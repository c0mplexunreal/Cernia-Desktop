#include "export/ExportMediaIO.h"

#include "media/AudioMixerEngine.h"
#include "media/FrameDecoder.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>

#pragma warning(push, 0)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#pragma warning(pop)

namespace cernia::exporter {
namespace {

struct AvFormatDeleter {
    void operator()(AVFormatContext* ctx) const noexcept { if (ctx) avformat_close_input(&ctx); }
};
struct AvCodecDeleter {
    void operator()(AVCodecContext* ctx) const noexcept { if (ctx) avcodec_free_context(&ctx); }
};
struct AvFrameDeleter {
    void operator()(AVFrame* frame) const noexcept { if (frame) av_frame_free(&frame); }
};
struct AvPacketDeleter {
    void operator()(AVPacket* packet) const noexcept { if (packet) av_packet_free(&packet); }
};
struct SwsDeleter {
    void operator()(SwsContext* ctx) const noexcept { if (ctx) sws_freeContext(ctx); }
};
struct SwrDeleter {
    void operator()(SwrContext* ctx) const noexcept { if (ctx) swr_free(&ctx); }
};

using FmtPtr = std::unique_ptr<AVFormatContext, AvFormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, AvCodecDeleter>;
using FramePtr = std::unique_ptr<AVFrame, AvFrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, AvPacketDeleter>;
using SwsPtr = std::unique_ptr<SwsContext, SwsDeleter>;
using SwrPtr = std::unique_ptr<SwrContext, SwrDeleter>;

enum AVPixelFormat selectExportD3D11Format(AVCodecContext* ctx, const enum AVPixelFormat* pixFmts) {
    const auto* desired = static_cast<const AVPixelFormat*>(ctx->opaque);
    for (const enum AVPixelFormat* p = pixFmts; *p != AV_PIX_FMT_NONE; ++p) {
        if (desired && *p == *desired) return *p;
    }
    return avcodec_default_get_format(ctx, pixFmts);
}

AVPixelFormat findExportD3D11PixFmt(const AVCodec* decoder) {
    if (!decoder) return AV_PIX_FMT_NONE;
    for (int i = 0;; ++i) {
        const AVCodecHWConfig* cfg = avcodec_get_hw_config(decoder, i);
        if (!cfg) break;
        if ((cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) &&
            cfg->device_type == AV_HWDEVICE_TYPE_D3D11VA) {
            return cfg->pix_fmt;
        }
    }
    return AV_PIX_FMT_NONE;
}

int64_t framePtsMs(const AVFrame* frame, const AVStream* stream) {
    if (!frame || !stream) return -1;
    int64_t pts = frame->best_effort_timestamp;
    if (pts == AV_NOPTS_VALUE) pts = frame->pts;
    if (pts == AV_NOPTS_VALUE) return -1;
    if (stream->start_time != AV_NOPTS_VALUE) pts -= stream->start_time;
    return av_rescale_q(pts, stream->time_base, AVRational{1, 1000});
}

int64_t streamTsForMs(const AVStream* stream, int64_t ms) {
    int64_t ts = av_rescale_q(std::max<int64_t>(0, ms), AVRational{1, 1000}, stream->time_base);
    if (stream->start_time != AV_NOPTS_VALUE) ts += stream->start_time;
    return ts;
}

}

struct SequentialVideoReader::Impl {
    FmtPtr fmt_;
    std::shared_ptr<void> hwDeviceHolder_;
    CodecPtr codec_;
    FramePtr frame_;
    FramePtr swFrame_;
    PacketPtr pkt_;
    SwsPtr sws_;
    AVPixelFormat hwPixFmt_ = AV_PIX_FMT_NONE;
    bool hwActive_ = false;
    int videoStreamIdx_ = -1;
    int activeClipId_ = -1;
    int srcW_ = 0;
    int srcH_ = 0;
    int swsW_ = 0;
    int swsH_ = 0;
    int swsFormat_ = -1;
    QImage lastDecodedFrame_;
    int64_t lastPtsMs_ = -1;
    bool eof_ = false;

    void resetResources() {
        sws_.reset();
        pkt_.reset();
        swFrame_.reset();
        frame_.reset();
        codec_.reset();
        hwDeviceHolder_.reset();
        fmt_.reset();
        hwPixFmt_ = AV_PIX_FMT_NONE;
        hwActive_ = false;
        videoStreamIdx_ = -1;
        srcW_ = 0;
        srcH_ = 0;
        swsW_ = 0;
        swsH_ = 0;
        swsFormat_ = -1;
        lastDecodedFrame_ = QImage();
        lastPtsMs_ = -1;
        eof_ = false;
    }

