# Cernia-Windows Implementation Plan (Phase 7: Export Video MP4)

> **Dành cho agent thực thi (DeepSeek V4.1-Flash-1214):** Thực hiện tuần tự từ Task 1 đến Task 9. Làm đúng từng chữ ký, từng `#include`, từng công thức trong bản vẽ bên dưới. Không tự sáng tạo abstraction thừa. Không đoán API FFmpeg cũ.

## 0. Ràng buộc chung & kết quả kiểm tra SDK thực tế

### Ràng buộc bắt buộc
- Đường dẫn repo hiện tại: `D:\Dev\Cernia-Windows`.
- Đường dẫn FFmpeg shared dev SDK (`FFMPEG_ROOT`): `D:\Dev\ffmpeg-dev`.
- Tuyệt đối không sửa bất kỳ file nào trong `D:\Dev\Cernia (new version)`.
- Không tạo `.github/`, `.sln`, `.vcxproj`, Electron, Tauri hay WebView2.
- Tuân thủ `D:\Dev\Cernia-Windows\human-code-style.md`: không dùng dấu gạch dài em-dash, không dùng Oxford comma (không đặt dấu phẩy trước `và`/`hoặc` hay `and`/`or`), không viết comment tường thuật hay comment hiển nhiên, không dùng emoji.
- Chỉ configure, build và test trong thư mục tách biệt `out/build/x64-debug-agent` từ Developer PowerShell của Visual Studio để không khóa file với Visual Studio đang mở.
- Giữ nguyên mọi tính năng chặng 5, 5.5 và 6 (GPU multi-layer preview, WASAPI `AudioMixerEngine`, `ProjectHubView`, `ProjectStore`, `Missing Media`, `SequenceSettingsDialog`, hotkeys).

### Kết quả kiểm tra SDK `D:\Dev\ffmpeg-dev` (đã xác minh trực tiếp)
- Phiên bản: `FFmpeg 9.1-full_build-www.gyan.dev` (`LIBAVCODEC_VERSION_MAJOR 63`, `LIBAVFORMAT_VERSION_MAJOR 63`, `avutil-61`, `swscale-10`, `swresample-7`).
- **Cảnh báo phá vỡ API FFmpeg 9.1 (`libavcodec 63`):**
  - `AVCodec::pix_fmts`, `AVCodec::sample_fmts`, `AVCodec::supported_samplerates` và `AVCodec::ch_layouts` **ĐÃ BỊ XÓA** khỏi `struct AVCodec`. Không bao giờ đọc các trường này.
  - `AVCodecContext::channel_layout` (uint64 cũ) và `AVCodecContext::channels` đã bị xóa. Phải dùng `AVChannelLayout` (`AV_CHANNEL_LAYOUT_STEREO`, `av_channel_layout_copy`, `av_channel_layout_default`, `av_channel_layout_uninit`).
  - Dùng `swr_alloc_set_opts2` + `swr_init`, không dùng `swr_alloc_set_opts`.
  - Dùng `avcodec_free_context(&ctx)`, không dùng `avcodec_close`.
- **Encoder thực tế có trong bản build này (đã xác minh từ `D:\Dev\ffmpeg-dev\README.txt`):**
  - H.264 GPU: `h264_nvenc` (CÓ, dùng `AV_PIX_FMT_NV12`).
  - H.264 CPU: `libx264` (CÓ, dùng `AV_PIX_FMT_YUV420P`). `libopenh264` KHÔNG có. Fallback cuối: `mpeg4` (`AV_PIX_FMT_YUV420P`).
  - HEVC / H.265 GPU: `hevc_nvenc` (CÓ, dùng `AV_PIX_FMT_NV12`).
  - HEVC / H.265 CPU: `libx265` (CÓ, dùng `AV_PIX_FMT_YUV420P`). Fallback cuối: `libx264`.
  - Audio: `aac` (CÓ, dùng `AV_SAMPLE_FMT_FLTP`, `48000 Hz`, `AV_CHANNEL_LAYOUT_STEREO`).
  - Muxer: `mp4` (CÓ, hỗ trợ `movflags=+faststart`).
- **Thứ tự chọn encoder chuẩn:**
  - Codec `"h264"`: `[preferNvenc ? "h264_nvenc" : skip] -> "libx264" -> "mpeg4"`.
  - Codec `"hevc"`: `[preferNvenc ? "hevc_nvenc" : skip] -> "libx265" -> "libx264"`.
- **Trạng thái repo hiện tại đã xác minh:**
  - `ProjectDocument` đã có `QString sequenceBackground = "#000000"`.
  - `AppController` đã có getter công khai: `sequenceWidth()`, `sequenceHeight()`, `sequenceFps()`, `sequenceBackground()`, `projectName()`, `currentProjectPath()`, `nvencReady()`, `timelineModel()`, `stopPlayback()`.
  - `TimelineModel` đã có `trackStates()`, `allClips()`, `totalDurationMs()`.
  - `resources/icons/` đã có sẵn `ic_export.svg`, `ic_close.svg`, `ic_folder_open.svg`, `ic_play.svg`, `ic_alert.svg`. Không cần tạo thêm icon SVG mới.

### Lệnh mở Developer PowerShell của Visual Studio (dùng cho mọi Verify Command)
```powershell
$devDll = "D:\Microsoft Visual Studio\18\Community\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Import-Module $devDll
Enter-VsDevShell -VsInstallPath "D:\Microsoft Visual Studio\18\Community" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
Set-Location "D:\Dev\Cernia-Windows"
$env:FFMPEG_ROOT = "D:\Dev\ffmpeg-dev"
```

---

## Task 1: `src/export/ExportTypes.h`

### 1. Files
- Create: `src/export/ExportTypes.h`

### 2. Headers / Includes
- `#pragma once`
- `"timeline/TimelineModel.h"`
- `<QString>`
- `<algorithm>`, `<atomic>`, `<cmath>`, `<cstdint>`, `<string>`, `<vector>`

### 3. Exact Declarations & Implementation Blueprint
Tạo nguyên vẹn file `src/export/ExportTypes.h`:

```cpp
#pragma once

#include "timeline/TimelineModel.h"

#include <QString>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace cernia::exporter {

struct ExportJobSpec {
    int width = 1920;
    int height = 1080;
    int sequenceWidth = 1920;
    int sequenceHeight = 1080;
    double fps = 30.0;
    int fpsNum = 30;
    int fpsDen = 1;
    QString background = QStringLiteral("#000000");

    std::vector<TrackState> tracks;
    std::vector<TimelineClip> clips;
    qint64 totalDurationMs = 0;

    QString outputPath;
    QString codec = QStringLiteral("h264"); // "h264" or "hevc"
    bool preferNvenc = true;
    int64_t videoBitrateBps = 10'000'000;
    int audioBitrateBps = 192'000;

    // Optional override for unit tests to force NVENC open failure and test CPU fallback.
    std::string forceNvencEncoderName;
};

struct ExportProgress {
    std::atomic<int64_t> currentFrame{0};
    std::atomic<int64_t> totalFrames{0};
    std::atomic<bool> done{false};
    std::atomic<bool> succeeded{false};
    std::atomic<bool> cancelled{false};
    std::atomic<bool> usedFallback{false};
};

struct ExportResult {
    bool ok = false;
    bool cancelled = false;
    bool usedFallback = false;
    std::string actualEncoderName;
    std::string errorMessage;
    int64_t framesWritten = 0;
};

inline void computeFpsRational(double fps, int& numOut, int& denOut) {
    const double clamped = (!std::isfinite(fps) || fps <= 0.5) ? 30.0 : std::clamp(fps, 1.0, 240.0);
    if (std::abs(clamped - 23.976) < 0.015 || std::abs(clamped - (24000.0 / 1001.0)) < 0.005) {
        numOut = 24000;
        denOut = 1001;
        return;
    }
    if (std::abs(clamped - 29.97) < 0.015 || std::abs(clamped - (30000.0 / 1001.0)) < 0.005) {
        numOut = 30000;
        denOut = 1001;
        return;
    }
    if (std::abs(clamped - 59.94) < 0.015 || std::abs(clamped - (60000.0 / 1001.0)) < 0.005) {
        numOut = 60000;
        denOut = 1001;
        return;
    }
    if (std::abs(clamped - std::round(clamped)) < 0.001) {
        numOut = std::max(1, static_cast<int>(std::llround(clamped)));
        denOut = 1;
        return;
    }
    numOut = std::max(1, static_cast<int>(std::llround(clamped * 1000.0)));
    denOut = 1000;
}

inline int makeEvenDimension(int v, int minVal, int maxVal) {
    const int clamped = std::clamp(v, minVal, maxVal);
    return std::max(minVal, (clamped / 2) * 2);
}

inline int64_t computeTotalFrames(qint64 totalDurationMs, int fpsNum, int fpsDen) {
    if (totalDurationMs <= 0 || fpsNum <= 0 || fpsDen <= 0) return 0;
    const double exact = (static_cast<double>(totalDurationMs) / 1000.0) *
                         (static_cast<double>(fpsNum) / static_cast<double>(fpsDen));
    return std::max<int64_t>(1, static_cast<int64_t>(std::ceil(exact - 1e-6)));
}

inline int64_t frameIndexToTimelineMs(int64_t frameIndex, int fpsNum, int fpsDen) {
    if (frameIndex <= 0 || fpsNum <= 0 || fpsDen <= 0) return 0;
    const double sec = (static_cast<double>(frameIndex) * static_cast<double>(fpsDen)) /
                       static_cast<double>(fpsNum);
    return static_cast<int64_t>(std::llround(sec * 1000.0));
}

}
```

