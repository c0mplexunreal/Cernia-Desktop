#include "media/AudioMixerEngine.h"

#include "audio/WasapiAudioOutput.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>

#pragma warning(push, 0)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libswresample/swresample.h>
}
#pragma warning(pop)

namespace cernia::media {
namespace {

constexpr int kOutRate = cernia::audio::WasapiAudioOutput::kSampleRate;
constexpr int kOutChannels = cernia::audio::WasapiAudioOutput::kChannels;
constexpr int kBlockFrames = (kOutRate * 20) / 1000; // 960 frames = 20ms

struct AvFormatDeleter {
    void operator()(AVFormatContext* ctx) const noexcept { if (ctx) avformat_close_input(&ctx); }
};
struct AvCodecDeleter {
    void operator()(AVCodecContext* ctx) const noexcept { if (ctx) avcodec_free_context(&ctx); }
};
struct AvFrameDeleter {
    void operator()(AVFrame* f) const noexcept { if (f) av_frame_free(&f); }
};
struct AvPacketDeleter {
    void operator()(AVPacket* p) const noexcept { if (p) av_packet_free(&p); }
};
struct SwrDeleter {
    void operator()(SwrContext* s) const noexcept { if (s) swr_free(&s); }
};

using FmtPtr = std::unique_ptr<AVFormatContext, AvFormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, AvCodecDeleter>;
using FramePtr = std::unique_ptr<AVFrame, AvFrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, AvPacketDeleter>;
using SwrPtr = std::unique_ptr<SwrContext, SwrDeleter>;

int64_t framePtsMs(const AVFrame* frame, const AVStream* stream) {
    if (!frame || !stream) return 0;
    int64_t pts = frame->best_effort_timestamp;
    if (pts == AV_NOPTS_VALUE) pts = frame->pts;
    if (pts == AV_NOPTS_VALUE) return 0;
    if (stream->start_time != AV_NOPTS_VALUE) pts -= stream->start_time;
    return av_rescale_q(pts, stream->time_base, AVRational{1, 1000});
}

class TrackAudioStream {
public:
    int activeClipId = -1;
    bool hasAudio = false;
    bool eofReached = false;

    void close() {
        swr_.reset();
        frame_.reset();
        pkt_.reset();
        codec_.reset();
        fmt_.reset();
        audioStreamIdx_ = -1;
        openPath_.clear();
        fadeInRemaining_ = 0;
        activeClipId = -1;
        hasAudio = false;
        eofReached = false;
        residual_.clear();
        resampleBuf_.clear();
        resamplePos_ = 0.0;
    }

