# Cernia-Windows Implementation Plan (Phase 7.5b Hotfix: Preview Resize & Filmstrip Long-GOP)

> **Dành cho agent thực thi (DeepSeek V4.1-Flash-1214):** Thực hiện tuần tự từ Task 1 đến Task 5. Chỉ sửa đúng 4 file nguồn được liệt kê bên dưới. Không thay đổi giao diện hay bảng màu Phase 7.5 vừa hoàn tất.

**Goal:** Xử lý triệt để 2 lỗi runtime vừa phát hiện: lag khung Preview khi kéo mở rộng SplitView và lỗi thiếu ảnh filmstrip từng khoảng trống trên clip 60fps / GOP dài.

**Tech Stack:** C++20, Qt 6.12 Quick (`Direct3D 11` Scene Graph), FFmpeg 9.1 C API.

---

## 0. Ràng buộc chung & Nguyên nhân gốc đã xác minh

### Nguyên nhân gốc
1. **Lag Preview khi kéo SplitView:**
   - Trong `qml/Main.qml` (dòng 1323-1340), `Canvas` vẽ nền caro transparent gắn `onWidthChanged: requestPaint()` và `onHeightChanged: requestPaint()`. Mỗi pixel kéo SplitView đều kích hoạt đổi kích thước FBO cùng vòng lặp JS `fillRect` hàng nghìn lần trên UI thread (ngay cả khi `visible` là `false`).
   - Trong `src/render/VideoPreviewItem.cpp`, hàm `updatePaintNode()` gọi `root->removeAllChildNodes()` rồi `appendChildNode()` lại ở mọi khung hình resize khiến `QSGBatchRenderer` phải phá và dựng lại toàn bộ batch D3D11 trên từng pixel kéo.
2. **Ảnh filmstrip trên Timeline bị mất từng khúc trống:**
   - Trong `src/media/FilmstripWorker.cpp`, `TileDecoderSession::decodeAt()` đặt `kMaxSkipFrames = 120` (chỉ được 2 giây trên video 60fps) và đọc bằng `while (avcodec_receive_frame(codec_.get(), frame_.get()) == 0)`. Khi chạm ngưỡng 120 frame trước khi đến `targetMs`, lần gọi `avcodec_receive_frame()` trả `AVERROR(EAGAIN)` tự động gọi `av_frame_unref(frame_)` làm `frame_->width` về `0`. Sau vòng lặp, `convertTile(frame_.get(), ...)` thấy `src->width <= 0` nên trả `false`, bỏ trống tile.
   - Ngoài ra `decodeAt()` luôn `av_seek_frame` từ đầu cho từng tile dù batch đã sort tăng dần theo `sourceMs`, dùng `thread_count = 1`, không bỏ qua B-frame không tham chiếu (`AVDISCARD_NONREF`) và chưa bù `stream->start_time` hay flush decoder ở EOF.

### Ràng buộc bắt buộc
- Đường dẫn repo: `D:\Dev\Cernia-Windows`.
- `FFMPEG_ROOT`: `D:\Dev\ffmpeg-dev`, `QT6_DIR`: `D:\Qt\6.12.1\msvc2022_64`.
- Tuân thủ `D:\Dev\Cernia-Windows\human-code-style.md` (không dấu gạch dài em-dash, không Oxford comma, không comment thừa, không emoji).
- Build và test tại `out/build/x64-debug-agent`. Không tạo file mới, không tự commit hay push git.

### Lệnh mở Developer PowerShell của Visual Studio
```powershell
$devDll = "D:\Microsoft Visual Studio\18\Community\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Import-Module $devDll
Enter-VsDevShell -VsInstallPath "D:\Microsoft Visual Studio\18\Community" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
Set-Location "D:\Dev\Cernia-Windows"
$env:FFMPEG_ROOT = "D:\Dev\ffmpeg-dev"
$env:QT6_DIR = "D:\Qt\6.12.1\msvc2022_64"
```

---

## Task 1: Thay `Canvas` nền transparent trong `qml/Main.qml` bằng GPU-tiled `Image`

### 1. Files
- Modify: `qml/Main.qml`

### 2. Exact Blueprint
Tại `previewStage` -> `stageBounds` -> `Rectangle` chứa `VideoPreviewItem` (quanh dòng 1313-1345 trong `qml/Main.qml`):
1. Làm tròn kích thước khung preview để tránh lệch sub-pixel khi kéo SplitView:
   - `width: Math.round(stageBounds.fitWidth)`
   - `height: Math.round(stageBounds.fitHeight)`
