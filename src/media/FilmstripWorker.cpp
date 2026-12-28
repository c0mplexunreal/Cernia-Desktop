#include "media/FilmstripWorker.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>

#pragma warning(push, 0)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}
#pragma warning(pop)

namespace cernia::media {
namespace {

constexpr int kDefaultTileW = 64;
constexpr int kDefaultTileH = 36;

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

int64_t framePtsMs(const AVFrame* frame, const AVStream* stream) {
    if (!frame || !stream) return 0;
    int64_t pts = frame->best_effort_timestamp;
    if (pts == AV_NOPTS_VALUE) pts = frame->pts;
    if (pts == AV_NOPTS_VALUE) return 0;
    if (stream->start_time != AV_NOPTS_VALUE) pts -= stream->start_time;
    return av_rescale_q(pts, stream->time_base, AVRational{1, 1000});
}

int64_t streamTsForMs(const AVStream* stream, int64_t ms) {
    int64_t ts = av_rescale_q(std::max<int64_t>(0, ms), AVRational{1, 1000}, stream->time_base);
    if (stream->start_time != AV_NOPTS_VALUE) ts += stream->start_time;
    return ts;
}

class TileDecoderSession {
public:
    bool openFor(const std::string& utf8Path) {
        if (fmt_ && codec_ && videoStreamIdx_ >= 0 && openPath_ == utf8Path) {
            return true;
        }
        close();

        AVFormatContext* rawFmt = nullptr;
        if (avformat_open_input(&rawFmt, utf8Path.c_str(), nullptr, nullptr) < 0 || !rawFmt) {
            return false;
        }
        fmt_.reset(rawFmt);

        if (avformat_find_stream_info(fmt_.get(), nullptr) < 0) {
            close();
            return false;
        }

        const AVCodec* decoder = nullptr;
        videoStreamIdx_ = av_find_best_stream(fmt_.get(), AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
        if (videoStreamIdx_ < 0 || !decoder) {
            close();
            return false;
        }

        AVStream* stream = fmt_->streams[videoStreamIdx_];
        codec_.reset(avcodec_alloc_context3(decoder));
        if (!codec_) {
            close();
            return false;
        }
        if (avcodec_parameters_to_context(codec_.get(), stream->codecpar) < 0) {
            close();
            return false;
        }
        codec_->thread_count = 0;
        codec_->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
        codec_->skip_frame = AVDISCARD_NONREF;
        if (avcodec_open2(codec_.get(), decoder, nullptr) < 0) {
            close();
            return false;
        }

        frame_.reset(av_frame_alloc());
        lastFrame_.reset(av_frame_alloc());
        packet_.reset(av_packet_alloc());
        if (!frame_ || !lastFrame_ || !packet_) {
            close();
            return false;
        }

        lastPtsMs_ = -1;
        eofReached_ = false;
        openPath_ = utf8Path;
        return true;
    }

    bool decodeAt(
        int64_t targetMs,
        int tileW,
        int tileH,
        DecodedFrame& outFrame,
        const std::atomic<uint64_t>* activeGen = nullptr,
        uint64_t expectedGen = 0) {
        if (!fmt_ || !codec_ || videoStreamIdx_ < 0) return false;
        AVStream* stream = fmt_->streams[videoStreamIdx_];
        const int64_t clampedMs = std::max<int64_t>(0, targetMs);

        if (lastFrame_ && lastFrame_->width > 0 && lastPtsMs_ >= 0 && std::abs(lastPtsMs_ - clampedMs) <= 40) {
            return convertTile(lastFrame_.get(), tileW, tileH, outFrame);
        }

        const bool needSeek = lastPtsMs_ < 0 || clampedMs < lastPtsMs_ - 40 || clampedMs - lastPtsMs_ > 12000 || eofReached_;
        if (needSeek) {
            const int64_t seekTs = streamTsForMs(stream, clampedMs);
            avcodec_flush_buffers(codec_.get());
            if (av_seek_frame(fmt_.get(), videoStreamIdx_, seekTs, AVSEEK_FLAG_BACKWARD) < 0) {
                const int64_t startTs = stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;
                av_seek_frame(fmt_.get(), videoStreamIdx_, startTs, AVSEEK_FLAG_BACKWARD);
            }
            av_frame_unref(lastFrame_.get());
            lastPtsMs_ = -1;
            eofReached_ = false;
        }

        int decodedCount = 0;
        constexpr int kMaxSkipFrames = 1200;

        auto storeFrame = [&]() {
            av_frame_unref(lastFrame_.get());
            av_frame_move_ref(lastFrame_.get(), frame_.get());
            lastPtsMs_ = framePtsMs(lastFrame_.get(), stream);
        };

        while (decodedCount < kMaxSkipFrames) {
            if (activeGen && activeGen->load(std::memory_order_acquire) != expectedGen) {
                return false;
            }
            const int readRet = av_read_frame(fmt_.get(), packet_.get());
            if (readRet < 0) {
                eofReached_ = true;
                avcodec_send_packet(codec_.get(), nullptr);
                while (avcodec_receive_frame(codec_.get(), frame_.get()) == 0) {
                    storeFrame();
                    if (lastPtsMs_ + 40 >= clampedMs) {
                        return convertTile(lastFrame_.get(), tileW, tileH, outFrame);
                    }
                }
                break;
            }
            if (packet_->stream_index != videoStreamIdx_) {
                av_packet_unref(packet_.get());
                continue;
            }
            const int sendRet = avcodec_send_packet(codec_.get(), packet_.get());
            av_packet_unref(packet_.get());
            if (sendRet < 0 && sendRet != AVERROR(EAGAIN)) {
                break;
            }

            while (avcodec_receive_frame(codec_.get(), frame_.get()) == 0) {
                ++decodedCount;
                storeFrame();
                if (lastPtsMs_ + 40 >= clampedMs) {
                    return convertTile(lastFrame_.get(), tileW, tileH, outFrame);
                }
            }
        }

        if (lastFrame_ && lastFrame_->width > 0) {
            return convertTile(lastFrame_.get(), tileW, tileH, outFrame);
        }
        return false;
    }

    void close() {
        sws_.reset();
        swsSrcW_ = 0;
        swsSrcH_ = 0;
        swsDstW_ = 0;
        swsDstH_ = 0;
        swsSrcFmt_ = AV_PIX_FMT_NONE;
        packet_.reset();
        lastFrame_.reset();
        frame_.reset();
        codec_.reset();
        fmt_.reset();
        videoStreamIdx_ = -1;
        openPath_.clear();
        lastPtsMs_ = -1;
        eofReached_ = false;
    }

private:
    bool convertTile(AVFrame* src, int tileW, int tileH, DecodedFrame& outFrame) {
        if (!src || src->width <= 0 || src->height <= 0) return false;
        const int dstW = std::max(2, tileW);
        const int dstH = std::max(2, tileH);
        const auto srcFmt = static_cast<AVPixelFormat>(src->format);
        if (!sws_ || swsSrcW_ != src->width || swsSrcH_ != src->height ||
            swsDstW_ != dstW || swsDstH_ != dstH || swsSrcFmt_ != srcFmt) {
            sws_.reset(sws_getContext(
                src->width, src->height, srcFmt,
                dstW, dstH, AV_PIX_FMT_RGBA,
                SWS_FAST_BILINEAR, nullptr, nullptr, nullptr));
            if (!sws_) return false;
            swsSrcW_ = src->width;
            swsSrcH_ = src->height;
            swsDstW_ = dstW;
            swsDstH_ = dstH;
            swsSrcFmt_ = srcFmt;
        }

        auto buf = std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(dstW) * static_cast<size_t>(dstH) * 4);
        uint8_t* dstData[4] = {buf->data(), nullptr, nullptr, nullptr};
        int dstLinesize[4] = {dstW * 4, 0, 0, 0};
        sws_scale(sws_.get(), src->data, src->linesize, 0, src->height, dstData, dstLinesize);

        outFrame.width = dstW;
        outFrame.height = dstH;
        outFrame.rgba = std::move(buf);
        return true;
    }