### 4. KHÔNG ĐƯỢC LÀM
- Không đưa con trỏ FFmpeg (`AVCodecContext*`, `AVFormatContext*`) vào `ExportTypes.h`.
- Không đặt `QObject` hay `Q_OBJECT` trong `ExportTypes.h`.
- Không dùng `std::atomic<std::string>` (không tồn tại trong C++20).

### 5. Verify Command
Kiểm tra header parse sạch khi tới Task 6 (hoặc biên dịch thử sau Task 2-6).

### 6. Done Criteria
- File `src/export/ExportTypes.h` tồn tại với đủ struct `ExportJobSpec`, `ExportProgress`, `ExportResult` và 4 hàm inline `computeFpsRational`, `makeEvenDimension`, `computeTotalFrames`, `frameIndexToTimelineMs`.

---

## Task 2: `src/export/ExportCompositor.h/.cpp`

### 1. Files
- Create: `src/export/ExportCompositor.h`
- Create: `src/export/ExportCompositor.cpp`

### 2. Headers / Includes
- `.h`: `"export/ExportTypes.h"`, `<QImage>`, `<vector>`
- `.cpp`: `"export/ExportCompositor.h"`, `<QColor>`, `<QPainter>`, `<QRectF>`, `<algorithm>`

### 3. Exact Declarations & Implementation Blueprint

`src/export/ExportCompositor.h`:
```cpp
#pragma once

#include "export/ExportTypes.h"

#include <QImage>

#include <vector>

namespace cernia::exporter {

struct CompositeLayer {
    int trackIndex = 0;
    QImage image;
    double scale = 1.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double opacity = 1.0;
};

class ExportCompositor {
public:
    ExportCompositor(int outWidth, int outHeight, int sequenceWidth, int sequenceHeight, const QString& background);

    // Draws background then layers sorted ascending by trackIndex (V1 -> V2 -> ...).
    // Returns a reusable Format_RGBA8888 canvas owned by this compositor.
    const QImage& composeFrame(const std::vector<CompositeLayer>& layers);

    int width() const { return outWidth_; }
    int height() const { return outHeight_; }
    QColor resolvedBackgroundColor() const { return bgColor_; }

private:
    int outWidth_ = 1920;
    int outHeight_ = 1080;
    int seqWidth_ = 1920;
    int seqHeight_ = 1080;
    QColor bgColor_{0, 0, 0, 255};
    QImage canvas_;
};

}
```

`src/export/ExportCompositor.cpp` (khớp 100% công thức `VideoPreviewItem.cpp`):
```cpp
#include "export/ExportCompositor.h"

#include <QColor>
#include <QPainter>
#include <QRectF>

#include <algorithm>

namespace cernia::exporter {
namespace {

QColor parseExportBackground(const QString& bg) {
    const QString trimmed = bg.trimmed().toLower();
    if (trimmed.isEmpty() || trimmed == QStringLiteral("transparent")) {
        return QColor(0, 0, 0, 255);
    }
    const QColor c(trimmed);
    return c.isValid() ? QColor(c.red(), c.green(), c.blue(), 255) : QColor(0, 0, 0, 255);
}

}

ExportCompositor::ExportCompositor(
    int outWidth,
    int outHeight,
    int sequenceWidth,
    int sequenceHeight,
    const QString& background)
    : outWidth_(makeEvenDimension(outWidth, 16, 7680))
    , outHeight_(makeEvenDimension(outHeight, 16, 4320))
    , seqWidth_(sequenceWidth > 0 ? sequenceWidth : outWidth_)
    , seqHeight_(sequenceHeight > 0 ? sequenceHeight : outHeight_)
    , bgColor_(parseExportBackground(background))
    , canvas_(outWidth_, outHeight_, QImage::Format_RGBA8888) {}

const QImage& ExportCompositor::composeFrame(const std::vector<CompositeLayer>& layers) {
    canvas_.fill(bgColor_);
    if (layers.empty()) return canvas_;

    std::vector<const CompositeLayer*> ordered;
    ordered.reserve(layers.size());
    for (const auto& l : layers) {
        if (!l.image.isNull() && l.image.width() > 0 && l.image.height() > 0) {
            ordered.push_back(&l);
        }
    }
    std::sort(ordered.begin(), ordered.end(), [](const CompositeLayer* a, const CompositeLayer* b) {
        return a->trackIndex < b->trackIndex;
    });

    QPainter painter(&canvas_);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

    const double outW = static_cast<double>(outWidth_);
    const double outH = static_cast<double>(outHeight_);
    const double cx = outW * 0.5;
    const double cy = outH * 0.5;
    const double mapX = seqWidth_ > 0 ? (outW / static_cast<double>(seqWidth_)) : 1.0;
    const double mapY = seqHeight_ > 0 ? (outH / static_cast<double>(seqHeight_)) : 1.0;

    for (const CompositeLayer* layer : ordered) {
        const double aspect = static_cast<double>(layer->image.width()) / static_cast<double>(layer->image.height());
        const double targetW = std::min(outW, outH * aspect);
        const double targetH = std::min(outH, outW / aspect);
        const double x = (outW - targetW) * 0.5;
        const double y = (outH - targetH) * 0.5;

        painter.save();
        painter.setOpacity(std::clamp(layer->opacity, 0.0, 1.0));
        painter.translate(cx + layer->offsetX * mapX, cy + layer->offsetY * mapY);
        const double s = std::clamp(layer->scale, 0.05, 8.0);
        painter.scale(s, s);
        painter.translate(-cx, -cy);
        painter.drawImage(QRectF(x, y, targetW, targetH), layer->image);
        painter.restore();
    }

    painter.end();
    return canvas_;
}

}
```

### 4. KHÔNG ĐƯỢC LÀM
- Không dùng `QPixmap` (chỉ chạy được trên GUI thread, sẽ crash trên worker thread và trong `media_smoke_test`).
- Không gọi `painter.drawText(...)` (tránh phụ thuộc font engine khi chạy test headless không có `QGuiApplication`).
- Không cấp phát `QImage` mới cho mỗi frame (tái sử dụng `canvas_` thành viên).

### 5. Verify Command
Kiểm tra biên dịch cùng Task 6 (`cmake --build out/build/x64-debug-agent`).

### 6. Done Criteria
- `ExportCompositor` tô nền `bgColor_` (ép `"transparent"` thành `#000000`), vẽ lớp từ `V1` lên `Vn` đúng công thức scale/offset/opacity của `VideoPreviewItem`.

---

## Task 3: `src/export/ExportMediaIO.h/.cpp`

### 1. Files
- Create: `src/export/ExportMediaIO.h`
- Create: `src/export/ExportMediaIO.cpp`

