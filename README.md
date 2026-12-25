# Cernia-Windows

Native Windows video studio foundation built with C++20, Qt 6 Quick (`Basic` style), FFmpeg C API, Direct3D 11 and WASAPI.

## Requirements

- Visual Studio 2022 or 2026 with **Desktop development with C++** (MSVC x64, CMake and Ninja)
- Qt 6 SDK (`msvc2022_64`) with `Core`, `Gui`, `Quick`, `QuickControls2`, `Qml`, `QuickDialogs2` and `Svg`
- Shared FFmpeg dev SDK (Windows x64) containing `include/`, `lib/*.lib` and `bin/*.dll` (for `avformat`, `avcodec`, `avutil`, `swscale` and `swresample`)
- Windows 10/11 SDK (`d3d11.h`, `d3d12.h`, `dxgi.h`, `mmdeviceapi.h`, `audioclient.h` and `dwmapi.h`)

## Local Configuration (`CMakeUserPresets.json`)

Set `QT6_DIR` (or `QTDIR`) and `FFMPEG_ROOT` in your environment or create a gitignored `CMakeUserPresets.json` in the repo root:

```json
{
  "version": 6,
  "configurePresets": [
    {
      "name": "local-x64-debug",
      "inherits": "x64-debug",
      "cacheVariables": {
        "QT6_DIR": "D:/Qt/6.12.1/msvc2022_64",
        "FFMPEG_ROOT": "D:/ffmpeg-dev"
      }
    }
  ]
}
```

## Build and Run

### Visual Studio (Open Folder)
1. Open `D:\Cernia-Windows` via **File -> Open -> Folder**.
2. Select `x64-debug` or `x64-release`.
3. Build and run `cernia.exe`. Post-build copies FFmpeg runtime DLLs and deploys Qt QML runtime files next to the executable.

### Developer PowerShell / Command Prompt
```powershell
cmake --preset x64-debug
cmake --build --preset x64-debug
ctest --test-dir out/build/x64-debug --output-on-failure
.\out\build\x64-debug\cernia.exe
```

## Repository Rules

- GitLab-ready layout: no `.github/` files and no committed `.sln` or `.vcxproj` files.
- Keep all file and directory names pure ASCII without diacritics or spaces.
- See [DESIGN_SYNC.md](docs/DESIGN_SYNC.md) for Cernia Web token mapping.