    void close() {
        resetResources();
        activeClipId_ = -1;
    }

    bool isOpen() const {
        return fmt_ && codec_ && videoStreamIdx_ >= 0;
    }

    void seekToMs(int64_t ms) {
        if (!fmt_ || !codec_ || videoStreamIdx_ < 0) return;
        const AVStream* stream = fmt_->streams[videoStreamIdx_];
        const int64_t ts = streamTsForMs(stream, ms);
        if (av_seek_frame(fmt_.get(), videoStreamIdx_, ts, AVSEEK_FLAG_BACKWARD) < 0) {
            const int64_t startTs = stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;
            av_seek_frame(fmt_.get(), videoStreamIdx_, startTs, AVSEEK_FLAG_BACKWARD);
        }
        avcodec_flush_buffers(codec_.get());
        lastPtsMs_ = -1;
        eof_ = false;
    }

    bool convertFrameToRgba(const AVFrame* frame) {
        if (!frame || frame->width <= 0 || frame->height <= 0 || frame->format < 0) return false;
        const AVFrame* pixelFrame = frame;
        if (hwActive_ && hwPixFmt_ != AV_PIX_FMT_NONE && frame->format == hwPixFmt_) {
            av_frame_unref(swFrame_.get());
            if (av_hwframe_transfer_data(swFrame_.get(), frame, 0) < 0) return false;
            pixelFrame = swFrame_.get();
        }
        if (lastDecodedFrame_.width() != pixelFrame->width || lastDecodedFrame_.height() != pixelFrame->height) {
            lastDecodedFrame_ = QImage(pixelFrame->width, pixelFrame->height, QImage::Format_RGBA8888);
            if (lastDecodedFrame_.isNull()) return false;
        }
        if (!sws_ || swsW_ != pixelFrame->width || swsH_ != pixelFrame->height || swsFormat_ != pixelFrame->format) {
            sws_.reset(sws_getContext(
                pixelFrame->width, pixelFrame->height, static_cast<AVPixelFormat>(pixelFrame->format),
                pixelFrame->width, pixelFrame->height, AV_PIX_FMT_RGBA,
                SWS_BILINEAR, nullptr, nullptr, nullptr));
            if (!sws_) return false;
            swsW_ = pixelFrame->width;
            swsH_ = pixelFrame->height;
            swsFormat_ = pixelFrame->format;
        }

        uint8_t* dstData[4] = { lastDecodedFrame_.bits(), nullptr, nullptr, nullptr };
        int dstLinesize[4] = { static_cast<int>(lastDecodedFrame_.bytesPerLine()), 0, 0, 0 };
        const int scaled = sws_scale(
            sws_.get(), pixelFrame->data, pixelFrame->linesize, 0, pixelFrame->height, dstData, dstLinesize);
        return scaled > 0;
    }

