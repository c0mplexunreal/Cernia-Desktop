#include "media/WaveformWorker.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#pragma warning(push, 0)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libswresample/swresample.h>
}
#pragma warning(pop)

namespace cernia::media {
namespace {

struct AvFormatDeleter {
    void operator()(AVFormatContext* ctx) const noexcept {
        if (ctx) avformat_close_input(&ctx);
    }
};

struct AvCodecDeleter {
    void operator()(AVCodecContext* ctx) const noexcept {
        if (ctx) avcodec_free_context(&ctx);
    }
};

struct AvFrameDeleter {
    void operator()(AVFrame* frame) const noexcept {
        if (frame) av_frame_free(&frame);
    }
};

struct AvPacketDeleter {
    void operator()(AVPacket* packet) const noexcept {
        if (packet) av_packet_free(&packet);
    }
};

struct SwrDeleter {
    void operator()(SwrContext* swr) const noexcept {
        if (swr) swr_free(&swr);
    }
};

using FmtPtr = std::unique_ptr<AVFormatContext, AvFormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, AvCodecDeleter>;
using FramePtr = std::unique_ptr<AVFrame, AvFrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, AvPacketDeleter>;
using SwrPtr = std::unique_ptr<SwrContext, SwrDeleter>;

std::string ffErrorString(int errnum) {
    char buf[AV_ERROR_MAX_STRING_SIZE]{};
    av_make_error_string(buf, sizeof(buf), errnum);
    return std::string(buf);
}

}

bool extractWaveformPeaksSync(
    const std::string& utf8Path,
    std::vector<float>& peaksOut,
    std::string& errorOut,
    int stepMs) {
    peaksOut.clear();
    errorOut.clear();
    if (utf8Path.empty()) {
        errorOut = "Empty file path";
        return false;
    }

    AVFormatContext* rawFmt = nullptr;
    int ret = avformat_open_input(&rawFmt, utf8Path.c_str(), nullptr, nullptr);
    if (ret < 0) {
        errorOut = "Failed to open audio file: " + ffErrorString(ret);
        return false;
    }
    FmtPtr fmt(rawFmt);

    ret = avformat_find_stream_info(fmt.get(), nullptr);
    if (ret < 0) {
        errorOut = "Failed to read stream info: " + ffErrorString(ret);
        return false;
    }

    const int audioIdx = av_find_best_stream(fmt.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audioIdx < 0) {
        return true;
    }

    AVStream* stream = fmt->streams[audioIdx];
    const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!decoder) {
        errorOut = "Unsupported audio codec";
        return false;
    }

    CodecPtr codec(avcodec_alloc_context3(decoder));
    if (!codec) {
        errorOut = "Failed to allocate decoder context";
        return false;
    }
    ret = avcodec_parameters_to_context(codec.get(), stream->codecpar);
    if (ret < 0) {
        errorOut = "Failed to copy codec parameters: " + ffErrorString(ret);
        return false;
    }
    ret = avcodec_open2(codec.get(), decoder, nullptr);
    if (ret < 0) {
        errorOut = "Failed to open decoder: " + ffErrorString(ret);
        return false;
    }

    AVChannelLayout inLayout{};
    if (codec->ch_layout.nb_channels > 0) {
        ret = av_channel_layout_copy(&inLayout, &codec->ch_layout);
        if (ret < 0) {
            errorOut = "Failed to copy channel layout: " + ffErrorString(ret);
            return false;
        }
    } else {
        av_channel_layout_default(&inLayout, 2);
    }

    constexpr int kWaveformRate = 8000;
    AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_MONO;
    SwrContext* rawSwr = nullptr;
    const int swrRet = swr_alloc_set_opts2(
        &rawSwr,
        &outLayout,
        AV_SAMPLE_FMT_FLT,
        kWaveformRate,
        &inLayout,
        codec->sample_fmt,
        codec->sample_rate,
        0,
        nullptr);
    av_channel_layout_uninit(&inLayout);
    if (swrRet < 0) {
        if (rawSwr) swr_free(&rawSwr);
        errorOut = "Failed to allocate audio converter: " + ffErrorString(swrRet);
        return false;
    }
    if (!rawSwr) {
        errorOut = "Failed to allocate audio converter";
        return false;
    }
    SwrPtr swr(rawSwr);
    ret = swr_init(swr.get());
    if (ret < 0) {
        errorOut = "Failed to initialize audio converter: " + ffErrorString(ret);
        return false;
    }

    FramePtr frame(av_frame_alloc());
    PacketPtr packet(av_packet_alloc());
    if (!frame || !packet) {
        errorOut = "Failed to allocate FFmpeg frame/packet";
        return false;
    }

    const int safeStepMs = std::max(1, stepMs);
    const int samplesPerBucket = std::max(1, (kWaveformRate * safeStepMs) / 1000);
    constexpr size_t kMaxPeaks = 90000;
    double bucketSumSq = 0.0;
    float bucketPeak = 0.0f;
    int bucketSamples = 0;
    bool reachedLimit = false;
    std::vector<float> converted;

