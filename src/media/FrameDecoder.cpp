#include "media/FrameDecoder.h"

#include <algorithm>
#include <cmath>
#include <memory>

#pragma warning(push, 0)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
}
#pragma warning(pop)

namespace cernia::media {
namespace {

constexpr size_t kMaxPlaybackQueue = 24;
std::atomic<bool> gD3D11VaEnabled{true};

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
    void operator()(AVFrame* f) const noexcept {
        if (f) av_frame_free(&f);
    }
};

struct AvPacketDeleter {
    void operator()(AVPacket* p) const noexcept {
        if (p) av_packet_free(&p);
    }
};

struct SwsDeleter {
    void operator()(SwsContext* s) const noexcept {
        if (s) sws_freeContext(s);
    }
};

using FmtPtr = std::unique_ptr<AVFormatContext, AvFormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, AvCodecDeleter>;
using FramePtr = std::unique_ptr<AVFrame, AvFrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, AvPacketDeleter>;
using SwsPtr = std::unique_ptr<SwsContext, SwsDeleter>;

enum AVPixelFormat selectD3D11Format(AVCodecContext* ctx, const enum AVPixelFormat* pixFmts) {
    const auto* desired = static_cast<const AVPixelFormat*>(ctx->opaque);
    for (const enum AVPixelFormat* p = pixFmts; *p != AV_PIX_FMT_NONE; ++p) {
        if (desired && *p == *desired) return *p;
    }
    return avcodec_default_get_format(ctx, pixFmts);
}

AVPixelFormat findD3D11HwPixFmt(const AVCodec* decoder) {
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

std::string ffErrorString(int errnum) {
    char buf[AV_ERROR_MAX_STRING_SIZE]{};
    av_make_error_string(buf, sizeof(buf), errnum);
    return std::string(buf);
}

int64_t framePtsMs(const AVFrame* frame, const AVStream* stream) {
    if (!frame || !stream) return 0;
    int64_t pts = frame->best_effort_timestamp;
    if (pts == AV_NOPTS_VALUE) {
        pts = frame->pts;
    }
    if (pts == AV_NOPTS_VALUE) {
        return 0;
    }
    if (stream->start_time != AV_NOPTS_VALUE) {
        pts -= stream->start_time;
    }
    return av_rescale_q(pts, stream->time_base, AVRational{1, 1000});
}

void computeScaledSize(int srcW, int srcH, int maxEdge, int& dstW, int& dstH) {
    if (srcW <= 0 || srcH <= 0 || maxEdge <= 0) {
        dstW = 0;
        dstH = 0;
        return;
    }
    const int longest = std::max(srcW, srcH);
    if (longest <= maxEdge) {
        dstW = srcW;
        dstH = srcH;
        return;
    }
    const double scale = static_cast<double>(maxEdge) / static_cast<double>(longest);
    dstW = std::max(2, (static_cast<int>(std::llround(srcW * scale)) / 2) * 2);
    dstH = std::max(2, (static_cast<int>(std::llround(srcH * scale)) / 2) * 2);
}

class DecoderSession {
public:
    bool isOpenFor(const std::string& path) const {
        return fmt_ && codec_ && videoStreamIdx_ >= 0 && openPath_ == path;
    }

    int64_t lastDecodedPtsMs() const { return lastDecodedPtsMs_; }

    void close() {
        sws_.reset();
        swFrame_.reset();
        frame_.reset();
        pkt_.reset();
        codec_.reset();
        hwDeviceHolder_.reset();
        fmt_.reset();
        hwPixFmt_ = AV_PIX_FMT_NONE;
        hwActive_ = false;
        videoStreamIdx_ = -1;
        openPath_.clear();
        lastDecodedPtsMs_ = -1;
        lastScaledPtsMs_ = -1;
        swsSrcW_ = 0;
        swsSrcH_ = 0;
        swsSrcFmt_ = AV_PIX_FMT_NONE;
        swsMaxEdge_ = 0;
        dstW_ = 0;
        dstH_ = 0;
    }

    bool open(const std::string& utf8Path, std::string& errorOut, bool allowHw = true) {
        close();
        if (utf8Path.empty()) {
            errorOut = "Empty file path";
            return false;
        }

        AVFormatContext* rawFmt = nullptr;
        int ret = avformat_open_input(&rawFmt, utf8Path.c_str(), nullptr, nullptr);
        if (ret < 0) {
            errorOut = "Failed to open media: " + ffErrorString(ret);
            return false;
        }
        fmt_.reset(rawFmt);

        ret = avformat_find_stream_info(fmt_.get(), nullptr);
        if (ret < 0) {
            errorOut = "Failed to read stream info: " + ffErrorString(ret);
            close();
            return false;
        }

        const int vIdx = av_find_best_stream(fmt_.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (vIdx < 0) {
            errorOut = "No video stream found";
            close();
            return false;
        }

        AVStream* stream = fmt_->streams[vIdx];
        const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!decoder) {
            errorOut = "Unsupported video codec";
            close();
            return false;
        }

        auto openCodec = [&](bool useHw) -> bool {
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
            hwDeviceHolder_.reset();
            hwPixFmt_ = AV_PIX_FMT_NONE;
            hwActive_ = false;

            if (useHw && allowHw && isD3D11VaEnabled()) {
                const AVPixelFormat hwFmt = findD3D11HwPixFmt(decoder);
                if (hwFmt != AV_PIX_FMT_NONE && isD3D11VaAvailable()) {
                    auto sharedDev = acquireSharedD3D11VaDevice();
                    auto* rawHw = static_cast<AVBufferRef*>(sharedDev.get());
                    if (rawHw) {
                        hwDeviceHolder_ = std::move(sharedDev);
                        hwPixFmt_ = hwFmt;
                        codec->hw_device_ctx = av_buffer_ref(rawHw);
                        codec->opaque = &hwPixFmt_;
                        codec->get_format = &selectD3D11Format;
                        codec->thread_count = 1;
                        hwActive_ = true;
                    }
                }
            }
            if (!hwActive_) {
                codec->thread_count = 0;
                codec->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
            }
            ret = avcodec_open2(codec.get(), decoder, nullptr);
            if (ret < 0) {
                hwDeviceHolder_.reset();
                hwPixFmt_ = AV_PIX_FMT_NONE;
                hwActive_ = false;
                errorOut = "Failed to open decoder: " + ffErrorString(ret);
                return false;
            }
            codec_ = std::move(codec);
            return true;
        };

        if (!openCodec(true)) {
            if (!openCodec(false)) {
                close();
                return false;
            }
        }

        frame_.reset(av_frame_alloc());
        swFrame_.reset(av_frame_alloc());
        pkt_.reset(av_packet_alloc());
        if (!frame_ || !swFrame_ || !pkt_) {
            errorOut = "Failed to allocate FFmpeg frame/packet";
            close();
            return false;
        }

        videoStreamIdx_ = vIdx;
        openPath_ = utf8Path;
        lastDecodedPtsMs_ = -1;
        lastScaledPtsMs_ = -1;
        return true;
    }

    bool seekTo(int64_t targetMs) {
        if (!fmt_ || !codec_ || videoStreamIdx_ < 0) {
            return false;
        }
        AVStream* stream = fmt_->streams[videoStreamIdx_];
        const int64_t safeTargetMs = std::max<int64_t>(0, targetMs);
        int64_t seekTs = av_rescale_q(safeTargetMs, AVRational{1, 1000}, stream->time_base);
        if (stream->start_time != AV_NOPTS_VALUE) {
            seekTs += stream->start_time;
        }
        if (av_seek_frame(fmt_.get(), videoStreamIdx_, seekTs, AVSEEK_FLAG_BACKWARD) < 0) {
            av_seek_frame(fmt_.get(), videoStreamIdx_, 0, AVSEEK_FLAG_BACKWARD);
        }
        avcodec_flush_buffers(codec_.get());
        lastDecodedPtsMs_ = -1;
        lastScaledPtsMs_ = -1;
        return true;
    }

    bool scaleFrame(AVFrame* srcFrame, int64_t ptsMs, int maxEdge, DecodedFrame& outFrame, std::string& errorOut) {
        AVFrame* pixelFrame = srcFrame;
        bool transferredFromHw = false;
        if (hwActive_ && hwPixFmt_ != AV_PIX_FMT_NONE && srcFrame->format == hwPixFmt_) {
            av_frame_unref(swFrame_.get());
            if (av_hwframe_transfer_data(swFrame_.get(), srcFrame, 0) < 0) {
                errorOut = "Failed to transfer D3D11VA hardware frame";
                return false;
            }
            pixelFrame = swFrame_.get();
            transferredFromHw = true;
        }

        const auto srcFmt = static_cast<AVPixelFormat>(pixelFrame->format);
        if (!sws_ || swsSrcW_ != pixelFrame->width || swsSrcH_ != pixelFrame->height ||
            swsSrcFmt_ != srcFmt || swsMaxEdge_ != maxEdge) {
            computeScaledSize(pixelFrame->width, pixelFrame->height, maxEdge, dstW_, dstH_);
            if (dstW_ <= 0 || dstH_ <= 0) {
                errorOut = "Invalid video frame dimensions";
                return false;
            }
            sws_.reset(sws_getContext(
                pixelFrame->width, pixelFrame->height, srcFmt,
                dstW_, dstH_, AV_PIX_FMT_RGBA,
                SWS_BILINEAR, nullptr, nullptr, nullptr));
            if (!sws_) {
                errorOut = "Failed to initialize scaler";
                return false;
            }
            swsSrcW_ = pixelFrame->width;
            swsSrcH_ = pixelFrame->height;
            swsSrcFmt_ = srcFmt;
            swsMaxEdge_ = maxEdge;
        }

        // Fresh buffer per frame so QImage on render thread stays immutable.
        auto buffer = std::make_shared<std::vector<uint8_t>>(
            static_cast<size_t>(dstW_) * static_cast<size_t>(dstH_) * 4);

        uint8_t* dstData[4] = { buffer->data(), nullptr, nullptr, nullptr };
        int dstLinesize[4] = { dstW_ * 4, 0, 0, 0 };
        sws_scale(sws_.get(), pixelFrame->data, pixelFrame->linesize, 0, pixelFrame->height, dstData, dstLinesize);

        outFrame.width = dstW_;
        outFrame.height = dstH_;
        outFrame.ptsMs = ptsMs;
        outFrame.hwDecoded = transferredFromHw;
        outFrame.sourcePath = openPath_;
        outFrame.rgba = std::move(buffer);
        return true;
    }

    bool decodeAt(
        int64_t targetMs,
        int maxEdge,
        const std::function<bool()>& isCancelled,
        DecodedFrame& outFrame,
        std::string& errorOut) {
        if (!fmt_ || !codec_ || videoStreamIdx_ < 0) {
            errorOut = "Decoder not open";
            return false;
        }

        AVStream* stream = fmt_->streams[videoStreamIdx_];
        const int64_t safeTargetMs = std::max<int64_t>(0, targetMs);
        const int64_t deltaMs = lastDecodedPtsMs_ >= 0 ? (safeTargetMs - lastDecodedPtsMs_) : -1;
        const bool forwardFastPath = (lastDecodedPtsMs_ >= 0 && deltaMs >= 0 && deltaMs <= 1000);

        FramePtr bestFrame(av_frame_alloc());
        bool haveFrame = false;
        int64_t bestPtsMs = 0;

        auto attemptDecodeFrom = [&](int64_t seekTargetMs, bool doSeek) -> bool {
            if (doSeek) {
                seekTo(seekTargetMs);
            }
            auto drainDecoder = [&]() -> int {
                while (true) {
                    if (isCancelled && isCancelled()) return 2;
                    const int recv = avcodec_receive_frame(codec_.get(), frame_.get());
                    if (recv == AVERROR(EAGAIN) || recv == AVERROR_EOF) return 0;
                    if (recv < 0) {
                        errorOut = "Decode error: " + ffErrorString(recv);
                        return -1;
                    }

                    const int64_t ptsMs = framePtsMs(frame_.get(), stream);
                    av_frame_unref(bestFrame.get());
                    av_frame_ref(bestFrame.get(), frame_.get());
                    bestPtsMs = ptsMs;
                    haveFrame = true;
                    lastDecodedPtsMs_ = ptsMs;
                    av_frame_unref(frame_.get());

                    if (ptsMs >= safeTargetMs) return 1;
                }
            };

            bool reachedTarget = false;
            while (!reachedTarget) {
                if (isCancelled && isCancelled()) return false;
                const int rd = av_read_frame(fmt_.get(), pkt_.get());
                if (rd < 0) {
                    avcodec_send_packet(codec_.get(), nullptr);
                    drainDecoder();
                    break;
                }
                if (pkt_->stream_index != videoStreamIdx_) {
                    av_packet_unref(pkt_.get());
                    continue;
                }
                const int sendRet = avcodec_send_packet(codec_.get(), pkt_.get());
                av_packet_unref(pkt_.get());
                if (sendRet < 0 && sendRet != AVERROR(EAGAIN)) continue;
                const int drainRet = drainDecoder();
                if (drainRet == 2) return false;
                if (drainRet == 1) reachedTarget = true;
                if (drainRet < 0) return false;
            }
            return haveFrame;
        };

        attemptDecodeFrom(safeTargetMs, !forwardFastPath);
        if (!haveFrame && !(isCancelled && isCancelled())) {
            const int64_t fallbacks[] = {
                std::max<int64_t>(0, safeTargetMs - 500),
                std::max<int64_t>(0, safeTargetMs - 2000),
                0
            };
            for (int64_t fb : fallbacks) {
                if (isCancelled && isCancelled()) return false;
                errorOut.clear();
                if (attemptDecodeFrom(fb, true)) {
                    break;
                }
            }
        }

        if (!haveFrame) {
            if (errorOut.empty()) errorOut = "EOF - no frame before end";
            return false;
        }

        return scaleFrame(bestFrame.get(), bestPtsMs, maxEdge, outFrame, errorOut);
    }

    int decodeSequentialNext(
        DecodedFrame& outFrame,
        int maxEdge,
        int64_t minPtsMs,
        int64_t minScaleIntervalMs,
        bool& eofFlushed,
        std::string& errorOut) {
        if (!fmt_ || !codec_ || videoStreamIdx_ < 0) {
            errorOut = "Decoder not open";
            return -1;
        }
        AVStream* stream = fmt_->streams[videoStreamIdx_];

        while (true) {
            const int recv = avcodec_receive_frame(codec_.get(), frame_.get());
            if (recv == 0) {
                const int64_t ptsMs = framePtsMs(frame_.get(), stream);
                lastDecodedPtsMs_ = ptsMs;
                if (ptsMs < minPtsMs) {
                    av_frame_unref(frame_.get());
                    continue;
                }
                if (minScaleIntervalMs > 0 && lastScaledPtsMs_ >= 0 &&
                    ptsMs >= lastScaledPtsMs_ && ptsMs - lastScaledPtsMs_ < minScaleIntervalMs) {
                    av_frame_unref(frame_.get());
                    continue;
                }
                const bool ok = scaleFrame(frame_.get(), ptsMs, maxEdge, outFrame, errorOut);
                lastScaledPtsMs_ = ptsMs;
                av_frame_unref(frame_.get());
                return ok ? 1 : -1;
            }
            if (recv == AVERROR_EOF) {
                return 0;
            }
            if (recv != AVERROR(EAGAIN)) {
                errorOut = "Decode error: " + ffErrorString(recv);
                return -1;
            }

            if (eofFlushed) {
                return 0;
            }

            const int rd = av_read_frame(fmt_.get(), pkt_.get());
            if (rd < 0) {
                eofFlushed = true;
                avcodec_send_packet(codec_.get(), nullptr);
                continue;
            }
            if (pkt_->stream_index != videoStreamIdx_) {
                av_packet_unref(pkt_.get());
                continue;
            }
            avcodec_send_packet(codec_.get(), pkt_.get());
            av_packet_unref(pkt_.get());
        }
    }

private:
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
    std::string openPath_;
    int64_t lastDecodedPtsMs_ = -1;
    int64_t lastScaledPtsMs_ = -1;
    int swsSrcW_ = 0;
    int swsSrcH_ = 0;
    AVPixelFormat swsSrcFmt_ = AV_PIX_FMT_NONE;
    int swsMaxEdge_ = 0;
    int dstW_ = 0;
    int dstH_ = 0;
};

}

FrameDecoder::FrameDecoder(
    FrameCallback onScrubFrame,
    ErrorCallback onError,
    std::shared_ptr<std::atomic<uint64_t>> sharedFrameIdCounter)
    : onScrubFrame_(std::move(onScrubFrame))
    , onError_(std::move(onError))
    , sharedFrameIdCounter_(sharedFrameIdCounter ? std::move(sharedFrameIdCounter) : std::make_shared<std::atomic<uint64_t>>(1))
    , worker_(&FrameDecoder::workerLoop, this) {}

uint64_t FrameDecoder::nextFrameId() {
    return sharedFrameIdCounter_->fetch_add(1, std::memory_order_relaxed) + 1;
}

FrameDecoder::~FrameDecoder() {
    stop();
}

uint64_t FrameDecoder::requestScrubFrame(const std::string& utf8Path, int64_t targetMs) {
    const uint64_t gen = activeScrubGen_.fetch_add(1, std::memory_order_relaxed) + 1;
    activePlaybackGen_.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(reqMutex_);
        mode_ = Mode::Scrub;
        pendingPlayback_.reset();
        pendingScrub_ = ScrubRequest{utf8Path, std::max<int64_t>(0, targetMs), gen, false};
    }
    queueNotFullCv_.notify_all();
    reqCv_.notify_one();
    return gen;
}