2. Xóa hoàn toàn block `Canvas { ... onWidthChanged: requestPaint() ... }` và thay bằng `Image` lặp tile 24x24 trên GPU (không repaint, không cấp phát FBO khi resize):
   ```qml
   Image {
       visible: appController.previewMode === "program" &&
                appController.timelineModel.count > 0 &&
                appController.sequenceBackground === "transparent"
       anchors.fill: parent
       fillMode: Image.Tile
       smooth: false
       sourceSize: Qt.size(24, 24)
       source: "data:image/svg+xml;utf8," + encodeURIComponent(
           "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'>" +
           "<rect width='24' height='24' fill='" + Theme.checkerDark + "'/>" +
           "<rect width='12' height='12' fill='" + Theme.checkerLight + "'/>" +
           "<rect x='12' y='12' width='12' height='12' fill='" + Theme.checkerLight + "'/>" +
           "</svg>")
   }
   ```

### 3. KHÔNG ĐƯỢC LÀM
- Không xóa `VideoPreviewItem { id: videoPreview }` hay thay đổi `Component.onCompleted`.
- Không sửa bất kỳ vùng nào khác trong `qml/Main.qml`.

### 4. Done Criteria
- `qml/Main.qml` không còn `Canvas` hay `onWidthChanged: requestPaint()` trong `previewStage`.

---

## Task 2: Giữ nguyên cây Scene Graph khi resize trong `src/render/VideoPreviewItem.cpp`

### 1. Files
- Modify: `src/render/VideoPreviewItem.cpp`

### 2. Exact Blueprint
Cập nhật `LayerNodeSlot`, `PreviewRootNode` và `VideoPreviewItem::updatePaintNode()` trong `src/render/VideoPreviewItem.cpp`:

1. Mở rộng `LayerNodeSlot` và `PreviewRootNode`:
   ```cpp
   struct LayerNodeSlot {
       int trackIndex = -1;
       uint64_t lastFrameId = 0;
       QSize lastSize;
       QRectF lastRect;
       QMatrix4x4 lastMatrix;
       double lastOpacity = -1.0;
       QSGTransformNode* xform = nullptr;
       QSGOpacityNode* opacity = nullptr;
       QSGSimpleTextureNode* texNode = nullptr;
   };

   class PreviewRootNode final : public QSGNode {
   public:
       std::unordered_map<int, LayerNodeSlot> slotsByTrack;
       std::vector<int> attachedOrder;
   };
   ```
2. Trong `VideoPreviewItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*)`:
   - Nếu `snapshot.empty()`: `delete oldNode; return nullptr;`.
   - Nếu `width() <= 0.0 || height() <= 0.0`: trả về `oldNode` (giữ nguyên texture GPU đã tạo, không hủy rồi tạo lại).
   - Dùng `std::vector<int> nextOrder` (không cấp phát `std::unordered_map<int, bool>` mỗi frame).
   - Xóa các track trong `root->slotsByTrack` không còn xuất hiện trong `snapshot` (gọi `root->removeChildNode(it->second.xform); delete it->second.xform;` và đặt `bool orderChanged = true`).
   - Duyệt từng `layer` hợp lệ trong `snapshot`:
     - Tạo slot mới nếu chưa có (`slot.xform`, `slot.opacity`, `slot.texNode` như cũ) và đặt `orderChanged = true`.
     - Chỉ tạo lại texture GPU khi `slot.lastFrameId != layer.frameId && window()`.
     - Nếu `!slot.texNode->texture() || slot.lastSize.isEmpty()` thì bỏ qua.
     - Đẩy `layer.trackIndex` vào `nextOrder`.
     - Chỉ gọi `slot.texNode->setRect(rect)` khi `slot.lastRect != rect` (rồi cập nhật `slot.lastRect = rect`).
     - Chỉ gọi `slot.xform->setMatrix(mat)` khi `slot.lastMatrix != mat` (rồi cập nhật `slot.lastMatrix = mat`).
     - Chỉ gọi `slot.opacity->setOpacity(clampedOpacity)` khi `slot.lastOpacity != clampedOpacity` (rồi cập nhật `slot.lastOpacity = clampedOpacity`).
   - Sau vòng lặp:
     - Nếu `nextOrder.empty()`: `delete root; return nullptr;`.
     - **Chỉ sắp lại cây node khi thứ tự track thật sự đổi:**
       ```cpp
       if (orderChanged || root->attachedOrder != nextOrder) {
           root->removeAllChildNodes();
           for (int trackIdx : nextOrder) {
               auto it = root->slotsByTrack.find(trackIdx);
               if (it != root->slotsByTrack.end() && it->second.xform) {
                   root->appendChildNode(it->second.xform);
               }
           }
           root->attachedOrder = std::move(nextOrder);
       }
       ```

