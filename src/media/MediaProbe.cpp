#include "media/MediaProbe.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <system_error>

#pragma warning(push, 0)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/pixdesc.h>
}
#pragma warning(pop)

namespace cernia::media {
namespace {

struct AvFormatDeleter {
    void operator()(AVFormatContext* ctx) const noexcept {
        if (ctx) {
            avformat_close_input(&ctx);
        }
    }
};

std::string ffErrorString(int errnum) {
    char buf[AV_ERROR_MAX_STRING_SIZE]{};
    av_make_error_string(buf, sizeof(buf), errnum);
    return std::string(buf);
}

std::string utf8FileName(const std::string& utf8Path) {
    const std::u8string u8(reinterpret_cast<const char8_t*>(utf8Path.data()), utf8Path.size());
    const std::u8string name = std::filesystem::path(u8).filename().u8string();
    return std::string(reinterpret_cast<const char*>(name.data()), name.size());
}

std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string friendlyContainerName(const std::string& utf8Path, const AVInputFormat* iformat) {
    const std::u8string u8(reinterpret_cast<const char8_t*>(utf8Path.data()), utf8Path.size());
    const std::u8string extU8 = std::filesystem::path(u8).extension().u8string();
    const std::string ext = toLowerAscii(std::string(reinterpret_cast<const char*>(extU8.data()), extU8.size()));

    if (ext == ".mp4" || ext == ".m4v") return "MP4";
    if (ext == ".mov") return "MOV";
    if (ext == ".mkv") return "MKV";
    if (ext == ".webm") return "WebM";
    if (ext == ".avi") return "AVI";
    if (ext == ".ts" || ext == ".m2ts" || ext == ".mts") return "MPEG-TS";
    if (ext == ".flv") return "FLV";
    if (ext == ".mp3") return "MP3";
    if (ext == ".wav") return "WAV";
    if (ext == ".m4a") return "M4A";
    if (ext == ".ogg" || ext == ".opus") return "OGG";

    if (iformat && iformat->name) {
        const std::string name = toLowerAscii(iformat->name);
        if (name.find("matroska") != std::string::npos) return "MKV";
        if (name.find("webm") != std::string::npos) return "WebM";
        if (name.find("mpegts") != std::string::npos) return "MPEG-TS";
        if (name.find("avi") != std::string::npos) return "AVI";
        if (name.find("flv") != std::string::npos) return "FLV";
        if (name.find("mp3") != std::string::npos) return "MP3";
        if (name.find("wav") != std::string::npos) return "WAV";
        if (iformat->long_name) return iformat->long_name;
        return iformat->name;
    }
    return {};
}

int64_t queryFileSize(const std::string& utf8Path, AVFormatContext* ctx) {
    if (ctx && ctx->pb) {
        const int64_t sz = avio_size(ctx->pb);
        if (sz > 0) {
            return sz;
        }
    }
    std::error_code ec;
    const std::u8string u8(reinterpret_cast<const char8_t*>(utf8Path.data()), utf8Path.size());
    const auto sz = std::filesystem::file_size(std::filesystem::path(u8), ec);
    return ec ? 0 : static_cast<int64_t>(sz);
}

}

MediaInfo probeMediaFile(const std::string& utf8Path) {
    MediaInfo info;
    info.filePath = utf8Path;
    info.fileName = utf8FileName(utf8Path);

    if (utf8Path.empty()) {
        info.errorMessage = "Empty file path";
        return info;
    }

    AVFormatContext* rawCtx = nullptr;
    int ret = avformat_open_input(&rawCtx, utf8Path.c_str(), nullptr, nullptr);
    if (ret < 0) {
        info.errorMessage = "Failed to open media: " + ffErrorString(ret);
        return info;
    }

    std::unique_ptr<AVFormatContext, AvFormatDeleter> ctx(rawCtx);

    ret = avformat_find_stream_info(ctx.get(), nullptr);
    if (ret < 0) {
        info.errorMessage = "Failed to read stream info: " + ffErrorString(ret);
        return info;
    }

    if (ctx->iformat) {
        info.containerLongName = ctx->iformat->long_name ? ctx->iformat->long_name
                                                         : (ctx->iformat->name ? ctx->iformat->name : "");
        info.containerFormat = friendlyContainerName(utf8Path, ctx->iformat);
    }

    info.fileSizeBytes = queryFileSize(utf8Path, ctx.get());
    if (ctx->duration != AV_NOPTS_VALUE && ctx->duration > 0) {
        info.durationSec = static_cast<double>(ctx->duration) / static_cast<double>(AV_TIME_BASE);
    }
    if (ctx->bit_rate > 0) {
        info.totalBitrateBps = ctx->bit_rate;
    }

    const int videoIdx = av_find_best_stream(ctx.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (videoIdx >= 0) {
        const AVStream* st = ctx->streams[videoIdx];
        if (st && st->codecpar) {
            info.hasVideo = true;
            const char* codecName = avcodec_get_name(st->codecpar->codec_id);
            info.videoCodec = codecName ? codecName : "unknown";
            info.width = st->codecpar->width;
            info.height = st->codecpar->height;

            const AVRational fr = av_guess_frame_rate(ctx.get(), const_cast<AVStream*>(st), nullptr);
            if (fr.num > 0 && fr.den > 0) {
                info.fps = av_q2d(fr);
            } else if (st->avg_frame_rate.num > 0 && st->avg_frame_rate.den > 0) {
                info.fps = av_q2d(st->avg_frame_rate);
            }

            const char* pixFmt = av_get_pix_fmt_name(static_cast<AVPixelFormat>(st->codecpar->format));
            info.pixelFormat = pixFmt ? pixFmt : "";

            if (info.durationSec <= 0.0 && st->duration != AV_NOPTS_VALUE && st->duration > 0 && st->time_base.den > 0) {
                info.durationSec = static_cast<double>(st->duration) * av_q2d(st->time_base);
            }
        }
    }

    const int audioIdx = av_find_best_stream(ctx.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audioIdx >= 0) {
        const AVStream* st = ctx->streams[audioIdx];
        if (st && st->codecpar) {
            info.hasAudio = true;
            const char* codecName = avcodec_get_name(st->codecpar->codec_id);
            info.audioCodec = codecName ? codecName : "unknown";
            info.audioSampleRate = st->codecpar->sample_rate;
            info.audioChannels = st->codecpar->ch_layout.nb_channels;

            if (info.durationSec <= 0.0 && st->duration != AV_NOPTS_VALUE && st->duration > 0 && st->time_base.den > 0) {
                info.durationSec = static_cast<double>(st->duration) * av_q2d(st->time_base);
            }
        }
    }

    if (!info.hasVideo && !info.hasAudio) {
        info.errorMessage = "No video or audio streams found";
        return info;
    }

    if (info.totalBitrateBps <= 0 && info.fileSizeBytes > 0 && info.durationSec > 0.0) {
        info.totalBitrateBps = static_cast<int64_t>((static_cast<double>(info.fileSizeBytes) * 8.0) / info.durationSec);
    }

    info.valid = true;
    return info;
}

}