    auto consume = [&](const float* samples, size_t count) {
        for (size_t i = 0; i < count; ++i) {
            const float a = std::min(1.0f, std::abs(samples[i]));
            bucketPeak = std::max(bucketPeak, a);
            bucketSumSq += static_cast<double>(a) * static_cast<double>(a);
            ++bucketSamples;
            if (bucketSamples < samplesPerBucket) continue;
            const float rms = static_cast<float>(std::sqrt(
                bucketSumSq / static_cast<double>(bucketSamples)));
            const float level = std::clamp(rms * 0.78f + bucketPeak * 0.22f, 0.0f, 1.0f);
            peaksOut.push_back(level);
            bucketSumSq = 0.0;
            bucketPeak = 0.0f;
            bucketSamples = 0;
            if (peaksOut.size() >= kMaxPeaks) {
                reachedLimit = true;
                return;
            }
        }
    };

    auto convertFrame = [&](const AVFrame* decoded) -> bool {
        const int outCap = swr_get_out_samples(swr.get(), decoded->nb_samples);
        if (outCap <= 0) return true;
        converted.resize(static_cast<size_t>(outCap));
        uint8_t* outPtrs[1] = { reinterpret_cast<uint8_t*>(converted.data()) };
        const int sampleCount = swr_convert(
            swr.get(),
            outPtrs,
            outCap,
            const_cast<const uint8_t**>(decoded->extended_data),
            decoded->nb_samples);
        if (sampleCount < 0) {
            errorOut = "Failed to convert audio: " + ffErrorString(sampleCount);
            return false;
        }
        consume(converted.data(), static_cast<size_t>(sampleCount));
        return true;
    };

    bool decoderFlushed = false;
    while (!reachedLimit) {
        const int recv = avcodec_receive_frame(codec.get(), frame.get());
        if (recv == 0) {
            if (!convertFrame(frame.get())) return false;
            av_frame_unref(frame.get());
            continue;
        }
        if (recv == AVERROR_EOF) break;
        if (recv != AVERROR(EAGAIN)) {
            errorOut = "Decode error: " + ffErrorString(recv);
            return false;
        }
        if (decoderFlushed) break;

        const int rd = av_read_frame(fmt.get(), packet.get());
        if (rd < 0) {
            decoderFlushed = true;
            avcodec_send_packet(codec.get(), nullptr);
            continue;
        }
        if (packet->stream_index != audioIdx) {
            av_packet_unref(packet.get());
            continue;
        }
        const int sendRet = avcodec_send_packet(codec.get(), packet.get());
        av_packet_unref(packet.get());
        if (sendRet < 0 && sendRet != AVERROR(EAGAIN)) {
            errorOut = "Failed to send audio packet: " + ffErrorString(sendRet);
            return false;
        }
    }

    if (!reachedLimit) {
        while (true) {
            const int outCap = swr_get_out_samples(swr.get(), 0);
            if (outCap <= 0) break;
            converted.resize(static_cast<size_t>(outCap));
            uint8_t* outPtrs[1] = { reinterpret_cast<uint8_t*>(converted.data()) };
            const int sampleCount = swr_convert(swr.get(), outPtrs, outCap, nullptr, 0);
            if (sampleCount < 0) {
                errorOut = "Failed to flush audio converter: " + ffErrorString(sampleCount);
                return false;
            }
            if (sampleCount == 0) break;
            consume(converted.data(), static_cast<size_t>(sampleCount));
            if (reachedLimit) break;
        }
    }
    if (!reachedLimit && bucketSamples > 0) {
        const float rms = static_cast<float>(std::sqrt(
            bucketSumSq / static_cast<double>(bucketSamples)));
        peaksOut.push_back(std::clamp(rms * 0.78f + bucketPeak * 0.22f, 0.0f, 1.0f));
    }
    return true;
}

WaveformWorker::WaveformWorker(ReadyCallback onReady)
    : onReady_(std::move(onReady))
    , worker_(&WaveformWorker::workerLoop, this) {}

WaveformWorker::~WaveformWorker() {
    stop();
}

void WaveformWorker::enqueue(int sourceId, const std::string& utf8Path) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        for (auto& job : queue_) {
            if (job.sourceId == sourceId) {
                job.utf8Path = utf8Path;
                return;
            }
        }
        queue_.push_back(Job{sourceId, utf8Path});
    }
    cv_.notify_one();
}

void WaveformWorker::clearPending() {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.clear();
}

void WaveformWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
        queue_.clear();
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void WaveformWorker::workerLoop() {
    while (true) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return stopping_ || !queue_.empty(); });
            if (stopping_) break;
            job = std::move(queue_.front());
            queue_.pop_front();
        }

        std::vector<float> peaks;
        std::string error;
        extractWaveformPeaksSync(job.utf8Path, peaks, error, kWaveformPeakStepMs);
        if (onReady_) {
            onReady_(job.sourceId, std::move(peaks));
        }
    }
}

}