uint64_t FrameDecoder::startPlayback(std::vector<DecoderSegment> segments, int64_t startTimelineMs) {
    const uint64_t gen = activePlaybackGen_.fetch_add(1, std::memory_order_relaxed) + 1;
    activeScrubGen_.fetch_add(1, std::memory_order_relaxed);

    {
        std::lock_guard<std::mutex> qlock(queueMutex_);
        playbackQueue_.clear();
        queuePlaybackGen_ = gen;
        playbackEof_ = false;
    }

    {
        std::lock_guard<std::mutex> lock(reqMutex_);
        mode_ = Mode::Playback;
        pendingScrub_.reset();
        pendingPlayback_ = PlaybackJob{std::move(segments), std::max<int64_t>(0, startTimelineMs), gen};
    }
    queueNotFullCv_.notify_all();
    reqCv_.notify_one();
    return gen;
}

void FrameDecoder::pausePlayback() {
    activePlaybackGen_.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(reqMutex_);
        if (mode_ == Mode::Playback) {
            mode_ = Mode::Idle;
        }
        pendingPlayback_.reset();
    }
    {
        std::lock_guard<std::mutex> qlock(queueMutex_);
        playbackQueue_.clear();
        playbackEof_ = false;
    }
    queueNotFullCv_.notify_all();
    reqCv_.notify_one();
}