    bool open(const std::string& utf8Path, int clipId, int64_t initialSourceMs) {
        close();
        activeClipId_ = clipId;
        if (utf8Path.empty()) return false;

        AVFormatContext* rawFmt = nullptr;
        if (avformat_open_input(&rawFmt, utf8Path.c_str(), nullptr, nullptr) < 0) {
            resetResources();
            return false;
        }
        fmt_.reset(rawFmt);

        if (avformat_find_stream_info(fmt_.get(), nullptr) < 0) {
            resetResources();
            return false;
        }

        const int streamIndex = av_find_best_stream(fmt_.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (streamIndex < 0) {
            resetResources();
            return false;
        }
        const AVStream* stream = fmt_->streams[streamIndex];
        const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!decoder) {
            resetResources();
            return false;
        }

        auto openVideoCodec = [&](bool useHw) -> CodecPtr {
            CodecPtr ctx(avcodec_alloc_context3(decoder));
            if (!ctx || avcodec_parameters_to_context(ctx.get(), stream->codecpar) < 0) return {};
            hwDeviceHolder_.reset();
            hwPixFmt_ = AV_PIX_FMT_NONE;
            hwActive_ = false;
            if (useHw && cernia::media::isD3D11VaEnabled()) {
                const AVPixelFormat hwFmt = findExportD3D11PixFmt(decoder);
                if (hwFmt != AV_PIX_FMT_NONE && cernia::media::isD3D11VaAvailable()) {
                    auto sharedDev = cernia::media::acquireSharedD3D11VaDevice();
                    auto* rawHw = static_cast<AVBufferRef*>(sharedDev.get());
                    if (rawHw) {
                        hwDeviceHolder_ = std::move(sharedDev);
                        hwPixFmt_ = hwFmt;
                        ctx->hw_device_ctx = av_buffer_ref(rawHw);
                        ctx->opaque = &hwPixFmt_;
                        ctx->get_format = &selectExportD3D11Format;
                        ctx->thread_count = 1;
                        hwActive_ = true;
                    }
                }
            }
            if (!hwActive_) {
                ctx->thread_count = 0;
                ctx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
            }
            if (avcodec_open2(ctx.get(), decoder, nullptr) < 0) {
                hwDeviceHolder_.reset();
                hwPixFmt_ = AV_PIX_FMT_NONE;
                hwActive_ = false;
                return {};
            }
            return ctx;
        };

        CodecPtr codec = openVideoCodec(true);
        if (!codec) codec = openVideoCodec(false);
        if (!codec) {
            resetResources();
            return false;
        }

        FramePtr frame(av_frame_alloc());
        FramePtr swFrame(av_frame_alloc());
        PacketPtr packet(av_packet_alloc());
        if (!frame || !swFrame || !packet) {
            resetResources();
            return false;
        }

        const int width = codec->width;
        const int height = codec->height;
        if (width <= 0 || height <= 0) {
            resetResources();
            return false;
        }
        QImage canvas(width, height, QImage::Format_RGBA8888);
        if (canvas.isNull()) {
            resetResources();
            return false;
        }

        codec_ = std::move(codec);
        frame_ = std::move(frame);
        swFrame_ = std::move(swFrame);
        pkt_ = std::move(packet);
        videoStreamIdx_ = streamIndex;
        srcW_ = width;
        srcH_ = height;
        lastDecodedFrame_ = std::move(canvas);
        lastPtsMs_ = -1;
        eof_ = false;
        seekToMs(initialSourceMs);
        return true;
    }

    bool readFrameAt(int64_t targetSourceMs, QImage& outRgba, int64_t frameStepMs) {
        if (!fmt_ || !codec_ || !frame_ || !pkt_ || videoStreamIdx_ < 0) return false;
        const int64_t target = std::max<int64_t>(0, targetSourceMs);
        const int64_t holdThresholdMs = std::max<int64_t>(2, frameStepMs / 2);

        if (lastPtsMs_ >= 0 && target >= lastPtsMs_ && target - lastPtsMs_ < holdThresholdMs) {
            if (!lastDecodedFrame_.isNull()) {
                outRgba = lastDecodedFrame_;
                return true;
            }
        }

        if (lastPtsMs_ < 0 || target < lastPtsMs_ - 5 || target - lastPtsMs_ > 2000) {
            seekToMs(target);
        }

        if (lastPtsMs_ >= 0 && target <= lastPtsMs_) {
            if (!lastDecodedFrame_.isNull()) {
                outRgba = lastDecodedFrame_;
                return true;
            }
        }

        const AVStream* stream = fmt_->streams[videoStreamIdx_];
        while (true) {
            const int recv = avcodec_receive_frame(codec_.get(), frame_.get());
            if (recv == 0) {
                const int64_t ptsMs = framePtsMs(frame_.get(), stream);
                if (ptsMs >= 0 && ptsMs >= target - 8) {
                    const bool converted = convertFrameToRgba(frame_.get());
                    av_frame_unref(frame_.get());
                    if (!converted) return false;
                    lastPtsMs_ = ptsMs;
                    outRgba = lastDecodedFrame_;
                    return true;
                }
                if (ptsMs >= 0) {
                    if (!convertFrameToRgba(frame_.get())) {
                        av_frame_unref(frame_.get());
                        return false;
                    }
                    lastPtsMs_ = ptsMs;
                }
                av_frame_unref(frame_.get());
                continue;
            }
            if (recv == AVERROR_EOF) {
                if (lastPtsMs_ >= 0 && !lastDecodedFrame_.isNull()) {
                    outRgba = lastDecodedFrame_;
                    return true;
                }
                return false;
            }
            if (recv != AVERROR(EAGAIN)) return false;
            if (eof_) {
                if (lastPtsMs_ >= 0 && !lastDecodedFrame_.isNull()) {
                    outRgba = lastDecodedFrame_;
                    return true;
                }
                return false;
            }

            const int read = av_read_frame(fmt_.get(), pkt_.get());
            if (read < 0) {
                avcodec_send_packet(codec_.get(), nullptr);
                eof_ = true;
                continue;
            }
            if (pkt_->stream_index != videoStreamIdx_) {
                av_packet_unref(pkt_.get());
                continue;
            }
            const int sent = avcodec_send_packet(codec_.get(), pkt_.get());
            av_packet_unref(pkt_.get());
            if (sent < 0 && sent != AVERROR(EAGAIN)) return false;
        }
    }
};

SequentialVideoReader::SequentialVideoReader()
    : impl_(std::make_unique<Impl>()) {}

SequentialVideoReader::~SequentialVideoReader() = default;

bool SequentialVideoReader::open(const std::string& utf8Path, int clipId, int64_t initialSourceMs) {
    return impl_ && impl_->open(utf8Path, clipId, initialSourceMs);
}

void SequentialVideoReader::close() {
    if (impl_) impl_->close();
}

int SequentialVideoReader::activeClipId() const {
    return impl_ ? impl_->activeClipId_ : -1;
}

bool SequentialVideoReader::isOpen() const {
    return impl_ && impl_->isOpen();
}

bool SequentialVideoReader::readFrameAt(int64_t targetSourceMs, QImage& outRgba, int64_t frameStepMs) {
    return impl_ && impl_->readFrameAt(targetSourceMs, outRgba, frameStepMs);
}

struct SequentialAudioReader::Impl {
    FmtPtr fmt_;
    CodecPtr codec_;
    FramePtr frame_;
    PacketPtr pkt_;
    SwrPtr swr_;
    int audioStreamIdx_ = -1;
    int activeClipId_ = -1;
    bool hasAudio_ = false;
    bool eofReached_ = false;
    bool swrFlushed_ = false;
    int64_t skipUntilMs_ = 0;
    std::deque<float> residual_;

