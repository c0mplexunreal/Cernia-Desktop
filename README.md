# Cernia Desktop

Native high-performance video editor for Windows built with C++20, Qt 6 Quick (`Basic` style), FFmpeg C API, Direct3D 11 and WASAPI.

Cernia targets fast everyday video editing workflows with hardware-accelerated rendering, responsive timeline scrubbing and smooth GPU-composited UI motion.

## Features

- **Project Hub & Storage:** Recent project gallery with search and sort, custom project folders, auto-save `.cernia` JSON project files with full UTF-8 / Unicode path support, safe delete, portable bundles (`.cernia` + copied `media/`) and missing media relinking.
- **Multi-Track Timeline:** Layered `V1..Vn` tracks with per-track visibility and mute toggles, Select (`V`) and Razor (`C`) tools, split at playhead (`S` / `Ctrl+K`), trim handles, drag reordering, magnetic snapping, ripple delete (`Shift+Delete`), copy/paste/duplicate and undo/redo history.
- **Real-Time Preview & Audio:** Multi-layer `Direct3D 11` Scene Graph preview supporting per-clip Scale, Position X/Y, Opacity and Volume, Source/Program preview tabs, J/K/L shuttle playback, single-frame stepping, multithreaded long-GOP filmstrip thumbnails and 48 kHz stereo WASAPI audio mixing.
- **MP4 Video Export:** Hardware-accelerated H.264 / H.265 (`h264_nvenc`, `hevc_nvenc` with `hvc1` compatibility tag) with automatic CPU fallback (`libx264`, `libx265`, `mpeg4`), AAC stereo audio (`48 kHz`), `faststart` MP4 muxing, atomic `.part` file commit, live progress/ETA and direct export from the Editor or Project Hub.
- **Carbon Monochrome UI:** Flat dark gray/black interface with Windows DWM dark titlebar synchronization and GPU-composited transitions.

## Requirements

- Windows 10 or Windows 11 (x64)
- Visual Studio 2022 or 2026 with **Desktop development with C++** (MSVC x64, CMake 3.24+ and Ninja)
- Qt 6 SDK (`msvc2022_64`) with `Core`, `Gui`, `Quick`, `QuickControls2`, `Qml`, `QuickDialogs2` and `Svg`
- Shared FFmpeg dev SDK (Windows x64) containing `include/`, `lib/*.lib` and `bin/*.dll` (`avformat`, `avcodec`, `avutil`, `swscale`, `swresample`)
- Windows 10/11 SDK (`d3d11.h`, `d3d12.h`, `dxgi.h`, `mmdeviceapi.h`, `audioclient.h`, `dwmapi.h`)

## Build and Run

### Local Configuration (`CMakeUserPresets.json`)

Set `QT6_DIR` (or `QTDIR`) and `FFMPEG_ROOT` in your environment or create a gitignored `CMakeUserPresets.json` in the repository root:

```json
{
  "version": 6,
  "configurePresets": [
    {
      "name": "local-x64-debug",
      "inherits": "x64-debug",
      "cacheVariables": {
        "QT6_DIR": "D:/Qt/6.12.1/msvc2022_64",
        "FFMPEG_ROOT": "D:/Dev/ffmpeg-dev"
      }
    }
  ]
}
```

### Developer PowerShell

```powershell
cmake --preset x64-debug
cmake --build --preset x64-debug
ctest --test-dir out/build/x64-debug --output-on-failure
.\out\build\x64-debug\cernia.exe
```

### Visual Studio (Open Folder)

1. Open the repository folder via **File -> Open -> Folder**.
2. Select `x64-debug` or `x64-release`.
3. Build and run `cernia.exe`. Post-build steps deploy FFmpeg runtime DLLs and Qt QML runtime files next to the executable.

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Space` / `K` | Play or Pause |
| `J` / `L` | Shuttle Reverse / Forward (`1x`, `2x`) |
| `Left` / `Right` | Step `-1` / `+1` frame (`Shift` for 10 frames) |
| `Up` / `Down` | Jump to previous / next clip edge |
| `V` / `C` | Select / Razor tool |
| `S` / `Ctrl+K` | Split clip at playhead |
| `Delete` / `Shift+Delete` | Delete / Ripple Delete |
| `Ctrl+Z` / `Ctrl+Shift+Z` (`Ctrl+Y`) | Undo / Redo |
| `Ctrl+C` / `Ctrl+V` / `Ctrl+D` | Copy / Paste / Duplicate clip |
| `M` | Mute active track or Source |
| `\` | Fit timeline to view |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / Save Project As |
| `Ctrl+E` | Open Export Video dialog |
| `F11` | Toggle fullscreen |

## Project Layout

- `src/app/` : Application entry point (`main.cpp`), `AppController`, `ExportController`
- `src/timeline/` : Multi-track `TimelineModel` and lock-free `LiveTrackFlags`
- `src/media/` : FFmpeg probe, frame decoder, filmstrip worker, thumbnail worker, encoder detector and audio mixer
- `src/render/` : Direct3D 11 `VideoPreviewItem` and image providers
- `src/audio/` : Low-latency `WasapiAudioOutput`
- `src/export/` : Offline compositor, sequential media readers and MP4 export engine
- `src/project/` : `.cernia` JSON serialization, project hub index and portable bundle exporter
- `qml/` : Qt Quick UI (`Main.qml`, `Theme.qml`, reusable studio components)
- `tests/` : Automated smoke test suite (`media_smoke_test.cpp`)

## License

This project is licensed under the **PolyForm Noncommercial License 1.0.0** (SPDX: `PolyForm-Noncommercial-1.0.0`). See [LICENSE](LICENSE) for full terms.

You may use, study, modify and distribute this software for any **noncommercial purpose** (personal use, education, research, hobby projects and noncommercial organizations). **Commercial use is not permitted** without separate written permission from the author.

> Required Notice: Copyright (c) 2026 c0mplexunreal (https://github.com/c0mplexunreal/Cernia-Desktop)

Third-party libraries dynamically or statically linked at build time (such as Qt 6 and FFmpeg) remain subject to their own respective licenses.