### 2. Headers / Includes
- `.h`: `<QImage>`, `<cstdint>`, `<memory>`, `<string>`, `<vector>`
- `.cpp`: `"export/ExportMediaIO.h"`, `"media/AudioMixerEngine.h"` (tái sử dụng `mixAndClampFloat`), `<algorithm>`, `<cmath>`, `<deque>`, FFmpeg headers bọc trong `#pragma warning(push, 0)` + `extern "C"`:
  - `<libavcodec/avcodec.h>`
  - `<libavformat/avformat.h>`
  - `<libavutil/channel_layout.h>`
  - `<libavutil/error.h>`
  - `<libswresample/swresample.h>`
  - `<libswscale/swscale.h>`

### 3. Exact Declarations & Implementation Blueprint

`src/export/ExportMediaIO.h`:
```cpp
#pragma once

#include <QImage>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cernia::exporter {

class SequentialVideoReader {
public:
    SequentialVideoReader();
    ~SequentialVideoReader();

    SequentialVideoReader(const SequentialVideoReader&) = delete;
    SequentialVideoReader& operator=(const SequentialVideoReader&) = delete;

    bool open(const std::string& utf8Path, int clipId, int64_t initialSourceMs);
    void close();

    int activeClipId() const;
    bool isOpen() const;

    // Reads forward sequentially to targetSourceMs; only seeks if jumping backward or > 2000ms ahead.
    bool readFrameAt(int64_t targetSourceMs, QImage& outRgba);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class SequentialAudioReader {
public:
    static constexpr int kSampleRate = 48000;
    static constexpr int kChannels = 2;

    SequentialAudioReader();
    ~SequentialAudioReader();

    SequentialAudioReader(const SequentialAudioReader&) = delete;
    SequentialAudioReader& operator=(const SequentialAudioReader&) = delete;

    bool open(const std::string& utf8Path, int clipId, int64_t seekSourceMs);
    void close();

    int activeClipId() const;
    bool hasAudio() const;

    // Reads interleaved float32 stereo 48kHz samples (wantFrames * 2 floats).
    // Flushes SwrContext at EOF so no trailing audio is dropped.
    size_t readInterleavedFrames(float* dst, size_t wantFrames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
```

**Thuật toán chi tiết trong `src/export/ExportMediaIO.cpp` (bắt buộc giữ đủ 5 chi tiết này):**
1. Dùng RAII `std::unique_ptr` với custom deleter cho `AVFormatContext` (`avformat_close_input`), `AVCodecContext` (`avcodec_free_context`), `AVFrame` (`av_frame_free`), `AVPacket` (`av_packet_free`), `SwsContext` (`sws_freeContext`), `SwrContext` (`swr_free`).
2. `SequentialVideoReader`:
   - Mở file qua `avformat_open_input(&rawFmt, utf8Path.c_str(), nullptr, nullptr)` (hỗ trợ UTF-8 tiếng Việt trên Windows).
   - Đặt `codec->thread_count = 0` và `codec->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE`.
   - Lưu `lastDecodedFrame_` (`QImage::Format_RGBA8888`, khởi tạo kích thước `srcW x srcH`) và `lastPtsMs_` (khởi tạo `-1`).
   - Trong `readFrameAt(targetSourceMs, outRgba)`:
     - Nếu `lastPtsMs_ >= 0 && targetSourceMs >= lastPtsMs_ && targetSourceMs - lastPtsMs_ < 18`: trả ngay `lastDecodedFrame_` (không decode dư khi FPS xuất > FPS nguồn).
     - Nếu `lastPtsMs_ < 0 || targetSourceMs < lastPtsMs_ - 5 || targetSourceMs - lastPtsMs_ > 2000`: gọi `av_seek_frame(..., AVSEEK_FLAG_BACKWARD)` + `avcodec_flush_buffers(codec)` + reset `eof_ = false`.
     - Đọc tiến liên tục bằng `av_read_frame` -> `avcodec_send_packet` -> `avcodec_receive_frame` cho đến khi `ptsMs >= targetSourceMs - 8` hoặc `AVERROR_EOF`. Khi gặp `AVERROR_EOF`, flush decoder bằng `avcodec_send_packet(codec, nullptr)` rồi giữ lại frame hợp lệ cuối cùng.
     - Chuyển sang `AV_PIX_FMT_RGBA` qua `sws_getContext(..., SWS_BILINEAR, ...)` vào `lastDecodedFrame_` (`QImage(w, h, QImage::Format_RGBA8888)`).
3. `SequentialAudioReader`:
   - Copy đúng mẫu `TrackAudioStream` từ `src/media/AudioMixerEngine.cpp` (dùng `AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO`, `swr_alloc_set_opts2` ra `AV_SAMPLE_FMT_FLT`, `48000 Hz`).
   - **Bắt buộc flush `SwrContext` khi `avcodec_receive_frame` trả `AVERROR_EOF`:**
     ```cpp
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
                     for (size_t i = copyCount; i < total; ++i) residual_.push_back(tmp[i]);
                 }
             }
         }
         eofReached_ = true;
         break;
     }
     ```
   - Không có audio stream trong file thì `hasAudio_ = false`, `open()` vẫn an toàn không báo lỗi, `readInterleavedFrames()` trả `0`.

### 4. KHÔNG ĐƯỢC LÀM
- Không đặt con trỏ FFmpeg trực tiếp trong `ExportMediaIO.h` (dùng PIMPL `struct Impl` để không rò header FFmpeg ra Qt/QML).
- Không dùng `codec->channel_layout` hay `codec->channels`.
- Không `av_seek_frame` cho mọi frame video khi đang đọc tuần tự.

### 5. Verify Command
Kiểm tra biên dịch cùng Task 6 (`cmake --build out/build/x64-debug-agent`).

### 6. Done Criteria
- `SequentialVideoReader` và `SequentialAudioReader` mở/đọc/flush/đóng sạch bằng RAII, hỗ trợ đường dẫn UTF-8 tiếng Việt và file không có track âm thanh.

---

## Task 4: `src/export/ExportEngine.h/.cpp`

### 1. Files
- Create: `src/export/ExportEngine.h`
- Create: `src/export/ExportEngine.cpp`

### 2. Headers / Includes
- `.h`: `"export/ExportTypes.h"`, `<atomic>`, `<string>`, `<vector>`
- `.cpp`: `"export/ExportEngine.h"`, `"export/ExportCompositor.h"`, `"export/ExportMediaIO.h"`, `"media/AudioMixerEngine.h"`, `<QDir>`, `<QFile>`, `<QFileInfo>`, `<algorithm>`, `<cmath>`, `<memory>`, `<unordered_map>`, `<vector>`, FFmpeg headers trong `#pragma warning(push, 0)` + `extern "C"`:
  - `<libavcodec/avcodec.h>`
  - `<libavformat/avformat.h>`
  - `<libavutil/audio_fifo.h>`
  - `<libavutil/channel_layout.h>`
  - `<libavutil/dict.h>`
  - `<libavutil/error.h>`
  - `<libavutil/opt.h>`
  - `<libswscale/swscale.h>`

### 3. Exact Declarations & Implementation Blueprint

`src/export/ExportEngine.h`:
```cpp
#pragma once

#include "export/ExportTypes.h"

#include <atomic>
#include <string>
#include <vector>

namespace cernia::exporter {

struct AvailableEncoders {
    bool h264Nvenc = false;
    bool hevcNvenc = false;
    bool h264Cpu = false;
    bool hevcCpu = false;
    bool aac = false;
};

AvailableEncoders probeExportEncoders();

// Synchronous export function; call from a background std::thread.
// Writes to <outputPath>.part, commits atomically via rename on success,
// and deletes <outputPath>.part on cancel or error.
ExportResult runExportJob(
    const ExportJobSpec& spec,
    ExportProgress& progress,
    const std::atomic<bool>& cancelFlag);

}
```

**Thuật toán bắt buộc trong `src/export/ExportEngine.cpp` (viết đúng từng bước):**

