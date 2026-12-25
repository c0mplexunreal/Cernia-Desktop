#include "media/EncoderDetector.h"

#include <memory>

#pragma warning(push, 0)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
}
#pragma warning(pop)

namespace cernia::media {
namespace {

struct AvCodecContextDeleter {
    void operator()(AVCodecContext* ctx) const noexcept {
        if (ctx) {
            avcodec_free_context(&ctx);
        }
    }
};

struct ScopedLogLevel {
    int previous = av_log_get_level();
    explicit ScopedLogLevel(int level) { av_log_set_level(level); }
    ~ScopedLogLevel() { av_log_set_level(previous); }
};

std::string ffErrorString(int errnum) {
    char buf[AV_ERROR_MAX_STRING_SIZE]{};
    av_make_error_string(buf, sizeof(buf), errnum);
    return std::string(buf);
}

bool tryOpenNvencCodec(const char* codecName, std::string& reasonOut) {
    const AVCodec* codec = avcodec_find_encoder_by_name(codecName);
    if (!codec) {
        reasonOut = std::string(codecName) + " not built into FFmpeg";
        return false;
    }

    std::unique_ptr<AVCodecContext, AvCodecContextDeleter> ctx(avcodec_alloc_context3(codec));
    if (!ctx) {
        reasonOut = std::string(codecName) + " context allocation failed";
        return false;
    }

    // NVENC rejects tiny frames; 256x256 NV12 at 30fps is a safe minimal open test.
    ctx->width = 256;
    ctx->height = 256;
    ctx->pix_fmt = AV_PIX_FMT_NV12;
    ctx->time_base = AVRational{1, 30};
    ctx->framerate = AVRational{30, 1};
    ctx->gop_size = 30;
    ctx->max_b_frames = 0;

    const int ret = avcodec_open2(ctx.get(), codec, nullptr);
    if (ret < 0) {
        reasonOut = std::string(codecName) + ": " + ffErrorString(ret);
        return false;
    }

    reasonOut.clear();
    return true;
}

}

EncoderProbeResult detectVideoEncoder() {
    ScopedLogLevel quiet(AV_LOG_QUIET);

    EncoderProbeResult result;
    std::string h264Reason;
    std::string hevcReason;

    result.h264NvencAvailable = tryOpenNvencCodec("h264_nvenc", h264Reason);
    result.hevcNvencAvailable = tryOpenNvencCodec("hevc_nvenc", hevcReason);
    result.nvencAvailable = result.h264NvencAvailable || result.hevcNvencAvailable;

    if (result.nvencAvailable) {
        result.activeBackend = "NVENC";
        result.selectedEncoder = result.h264NvencAvailable ? "h264_nvenc" : "hevc_nvenc";
        if (result.h264NvencAvailable && result.hevcNvencAvailable) {
            result.detailMessage = "NVIDIA NVENC ready (H.264, HEVC)";
        } else if (result.h264NvencAvailable) {
            result.detailMessage = "NVIDIA NVENC ready (H.264 only)";
        } else {
            result.detailMessage = "NVIDIA NVENC ready (HEVC only)";
        }
        return result;
    }

    result.activeBackend = "CPU";
    result.selectedEncoder = "CPU";
    result.detailMessage = "Fallback to CPU - " + (h264Reason.empty() ? hevcReason : h264Reason);
    return result;
}

}