    bool openFor(const MixerAudioClip& clip, int64_t seekMs) {
        const bool reuse = hasAudio && fmt_ && codec_ && swr_ && audioStreamIdx_ >= 0 && openPath_ == clip.utf8Path;
        if (!reuse) {
            close();
        }
        activeClipId = clip.clipId;
        if (clip.utf8Path.empty()) return false;

        if (reuse) {
            eofReached = false;
            residual_.clear();
            resampleBuf_.clear();
            resamplePos_ = 0.0;
            fadeInRemaining_ = 240;
            AVStream* stream = fmt_->streams[audioStreamIdx_];
            int64_t seekTs = av_rescale_q(std::max<int64_t>(0, seekMs), AVRational{1, 1000}, stream->time_base);
            if (stream->start_time != AV_NOPTS_VALUE) seekTs += stream->start_time;
            if (av_seek_frame(fmt_.get(), audioStreamIdx_, seekTs, AVSEEK_FLAG_BACKWARD) < 0) {
                av_seek_frame(fmt_.get(), audioStreamIdx_, 0, AVSEEK_FLAG_BACKWARD);
            }
            avcodec_flush_buffers(codec_.get());
            skipUntilMs_ = std::max<int64_t>(0, seekMs);
            return true;
        }

        AVFormatContext* rawFmt = nullptr;
        if (avformat_open_input(&rawFmt, clip.utf8Path.c_str(), nullptr, nullptr) < 0) return false;
        fmt_.reset(rawFmt);

        if (avformat_find_stream_info(fmt_.get(), nullptr) < 0) {
            close();
            return false;
        }

        const int aIdx = av_find_best_stream(fmt_.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (aIdx < 0) {
            hasAudio = false;
            return false;
        }

        AVStream* stream = fmt_->streams[aIdx];
        const AVCodec* dec = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!dec) return false;

        CodecPtr codec(avcodec_alloc_context3(dec));
        if (!codec || avcodec_parameters_to_context(codec.get(), stream->codecpar) < 0 ||
            avcodec_open2(codec.get(), dec, nullptr) < 0) {
            return false;
        }

        AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
        AVChannelLayout inLayout{};
        if (codec->ch_layout.nb_channels > 0) av_channel_layout_copy(&inLayout, &codec->ch_layout);
        else av_channel_layout_default(&inLayout, 2);

        SwrContext* rawSwr = nullptr;
        const int swrRet = swr_alloc_set_opts2(
            &rawSwr, &outLayout, AV_SAMPLE_FMT_FLT, kOutRate,
            &inLayout, codec->sample_fmt, codec->sample_rate, 0, nullptr);
        av_channel_layout_uninit(&inLayout);
        if (swrRet < 0 || !rawSwr || swr_init(rawSwr) < 0) {
            if (rawSwr) swr_free(&rawSwr);
            return false;
        }

        codec_ = std::move(codec);
        swr_.reset(rawSwr);
        frame_.reset(av_frame_alloc());
        pkt_.reset(av_packet_alloc());
        if (!frame_ || !pkt_) {
            close();
            return false;
        }

        audioStreamIdx_ = aIdx;
        openPath_ = clip.utf8Path;
        fadeInRemaining_ = 240;
        hasAudio = true;
        eofReached = false;

        int64_t seekTs = av_rescale_q(std::max<int64_t>(0, seekMs), AVRational{1, 1000}, stream->time_base);
        if (stream->start_time != AV_NOPTS_VALUE) seekTs += stream->start_time;
        if (av_seek_frame(fmt_.get(), aIdx, seekTs, AVSEEK_FLAG_BACKWARD) < 0) {
            av_seek_frame(fmt_.get(), aIdx, 0, AVSEEK_FLAG_BACKWARD);
        }
        avcodec_flush_buffers(codec_.get());
        skipUntilMs_ = std::max<int64_t>(0, seekMs);
        return true;
    }

    size_t readFrames(float* dst, size_t wantFrames) {
        if (!hasAudio || !fmt_ || !codec_ || !swr_) return 0;

        const size_t wantSamples = wantFrames * kOutChannels;
        size_t written = 0;

        while (written < wantSamples && !residual_.empty()) {
            dst[written++] = residual_.front();
            residual_.pop_front();
        }

        AVStream* stream = fmt_->streams[audioStreamIdx_];
        std::vector<float> tmp;

        while (written < wantSamples && !eofReached) {
            const int recv = avcodec_receive_frame(codec_.get(), frame_.get());
            if (recv == 0) {
                const int64_t ptsMs = framePtsMs(frame_.get(), stream);
                if (skipUntilMs_ > 0 && ptsMs + 20 < skipUntilMs_) {
                    av_frame_unref(frame_.get());
                    continue;
                }
                skipUntilMs_ = 0;

                const int outCap = swr_get_out_samples(swr_.get(), frame_->nb_samples);
                if (outCap > 0) {
                    tmp.resize(static_cast<size_t>(outCap) * kOutChannels);
                    uint8_t* outPtrs[1] = { reinterpret_cast<uint8_t*>(tmp.data()) };
                    const int converted = swr_convert(
                        swr_.get(), outPtrs, outCap,
                        const_cast<const uint8_t**>(frame_->extended_data), frame_->nb_samples);
                    if (converted > 0) {
                        const size_t total = static_cast<size_t>(converted) * kOutChannels;
                        const size_t copyCount = std::min(total, wantSamples - written);
                        std::copy_n(tmp.data(), copyCount, dst + written);
                        written += copyCount;
                        for (size_t i = copyCount; i < total; ++i) {
                            residual_.push_back(tmp[i]);
                        }
                    }
                }
                av_frame_unref(frame_.get());
                continue;
            }
            if (recv == AVERROR_EOF) {
                eofReached = true;
                break;
            }
            if (recv != AVERROR(EAGAIN)) {
                eofReached = true;
                break;
            }
            const int rd = av_read_frame(fmt_.get(), pkt_.get());
            if (rd < 0) {
                avcodec_send_packet(codec_.get(), nullptr);
                continue;
            }
            if (pkt_->stream_index != audioStreamIdx_) {
                av_packet_unref(pkt_.get());
                continue;
            }
            avcodec_send_packet(codec_.get(), pkt_.get());
            av_packet_unref(pkt_.get());
        }

        const size_t gotFrames = written / kOutChannels;
        if (fadeInRemaining_ > 0 && gotFrames > 0) {
            const size_t rampFrames = std::min(gotFrames, static_cast<size_t>(fadeInRemaining_));
            for (size_t i = 0; i < rampFrames; ++i) {
                const float gain = static_cast<float>(240 - fadeInRemaining_ + 1) / 240.0f;
                dst[i * kOutChannels] *= gain;
                dst[i * kOutChannels + 1] *= gain;
                --fadeInRemaining_;
            }
        }
        return gotFrames;
    }