1. **Chọn và mở Video Encoder + Fallback:**
```cpp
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
```
Khi thử mở từng candidate:
- `const AVCodec* enc = avcodec_find_encoder_by_name(cand.name.c_str());` nếu `nullptr` thì chuyển candidate kế tiếp.
- Cấp phát `AVCodecContext`:
  - `ctx->width = outW; ctx->height = outH;` (đã ép chẵn bằng `makeEvenDimension`).
  - `ctx->pix_fmt = cand.pixFmt;`
  - `ctx->time_base = AVRational{fpsDen, fpsNum};`
  - `ctx->framerate = AVRational{fpsNum, fpsDen};`
  - `ctx->bit_rate = std::max<int64_t>(500'000, spec.videoBitrateBps);`
  - `ctx->gop_size = std::max(1, static_cast<int>(std::llround(static_cast<double>(fpsNum) / fpsDen)) * 2);`
  - `ctx->max_b_frames = cand.isNvenc ? 0 : 2;`
  - Nếu `fmtCtx->oformat->flags & AVFMT_GLOBALHEADER`: `ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;`
  - Options qua `AVDictionary* opts = nullptr`:
    - Nếu `cand.isNvenc`: `av_dict_set(&opts, "preset", "p4", 0); av_dict_set(&opts, "rc", "vbr", 0);`
    - Nếu `cand.name == "libx264"` hoặc `"libx265"`: `av_dict_set(&opts, "preset", "medium", 0);`
  - Gọi `avcodec_open2(ctx.get(), enc, &opts)` và `av_dict_free(&opts)`.
  - Nếu thành công: ghi nhận `actualEncoderName = cand.name`, `usedFallback = (spec.preferNvenc && !cand.isNvenc)`.
  - Nếu `enc->id == AV_CODEC_ID_HEVC`: sau `avcodec_parameters_from_context(vStream->codecpar, vCtx.get())`, đặt `vStream->codecpar->codec_tag = MKTAG('h', 'v', 'c', '1');` để Windows Media Player và QuickTime mở được MP4 HEVC.

2. **Mở Audio Encoder (`aac`) + `AVAudioFifo`:**
```cpp
const AVCodec* aEnc = avcodec_find_encoder_by_name("aac");
// sample_fmt = AV_SAMPLE_FMT_FLTP, sample_rate = 48000, AV_CHANNEL_LAYOUT_STEREO
aCtx->sample_fmt = AV_SAMPLE_FMT_FLTP;
aCtx->sample_rate = 48000;
AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
av_channel_layout_copy(&aCtx->ch_layout, &stereo);
aCtx->bit_rate = std::clamp(spec.audioBitrateBps, 64'000, 320'000);
aCtx->time_base = AVRational{1, 48000};
if (fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
    aCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
}
// Open -> copy params to aStream->codecpar -> aStream->time_base = aCtx->time_base
const int aFrameSize = aCtx->frame_size > 0 ? aCtx->frame_size : 1024;
AVAudioFifo* fifo = av_audio_fifo_alloc(AV_SAMPLE_FMT_FLTP, 2, aFrameSize * 4);
```

3. **Tạo file tạm `.part` + mở `avio_open` + `movflags=+faststart`:**
- `const QString partPath = spec.outputPath + QStringLiteral(".part");`
- Tạo thư mục cha bằng `QDir().mkpath(QFileInfo(spec.outputPath).absolutePath())`.
- Chuyển `partPath.toUtf8()` thành `std::string partUtf8`.
- **BẮT BUỘC truyền tường minh `"mp4"`**:
  ```cpp
  AVFormatContext* rawOut = nullptr;
  avformat_alloc_output_context2(&rawOut, nullptr, "mp4", partUtf8.c_str());
  ```
- Mở IO: `avio_open(&fmtCtx->pb, partUtf8.c_str(), AVIO_FLAG_WRITE)`.
- Ghi header với faststart:
  ```cpp
  AVDictionary* muxOpts = nullptr;
  av_dict_set(&muxOpts, "movflags", "+faststart", 0);
  int ret = avformat_write_header(fmtCtx.get(), &muxOpts);
  av_dict_free(&muxOpts);
  ```

4. **Vòng lặp dựng hình & trộn audio (interleaved theo thời gian):**
- Tạo `std::vector<SequentialVideoReader> videoReaders(trackCount)` và `std::vector<SequentialAudioReader> audioReaders(trackCount)`.
- Tạo `ExportCompositor compositor(outW, outH, spec.sequenceWidth, spec.sequenceHeight, spec.background)`.
- Tạo `SwsContext` chuyển từ `(outW, outH, AV_PIX_FMT_RGBA)` -> `(outW, outH, vCtx->pix_fmt)`.
- Tạo `int64_t nextAudioSample = 0` và `int64_t totalAudioSamples = std::llround((static_cast<double>(spec.totalDurationMs) / 1000.0) * 48000.0)`.
- Vòng lặp `for (int64_t fIdx = 0; fIdx < totalFrames; ++fIdx)`:
  - Kiểm tra `if (cancelFlag.load(std::memory_order_acquire))` -> đánh dấu `cancelled = true` và thoát vòng lặp.
  - Tính `const int64_t tMs = frameIndexToTimelineMs(fIdx, fpsNum, fpsDen);`
  - **Video:** với từng track `t = 0..trackCount-1`:
    - Nếu `!spec.tracks[t].visible`: bỏ qua.
    - Tìm clip trên track `t` có `!c.missing && !c.sourcePath.isEmpty() && tMs >= c.startMs && tMs < c.startMs + c.durationMs`.
    - Nếu tìm thấy: tính `sourceMs = (tMs - c.startMs) + c.inMs`. Nếu `videoReaders[t].activeClipId() != c.id` thì mở `videoReaders[t].open(c.sourcePath.toUtf8()..., c.id, sourceMs)`. Gọi `videoReaders[t].readFrameAt(sourceMs, img)`. Nếu `!img.isNull()` đẩy `CompositeLayer{t, img, c.scale, c.offsetX, c.offsetY, c.opacity}` vào `layers`.
    - Gọi `const QImage& composed = compositor.composeFrame(layers);`
    - Gọi `av_frame_make_writable(vFrame)` rồi `sws_scale` từ `composed.constBits()` (linesize `composed.bytesPerLine()`) sang `vFrame->data`.
    - Gán `vFrame->pts = fIdx;` rồi gọi helper `encodeAndWritePackets(vCtx, vStream, vFrame, fmtCtx)`.
  - **Audio:** tính `targetSample = std::min<int64_t>(totalAudioSamples, std::llround((static_cast<double>(fIdx + 1) * fpsDen / fpsNum) * 48000.0))`.
    - Trong khi `nextAudioSample < targetSample`:
      - Đọc block `chunk = std::min<int64_t>(960, targetSample - nextAudioSample)`.
      - Tính `audioMs = (nextAudioSample * 1000) / 48000`.
      - Khởi tạo `mixInterleaved(chunk * 2, 0.0f)`.
      - Với từng track `t`: nếu `spec.tracks[t].visible && !spec.tracks[t].muted`, tìm clip hợp lệ (`!c.missing && !c.sourcePath.isEmpty()`) tại `audioMs`. Nếu đổi clip thì mở `audioReaders[t].open(..., c.id, (audioMs - c.startMs) + c.inMs)`. Đọc `got = audioReaders[t].readInterleavedFrames(tmpBuf.data(), chunk)` và gọi `cernia::media::mixAndClampFloat(mixInterleaved.data(), tmpBuf.data(), got * 2, static_cast<float>(c.volume))`.
      - Tách `mixInterleaved` thành 2 plane float (`left[chunk]`, `right[chunk]`), nạp vào `AVAudioFifo` bằng `av_audio_fifo_write`.
      - Trong khi `av_audio_fifo_size(fifo) >= aFrameSize`: rút đúng `aFrameSize` sample vào `aFrame`, đặt `aFrame->pts = audioPts`, `audioPts += aFrameSize`, gọi `encodeAndWritePackets(aCtx, aStream, aFrame, fmtCtx)`.
      - `nextAudioSample += chunk`.
  - Cập nhật `progress.currentFrame.store(fIdx + 1, std::memory_order_release);`.