    FmtPtr fmt_;
    CodecPtr codec_;
    FramePtr frame_;
    FramePtr lastFrame_;
    PacketPtr packet_;
    SwsPtr sws_;
    int videoStreamIdx_ = -1;
    int swsSrcW_ = 0;
    int swsSrcH_ = 0;
    int swsDstW_ = 0;
    int swsDstH_ = 0;
    AVPixelFormat swsSrcFmt_ = AV_PIX_FMT_NONE;
    std::string openPath_;
    int64_t lastPtsMs_ = -1;
    bool eofReached_ = false;
};

}

bool decodeFilmstripTileSync(
    const std::string& utf8Path,
    int64_t targetMs,
    int tileW,
    int tileH,
    DecodedFrame& outFrame,
    std::string& errorOut) {
    if (utf8Path.empty()) {
        errorOut = "Empty media path";
        return false;
    }
    TileDecoderSession session;
    if (!session.openFor(utf8Path)) {
        errorOut = "Unable to open media for filmstrip";
        return false;
    }
    if (!session.decodeAt(targetMs, tileW, tileH, outFrame)) {
        errorOut = "No decodable filmstrip frame";
        return false;
    }
    return true;
}

FilmstripWorker::FilmstripWorker(TileReadyCallback onReady)
    : onReady_(std::move(onReady))
    , worker_(&FilmstripWorker::workerLoop, this) {}

FilmstripWorker::~FilmstripWorker() {
    stop();
}

void FilmstripWorker::replacePendingBatch(uint64_t generation, std::vector<FilmstripRequest> requests) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        activeGen_.store(generation, std::memory_order_release);
        pending_ = std::move(requests);
        hasWork_ = !pending_.empty();
    }
    cv_.notify_one();
}

void FilmstripWorker::cancelAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    activeGen_.fetch_add(1, std::memory_order_acq_rel);
    pending_.clear();
    hasWork_ = false;
}

void FilmstripWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
        activeGen_.fetch_add(1, std::memory_order_acq_rel);
        pending_.clear();
        hasWork_ = false;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void FilmstripWorker::workerLoop() {
    TileDecoderSession session;
    while (true) {
        std::vector<FilmstripRequest> batch;
        uint64_t gen = 0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return stopping_ || hasWork_; });
            if (stopping_) break;
            batch = std::move(pending_);
            pending_.clear();
            hasWork_ = false;
            gen = activeGen_.load(std::memory_order_acquire);
        }

        std::sort(batch.begin(), batch.end(), [](const FilmstripRequest& a, const FilmstripRequest& b) {
            if (a.utf8Path != b.utf8Path) return a.utf8Path < b.utf8Path;
            return a.sourceMs < b.sourceMs;
        });

        for (const auto& req : batch) {
            if (activeGen_.load(std::memory_order_acquire) != gen) break;
            if (!session.openFor(req.utf8Path)) continue;
            DecodedFrame frame;
            if (session.decodeAt(req.sourceMs, kDefaultTileW, kDefaultTileH, frame, &activeGen_, gen)) {
                if (activeGen_.load(std::memory_order_acquire) != gen) break;
                if (onReady_) onReady_(req.key, std::move(frame));
            }
        }
    }
    session.close();
}

}