### 3. KHÔNG ĐƯỢC LÀM
- Không sửa `src/render/VideoPreviewItem.h` hay chữ ký công khai của `VideoPreviewItem`.
- Không tạo lại `QSGTexture` khi `slot.lastFrameId == layer.frameId`.

### 4. Done Criteria
- Kéo SplitView làm đổi kích thước Preview chỉ cập nhật `setRect` và `setMatrix` trên node có sẵn, không gọi `removeAllChildNodes()`.

---

## Task 3: Sửa lỗi mất frame trên GOP dài & tăng tốc decode trong `src/media/FilmstripWorker.cpp`

### 1. Files
- Modify: `src/media/FilmstripWorker.cpp`

### 2. Exact Blueprint
Cập nhật `framePtsMs()` và `TileDecoderSession` trong `src/media/FilmstripWorker.cpp`:

1. **Bù `stream->start_time` chính xác bằng `av_rescale_q`:**
   ```cpp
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
   ```
2. **Trong `TileDecoderSession::openFor()`:**
   - Bật decode đa luồng và bỏ qua non-reference B-frame (an toàn cho thumbnail 64x36 và nhanh gấp 2-3 lần trên H.264/HEVC 60fps):
     ```cpp
     codec_->thread_count = 0;
     codec_->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
     codec_->skip_frame = AVDISCARD_NONREF;
     ```
   - Cấp phát thêm `lastFrame_.reset(av_frame_alloc())` cùng với `frame_` và `packet_`.
   - Khởi tạo `lastPtsMs_ = -1; eofReached_ = false;`.
3. **Trong `TileDecoderSession::close()`:**
   - Giải phóng `lastFrame_.reset();`, đặt `lastPtsMs_ = -1; eofReached_ = false;`.
4. **Trong `TileDecoderSession::decodeAt(...)`:**
   Chữ ký:
   ```cpp
   bool decodeAt(
       int64_t targetMs,
       int tileW,
       int tileH,
       DecodedFrame& outFrame,
       const std::atomic<uint64_t>* activeGen = nullptr,
       uint64_t expectedGen = 0)
   ```
   Thuật toán bắt buộc:
   - `const int64_t clampedMs = std::max<int64_t>(0, targetMs);`
   - **Tái sử dụng frame vừa giải mã nếu đã nằm ngay đích:**
     Nếu `lastFrame_ && lastFrame_->width > 0 && lastPtsMs_ >= 0 && std::abs(lastPtsMs_ - clampedMs) <= 40`: gọi ngay `return convertTile(lastFrame_.get(), tileW, tileH, outFrame);`.
   - **Chỉ seek khi cần (tránh seek lặp lại trên batch đã sort tăng dần):**
     ```cpp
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
     ```
   - **Vòng lặp decode giữ `lastFrame_` an toàn, hỗ trợ hủy giữa chừng và flush EOF:**
     - Đặt `constexpr int kMaxSkipFrames = 1200;`
     - Helper nội bộ `storeFrame`:
       ```cpp
       auto storeFrame = [&]() {
           av_frame_unref(lastFrame_.get());
           av_frame_move_ref(lastFrame_.get(), frame_.get());
           lastPtsMs_ = framePtsMs(lastFrame_.get(), stream);
       };
       ```
     - Trong vòng `while (decodedCount < kMaxSkipFrames)`:
       - Nếu `activeGen && activeGen->load(std::memory_order_acquire) != expectedGen`: `return false;` (hủy tức thì khi người dùng zoom/cuộn mới).
       - Gọi `const int readRet = av_read_frame(fmt_.get(), packet_.get());`
       - Nếu `readRet < 0`:
         - Đặt `eofReached_ = true;`
         - Gửi flush `avcodec_send_packet(codec_.get(), nullptr);`
         - Drain `while (avcodec_receive_frame(codec_.get(), frame_.get()) == 0)` -> gọi `storeFrame()`, nếu `lastPtsMs_ + 40 >= clampedMs` thì `return convertTile(lastFrame_.get(), tileW, tileH, outFrame);`.
         - `break;`
       - Nếu `packet_->stream_index != videoStreamIdx_`: `av_packet_unref(packet_.get()); continue;`.
       - Gọi `avcodec_send_packet(codec_.get(), packet_.get())` rồi `av_packet_unref(packet_.get())`. Nếu lỗi không phải `AVERROR(EAGAIN)` thì `break;`.
       - Vòng nhận frame:
         ```cpp
         while (avcodec_receive_frame(codec_.get(), frame_.get()) == 0) {
             ++decodedCount;
             storeFrame();
             if (lastPtsMs_ + 40 >= clampedMs) {
                 return convertTile(lastFrame_.get(), tileW, tileH, outFrame);
             }
         }
         ```
     - **Sau vòng lặp:**
       ```cpp
       if (lastFrame_ && lastFrame_->width > 0) {
           return convertTile(lastFrame_.get(), tileW, tileH, outFrame);
       }
       return false;
       ```