5. **Flush cuối file & commit atomic `.part` -> `.mp4`:**
- Nếu không hủy và không lỗi:
  - Rút phần dư còn lại trong `AVAudioFifo` (nếu `rem > 0`, pad 0 cho đủ `aFrameSize` hoặc gửi `rem` với `aFrame->nb_samples = rem`), đặt `aFrame->pts = audioPts`.
  - Flush video encoder: `encodeAndWritePackets(vCtx, vStream, nullptr, fmtCtx)`.
  - Flush audio encoder: `encodeAndWritePackets(aCtx, aStream, nullptr, fmtCtx)`.
  - Ghi trailer: `av_write_trailer(fmtCtx.get())`.
- **BẮT BUỘC đóng mọi handle FFmpeg trước khi rename hoặc xóa `.part`:**
  - Gọi `avio_closep(&fmtCtx->pb)`, giải phóng `fmtCtx`, `vCtx`, `aCtx`, `fifo`, `sws`, `videoReaders`, `audioReaders` (đóng block scope RAII trước lệnh `QFile`).
- Nếu thành công:
  - Nếu `QFile::exists(spec.outputPath)` thì `QFile::remove(spec.outputPath)`.
  - Gọi `QFile::rename(partPath, spec.outputPath)`.
- Nếu hủy hoặc lỗi:
  - `QFile::remove(partPath)` (đảm bảo không còn file `.part` rác trên đĩa).

6. **Helper `encodeAndWritePackets` (nhớ rescale timestamp):**
```cpp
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
```

### 4. KHÔNG ĐƯỢC LÀM
- Không quên truyền `"mp4"` làm `format_name` trong `avformat_alloc_output_context2` (vì tên file kết thúc bằng `.part`, FFmpeg sẽ không đoán được format MP4 nếu truyền `nullptr`).
- Không `QFile::rename` hay `QFile::remove` file `.part` trước khi đã gọi `avio_closep(&fmtCtx->pb)` (Windows sẽ khóa file đang mở).
- Không đọc `codec->pix_fmts` hay `codec->sample_fmts`.
- Không dùng `av_write_frame` thay cho `av_interleaved_write_frame` (MP4 có cả video và audio phải interleave).

### 5. Verify Command
Kiểm tra biên dịch và test cùng Task 6 và Task 9.

### 6. Done Criteria
- `probeExportEncoders()` và `runExportJob(...)` hoàn thiện, tự fallback NVENC -> CPU, ghi `.part` rồi đổi tên atomic, dọn sạch `.part` khi cancel/lỗi.

---

## Task 5: `src/app/ExportController.h/.cpp`

### 1. Files
- Create: `src/app/ExportController.h`
- Create: `src/app/ExportController.cpp`

### 2. Headers / Includes
- `.h`: `"export/ExportEngine.h"`, `<QObject>`, `<QString>`, `<QTimer>`, `<QUrl>`, `<QVariantMap>`, `<atomic>`, `<chrono>`, `<memory>`, `<mutex>`, `<thread>`
- `.cpp`: `"app/ExportController.h"`, `"app/AppController.h"`, `"project/ProjectStore.h"`, `<QDesktopServices>`, `<QDir>`, `<QFileInfo>`, `<QStandardPaths>`, `<algorithm>`, `<cmath>`

### 3. Exact Declarations & Implementation Blueprint

`src/app/ExportController.h`:
```cpp
#pragma once

#include "export/ExportEngine.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

class AppController;

class ExportController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isExporting READ isExporting NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(qint64 currentFrame READ currentFrame NOTIFY progressChanged)
    Q_PROPERTY(qint64 totalFrames READ totalFrames NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString actualEncoderText READ actualEncoderText NOTIFY stateChanged)
    Q_PROPERTY(bool usedFallback READ usedFallback NOTIFY stateChanged)
    Q_PROPERTY(QString etaText READ etaText NOTIFY progressChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(QString outputPath READ outputPath NOTIFY stateChanged)
    Q_PROPERTY(bool doneSuccess READ doneSuccess NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap availableEncoders READ availableEncoders CONSTANT)

public:
    explicit ExportController(AppController* appController, QObject* parent = nullptr);
    ~ExportController() override;

    bool isExporting() const { return isExporting_; }
    double progress() const { return progress_; }
    qint64 currentFrame() const { return currentFrame_; }
    qint64 totalFrames() const { return totalFrames_; }
    QString statusText() const { return statusText_; }
    QString actualEncoderText() const { return actualEncoderText_; }
    bool usedFallback() const { return usedFallback_; }
    QString etaText() const { return etaText_; }
    QString errorText() const { return errorText_; }
    QString outputPath() const { return outputPath_; }
    bool doneSuccess() const { return doneSuccess_; }
    QVariantMap availableEncoders() const { return availableEncoders_; }

    Q_INVOKABLE QString defaultOutputPathForName(const QString& projectName) const;
    Q_INVOKABLE QString estimateOutputSizeText(qint64 durationMs, qint64 videoBitrateBps, int audioBitrateBps) const;
    Q_INVOKABLE QVariantMap inspectProjectForExport(const QString& projectFilePath) const;

    Q_INVOKABLE bool startExportFromEditor(
        const QString& outputPath,
        int width,
        int height,
        double fps,
        const QString& codec,
        bool preferNvenc,
        qint64 videoBitrateBps,
        int audioBitrateBps);

    Q_INVOKABLE bool startExportFromProject(
        const QString& projectFilePath,
        const QString& outputPath,
        int width,
        int height,
        double fps,
        const QString& codec,
        bool preferNvenc,
        qint64 videoBitrateBps,
        int audioBitrateBps);

    Q_INVOKABLE void cancelExport();
    Q_INVOKABLE void openOutputFile() const;
    Q_INVOKABLE void openOutputFolder() const;
    Q_INVOKABLE void resetState();

signals:
    void stateChanged();
    void progressChanged();

private:
    bool launchJob(cernia::exporter::ExportJobSpec spec);
    void onPollTimer();
    void joinWorker();

    AppController* appController_ = nullptr;
    QVariantMap availableEncoders_;

    bool isExporting_ = false;
    double progress_ = 0.0;
    qint64 currentFrame_ = 0;
    qint64 totalFrames_ = 0;
    QString statusText_;
    QString actualEncoderText_;
    bool usedFallback_ = false;
    QString etaText_;
    QString errorText_;
    QString outputPath_;
    bool doneSuccess_ = false;

    std::shared_ptr<cernia::exporter::ExportProgress> activeProgress_;
    std::atomic<bool> cancelFlag_{false};
    std::mutex resultMutex_;
    cernia::exporter::ExportResult pendingResult_;
    std::chrono::steady_clock::time_point startClock_{};
    std::thread worker_;
    QTimer pollTimer_;
};
```

**Chi tiết triển khai `src/app/ExportController.cpp`:**
- Trong constructor: gọi `cernia::exporter::probeExportEncoders()` một lần, lưu vào `availableEncoders_` với các key `"h264Nvenc"`, `"hevcNvenc"`, `"h264Cpu"`, `"hevcCpu"`, `"aac"`. Đặt `pollTimer_.setInterval(100)` và connect `&QTimer::timeout` vào `onPollTimer()`.
- Trong destructor: đặt `cancelFlag_.store(true)` và gọi `joinWorker()` + `pollTimer_.stop()`.
- `defaultOutputPathForName(projectName)`: dùng `QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)` (fallback `HomeLocation`), nối `cernia::project::sanitizeSafeName(projectName) + ".mp4"`.
- `estimateOutputSizeText(durationMs, videoBitrateBps, audioBitrateBps)`: tính `bytes = (durationMs / 1000.0) * (videoBitrateBps + audioBitrateBps) / 8.0`, trả `"~XX.X MB"` hoặc `"~X.XX GB"`.
- `inspectProjectForExport(projectFilePath)`: gọi `cernia::project::loadProjectDocument`, trả `QVariantMap` gồm `valid`, `name`, `width`, `height`, `fps`, `background`, `durationMs`, `clipCount`, `error`.
- `startExportFromEditor(...)`: kiểm tra `!isExporting_` và `appController_->timelineModel()->count() > 0`. Gọi `appController_->stopPlayback()` trước để nhả WASAPI/decoder. Chụp `ExportJobSpec` từ `appController_->sequenceWidth()/Height()/Background()` và `timelineModel()->trackStates()/allClips()/totalDurationMs()`. Nếu `width <= 0` dùng `sequenceWidth`, `height <= 0` dùng `sequenceHeight`, `fps <= 0` dùng `sequenceFps`. Gọi `computeFpsRational` và `makeEvenDimension`.
- `startExportFromProject(...)`: đọc `ProjectDocument` bằng `loadProjectDocument(projectFilePath, doc, err)`, dựng `ExportJobSpec` từ `doc` rồi gọi `launchJob`.
- `launchJob(spec)`:
  - Ép đuôi `.mp4` nếu `spec.outputPath` chưa kết thúc bằng `.mp4`.
  - Tạo `activeProgress_ = std::make_shared<ExportProgress>()`, đặt `cancelFlag_.store(false)`, reset `progress_ = 0`, `doneSuccess_ = false`, `errorText_.clear()`, `statusText_ = "Exporting..."`.
  - Chạy `worker_ = std::thread([this, spec, prog = activeProgress_]() { auto res = runExportJob(spec, *prog, cancelFlag_); { std::lock_guard lk(resultMutex_); pendingResult_ = std::move(res); } prog->done.store(true, std::memory_order_release); });`
  - Bắt đầu `pollTimer_.start()`.