bool FrameDecoder::popDuePlaybackFrame(
    uint64_t playbackGen,
    int64_t currentTimelineMs,
    DecodedFrame& outFrame,
    bool& reachedEof) {
    reachedEof = false;
    bool gotFrame = false;

    {
        std::lock_guard<std::mutex> qlock(queueMutex_);
        if (queuePlaybackGen_ != playbackGen) {
            return false;
        }
        while (!playbackQueue_.empty() && playbackQueue_.front().timelinePtsMs <= currentTimelineMs) {
            outFrame = std::move(playbackQueue_.front());
            playbackQueue_.pop_front();
            gotFrame = true;
        }
        reachedEof = playbackEof_ && playbackQueue_.empty();
    }

    if (gotFrame) {
        queueNotFullCv_.notify_one();
    }
    return gotFrame;
}

void FrameDecoder::clear() {
    const uint64_t gen = activeScrubGen_.fetch_add(1, std::memory_order_relaxed) + 1;
    activePlaybackGen_.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> qlock(queueMutex_);
        playbackQueue_.clear();
        playbackEof_ = false;
    }
    {
        std::lock_guard<std::mutex> lock(reqMutex_);
        mode_ = Mode::Scrub;
        pendingPlayback_.reset();
        pendingScrub_ = ScrubRequest{{}, 0, gen, true};
    }
    queueNotFullCv_.notify_all();
    reqCv_.notify_one();
}

