# Cernia Desktop

Native high-performance video and motion graphics editor for Windows built with C++20, Qt 6 Quick (`Basic` style), FFmpeg C API, Direct3D 11 and WASAPI.

Cernia combines an Alight Motion 5.x layer-stack workflow with native desktop performance, GPU-accelerated decoding/encoding, keyframe curve animation and a Carbon Monochrome OLED interface.

## Features

- **Alight Motion 5.x Layer Stack:** Unified layer timeline supporting Video, Image, Audio, Text, Vector Shapes (Rectangle, Rounded Rect, Circle, Triangle, Star), Null Objects and 2.5D Camera layers with per-layer visibility, lock, mute, parenting (`P`), clipping mask (`M`), Group and Masking Groups (`G#` / `GM`) and multi-select batch operations.
- **56px Studio Vertical Icon Rail & Saved Layouts:** Dedicated `Media`, `Fill`, `Border`, `Blend`, `Move`, `Edit`, `FX` and `Speed` inspector panels with persistent workspace layout and Preview Proxy quality (`Full`, `1/2`, `1/4`).
- **Keyframe Animation & 6-Mode Graph Editor:** Keyframeable Position X/Y/Z, Scale X/Y, Rotation (multi-turn dial), Pivot, Skew X/Y, Opacity, Typography (`Tracking`, `Line H`, `Size`), Speed Ramp and Effect parameters with a 4:3 Curve Editor supporting Cubic Bezier, Bounce, Elastic, Cycle, Random and Multi-Step easing plus Copy/Paste/Reverse curve actions.
- **29 Multi-Threaded Effects across 12 Categories:** Color & Light (`Brightness/Contrast`, `Hue/Saturation`, `Exposure/Gamma`, `Invert`, `Glow`, `Colorize`), Drawing & Edge (`Edge Detect`), Blur (`Gaussian`, `Directional`, `Motion Blur`, `Zoom Blur`), Distortion/Warp (`Tiles`, `Wave Warp`, `Pinch/Bulge`, `Turbulent Displace`), Procedural (`Noise/Grain`), 3D (`Perspective Tilt`), Move/Transform (`Auto Shake`, `Oscillate`, `Swing`), Repeat (`Mirror`), Matte/Mask/Key (`Vignette`, `Chroma Key`, `Wipe`), Opacity/Visibility (`Flicker`), Text (`Typewriter`) and Other (`Pixelate`, `Chromatic Aberration`, `RGB Split`).
- **18 Blend Modes & Layer Styling:** Full Alight Motion blend mode suite (`Normal`, `Multiply`, `Darken`, `Color Burn`, `Screen`, `Lighten`, `Add`, `Color Dodge`, `Overlay`, `Soft Light`, `Hard Light`, `Difference`, `Exclusion`, `Subtract`, `Hue`, `Saturation`, `Color`, `Luminosity`), 4 Fill modes (Empty, Solid, Gradient, Media Replace), 3 Stroke styles, 3 Border alignments and Shadow with color and alpha.
- **Typography & System/Custom Fonts:** Full Windows font enumeration via `QFontDatabase`, custom `.ttf`/`.otf` import (`+TTF`), Bold/Italic toggles, keyframeable Tracking and Line Height and crisp tight-bound rendering.
- **Speed Ramp & Beat Markers:** Keyframeable layer speed (`0.05x` to `4.00x`) with trapezoidal source-time integration plus Timeline Beat Markers (`B`, `[`, `]`) with magnetic snapping.
- **Hardware Acceleration (D3D11VA + NVENC + Multi-Thread):** Automatic Direct3D 11 (`D3D11VA`) hardware video decoding with safe CPU fallback, multi-threaded row-parallel pixel processing, NVIDIA NVENC (`h264_nvenc`, `hevc_nvenc` with `hvc1`) encoding with CPU fallback (`libx264`, `libx265`, `mpeg4`), 48 kHz WASAPI audio mixing and full-resolution PNG Frame Export (`Ctrl+Shift+P`) with Alpha transparency preservation.
- **Project Hub & Storage:** Recent project gallery with search and sort, auto-save `.cernia` JSON project files with UTF-8/Unicode path support, portable bundles and missing media relinking.

## Requirements

- Windows 10 or Windows 11 (x64)
- Visual Studio 2022 or 2026 with **Desktop development with C++** (MSVC x64, CMake 3.24+ and Ninja)
- Qt 6 SDK (`msvc2022_64`) with `Core`, `Gui`, `Quick`, `QuickControls2`, `Qml`, `QuickDialogs2` and `Svg`
- Shared FFmpeg dev SDK (Windows x64) containing `include/`, `lib/*.lib` and `bin/*.dll` (`avformat`, `avcodec`, `avutil`, `swscale`, `swresample`)
- Windows 10/11 SDK (`d3d11.h`, `dxgi.h`, `mmdeviceapi.h`, `audioclient.h`, `dwmapi.h`)