- `onPollTimer()`:
  - Đọc `cur = activeProgress_->currentFrame.load()`, `tot = activeProgress_->totalFrames.load()`.
  - Tính `progress_ = tot > 0 ? std::clamp(double(cur) / tot, 0.0, 1.0) : 0.0` và `etaText_` từ thời gian đã chạy (`elapsedSec * (tot - cur) / cur`).
  - Nếu `activeProgress_->done.load(std::memory_order_acquire)`: dừng `pollTimer_`, gọi `joinWorker()`, khóa `resultMutex_` đọc `pendingResult_`, cập nhật `isExporting_ = false`, `doneSuccess_ = pendingResult_.ok`, `actualEncoderText_`, `usedFallback_`, `errorText_`, `statusText_` (`"Export complete"`, `"Export cancelled"` hoặc `"Export failed"`), emit `progressChanged()` và `stateChanged()`.
- `openOutputFile()` / `openOutputFolder()`: dùng `QDesktopServices::openUrl(QUrl::fromLocalFile(...))`.

### 4. KHÔNG ĐƯỢC LÀM
- Không gọi `QMetaObject::invokeMethod` liên tục theo từng frame từ worker thread (chỉ poll bằng `pollTimer_` `100ms`).
- Không giữ lock `resultMutex_` trong lúc đang chạy `runExportJob`.
- Không để `worker_` chưa `join()` khi hủy `ExportController` hoặc khi bắt đầu job mới.

### 5. Verify Command
Biên dịch cùng Task 6 (`cmake --build out/build/x64-debug-agent`).

### 6. Done Criteria
- `ExportController` expose đủ 12 `Q_PROPERTY` và 9 `Q_INVOKABLE`, dừng playback trước khi xuất từ Editor và quản lý vòng đời thread an toàn.

---

## Task 6: `src/app/main.cpp` & `CMakeLists.txt`

### 1. Files
- Modify: `src/app/main.cpp`
- Modify: `CMakeLists.txt`

### 2. Headers / Includes
- Trong `src/app/main.cpp`: thêm `#include "app/ExportController.h"`.

### 3. Exact Declarations & Implementation Blueprint

Trong `CMakeLists.txt`:
1. Đổi `project(CerniaWindows VERSION 0.7.0 LANGUAGES CXX)`.
2. Thêm vào `add_library(cernia_core STATIC ...)`:
   - `src/export/ExportTypes.h`
   - `src/export/ExportCompositor.h`
   - `src/export/ExportCompositor.cpp`
   - `src/export/ExportMediaIO.h`
   - `src/export/ExportMediaIO.cpp`
   - `src/export/ExportEngine.h`
   - `src/export/ExportEngine.cpp`
3. Thêm `Qt6::Gui` vào `target_link_libraries(cernia_core PUBLIC Qt6::Core Qt6::Gui ...)` (bắt buộc cho `QPainter` + `QImage` trong `ExportCompositor`).
4. Thêm vào `qt_add_executable(cernia WIN32 ...)`:
   - `src/app/ExportController.h`
   - `src/app/ExportController.cpp`
5. Thêm `qml/components/ExportDialog.qml` vào `qt_add_qml_module(cernia ... QML_FILES ...)` (sau Task 7 tạo file QML, hoặc tạo file rỗng rồi điền ở Task 7).

Trong `src/app/main.cpp`:
- Sau dòng `AppController controller;`:
  ```cpp
  ExportController exportController(&controller);
  ```
- Kết nối `aboutToQuit` gọi `&ExportController::cancelExport`:
  ```cpp
  QObject::connect(&app, &QCoreApplication::aboutToQuit, &exportController, &ExportController::cancelExport);
  ```
- Expose sang QML:
  ```cpp
  engine.rootContext()->setContextProperty(QStringLiteral("exportController"), &exportController);
  ```

### 4. KHÔNG ĐƯỢC LÀM
- Không xóa bất kỳ file nguồn hay icon hiện có nào trong `CMakeLists.txt`.
- Không hardcode đường dẫn máy cá nhân vào `CMakeLists.txt` hay `CMakePresets.json`.

### 5. Verify Command
(Chạy sau khi hoàn tất Task 7 để QML module đủ file `ExportDialog.qml`):
```powershell
cmake --preset x64-debug -B out/build/x64-debug-agent
cmake --build out/build/x64-debug-agent
```

### 6. Done Criteria
- `cernia_core`, `cernia.exe` và `media_smoke_test.exe` link sạch với `/W4`, không lỗi thiếu symbol `Qt6::Gui` hay `av_audio_fifo_*`.

---

## Task 7: `qml/components/ExportDialog.qml`

### 1. Files
- Create: `qml/components/ExportDialog.qml`

### 2. Headers / Includes (QML Imports)
- `import QtQuick`
- `import QtQuick.Controls.Basic`
- `import QtQuick.Dialogs`
- `import QtQuick.Layouts`
- `import QtQuick.Window`
- `import "../theme"`

### 3. Exact Declarations & Implementation Blueprint

Cấu trúc phẳng tối dùng đúng token thật trong `qml/theme/Theme.qml` (`bgPopover`, `bgRecessed`, `borderSubtle`, `borderStrong`, `accent`, `accentText`, `accentSoft`, `textPrimary`, `textSecondary`, `textMuted`, `warnSoft`, `warnBorder`, `warnText`, `okSoft`, `okBorder`, `okText`, `dangerSoft`, `dangerBorder`, `dangerText`, `fontSans`, `fontMono`, `radiusSm`, `radiusMd`, `spaceMd`, `spaceLg`):

- **API public của `ExportDialog`:**
  - `function openFromEditor()`: gọi `exportController.resetState()`, lấy `projectName`, `sequenceWidth`, `sequenceHeight`, `sequenceFps`, `sequenceBackground`, `timelineModel.totalDurationMs` từ `appController`, đặt `sourceMode = "editor"`, điền `outputPathInput.text = exportController.defaultOutputPathForName(projectName)`, mở popup.
  - `function openFromProject(projectFilePath)`: gọi `exportController.resetState()` và `const info = exportController.inspectProjectForExport(projectFilePath)`. Nếu `!info.valid` hoặc `info.clipCount <= 0` thì hiện lỗi rõ trên banner; ngược lại điền thông số sequence của project đó, đặt `sourceMode = "project"`, `sourceProjectFilePath = projectFilePath`, mở popup.
- **`FileDialog` (Qt 6.12 `SaveFile`):**
  ```qml
  FileDialog {
      id: saveMp4Dialog
      title: "Choose Export Video Path"
      fileMode: FileDialog.SaveFile
      defaultSuffix: "mp4"
      nameFilters: ["MP4 Video (*.mp4)"]
      onAccepted: {
          const p = selectedFile.toString().replace(/^file:\/\/\//, "").replace(/^file:\/\//, "")
          if (p.length > 0) root.draftOutputPath = decodeURIComponent(p)
      }
  }
  ```
