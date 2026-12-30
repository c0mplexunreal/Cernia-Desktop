#include "export/ExportEngine.h"

#include "export/ExportCompositor.h"
#include "export/ExportMediaIO.h"
#include "media/AudioMixerEngine.h"
#include "media/LayerEffectProcessor.h"
#include "media/TextRenderer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#pragma warning(push, 0)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
#include <libavutil/error.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
}
#pragma warning(pop)

namespace cernia::exporter {
namespace {

struct AvOutFormatDeleter {
    void operator()(AVFormatContext* ctx) const noexcept {
        if (!ctx) return;
        if (ctx->pb) avio_closep(&ctx->pb);
        avformat_free_context(ctx);
    }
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
struct AudioFifoDeleter {
    void operator()(AVAudioFifo* fifo) const noexcept { if (fifo) av_audio_fifo_free(fifo); }
};
struct SwsDeleter {
    void operator()(SwsContext* ctx) const noexcept { if (ctx) sws_freeContext(ctx); }
};

using OutFmtPtr = std::unique_ptr<AVFormatContext, AvOutFormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, AvCodecDeleter>;
using FramePtr = std::unique_ptr<AVFrame, AvFrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, AvPacketDeleter>;
using AudioFifoPtr = std::unique_ptr<AVAudioFifo, AudioFifoDeleter>;
using SwsPtr = std::unique_ptr<SwsContext, SwsDeleter>;

std::string ffErrorString(int error) {
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(error, buffer, sizeof(buffer));
    return std::string(buffer);
}

struct VideoEncoderCandidate {
    std::string name;
    AVPixelFormat pixFmt;
    bool isNvenc;
};

std::vector<VideoEncoderCandidate> buildVideoCandidates(const ExportJobSpec& spec) {
    std::vector<VideoEncoderCandidate> list;
    const bool isHevc = (spec.codec.compare(QStringLiteral("hevc"), Qt::CaseInsensitive) == 0);
    if (spec.preferNvenc) {
        const std::string nvName = !spec.forceNvencEncoderName.empty()
            ? spec.forceNvencEncoderName
            : (isHevc ? "hevc_nvenc" : "h264_nvenc");
        list.push_back({nvName, AV_PIX_FMT_NV12, true});
    }
    if (isHevc) {
        list.push_back({"libx265", AV_PIX_FMT_YUV420P, false});
        list.push_back({"libx264", AV_PIX_FMT_YUV420P, false});
    } else {
        list.push_back({"libx264", AV_PIX_FMT_YUV420P, false});
        list.push_back({"mpeg4", AV_PIX_FMT_YUV420P, false});
    }
    return list;
}

bool encodeAndWritePackets(
    AVCodecContext* ctx,
    AVStream* stream,
    AVFrame* frame,
    AVFormatContext* fmtCtx,
    AVPacket* pkt,
    std::string& errorOut) {
    int ret = avcodec_send_frame(ctx, frame);
    if (ret < 0) {
        errorOut = "avcodec_send_frame failed: " + ffErrorString(ret);
        return false;
    }
    while (true) {
        ret = avcodec_receive_packet(ctx, pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            return true;
        }
        if (ret < 0) {
            errorOut = "avcodec_receive_packet failed: " + ffErrorString(ret);
            return false;
        }
        av_packet_rescale_ts(pkt, ctx->time_base, stream->time_base);
        pkt->stream_index = stream->index;
        ret = av_interleaved_write_frame(fmtCtx, pkt);
        av_packet_unref(pkt);
        if (ret < 0) {
            errorOut = "av_interleaved_write_frame failed: " + ffErrorString(ret);
            return false;
        }
    }
}

struct ExportAudioResampler {
    std::vector<float> buffer;
    double pos = 0.0;