## Build and Package

### Local Configuration (`CMakeUserPresets.json`)

Set `QT6_DIR` (or `QTDIR`) and `FFMPEG_ROOT` in your environment or create a gitignored `CMakeUserPresets.json` in the repository root:

```json
{
  "version": 6,
  "configurePresets": [
    {
      "name": "local-x64-release",
      "inherits": "x64-release",
      "cacheVariables": {
        "QT6_DIR": "D:/Qt/6.12.1/msvc2022_64",
        "FFMPEG_ROOT": "D:/Dev/ffmpeg-dev"
      }
    }
  ]
}
```

### Developer PowerShell (Release & Smoke Tests)

```powershell
cmake --preset x64-release
cmake --build --preset x64-release
ctest --test-dir out/build/x64-release --output-on-failure
.\out\build\x64-release\cernia.exe
```

### Portable Zip & Windows Setup Installer

After building `x64-release`, package both the self-contained portable `.zip` and the per-user Inno Setup `.exe` installer (including app-local MSVC x64 CRT DLLs) into `dist/`:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\package_release.ps1
```

Outputs in `dist/`:
- `Cernia-Desktop-v1.0.0-beta-Setup-x64.exe` (Windows installer via Inno Setup 6, per-user by default with Start Menu/Desktop shortcuts, `.cernia` file association and uninstaller)
- `Cernia-Desktop-v1.0.0-beta-win64.zip` (portable archive, unzip and run `cernia.exe`)

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Space` / `K` | Play or Pause |
| `J` / `L` | Shuttle Reverse / Forward (`1x`, `2x`) |
| `Left` / `Right` | Step `-1` / `+1` frame (`Shift` for 10 frames) |
| `Up` / `Down` | Jump to previous / next clip edge |
| `B` | Add or remove Beat Marker at playhead |
| `[` / `]` | Jump to previous / next Beat Marker |
| `V` / `C` | Select / Razor tool |
| `S` / `Ctrl+K` | Split layer at playhead |
| `T` | Add Text layer at playhead |
| `Ctrl+G` / `Ctrl+Shift+G` | Group selected layers / Masking Group |
| `Delete` / `Shift+Delete` | Delete / Ripple Delete |
| `Ctrl+Z` / `Ctrl+Shift+Z` (`Ctrl+Y`) | Undo / Redo |
| `Ctrl+C` / `Ctrl+V` / `Ctrl+D` | Copy / Paste / Duplicate layer |
| `M` | Mute active layer or Source |
| `\` | Fit timeline to view |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / Save Project As |
| `Ctrl+E` | Open Export Video dialog |
| `Ctrl+Shift+P` | Export current frame as PNG (with Alpha) |
| `F11` | Toggle fullscreen |

## Project Layout

- `src/app/` : Entry point (`main.cpp`), modular `AppController` (`AppController.cpp`, `AppControllerProject.cpp`, `AppControllerInspector.cpp`) and `ExportController`
- `src/timeline/` : Layer-stack `TimelineModel`, `KeyframeTrack` easing curves and lock-free `LiveTrackFlags`
- `src/media/` : FFmpeg probe, D3D11VA/CPU `FrameDecoder`, 29-effect `LayerEffectProcessor`, `TextRenderer`, `ParallelRows` worker pool, filmstrip/thumbnail/waveform workers, NVENC detector and audio mixer
- `src/render/` : Direct3D 11 `VideoPreviewItem`, `WaveformItem` and image providers
- `src/audio/` : Low-latency `WasapiAudioOutput`
- `src/export/` : 18-blend-mode `ExportCompositor`, D3D11VA/CPU sequential readers and MP4 `ExportEngine`
- `src/project/` : `.cernia` JSON serialization, project hub index and portable bundle exporter
- `qml/` : Qt Quick UI (`Main.qml`, `Theme.qml`, modular `qml/components/inspector/*Tab.qml` and studio components)
- `scripts/` : Portable Release packaging script (`package_release.ps1`)
- `tests/` : Automated smoke test suite (`media_smoke_test.cpp`)

## License

This project is licensed under the **PolyForm Noncommercial License 1.0.0** (SPDX: `PolyForm-Noncommercial-1.0.0`). See [LICENSE](LICENSE) for full terms.

You may use, study, modify and distribute this software for any **noncommercial purpose** (personal use, education, research, hobby projects and noncommercial organizations). **Commercial use is not permitted** without separate written permission from the author.

> Required Notice: Copyright (c) 2026 c0mplexunreal (https://github.com/c0mplexunreal/Cernia-Desktop)

Third-party libraries dynamically or statically linked at build time (such as Qt 6 and FFmpeg) remain subject to their own respective licenses.