void FrameDecoder::setMaxPreviewEdge(int maxEdge) {
    maxPreviewEdge_.store(std::clamp(maxEdge, 320, 3840), std::memory_order_relaxed);
}

void FrameDecoder::stop() {
    activeScrubGen_.fetch_add(1, std::memory_order_relaxed);
    activePlaybackGen_.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(reqMutex_);
        if (stopping_) {
            return;
        }
        stopping_ = true;
        mode_ = Mode::Idle;
        pendingScrub_.reset();
        pendingPlayback_.reset();
    }
    {
        std::lock_guard<std::mutex> qlock(queueMutex_);
        playbackQueue_.clear();
    }
    queueNotFullCv_.notify_all();
    reqCv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void FrameDecoder::workerLoop() {
    DecoderSession scrubSession;
    auto runPlaybackJob = [this](DecoderSession& session, const PlaybackJob& job) {
        auto isCancelled = [this, gen = job.generation]() {
            return stopping_ || gen != activePlaybackGen_.load(std::memory_order_relaxed);
        };

        for (const auto& seg : job.segments) {
            if (isCancelled()) {
                return;
            }
            if (seg.utf8Path.empty()) {
                // Gap segment emits a sentinel frame (frameId == 0) so Preview clears cleanly.
                std::unique_lock<std::mutex> qlock(queueMutex_);
                queueNotFullCv_.wait(qlock, [&]() {
                    return isCancelled() || playbackQueue_.size() < kMaxPlaybackQueue;
                });
                if (isCancelled()) return;
                DecodedFrame gap;
                gap.timelinePtsMs = seg.timelineStartMs;
                gap.generation = job.generation;
                gap.frameId = 0;
                playbackQueue_.push_back(std::move(gap));
                continue;
            }

            std::string err;
            if (!session.isOpenFor(seg.utf8Path)) {
                if (!session.open(seg.utf8Path, err)) {
                    if (!isCancelled() && onError_) {
                        onError_(err, job.generation);
                    }
                    continue;
                }
            }

            const int64_t curPts = session.lastDecodedPtsMs();
            const bool alreadyNearStart =
                curPts >= 0 && curPts >= seg.sourceInMs - 100 && curPts <= seg.sourceInMs + 60;
            if (!alreadyNearStart) {
                session.seekTo(seg.sourceInMs);
            }
            bool eofFlushed = false;
            const double speed = std::clamp(seg.speed, 0.05, 4.0);
            const int64_t minScaleIntervalMs = speed > 1.5
                ? static_cast<int64_t>(std::llround((1000.0 / 60.0) * speed))
                : 0;
            bool firstFrameInSeg = true;

            while (!isCancelled()) {
                DecodedFrame frame;
                const int64_t minPtsMs = firstFrameInSeg
                    ? (alreadyNearStart ? std::max<int64_t>(0, seg.sourceInMs - 60) : seg.sourceInMs)
                    : 0;
                const int status = session.decodeSequentialNext(
                    frame, maxPreviewEdge_.load(std::memory_order_relaxed),
                    minPtsMs, minScaleIntervalMs, eofFlushed, err);
                if (status <= 0) {
                    break;
                }
                if (frame.ptsMs < seg.sourceInMs) {
                    continue;
                }
                const int64_t timelinePtsMs = seg.timelineStartMs +
                    std::llround((frame.ptsMs - seg.sourceInMs) / speed);
                if (timelinePtsMs > seg.timelineEndMs) {
                    break;
                }

                frame.timelinePtsMs = firstFrameInSeg ? seg.timelineStartMs : timelinePtsMs;
                firstFrameInSeg = false;
                frame.generation = job.generation;
                frame.frameId = nextFrameId();

                std::unique_lock<std::mutex> qlock(queueMutex_);
                queueNotFullCv_.wait(qlock, [&]() {
                    return isCancelled() || playbackQueue_.size() < kMaxPlaybackQueue;
                });
                if (isCancelled()) {
                    return;
                }
                playbackQueue_.push_back(std::move(frame));
            }
        }

        if (!isCancelled()) {
            std::lock_guard<std::mutex> qlock(queueMutex_);
            if (queuePlaybackGen_ == job.generation) {
                playbackEof_ = true;
            }
        }
    };

    while (true) {
        std::optional<ScrubRequest> scrubReq;
        std::optional<PlaybackJob> playJob;

        {
            std::unique_lock<std::mutex> lock(reqMutex_);
            reqCv_.wait(lock, [this]() {
                return stopping_ || pendingScrub_.has_value() || pendingPlayback_.has_value();
            });
            if (stopping_) {
                break;
            }
            if (pendingPlayback_.has_value()) {
                playJob = std::move(pendingPlayback_);
                pendingPlayback_.reset();
            } else if (pendingScrub_.has_value()) {
                scrubReq = std::move(pendingScrub_);
                pendingScrub_.reset();
            }
        }

        if (playJob.has_value()) {
            runPlaybackJob(scrubSession, *playJob);
            continue;
        }

        if (!scrubReq.has_value()) {
            continue;
        }

        if (scrubReq->clearOnly) {
            scrubSession.close();
            continue;
        }

        auto isCancelled = [this, gen = scrubReq->generation]() {
            return stopping_ || gen < activeScrubGen_.load(std::memory_order_relaxed);
        };
        if (isCancelled()) {
            continue;
        }

        std::string error;
        if (!scrubSession.isOpenFor(scrubReq->path)) {
            if (!scrubSession.open(scrubReq->path, error)) {
                if (!isCancelled() && onError_) {
                    onError_(error, scrubReq->generation);
                }
                continue;
            }
        }

        DecodedFrame frame;
        if (scrubSession.decodeAt(
                scrubReq->targetMs, maxPreviewEdge_.load(std::memory_order_relaxed),
                isCancelled, frame, error)) {
            if (!isCancelled() && onScrubFrame_) {
                frame.generation = scrubReq->generation;
                frame.frameId = nextFrameId();
                onScrubFrame_(std::move(frame));
            }
        } else if (!isCancelled() && !error.empty() && onError_) {
            onError_(error, scrubReq->generation);
        }
    }

    scrubSession.close();
}