    size_t read(float* dst, size_t wantFrames, double speed, SequentialAudioReader& reader) {
        speed = std::clamp(speed, 0.05, 4.0);
        if (wantFrames == 0) return 0;
        const int channels = SequentialAudioReader::kChannels;
        const size_t needFrames = static_cast<size_t>(
            std::floor(pos + static_cast<double>(wantFrames - 1) * speed)) + 2;
        while (buffer.size() / channels < needFrames) {
            const size_t missing = needFrames - buffer.size() / channels;
            std::vector<float> tmp(missing * channels);
            const size_t got = reader.readInterleavedFrames(tmp.data(), missing);
            if (got == 0) break;
            buffer.insert(buffer.end(), tmp.begin(), tmp.begin() + got * channels);
            if (got < missing) break;
        }
        const size_t avail = buffer.size() / channels;
        for (size_t f = 0; f < wantFrames; ++f) {
            const double p = pos + static_cast<double>(f) * speed;
            const size_t i0 = static_cast<size_t>(std::floor(p));
            const double frac = p - static_cast<double>(i0);
            for (int ch = 0; ch < channels; ++ch) {
                dst[f * channels + ch] = i0 + 1 >= avail
                    ? 0.0f
                    : static_cast<float>(
                        buffer[i0 * channels + ch] * (1.0 - frac) +
                        buffer[(i0 + 1) * channels + ch] * frac);
            }
        }
        const double advance = pos + static_cast<double>(wantFrames) * speed;
        const size_t consume = static_cast<size_t>(std::floor(advance));
        pos = advance - static_cast<double>(consume);
        if (consume > 0) {
            const size_t n = std::min(consume, avail);
            buffer.erase(buffer.begin(), buffer.begin() + n * channels);
            if (n < consume) pos = 0.0;
        }
        return wantFrames;
    }
};

bool isStaticImagePath(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("png") || suffix == QStringLiteral("jpg") ||
           suffix == QStringLiteral("jpeg") || suffix == QStringLiteral("webp") ||
           suffix == QStringLiteral("bmp");
}

cernia::media::LayerStyleSpec makeRasterStyleSpec(const TimelineClip& clip) {
    cernia::media::LayerStyleSpec style;
    style.fillMode = clip.fillMode;
    style.fillColor = clip.textColor;
    style.fillColor2 = clip.fillColor2;
    style.fillGradientType = clip.fillGradientType;
    style.fillGradientAngle = clip.fillGradientAngle;
    style.strokeEnabled = clip.strokeEnabled;
    style.strokeColor = clip.outlineColor;
    style.strokeWidth = clip.outlineWidth;
    style.strokeStyle = clip.strokeStyle;
    style.borderEnabled = clip.borderEnabled;
    style.borderColor = clip.borderColor;
    style.borderWidth = clip.borderWidth;
    style.borderAlign = clip.borderAlign;
    style.shadowEnabled = clip.shadowEnabled;
    style.shadowColor = clip.shadowColor;
    style.shadowAlpha = clip.shadowAlpha;
    style.shadowBlur = clip.shadowBlur;
    style.shadowOffsetX = clip.shadowOffsetX;
    style.shadowOffsetY = clip.shadowOffsetY;
    return style;
}

}

AvailableEncoders probeExportEncoders() {
    AvailableEncoders encoders;
    encoders.h264Nvenc = avcodec_find_encoder_by_name("h264_nvenc") != nullptr;
    encoders.hevcNvenc = avcodec_find_encoder_by_name("hevc_nvenc") != nullptr;
    encoders.h264Cpu = avcodec_find_encoder_by_name("libx264") != nullptr;
    encoders.hevcCpu = avcodec_find_encoder_by_name("libx265") != nullptr;
    encoders.aac = avcodec_find_encoder_by_name("aac") != nullptr;
    return encoders;
}

ExportResult runExportJob(
    const ExportJobSpec& spec,
    ExportProgress& progress,
    const std::atomic<bool>& cancelFlag) {
    ExportResult result;
    progress.currentFrame.store(0, std::memory_order_release);
    progress.totalFrames.store(0, std::memory_order_release);
    progress.done.store(false, std::memory_order_release);
    progress.succeeded.store(false, std::memory_order_release);
    progress.cancelled.store(false, std::memory_order_release);
    progress.usedFallback.store(false, std::memory_order_release);

    int fpsNum = 30;
    int fpsDen = 1;
    int64_t totalFrames = 0;
    if (spec.totalDurationMs <= 0) {
        result.errorMessage = "Export duration must be greater than zero";
    } else if (spec.outputPath.trimmed().isEmpty()) {
        result.errorMessage = "Export output path is empty";
    } else {
        computeFpsRational(spec.fps, fpsNum, fpsDen);
        totalFrames = computeTotalFrames(spec.totalDurationMs, fpsNum, fpsDen);
        if (totalFrames <= 0) {
            result.errorMessage = "Export duration produces no video frames";
        }
    }

    if (result.errorMessage.empty()) {
        progress.totalFrames.store(totalFrames, std::memory_order_release);
        const QString partPath = spec.outputPath + QStringLiteral(".part");

        auto runCore = [&]() -> ExportResult {
            ExportResult out;
            const int outW = makeEvenDimension(spec.width, 16, 7680);
            const int outH = makeEvenDimension(spec.height, 16, 4320);
            const std::string partUtf8 = partPath.toUtf8().toStdString();

            auto fail = [&](std::string message) {
                out.ok = false;
                out.errorMessage = std::move(message);
                return out;
            };

            OutFmtPtr fmtCtx;
            {
                AVFormatContext* rawOut = nullptr;
                const int allocRet = avformat_alloc_output_context2(
                    &rawOut, nullptr, "mp4", partUtf8.c_str());
                if (allocRet < 0 || !rawOut) {
                    if (rawOut) avformat_free_context(rawOut);
                    return fail("avformat_alloc_output_context2 failed: " + ffErrorString(allocRet));
                }
                fmtCtx.reset(rawOut);
            }

            CodecPtr vCtx;
            std::string actualEncoderName;
            bool usedFallback = false;
            std::string lastOpenError;
            for (const auto& cand : buildVideoCandidates(spec)) {
                const AVCodec* enc = avcodec_find_encoder_by_name(cand.name.c_str());
                if (!enc) {
                    lastOpenError = "Video encoder not found: " + cand.name;
                    continue;
                }
                CodecPtr ctx(avcodec_alloc_context3(enc));
                if (!ctx) {
                    lastOpenError = "Failed to allocate encoder context: " + cand.name;
                    continue;
                }
                ctx->width = outW;
                ctx->height = outH;
                ctx->pix_fmt = cand.pixFmt;
                ctx->time_base = AVRational{fpsDen, fpsNum};
                ctx->framerate = AVRational{fpsNum, fpsDen};
                ctx->bit_rate = std::max<int64_t>(500'000, spec.videoBitrateBps);
                ctx->gop_size = std::max(
                    1, static_cast<int>(std::llround(static_cast<double>(fpsNum) / fpsDen)) * 2);
                ctx->max_b_frames = cand.isNvenc ? 0 : 2;
                if (fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
                    ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
                }
                AVDictionary* opts = nullptr;
                if (cand.isNvenc) {
                    av_dict_set(&opts, "preset", "p4", 0);
                    av_dict_set(&opts, "rc", "vbr", 0);
                } else if (cand.name == "libx264" || cand.name == "libx265") {
                    av_dict_set(&opts, "preset", "medium", 0);
                }
                const int openRet = avcodec_open2(ctx.get(), enc, &opts);
                av_dict_free(&opts);
                if (openRet < 0) {
                    lastOpenError = "Failed to open encoder " + cand.name + ": " + ffErrorString(openRet);
                    continue;
                }
                vCtx = std::move(ctx);
                actualEncoderName = cand.name;
                usedFallback = spec.preferNvenc && !cand.isNvenc;
                break;
            }
            if (!vCtx) {
                return fail(lastOpenError.empty() ? "No usable video encoder found" : lastOpenError);
            }
            out.actualEncoderName = actualEncoderName;
            out.usedFallback = usedFallback;
            progress.usedFallback.store(usedFallback, std::memory_order_release);

            AVStream* vStream = avformat_new_stream(fmtCtx.get(), nullptr);
            if (!vStream) return fail("Failed to create video stream");
            if (avcodec_parameters_from_context(vStream->codecpar, vCtx.get()) < 0) {
                return fail("Failed to copy video encoder parameters");
            }
            vStream->time_base = vCtx->time_base;
            if (vCtx->codec_id == AV_CODEC_ID_HEVC) {
                // hvc1 lets Windows Media Player and QuickTime open the MP4.
                vStream->codecpar->codec_tag = MKTAG('h', 'v', 'c', '1');
            }

            const AVCodec* aEnc = avcodec_find_encoder_by_name("aac");
            if (!aEnc) return fail("AAC encoder is not available");
            CodecPtr aCtx(avcodec_alloc_context3(aEnc));
            if (!aCtx) return fail("Failed to allocate AAC encoder context");
            AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
            aCtx->sample_fmt = AV_SAMPLE_FMT_FLTP;
            aCtx->sample_rate = SequentialAudioReader::kSampleRate;
            if (av_channel_layout_copy(&aCtx->ch_layout, &stereo) < 0) {
                return fail("Failed to set AAC channel layout");
            }
            aCtx->bit_rate = std::clamp(spec.audioBitrateBps, 64'000, 320'000);
            aCtx->time_base = AVRational{1, SequentialAudioReader::kSampleRate};
            if (fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
                aCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
            }
            const int audioOpenRet = avcodec_open2(aCtx.get(), aEnc, nullptr);
            if (audioOpenRet < 0) {
                return fail("Failed to open AAC encoder: " + ffErrorString(audioOpenRet));
            }

            AVStream* aStream = avformat_new_stream(fmtCtx.get(), nullptr);
            if (!aStream) return fail("Failed to create audio stream");
            if (avcodec_parameters_from_context(aStream->codecpar, aCtx.get()) < 0) {
                return fail("Failed to copy audio encoder parameters");
            }
            aStream->time_base = aCtx->time_base;

            const int aFrameSize = aCtx->frame_size > 0 ? aCtx->frame_size : 1024;
            AudioFifoPtr fifo(av_audio_fifo_alloc(
                AV_SAMPLE_FMT_FLTP, SequentialAudioReader::kChannels, aFrameSize * 4));
            if (!fifo) return fail("Failed to allocate audio FIFO");

            FramePtr vFrame(av_frame_alloc());
            FramePtr aFrame(av_frame_alloc());
            if (!vFrame || !aFrame) return fail("Failed to allocate encoder frames");

            vFrame->format = vCtx->pix_fmt;
            vFrame->width = outW;
            vFrame->height = outH;
            if (av_frame_get_buffer(vFrame.get(), 0) < 0) {
                return fail("Failed to allocate video frame buffer");
            }

            aFrame->nb_samples = aFrameSize;
            aFrame->format = AV_SAMPLE_FMT_FLTP;
            aFrame->sample_rate = SequentialAudioReader::kSampleRate;
            if (av_channel_layout_copy(&aFrame->ch_layout, &stereo) < 0) {
                return fail("Failed to set audio frame layout");
            }
            if (av_frame_get_buffer(aFrame.get(), 0) < 0) {
                return fail("Failed to allocate audio frame buffer");
            }

            PacketPtr pkt(av_packet_alloc());
            if (!pkt) return fail("Failed to allocate packet");

            SwsPtr sws(sws_getContext(
                outW, outH, AV_PIX_FMT_RGBA,
                outW, outH, vCtx->pix_fmt,
                SWS_BILINEAR, nullptr, nullptr, nullptr));
            if (!sws) return fail("Failed to initialize image converter");

            if (!QDir().mkpath(QFileInfo(spec.outputPath).absolutePath())) {
                return fail("Failed to create output directory");
            }
            const int ioRet = avio_open(&fmtCtx->pb, partUtf8.c_str(), AVIO_FLAG_WRITE);
            if (ioRet < 0) return fail("avio_open failed: " + ffErrorString(ioRet));

            AVDictionary* muxOpts = nullptr;
            av_dict_set(&muxOpts, "movflags", "+faststart", 0);
            const int headerRet = avformat_write_header(fmtCtx.get(), &muxOpts);
            av_dict_free(&muxOpts);
            if (headerRet < 0) {
                return fail("avformat_write_header failed: " + ffErrorString(headerRet));
            }

            bool hasAudioClip = false;
            for (const auto& c : spec.clips) {
                if (c.isAudio) {
                    hasAudioClip = true;
                    break;
                }
            }
            const bool useSplitAudio = hasAudioClip || !spec.audioTracks.empty();
            const size_t trackCount = spec.tracks.size();
            std::unordered_map<int, SequentialVideoReader> videoReaders;
            std::unordered_map<int, QImage> staticImages;
            std::unordered_map<int, SequentialAudioReader> audioReaders;
            std::unordered_map<int, ExportAudioResampler> audioResamplers;
            ExportCompositor compositor(
                outW, outH, spec.sequenceWidth, spec.sequenceHeight, spec.background);

            const int64_t frameStepMs = std::max<int64_t>(
                1, static_cast<int64_t>(std::llround(1000.0 * fpsDen / fpsNum)));
            const int64_t totalAudioSamples = std::llround(
                (static_cast<double>(spec.totalDurationMs) / 1000.0) * SequentialAudioReader::kSampleRate);
            int64_t nextAudioSample = 0;
            int64_t audioPts = 0;
            int64_t framesWritten = 0;
            std::vector<CompositeLayer> layers;
            layers.reserve(trackCount);
            std::vector<float> mixInterleaved;
            std::vector<float> tmpBuf;
            tmpBuf.resize(960 * 2);
            std::vector<float> left;
            std::vector<float> right;
            std::string encodeError;

            for (int64_t fIdx = 0; fIdx < totalFrames; ++fIdx) {
                if (cancelFlag.load(std::memory_order_acquire)) {
                    out.cancelled = true;
                    out.framesWritten = framesWritten;
                    return out;
                }
                const int64_t tMs = frameIndexToTimelineMs(fIdx, fpsNum, fpsDen);

                layers.clear();
                std::optional<TimelineClip> evalCam;
                int camLayerOrder = -1;
                for (const auto& c : spec.clips) {
                    if (!c.isCamera || !c.layerVisible) continue;
                    if (c.trackIndex >= 0 && c.trackIndex < static_cast<int>(trackCount) &&
                        !spec.tracks[static_cast<size_t>(c.trackIndex)].visible) {
                        continue;
                    }
                    if (tMs < c.startMs || tMs >= c.startMs + c.durationMs) continue;
                    if (c.layerOrder >= camLayerOrder) {
                        camLayerOrder = c.layerOrder;
                        evalCam = evaluateClipAt(c, tMs);
                    }
                }
                std::vector<const TimelineClip*> activeClips;
                for (const auto& c : spec.clips) {
                    if (c.isAudio || c.isNull || c.isCamera || !c.layerVisible) continue;
                    if (c.trackIndex >= 0 && c.trackIndex < static_cast<int>(trackCount) &&
                        !spec.tracks[static_cast<size_t>(c.trackIndex)].visible) {
                        continue;
                    }
                    if (tMs < c.startMs || tMs >= c.startMs + c.durationMs) continue;
                    if (!c.isText && !c.isShape && (c.missing || c.sourcePath.isEmpty())) continue;
                    activeClips.push_back(&c);
                }
                std::sort(activeClips.begin(), activeClips.end(), [](const TimelineClip* a, const TimelineClip* b) {
                    if (a->layerOrder != b->layerOrder) return a->layerOrder < b->layerOrder;
                    if (a->trackIndex != b->trackIndex) return a->trackIndex < b->trackIndex;
                    return a->id < b->id;
                });
                for (const TimelineClip* active : activeClips) {
                    const TimelineClip eval = evaluateClipAt(*active, tMs);
                    TimelineClip world = resolveLayerWorldTransform(spec.clips, eval, tMs);
                    if (evalCam) applyCameraTransform(world, *evalCam);
                    const auto applyEffects = [&eval, &spec, active, tMs, frameStepMs, &world](CompositeLayer& layer, bool nativeCoords) {
                        if (eval.hasActiveEffects()) {
                            const int preW = layer.image.width();
                            const int preH = layer.image.height();
                            const double fxTimeSec = std::max(0.0, static_cast<double>(tMs - active->startMs) / 1000.0);
                            layer.image = cernia::media::applyLayerEffects(layer.image, eval.effects, false, fxTimeSec);
                            for (const auto& ef : eval.effects) {
                                if (ef.enabled && ef.type == QStringLiteral("motion_blur")) {
                                    const int64_t dt = std::max<int64_t>(8, frameStepMs / 2);
                                    const int64_t tPrev = std::max<int64_t>(0, tMs - dt);
                                    const int64_t tNext = tMs + dt;
                                    TimelineClip wPrev = resolveLayerWorldTransform(spec.clips, evaluateClipAt(*active, tPrev), tPrev);
                                    TimelineClip wNext = resolveLayerWorldTransform(spec.clips, evaluateClipAt(*active, tNext), tNext);
                                    const double scaleRatio = (!nativeCoords && layer.image.width() > 0 && spec.sequenceWidth > 0)
                                        ? static_cast<double>(layer.image.width()) / static_cast<double>(spec.sequenceWidth)
                                        : 1.0;
                                    cernia::media::MotionBlurVelocity vel{
                                        (wNext.offsetX - wPrev.offsetX) * scaleRatio,
                                        (wNext.offsetY - wPrev.offsetY) * scaleRatio,
                                        wNext.rotationDeg - wPrev.rotationDeg,
                                        (wNext.scale - wPrev.scale) / std::max(0.1, world.scale)
                                    };
                                    layer.image = cernia::media::applyMotionBlurVelocity(
                                        layer.image, ef.param1, static_cast<int>(std::lround(ef.param2)), vel);
                                }
                            }
                            if (!nativeCoords && !layer.image.isNull() && preW > 0 && preH > 0) {
                                layer.contentAspect = static_cast<double>(preW) / static_cast<double>(preH);
                                layer.expandX = static_cast<double>(layer.image.width()) / static_cast<double>(preW);
                                layer.expandY = static_cast<double>(layer.image.height()) / static_cast<double>(preH);
                            }
                        }
                    };
                    const double opacity = eval.opacity * computeFadeFactor(
                        tMs - active->startMs, active->durationMs, active->fadeInMs, active->fadeOutMs);
                    if (active->isText || active->isShape) {
                        CompositeLayer layer;
                        layer.trackIndex = active->trackIndex;
                        layer.scale = world.scale;
                        layer.scaleY = world.scaleY;
                        layer.offsetX = world.offsetX;
                        layer.offsetY = world.offsetY;
                        layer.opacity = opacity;
                        layer.layerOrder = active->layerOrder;
                        layer.rotationDeg = world.rotationDeg;
                        layer.pivotX = world.pivotX;
                        layer.pivotY = world.pivotY;
                        layer.offsetZ = world.offsetZ;
                        layer.skewX = world.skewX;
                        layer.skewY = world.skewY;
                        layer.flipH = world.flipH;
                        layer.flipV = world.flipV;
                        layer.blendMode = eval.blendMode;
                        layer.maskMode = eval.maskMode;
                        layer.groupId = eval.groupId;
                        layer.groupMask = eval.groupMask;
                        if (active->isShape && active->hasVectorStyleKeyframes()) {
                            const auto rendered = cernia::media::renderVectorLayerTight(
                                cernia::media::textSpecFromClip(eval, spec.sequenceWidth, spec.sequenceHeight));
                            if (!rendered.image.isNull()) {
                                layer.image = rendered.image;
                                applyEffects(layer, true);
                                layer.useNativeSize = true;
                                layer.centerShiftX = rendered.centerShiftX;
                                layer.centerShiftY = rendered.centerShiftY;
                                layers.push_back(std::move(layer));
                            }
                            continue;
                        }
                        if (active->isText && active->hasVectorStyleKeyframes()) {
                            const auto framesIt = spec.animatedTextFrames.find(active->id);
                            if (framesIt != spec.animatedTextFrames.end() &&
                                fIdx >= 0 && static_cast<size_t>(fIdx) < framesIt->second.size()) {
                                const auto& frameLayer = framesIt->second[static_cast<size_t>(fIdx)];
                                if (!frameLayer.image.isNull()) {
                                    layer.image = frameLayer.image;
                                    applyEffects(layer, true);
                                    layer.useNativeSize = true;
                                    layer.centerShiftX = frameLayer.centerShiftX;
                                    layer.centerShiftY = frameLayer.centerShiftY;
                                    layers.push_back(std::move(layer));
                                }
                            }
                            continue;
                        }
                        const auto vecIt = spec.vectorLayers.find(active->id);
                        if (vecIt != spec.vectorLayers.end() && !vecIt->second.image.isNull()) {
                            layer.image = vecIt->second.image;
                            applyEffects(layer, true);
                            layer.useNativeSize = true;
                            layer.centerShiftX = vecIt->second.centerShiftX;
                            layer.centerShiftY = vecIt->second.centerShiftY;
                            layers.push_back(std::move(layer));
                            continue;
                        }
                        const auto textIt = spec.textImages.find(active->id);
                        if (textIt != spec.textImages.end() && !textIt->second.isNull()) {
                            layer.image = textIt->second;
                            applyEffects(layer, true);
                            layers.push_back(std::move(layer));
                        }
                        continue;
                    }
                    QImage img;
                    if (isStaticImagePath(active->sourcePath)) {
                        auto imgIt = staticImages.find(active->id);
                        if (imgIt == staticImages.end()) {
                            const QImage loaded = QImage(active->sourcePath)
                                .convertToFormat(QImage::Format_RGBA8888_Premultiplied);
                            imgIt = staticImages.emplace(active->id, loaded).first;
                        }
                        if (imgIt->second.isNull()) continue;
                        img = imgIt->second;
                    } else {
                        const int64_t sourceMs = integrateClipSourceMs(*active, tMs);
                        auto& reader = videoReaders[active->id];
                        if (reader.activeClipId() != active->id) {
                            reader.open(active->sourcePath.toUtf8().toStdString(), active->id, sourceMs);
                        }
                        if (!reader.readFrameAt(sourceMs, img, frameStepMs) || img.isNull()) continue;
                    }
                    CompositeLayer layer;
                    layer.trackIndex = active->trackIndex;
                    layer.image = std::move(img);
                    layer.scale = world.scale;
                    layer.scaleY = world.scaleY;
                    layer.offsetX = world.offsetX;
                    layer.offsetY = world.offsetY;
                    layer.opacity = opacity;
                    layer.layerOrder = active->layerOrder;
                    layer.rotationDeg = world.rotationDeg;
                    layer.pivotX = world.pivotX;
                    layer.pivotY = world.pivotY;
                    layer.offsetZ = world.offsetZ;
                    layer.skewX = world.skewX;
                    layer.skewY = world.skewY;
                    layer.flipH = world.flipH;
                    layer.flipV = world.flipV;
                    layer.blendMode = eval.blendMode;
                    layer.maskMode = eval.maskMode;
                    layer.groupId = eval.groupId;
                    layer.groupMask = eval.groupMask;
                    const auto style = makeRasterStyleSpec(eval);
                    if (cernia::media::hasActiveRasterStyle(style)) {
                        auto styled = cernia::media::applyRasterLayerStyle(layer.image, style);
                        layer.image = std::move(styled.image);
                        layer.scale *= styled.scaleFactor;
                        layer.scaleY *= styled.scaleFactor;
                    }
                    applyEffects(layer, false);
                    layers.push_back(std::move(layer));
                }

                const QImage& composed = compositor.composeFrame(layers);
                if (av_frame_make_writable(vFrame.get()) < 0) {
                    return fail("Failed to make video frame writable");
                }
                const uint8_t* srcData[4] = { composed.constBits(), nullptr, nullptr, nullptr };
                const int srcLinesize[4] = { static_cast<int>(composed.bytesPerLine()), 0, 4 * 0, 0 };
                if (sws_scale(
                        sws.get(), srcData, srcLinesize, 0, outH,
                        vFrame->data, vFrame->linesize) <= 0) {
                    return fail("Failed to convert composed frame");
                }
                vFrame->pts = fIdx;
                if (!encodeAndWritePackets(
                        vCtx.get(), vStream, vFrame.get(), fmtCtx.get(), pkt.get(), encodeError)) {
                    return fail(encodeError);
                }
                ++framesWritten;
                out.framesWritten = framesWritten;

                const int64_t targetSample = std::min<int64_t>(
                    totalAudioSamples,
                    std::llround(
                        (static_cast<double>(fIdx + 1) * fpsDen / fpsNum) *
                        SequentialAudioReader::kSampleRate));

                while (nextAudioSample < targetSample) {
                    const int64_t chunk = std::min<int64_t>(960, targetSample - nextAudioSample);
                    const int64_t audioMs =
                        (nextAudioSample * 1000) / SequentialAudioReader::kSampleRate;
                    mixInterleaved.assign(
                        static_cast<size_t>(chunk) * SequentialAudioReader::kChannels, 0.0f);

                    for (const auto& c : spec.clips) {
                        if (useSplitAudio ? !c.isAudio : c.isAudio) continue;
                        if (c.layerMuted) continue;
                        if (c.missing || c.sourcePath.isEmpty()) continue;
                        if (useSplitAudio) {
                            if (c.trackIndex < 0 || c.trackIndex >= static_cast<int>(spec.audioTracks.size()) ||
                                spec.audioTracks[static_cast<size_t>(c.trackIndex)].muted) {
                                continue;
                            }
                        } else {
                            if (c.trackIndex < 0 || c.trackIndex >= static_cast<int>(spec.tracks.size())) continue;
                            if (!spec.tracks[static_cast<size_t>(c.trackIndex)].visible ||
                                spec.tracks[static_cast<size_t>(c.trackIndex)].muted) {
                                continue;
                            }
                        }
                        if (audioMs < c.startMs || audioMs >= c.startMs + c.durationMs) continue;
                        const TimelineClip evalAudio = evaluateClipAt(c, audioMs);
                        const double speed = std::clamp(evalAudio.speed, 0.05, 4.0);
                        const int64_t sourceMs = integrateClipSourceMs(c, audioMs);
                        auto& reader = audioReaders[c.id];
                        if (reader.activeClipId() != c.id) {
                            reader.open(c.sourcePath.toUtf8().toStdString(), c.id, sourceMs);
                            audioResamplers[c.id] = ExportAudioResampler{};
                        }
                        const size_t got = std::abs(speed - 1.0) > 0.005
                            ? audioResamplers[c.id].read(
                                tmpBuf.data(), static_cast<size_t>(chunk), speed, reader)
                            : reader.readInterleavedFrames(tmpBuf.data(), static_cast<size_t>(chunk));
                        if (got > 0) {
                            const double volume = evalAudio.volume;
                            cernia::media::mixAndClampFloat(
                                mixInterleaved.data(),
                                tmpBuf.data(),
                                got * SequentialAudioReader::kChannels,
                                static_cast<float>(volume * computeFadeFactor(audioMs - c.startMs, c.durationMs, c.fadeInMs, c.fadeOutMs)));
                        }
                    }

                    left.resize(static_cast<size_t>(chunk));
                    right.resize(static_cast<size_t>(chunk));
                    for (int64_t i = 0; i < chunk; ++i) {
                        const size_t base = static_cast<size_t>(i) * SequentialAudioReader::kChannels;
                        left[static_cast<size_t>(i)] = mixInterleaved[base];
                        right[static_cast<size_t>(i)] = mixInterleaved[base + 1];
                    }
                    void* writePlanes[2] = { left.data(), right.data() };
                    if (av_audio_fifo_write(fifo.get(), writePlanes, static_cast<int>(chunk)) < chunk) {
                        return fail("Failed to write audio to FIFO");
                    }

                    while (av_audio_fifo_size(fifo.get()) >= aFrameSize) {
                        if (av_frame_make_writable(aFrame.get()) < 0) {
                            return fail("Failed to make audio frame writable");
                        }
                        void* readPlanes[2] = { aFrame->data[0], aFrame->data[1] };
                        if (av_audio_fifo_read(fifo.get(), readPlanes, aFrameSize) < aFrameSize) {
                            return fail("Failed to read audio from FIFO");
                        }
                        aFrame->nb_samples = aFrameSize;
                        aFrame->pts = audioPts;
                        audioPts += aFrameSize;
                        if (!encodeAndWritePackets(
                                aCtx.get(), aStream, aFrame.get(), fmtCtx.get(), pkt.get(), encodeError)) {
                            return fail(encodeError);
                        }
                    }

                    nextAudioSample += chunk;
                }

                progress.currentFrame.store(fIdx + 1, std::memory_order_release);
            }

            const int remaining = av_audio_fifo_size(fifo.get());
            if (remaining > aFrameSize) {
                return fail("Audio FIFO has more samples than one frame");
            }
            if (remaining > 0) {
                if (av_frame_make_writable(aFrame.get()) < 0) {
                    return fail("Failed to make audio frame writable");
                }
                av_samples_set_silence(
                    aFrame->data, 0, aFrameSize,
                    SequentialAudioReader::kChannels, AV_SAMPLE_FMT_FLTP);
                void* readPlanes[2] = { aFrame->data[0], aFrame->data[1] };
                if (av_audio_fifo_read(fifo.get(), readPlanes, remaining) != remaining) {
                    return fail("Failed to read trailing audio from FIFO");
                }
                aFrame->nb_samples = aFrameSize;
                aFrame->pts = audioPts;
                audioPts += aFrameSize;
                if (!encodeAndWritePackets(
                        aCtx.get(), aStream, aFrame.get(), fmtCtx.get(), pkt.get(), encodeError)) {
                    return fail(encodeError);
                }
            }

            if (!encodeAndWritePackets(
                    vCtx.get(), vStream, nullptr, fmtCtx.get(), pkt.get(), encodeError)) {
                return fail(encodeError);
            }
            if (!encodeAndWritePackets(
                    aCtx.get(), aStream, nullptr, fmtCtx.get(), pkt.get(), encodeError)) {
                return fail(encodeError);
            }
            const int trailerRet = av_write_trailer(fmtCtx.get());
            if (trailerRet < 0) {
                return fail("av_write_trailer failed: " + ffErrorString(trailerRet));
            }
            avio_closep(&fmtCtx->pb);

            out.ok = true;
            out.framesWritten = framesWritten;
            return out;
        };

        result = runCore();
        if (result.ok) {
            if (QFile::exists(spec.outputPath) && !QFile::remove(spec.outputPath)) {
                QFile::remove(partPath);
                result.ok = false;
                result.errorMessage = "Failed to replace existing output file";
            } else if (!QFile::rename(partPath, spec.outputPath)) {
                QFile::remove(partPath);
                result.ok = false;
                result.errorMessage = "Failed to move exported file into place";
            }
        } else {
            QFile::remove(partPath);
        }
    }

    progress.succeeded.store(result.ok, std::memory_order_release);
    progress.cancelled.store(result.cancelled, std::memory_order_release);
    progress.done.store(true, std::memory_order_release);
    return result;
}

}