    void resetResources() {
        swr_.reset();
        pkt_.reset();
        frame_.reset();
        codec_.reset();
        fmt_.reset();
        audioStreamIdx_ = -1;
        hasAudio_ = false;
        eofReached_ = false;
        swrFlushed_ = false;
        skipUntilMs_ = 0;
        residual_.clear();
    }

    void close() {
        resetResources();
        activeClipId_ = -1;
    }

    bool open(const std::string& utf8Path, int clipId, int64_t seekSourceMs) {
        close();
        activeClipId_ = clipId;
        if (utf8Path.empty()) return false;

        AVFormatContext* rawFmt = nullptr;
        if (avformat_open_input(&rawFmt, utf8Path.c_str(), nullptr, nullptr) < 0) {
            resetResources();
            return false;
        }
        fmt_.reset(rawFmt);

        if (avformat_find_stream_info(fmt_.get(), nullptr) < 0) {
            resetResources();
            return false;
        }

        const int streamIndex = av_find_best_stream(fmt_.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (streamIndex < 0) {
            hasAudio_ = false;
            return true;
        }
        AVStream* stream = fmt_->streams[streamIndex];
        const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!decoder) {
            resetResources();
            return false;
        }

        CodecPtr codec(avcodec_alloc_context3(decoder));
        if (!codec || avcodec_parameters_to_context(codec.get(), stream->codecpar) < 0 ||
            avcodec_open2(codec.get(), decoder, nullptr) < 0) {
            resetResources();
            return false;
        }

        AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
        AVChannelLayout inLayout{};
        if (codec->ch_layout.nb_channels > 0) {
            av_channel_layout_copy(&inLayout, &codec->ch_layout);
        } else {
            av_channel_layout_default(&inLayout, 2);
        }
        if (inLayout.order == AV_CHANNEL_ORDER_UNSPEC) {
            av_channel_layout_default(&inLayout, inLayout.nb_channels > 0 ? inLayout.nb_channels : 2);
        }

        SwrContext* rawSwr = nullptr;
        const int swrRet = swr_alloc_set_opts2(
            &rawSwr,
            &outLayout, AV_SAMPLE_FMT_FLT, kSampleRate,
            &inLayout, codec->sample_fmt, codec->sample_rate,
            0, nullptr);
        av_channel_layout_uninit(&inLayout);
        if (swrRet < 0 || !rawSwr || swr_init(rawSwr) < 0) {
            if (rawSwr) swr_free(&rawSwr);
            resetResources();
            return false;
        }

        codec_ = std::move(codec);
        swr_.reset(rawSwr);
        frame_.reset(av_frame_alloc());
        pkt_.reset(av_packet_alloc());
        if (!frame_ || !pkt_) {
            resetResources();
            return false;
        }

        audioStreamIdx_ = streamIndex;
        hasAudio_ = true;
        eofReached_ = false;
        swrFlushed_ = false;
        residual_.clear();

        const int64_t clamped = std::max<int64_t>(0, seekSourceMs);
        const int64_t ts = streamTsForMs(stream, clamped);
        if (av_seek_frame(fmt_.get(), streamIndex, ts, AVSEEK_FLAG_BACKWARD) < 0) {
            const int64_t startTs = stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;
            av_seek_frame(fmt_.get(), streamIndex, startTs, AVSEEK_FLAG_BACKWARD);
        }
        avcodec_flush_buffers(codec_.get());
        skipUntilMs_ = clamped;
        return true;
    }