bool isD3D11VaAvailable() {
    static std::once_flag once;
    static bool available = false;
    std::call_once(once, []() {
        const int prevLevel = av_log_get_level();
        av_log_set_level(AV_LOG_QUIET);
        AVBufferRef* hw = nullptr;
        if (av_hwdevice_ctx_create(&hw, AV_HWDEVICE_TYPE_D3D11VA, nullptr, nullptr, 0) >= 0 && hw) {
            available = true;
            av_buffer_unref(&hw);
        }
        av_log_set_level(prevLevel);
    });
    return available;
}

void setD3D11VaEnabled(bool enabled) {
    gD3D11VaEnabled.store(enabled, std::memory_order_relaxed);
}

bool isD3D11VaEnabled() {
    return gD3D11VaEnabled.load(std::memory_order_relaxed);
}

std::shared_ptr<void> acquireSharedD3D11VaDevice() {
    static std::mutex sMutex;
    static std::weak_ptr<void> sWeakDev;
    std::lock_guard<std::mutex> lock(sMutex);
    if (auto existing = sWeakDev.lock()) {
        return existing;
    }
    AVBufferRef* rawHw = nullptr;
    if (av_hwdevice_ctx_create(&rawHw, AV_HWDEVICE_TYPE_D3D11VA, nullptr, nullptr, 0) < 0 || !rawHw) {
        return {};
    }
    std::shared_ptr<void> holder(rawHw, [](void* p) {
        auto* buf = static_cast<AVBufferRef*>(p);
        if (buf) av_buffer_unref(&buf);
    });
    sWeakDev = holder;
    return holder;
}

bool decodeSingleFrameSync(
    const std::string& utf8Path,
    int64_t targetMs,
    DecodedFrame& outFrame,
    std::string& errorOut,
    int maxEdge,
    bool allowHw) {
    DecoderSession session;
    if (!session.open(utf8Path, errorOut, allowHw)) {
        return false;
    }
    return session.decodeAt(targetMs, maxEdge, {}, outFrame, errorOut);
}

}