    size_t readResampled(float* dst, size_t wantFrames, double speed) {
        speed = std::clamp(speed, 0.05, 4.0);
        if (wantFrames == 0) return 0;
        const size_t needFrames = static_cast<size_t>(
            std::floor(resamplePos_ + static_cast<double>(wantFrames - 1) * speed)) + 2;
        while (resampleBuf_.size() / kOutChannels < needFrames) {
            const size_t missing = needFrames - resampleBuf_.size() / kOutChannels;
            std::vector<float> tmp(missing * kOutChannels);
            const size_t got = readFrames(tmp.data(), missing);
            if (got == 0) break;
            resampleBuf_.insert(resampleBuf_.end(), tmp.begin(), tmp.begin() + got * kOutChannels);
            if (got < missing) break;
        }
        const size_t avail = resampleBuf_.size() / kOutChannels;
        for (size_t f = 0; f < wantFrames; ++f) {
            const double pos = resamplePos_ + static_cast<double>(f) * speed;
            const size_t i0 = static_cast<size_t>(std::floor(pos));
            const double frac = pos - static_cast<double>(i0);
            for (int ch = 0; ch < kOutChannels; ++ch) {
                if (i0 + 1 >= avail) {
                    dst[f * kOutChannels + ch] = 0.0f;
                } else {
                    dst[f * kOutChannels + ch] = static_cast<float>(
                        resampleBuf_[i0 * kOutChannels + ch] * (1.0 - frac) +
                        resampleBuf_[(i0 + 1) * kOutChannels + ch] * frac);
                }
            }
        }
        const double advance = resamplePos_ + static_cast<double>(wantFrames) * speed;
        const size_t consume = static_cast<size_t>(std::floor(advance));
        resamplePos_ = advance - static_cast<double>(consume);
        if (consume > 0) {
            const size_t n = std::min(consume, avail);
            resampleBuf_.erase(resampleBuf_.begin(), resampleBuf_.begin() + n * kOutChannels);
            if (n < consume) resamplePos_ = 0.0;
        }
        return wantFrames;
    }

private:
    FmtPtr fmt_;
    CodecPtr codec_;
    FramePtr frame_;
    PacketPtr pkt_;
    SwrPtr swr_;
    int audioStreamIdx_ = -1;
    int64_t skipUntilMs_ = 0;
    std::deque<float> residual_;
    std::vector<float> resampleBuf_;
    double resamplePos_ = 0.0;
    std::string openPath_;
    int fadeInRemaining_ = 0;
};

float softClipSample(float x) {
    if (x >= -0.9f && x <= 0.9f) return x;
    return std::clamp(std::tanh(x), -1.0f, 1.0f);
}

}

void mixAndClampFloat(float* dst, const float* src, size_t sampleCount, float gain) {
    for (size_t i = 0; i < sampleCount; ++i) {
        dst[i] = softClipSample(dst[i] + src[i] * gain);
    }
}

double evaluateMixerClipSpeedAt(const MixerAudioClip& clip, int64_t timelineMs) {
    const double base = std::clamp(clip.speed, 0.05, 4.0);
    if (clip.speedKeyframes.empty()) return base;
    const int64_t relMs = std::max<int64_t>(0, timelineMs - clip.clipStartMs);
    return std::clamp(cernia::timeline::evaluateNumericTrack(clip.speedKeyframes, relMs, base), 0.05, 4.0);
}

float evaluateMixerClipVolumeAt(const MixerAudioClip& clip, int64_t timelineMs, float fallbackVolume) {
    const float base = std::clamp(fallbackVolume, 0.0f, 2.0f);
    if (clip.volumeKeyframes.empty()) return base;
    const int64_t relMs = std::max<int64_t>(0, timelineMs - clip.clipStartMs);
    return static_cast<float>(std::clamp(
        cernia::timeline::evaluateNumericTrack(clip.volumeKeyframes, relMs, static_cast<double>(base)),
        0.0, 2.0));
}

int64_t integrateMixerClipSourceMs(const MixerAudioClip& clip, int64_t timelineMs) {
    const int64_t elapsed = std::max<int64_t>(0, timelineMs - clip.timelineStartMs);
    if (elapsed == 0) return clip.sourceInMs;
    if (clip.speedKeyframes.empty()) {
        return clip.sourceInMs + std::llround(static_cast<double>(elapsed) * std::clamp(clip.speed, 0.05, 4.0));
    }
    constexpr int kSteps = 32;
    const double dt = static_cast<double>(elapsed) / static_cast<double>(kSteps);
    double acc = 0.0;
    double prev = evaluateMixerClipSpeedAt(clip, clip.timelineStartMs);
    for (int i = 1; i <= kSteps; ++i) {
        const int64_t tMs = clip.timelineStartMs + std::llround(dt * static_cast<double>(i));
        const double cur = evaluateMixerClipSpeedAt(clip, tMs);
        acc += 0.5 * (prev + cur) * dt;
        prev = cur;
    }
    return clip.sourceInMs + std::llround(acc);
}

AudioMixerEngine::AudioMixerEngine(
    cernia::audio::WasapiAudioOutput* output,
    std::shared_ptr<cernia::timeline::LiveTrackFlags> trackFlags)
    : output_(output)
    , trackFlags_(std::move(trackFlags))
    , worker_(&AudioMixerEngine::workerLoop, this) {}

AudioMixerEngine::~AudioMixerEngine() {
    stop();
}

void AudioMixerEngine::startPlayback(MixerJob job) {
    cancelCurrent_.store(true, std::memory_order_release);
    if (output_) output_->clearRing();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        pendingJob_ = std::move(job);
    }
    cv_.notify_one();
}