    size_t readInterleavedFrames(float* dst, size_t wantFrames) {
        if (!hasAudio_ || !fmt_ || !codec_ || !swr_ || !frame_ || !pkt_ || !dst || wantFrames == 0) {
            return 0;
        }

        const size_t wantSamples = wantFrames * kChannels;
        size_t written = 0;
        while (written < wantSamples && !residual_.empty()) {
            dst[written++] = residual_.front();
            residual_.pop_front();
        }
        if (written == wantSamples || eofReached_) return written / kChannels;

        const AVStream* stream = fmt_->streams[audioStreamIdx_];
        std::vector<float> tmp;
        while (written < wantSamples && !eofReached_) {
            const int recv = avcodec_receive_frame(codec_.get(), frame_.get());
            if (recv == 0) {
                const int64_t ptsMs = framePtsMs(frame_.get(), stream);
                if (skipUntilMs_ > 0 && ptsMs >= 0 && ptsMs + 20 < skipUntilMs_) {
                    av_frame_unref(frame_.get());
                    continue;
                }
                skipUntilMs_ = 0;

                const int outCap = swr_get_out_samples(swr_.get(), frame_->nb_samples);
                if (outCap > 0) {
                    tmp.resize(static_cast<size_t>(outCap) * kChannels);
                    uint8_t* outPtrs[1] = { reinterpret_cast<uint8_t*>(tmp.data()) };
                    const int converted = swr_convert(
                        swr_.get(), outPtrs, outCap,
                        const_cast<const uint8_t**>(frame_->extended_data), frame_->nb_samples);
                    if (converted > 0) {
                        const size_t total = static_cast<size_t>(converted) * kChannels;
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
                if (!swrFlushed_) {
                    swrFlushed_ = true;
                    const int delayed = swr_get_out_samples(swr_.get(), 0);
                    if (delayed > 0) {
                        tmp.resize(static_cast<size_t>(delayed) * kChannels);
                        uint8_t* outPtrs[1] = { reinterpret_cast<uint8_t*>(tmp.data()) };
                        const int flushed = swr_convert(swr_.get(), outPtrs, delayed, nullptr, 0);
                        if (flushed > 0) {
                            const size_t total = static_cast<size_t>(flushed) * kChannels;
                            const size_t copyCount = std::min(total, wantSamples - written);
                            std::copy_n(tmp.data(), copyCount, dst + written);
                            written += copyCount;
                            for (size_t i = copyCount; i < total; ++i) {
                                residual_.push_back(tmp[i]);
                            }
                        }
                    }
                }
                eofReached_ = true;
                break;
            }
            if (recv != AVERROR(EAGAIN)) {
                eofReached_ = true;
                break;
            }

            const int read = av_read_frame(fmt_.get(), pkt_.get());
            if (read < 0) {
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
        return written / kChannels;
    }
};

SequentialAudioReader::SequentialAudioReader()
    : impl_(std::make_unique<Impl>()) {}

SequentialAudioReader::~SequentialAudioReader() = default;

bool SequentialAudioReader::open(const std::string& utf8Path, int clipId, int64_t seekSourceMs) {
    return impl_ && impl_->open(utf8Path, clipId, seekSourceMs);
}

void SequentialAudioReader::close() {
    if (impl_) impl_->close();
}

int SequentialAudioReader::activeClipId() const {
    return impl_ ? impl_->activeClipId_ : -1;
}

bool SequentialAudioReader::hasAudio() const {
    return impl_ && impl_->hasAudio_;
}

size_t SequentialAudioReader::readInterleavedFrames(float* dst, size_t wantFrames) {
    return impl_ ? impl_->readInterleavedFrames(dst, wantFrames) : 0;
}

}