5. **Trong `FilmstripWorker::workerLoop()`:**
   Truyền `&activeGen_, gen` vào `session.decodeAt(req.sourceMs, kDefaultTileW, kDefaultTileH, frame, &activeGen_, gen)`.

### 3. KHÔNG ĐƯỢC LÀM
- Không sửa `src/media/FilmstripWorker.h` hay chữ ký `decodeFilmstripTileSync`.
- Không truyền `frame_.get()` trực tiếp vào `convertTile()` sau khi vòng `avcodec_receive_frame` kết thúc bằng `AVERROR(EAGAIN)` (bắt buộc dùng `lastFrame_.get()`).

### 4. Done Criteria
- Mọi timestamp trong video 60fps có GOP dài (300+ frame không có keyframe giữa chừng) đều giải mã ra ảnh hợp lệ thay vì trả `false`.

---

## Task 4: Thêm Regression Test cho Long-GOP 60fps trong `tests/media_smoke_test.cpp`

### 1. Files
- Modify: `tests/media_smoke_test.cpp`

### 2. Exact Blueprint
Trong hàm `testPhase55FpsAndFilmstrip()` của `tests/media_smoke_test.cpp` (ngay sau khối `viDecodeOk` hiện có):
- Nếu `!ffmpegExe.empty()`, tạo 1 file tạm `long_gop_60fps_test.mp4` dài 4 giây ở 60fps với GOP 300 frame (`-g 300 -keyint_min 300 -sc_threshold 0 -r 60` từ `testsrc=duration=4:size=160x90:rate=60`).
- Gọi `cernia::media::decodeFilmstripTileSync` tại 4 mốc thời gian: `0`, `1500`, `2500`, `3500` ms (trong đó `2500ms` và `3500ms` vượt xa mốc cũ 120 frame = 2000ms sau keyframe đầu).
- `assert` cả 4 mốc đều trả `true`, `width == 64`, `height == 36` và `rgba && !rgba->empty()`.
- Xóa file tạm ngay sau khi assert xong.

### 3. KHÔNG ĐƯỢC LÀM
- Không xóa bất kỳ test nào của Phase 5, 5.5, 6 hay 7.
- Không để lại file `.mp4` tạm trên đĩa sau khi test chạy xong.

### 4. Done Criteria
- `media_smoke_test.exe` chạy pass cả test mới cho video 60fps GOP 300 frame.

---

## Task 5: Build & Kiểm tra toàn diện

### 1. Verify Command
Chạy trong Developer PowerShell của Visual Studio:
```powershell
$devDll = "D:\Microsoft Visual Studio\18\Community\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Import-Module $devDll
Enter-VsDevShell -VsInstallPath "D:\Microsoft Visual Studio\18\Community" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
Set-Location "D:\Dev\Cernia-Windows"
$env:FFMPEG_ROOT = "D:\Dev\ffmpeg-dev"
$env:QT6_DIR = "D:\Qt\6.12.1\msvc2022_64"

cmake --build out/build/x64-debug-agent
ctest --test-dir out/build/x64-debug-agent --output-on-failure
& "D:\Dev\Cernia-Windows\out\build\x64-debug-agent\media_smoke_test.exe"
$p = Start-Process -FilePath "D:\Dev\Cernia-Windows\out\build\x64-debug-agent\cernia.exe" -ArgumentList "--smoke-exit" -PassThru -Wait
Write-Host "cernia.exe exit: $($p.ExitCode)"
```

### 2. Done Criteria
- Build `out/build/x64-debug-agent` thành công 0 lỗi.
- `ctest` pass `1/1` (`100%`), `media_smoke_test.exe` pass toàn bộ Phase 5 đến Phase 7 kèm long-GOP 60fps test.
- `cernia.exe --smoke-exit` thoát mã `0`.
- Không còn `Canvas` trong `previewStage` của `qml/Main.qml`.