- **Các mục cài đặt (ẩn hoặc disable khi `exportController.isExporting`):**
  1. **Output Path:** ô nhập/hiển thị đường dẫn monospace + nút `Browse...` (`AppButton`, `variant: "secondary"`).
  2. **Resolution:** hàng chip `AppButton`: `"Match Sequence"`, `"720p"`, `"1080p"`, `"1440p"`, `"4K"` (tính theo tỷ lệ của sequence gốc, ép chẵn: ví dụ `shortEdge = 720/1080/1440/2160`, `if (seqW >= seqH) { outH = shortEdge; outW = even(shortEdge * seqW / seqH); } else { outW = shortEdge; outH = even(shortEdge * seqH / seqW); }`).
  3. **Frame Rate:** hàng chip `AppButton`: `"Match Sequence"`, `"24"`, `"30"`, `"60"`.
  4. **Codec:** `"H.264"` (`"h264"`), thêm `"H.265"` (`"hevc"`) chỉ khi `exportController.availableEncoders.hevcNvenc || exportController.availableEncoders.hevcCpu`.
  5. **Hardware NVENC toggle:** `AppButton` toggle (`activeTone: draftPreferNvenc ? "accent" : ""`, `enabled: nvencCapableForSelectedCodec`), hiện rõ `"NVENC On"` / `"CPU Only"`.
  6. **Quality preset:** `"Draft"` (`4 Mbps`), `"Standard"` (`10 Mbps`), `"High"` (`20 Mbps`) (tự nhân hệ số `1.6x` khi xuất `1440p` và `2.5x` khi xuất `4K`).
  7. **Audio Bitrate:** `"128 kbps"`, `"192 kbps"`, `"320 kbps"`.
  8. **Banner cảnh báo nền trong suốt:** hiển thị `Rectangle` (`Theme.warnSoft`, `Theme.warnBorder`) khi `draftBackground === "transparent"` với chữ `"MP4 does not support alpha transparency. Transparent background will export as solid black (#000000)."`
  9. **Dòng ước lượng dung lượng:** `exportController.estimateOutputSizeText(draftDurationMs, computedVideoBitrate, draftAudioBitrate)`.
- **Trạng thái khi đang xuất (`exportController.isExporting`):**
  - Khóa `closePolicy: Popup.NoAutoClose` khi đang export (bắt buộc nhấn `Cancel` mới dừng).
  - Thanh tiến trình phẳng `6px` (`Theme.sliderTrackBg` + `Theme.accent` fill theo `exportController.progress`).
  - Dòng chữ monospace: `Math.round(exportController.progress * 100) + "% • Frame " + exportController.currentFrame + " / " + exportController.totalFrames + " • ETA " + exportController.etaText`.
  - Dòng encoder: `exportController.actualEncoderText` (nếu `usedFallback` thêm ghi chú màu `Theme.warnText`: `"(CPU fallback)"`).
  - Nút `Cancel Export` (`activeTone: "danger"`, gọi `exportController.cancelExport()`).
- **Trạng thái hoàn tất (`exportController.doneSuccess`):**
  - Banner `Theme.okSoft` hiện `"Export complete (" + exportController.actualEncoderText + ")"`.
  - Hai nút: `Open Video` (`exportController.openOutputFile()`) và `Open Folder` (`exportController.openOutputFolder()`) + nút `Close`.
- **Trạng thái lỗi (`exportController.errorText.length > 0`):**
  - Banner `Theme.dangerSoft` hiện `exportController.errorText`.
- **`onClosed`:** trả focus về `Window.window.contentItem` (có null-check `Window.window`) để các phím tắt NLE hoạt động ngay sau khi đóng dialog.

### 4. KHÔNG ĐƯỢC LÀM
- Không dùng `GaussianBlur`, `FastBlur`, `DropShadow`, `MultiEffect` hay animation nảy.
- Không bỏ quên `focusPolicy: Qt.NoFocus` trên bất kỳ nút bấm tự tạo nào (`AppButton` đã có sẵn).
- Không dùng `Qt.labs.platform` (dùng `import QtQuick.Dialogs` của Qt 6.12).

### 5. Verify Command
```powershell
cmake --preset x64-debug -B out/build/x64-debug-agent
cmake --build out/build/x64-debug-agent
```

### 6. Done Criteria
- `ExportDialog.qml` biên dịch AOT `qmlcachegen` sạch không warning, không hardcode màu ngoài `Theme.qml`.

---

## Task 8: `qml/Main.qml` & `qml/components/ProjectHubView.qml`

### 1. Files
- Modify: `qml/Main.qml`
- Modify: `qml/components/ProjectHubView.qml`

### 2. Headers / Includes
- Không cần thêm import mới.

### 3. Exact Declarations & Implementation Blueprint

Trong `qml/components/ProjectHubView.qml`:
1. Thêm signal ở đầu file (cạnh `newProjectRequested` và `openProjectRequested`):
   ```qml
   signal exportVideoRequested(string projectFilePath)
   ```
2. Thêm property lưu đường dẫn project đang mở menu (cạnh `menuProjectName`):
   ```qml
   property string menuProjectPath: ""
   ```
3. Tại nút `ic_more.svg` trên mỗi thẻ project, gán thêm:
   ```qml
   root.menuProjectPath = cardWrap.modelData.projectFilePath
   ```
4. Trong `Menu { id: cardMenu }` (ngay trên hoặc dưới `"Export Project..."`), thêm mục `"Export Video..."`:
   ```qml
   MenuItem {
       text: "Export Video..."
       onTriggered: root.exportVideoRequested(root.menuProjectPath)
       contentItem: Text {
           text: parent.text
           font.family: Theme.fontSans
           font.pixelSize: Theme.fontSizeXs
           color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
           verticalAlignment: Text.AlignVCenter
       }
       background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
   }
   ```

Trong `qml/Main.qml`:
1. Khai báo `ExportDialog { id: exportDialog }` ngay dưới `SequenceSettingsDialog`.
2. Trên `ProjectHubView { id: projectHubView }`, nối signal:
   ```qml
   onExportVideoRequested: (projectFilePath) => exportDialog.openFromProject(projectFilePath)
   ```
3. Mở khóa nút `Export` trên Top Bar Editor (`qml/Main.qml` quanh dòng 392):
   ```qml
   AppButton {
       text: "Export"
       iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_export.svg"
       iconSize: 13
       variant: "primary"
       enabled: appController.timelineModel.count > 0 && !exportController.isExporting
       tooltipText: appController.timelineModel.count > 0
           ? "Export timeline to MP4 (Ctrl+E)"
           : "Add at least one clip to Timeline to export"
       onClicked: exportDialog.openFromEditor()
   }
   ```
4. Thêm phím tắt `Ctrl+E` (chỉ bật khi `window.editorActive && appController.timelineModel.count > 0 && !exportController.isExporting`) gọi `exportDialog.openFromEditor()`.
5. Bảo vệ `onClosing` trên `ApplicationWindow`: gọi `exportController.cancelExport()` trước `appController.flushBeforeExit()`.
6. Vô hiệu hóa nút `Home` trên Top Bar khi `exportController.isExporting` (`enabled: !exportController.isExporting`) để người dùng không vô tình chuyển chế độ khi đang xuất.

### 4. KHÔNG ĐƯỢC LÀM
- Không xóa mục `"Export Project..."` (xuất gói `.cernia` / bundle của chặng 6). Hai mục phải phân biệt rõ: `"Export Video..."` (xuất `.mp4`) và `"Export Project..."` (xuất gói `.cernia`).
- Không phá hỏng danh sách phím tắt hiện có trong `Main.qml`.

### 5. Verify Command
```powershell
cmake --build out/build/x64-debug-agent
& "D:\Dev\Cernia-Windows\out\build\x64-debug-agent\cernia.exe" --smoke-exit
Write-Host "exit=$LASTEXITCODE"
```