void AudioMixerEngine::setClipVolume(int clipId, float volume) {
    std::lock_guard<std::mutex> lock(volMutex_);
    liveClipVolumes_[clipId] = std::clamp(volume, 0.0f, 2.0f);
}

void AudioMixerEngine::pause() {
    cancelCurrent_.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingJob_.reset();
    }
    if (output_) output_->clearRing();
}

void AudioMixerEngine::stop() {
    cancelCurrent_.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
        pendingJob_.reset();
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

float AudioMixerEngine::lookupClipVolume(int clipId, float fallback) const {
    std::lock_guard<std::mutex> lock(volMutex_);
    const auto it = liveClipVolumes_.find(clipId);
    return it != liveClipVolumes_.end() ? it->second : fallback;
}

void AudioMixerEngine::workerLoop() {
    while (true) {
        MixerJob job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return stopping_ || pendingJob_.has_value(); });
            if (stopping_) break;
            job = std::move(*pendingJob_);
            pendingJob_.reset();
            cancelCurrent_.store(false, std::memory_order_release);
        }

        if (!output_ || job.endMs <= job.startMs) continue;
        runJob(job, cancelCurrent_);
    }
}

void AudioMixerEngine::runJob(const MixerJob& job, const std::atomic<bool>& cancelFlag) {
    const size_t trackCount = job.clipsByTrack.size();
    std::vector<TrackAudioStream> streams(trackCount);
    std::vector<bool> wasAudible(trackCount, false);
    std::vector<float> mixBuf(static_cast<size_t>(kBlockFrames) * kOutChannels, 0.0f);
    std::vector<float> trackBuf(static_cast<size_t>(kBlockFrames) * kOutChannels, 0.0f);

    for (size_t t = 0; t < trackCount; ++t) {
        const MixerAudioClip* firstClip = nullptr;
        for (const auto& c : job.clipsByTrack[t]) {
            if (c.timelineEndMs > job.startMs) {
                firstClip = &c;
                break;
            }
        }
        if (firstClip) {
            const int64_t initSourceMs = integrateMixerClipSourceMs(*firstClip, std::max(job.startMs, firstClip->timelineStartMs));
            streams[t].openFor(*firstClip, initSourceMs);
        }
    }

    int64_t cursorMs = job.startMs;
    while (cursorMs < job.endMs && !cancelFlag.load(std::memory_order_acquire) && !stopping_) {
        const int64_t blockMs = std::min<int64_t>(20, job.endMs - cursorMs);
        const size_t blockFrames = std::max<size_t>(1, static_cast<size_t>((blockMs * kOutRate) / 1000));
        const size_t blockSamples = blockFrames * kOutChannels;
        std::fill_n(mixBuf.data(), blockSamples, 0.0f);

        for (size_t t = 0; t < trackCount; ++t) {
            const bool audible = !trackFlags_
                ? true
                : (job.useAudioTracks
                    ? trackFlags_->isAudioTrackAudible(static_cast<int>(t))
                    : trackFlags_->isTrackAudible(static_cast<int>(t)));
            const MixerAudioClip* activeClip = nullptr;
            for (const auto& c : job.clipsByTrack[t]) {
                if (cursorMs >= c.timelineStartMs && cursorMs < c.timelineEndMs) {
                    activeClip = &c;
                    break;
                }
            }

            if (!activeClip || !audible) {
                if (!activeClip && streams[t].activeClipId >= 0) {
                    bool awaitingStart = false;
                    for (const auto& c : job.clipsByTrack[t]) {
                        if (c.clipId == streams[t].activeClipId && c.timelineStartMs > cursorMs) {
                            awaitingStart = true;
                            break;
                        }
                    }
                    if (!awaitingStart) {
                        streams[t].close();
                    }
                }
                wasAudible[t] = audible;
                continue;
            }

            const bool needsReopen = (streams[t].activeClipId != activeClip->clipId) || !wasAudible[t];
            if (needsReopen) {
                const int64_t sourceMs = integrateMixerClipSourceMs(*activeClip, cursorMs);
                streams[t].openFor(*activeClip, sourceMs);
            }
            wasAudible[t] = true;

            if (!streams[t].hasAudio) continue;

            std::fill_n(trackBuf.data(), blockSamples, 0.0f);
            const double speed = evaluateMixerClipSpeedAt(*activeClip, cursorMs);
            const size_t gotFrames = std::abs(speed - 1.0) > 0.005
                ? streams[t].readResampled(trackBuf.data(), blockFrames, speed)
                : streams[t].readFrames(trackBuf.data(), blockFrames);
            if (gotFrames > 0) {
                double fadeFactor = 1.0;
                const int64_t durMs = activeClip->clipDurationMs;
                if (durMs > 0) {
                    const int64_t relMs = cursorMs - activeClip->clipStartMs;
                    const int64_t sIn = std::clamp<int64_t>(activeClip->fadeInMs, 0, durMs);
                    const int64_t sOut = std::clamp<int64_t>(activeClip->fadeOutMs, 0, durMs);
                    if (sIn > 0 && relMs < sIn) fadeFactor = std::min(fadeFactor, static_cast<double>(std::max<int64_t>(0, relMs)) / static_cast<double>(sIn));
                    const int64_t rem = durMs - relMs;
                    if (sOut > 0 && rem < sOut) fadeFactor = std::min(fadeFactor, static_cast<double>(std::max<int64_t>(0, rem)) / static_cast<double>(sOut));
                    fadeFactor = std::clamp(fadeFactor, 0.0, 1.0);
                }
                const float liveFallback = lookupClipVolume(activeClip->clipId, activeClip->volume);
                const float gain = evaluateMixerClipVolumeAt(*activeClip, cursorMs, liveFallback) * static_cast<float>(fadeFactor);
                mixAndClampFloat(mixBuf.data(), trackBuf.data(), gotFrames * kOutChannels, gain);
            }
        }

        if (!output_->writePcm(mixBuf.data(), blockFrames, cancelFlag)) {
            break;
        }
        cursorMs += blockMs;
    }

    for (auto& s : streams) s.close();
}

}