### 6. Done Criteria
- `cernia.exe --smoke-exit` thoát mã `0`.
- Nút `Export` trên Top Bar Editor bật sáng khi Timeline có clip và mở `ExportDialog`; menu `...` trên Project Hub có `"Export Video..."` mở đúng `ExportDialog` cho project đó.

---

## Task 9: `tests/media_smoke_test.cpp`

### 1. Files
- Modify: `tests/media_smoke_test.cpp`

### 2. Headers / Includes
- Thêm `#include "export/ExportEngine.h"` và `#include "export/ExportCompositor.h"` vào `tests/media_smoke_test.cpp`.

### 3. Exact Declarations & Implementation Blueprint

Giữ nguyên toàn bộ `testPhase5TimelineAndMixer()`, `testWasapiAndThumbs()`, `testPhase55FpsAndFilmstrip()`, `testPhase6ProjectStore()` và `testPhase6Delta()`.
Cập nhật đường dẫn tìm `ffmpeg.exe` trong `testPhase55FpsAndFilmstrip()` để đọc `FFMPEG_ROOT` trước rồi mới fallback `D:\Dev\ffmpeg-dev\bin\ffmpeg.exe` và `D:\ffmpeg-dev\bin\ffmpeg.exe`.

Thêm hàm `testPhase7Export()` và gọi nó trong `main()`:
1. **Tạo 2 file `.mp4` nguồn test bằng chính `runExportJob` hoặc `ffmpeg.exe` (nếu có):**
   - Cách không phụ thuộc `ffmpeg.exe`: dùng `runExportJob` với `clips = {}`, `totalDurationMs = 1200`, `background = "#2266cc"`, `width = 320`, `height = 180`, `fps = 30` để sinh ra `src_v1.mp4` (`16:9`, xanh dương) và `background = "#cc3344"`, `width = 180`, `height = 320` để sinh ra `src_v2.mp4` (`9:16`, đỏ). Hoặc nếu `ffmpeg.exe` có tại `%FFMPEG_ROOT%\bin\ffmpeg.exe` thì sinh kèm sóng sine `440 Hz` / `880 Hz` để test luôn trộn audio AAC!
2. **Test 1 - Xuất đa track + Transform + Hidden/Muted + Missing Gap + NTSC `29.97` + Đường dẫn tiếng Việt:**
   - Dựng `ExportJobSpec` với:
     - `width = 320`, `height = 180`, `sequenceWidth = 1920`, `sequenceHeight = 1080`, `fps = 29.97` (`computeFpsRational` -> `30000/1001`).
     - `tracks = { TrackState{true, false}, TrackState{true, true}, TrackState{false, false} }` (`V1` hiện có tiếng, `V2` hiện tắt tiếng, `V3` ẩn).
     - `V1`: `src_v1.mp4` từ `0..1000ms`.
     - `V2`: `src_v2.mp4` từ `0..1000ms` với `scale = 0.5`, `offsetX = 200`, `offsetY = -50`, `opacity = 0.8`.
     - `V3` (ẩn): `src_v2.mp4` từ `0..1000ms`.
     - Clip missing trên `V1`: `D:/no_such_missing_phase7.mp4` từ `1000..1500ms` (`missing = true`).
     - `totalDurationMs = 1500`.
     - `outputPath = tempDir + "/xuất_video_tiếng_việt.mp4"`.
   - Gọi `runExportJob(spec, progress, cancelFlag)`.
   - Assert: `res.ok == true`, `!res.cancelled`, `QFileInfo::exists(spec.outputPath)`, `!QFileInfo::exists(spec.outputPath + ".part")`.
   - Gọi `cernia::media::probeMediaFile(utf8Output)` và assert: `info.valid`, `info.hasVideo`, `info.width == 320`, `info.height == 180`, `info.hasAudio`, `info.durationSec >= 1.3 && info.durationSec <= 1.7`.
3. **Test 2 - Fallback NVENC -> CPU:**
   - Gán `spec.preferNvenc = true`, `spec.forceNvencEncoderName = "nonexistent_nvenc_test"`, `spec.codec = "h264"`, `spec.totalDurationMs = 400`, xuất ra `fallback_test.mp4`.
   - Assert: `res.ok == true`, `res.usedFallback == true`, `res.actualEncoderName == "libx264" || res.actualEncoderName == "mpeg4"`.
4. **Test 3 - Cancel dọn sạch file `.part`:**
   - Đặt `cancelFlag.store(true)` trước (hoặc sau 1 frame) khi gọi `runExportJob` ra `cancelled_test.mp4`.
   - Assert: `res.cancelled == true`, `!res.ok`, `!QFileInfo::exists(cancelledPath)`, `!QFileInfo::exists(cancelledPath + ".part")`.
5. **Dọn sạch `tempDir` sau test** và in:
   ```cpp
   std::cout << "Phase 7 OK | encoder=" << res1.actualEncoderName
             << " | fallback=" << resFallback.actualEncoderName
             << " | vi_mp4=yes | cancel_cleanup=yes\n";
   ```

### 4. KHÔNG ĐƯỢC LÀM
- Không xóa hay làm yếu các test chặng 5, 5.5 và 6.
- Không để sót file `.mp4` hay `.part` trong `D:\Dev\Cernia-Windows`.

### 5. Verify Command
```powershell
$devDll = "D:\Microsoft Visual Studio\18\Community\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Import-Module $devDll
Enter-VsDevShell -VsInstallPath "D:\Microsoft Visual Studio\18\Community" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
Set-Location "D:\Dev\Cernia-Windows"
$env:FFMPEG_ROOT = "D:\Dev\ffmpeg-dev"
cmake --preset x64-debug -B out/build/x64-debug-agent
cmake --build out/build/x64-debug-agent
ctest --test-dir out/build/x64-debug-agent --output-on-failure
& "D:\Dev\Cernia-Windows\out\build\x64-debug-agent\media_smoke_test.exe"
$p = Start-Process -FilePath "D:\Dev\Cernia-Windows\out\build\x64-debug-agent\cernia.exe" -ArgumentList "--smoke-exit" -PassThru -Wait
Write-Host "cernia.exe exit: $($p.ExitCode)"
```

### 6. Done Criteria
- `ctest` pass `1/1` (`100%`), in đủ 4 dòng `Phase 5 OK`, `Phase 5.5 OK`, `Phase 6 OK`, `Phase 6 Delta OK` và `Phase 7 OK`.
- `cernia.exe --smoke-exit` thoát mã `0`.
- `D:\Dev\Cernia (new version)` không có thay đổi; không có `.github/`, `.sln` hay `.vcxproj`.

---

## Checklist tự test GUI thật sau khi hoàn tất chặng 7

1. **Xuất từ Editor (`Export` / `Ctrl+E`):** đặt clip `9:16` ở `V2` (chỉnh `Scale`, `Pos X/Y`, `Opacity`) đè lên clip `16:9` ở `V1`, bấm `Export`, chọn `1080p`, `Match Sequence FPS`, `H.264`, bật `NVENC`, xuất ra đường dẫn có tên tiếng Việt. Mở file `.mp4` bằng Windows Media Player kiểm tra hình khớp Preview, tiếng đồng bộ và thanh progress / ETA chạy mượt.
2. **Kiểm tra H.265 (`hevc_nvenc`) và CPU fallback:** thử tắt `Hardware NVENC` để xuất bằng `libx264` và thử chọn `H.265` (`hevc_nvenc`) kiểm tra Windows Media Player đọc được bình thường nhờ tag `hvc1`.
3. **Nền `Transparent`:** đặt nền Sequence là `Transparent`, mở `ExportDialog` xác nhận hiện banner cảnh báo màu hổ phách và file `.mp4` xuất ra nền đen `#000000`.
4. **Hủy giữa chừng (`Cancel`):** xuất đoạn dài rồi bấm `Cancel`, xác nhận dừng nhanh, không còn file `.mp4.part` rác và Editor tiếp tục hoạt động bình thường.
5. **Xuất từ Project Hub (`Export Video...`):** về `Home`, bấm menu `...` trên thẻ project -> chọn `Export Video...` (khác với `Export Project...`), xuất `.mp4` trực tiếp từ Hub rồi bấm `Open Video` và `Open Folder`.
