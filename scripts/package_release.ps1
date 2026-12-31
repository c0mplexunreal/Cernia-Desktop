param(
    [string]$BuildDir = "out\build\x64-release",
    [string]$OutDir = "dist",
    [string]$Version = "1.2.0-tester",
    [string]$FfmpegBinDir = "",
    [string]$YtDlpPath = "",
    [switch]$SkipInstaller
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$AbsBuild = Join-Path $RepoRoot $BuildDir
$ExePath = Join-Path $AbsBuild "cernia.exe"

if (-not (Test-Path $ExePath)) {
    throw "Release binary not found at $ExePath. Run: cmake --preset x64-release; cmake --build --preset x64-release --target cernia"
}

$StageName = "Cernia-Desktop-v$Version-win64"
$AbsOut = Join-Path $RepoRoot $OutDir
$StageDir = Join-Path $AbsOut $StageName
$ZipPath = Join-Path $AbsOut "$StageName.zip"

if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
if (Test-Path $ZipPath) { Remove-Item $ZipPath -Force }
New-Item -ItemType Directory -Path $StageDir -Force | Out-Null

Copy-Item $ExePath $StageDir
Get-ChildItem -Path $AbsBuild -Filter "*.dll" | ForEach-Object {
    Copy-Item $_.FullName $StageDir
}

$CrtDlls = @(
    "vcruntime140.dll",
    "vcruntime140_1.dll",
    "msvcp140.dll",
    "msvcp140_1.dll",
    "msvcp140_2.dll",
    "concrt140.dll"
)
$CrtSearchDirs = @()
if ($env:VCToolsRedistDir) {
    $CrtSearchDirs += (Get-ChildItem -Path (Join-Path $env:VCToolsRedistDir "x64") -Directory -Filter "Microsoft.VC14*.CRT" -ErrorAction SilentlyContinue | Select-Object -ExpandProperty FullName)
}
foreach ($vsRoot in @(
    "D:\Microsoft Visual Studio\18\Community\VC\Redist\MSVC",
    "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Redist\MSVC",
    "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Redist\MSVC",
    "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Redist\MSVC"
)) {
    if (Test-Path $vsRoot) {
        $CrtSearchDirs += (Get-ChildItem -Path $vsRoot -Recurse -Directory -Filter "Microsoft.VC14*.CRT" -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match "\\x64\\" -and $_.FullName -notmatch "onecore" } |
            Sort-Object FullName -Descending |
            Select-Object -First 1 -ExpandProperty FullName)
    }
}
$CrtSearchDirs += "$env:SystemRoot\System32"

$copiedCrt = @()
foreach ($dll in $CrtDlls) {
    $dst = Join-Path $StageDir $dll
    if (Test-Path $dst) { continue }
    foreach ($dir in $CrtSearchDirs) {
        if (-not $dir) { continue }
        $candidate = Join-Path $dir $dll
        if (Test-Path $candidate) {
            Copy-Item $candidate $dst -Force
            $copiedCrt += $dll
            break
        }
    }
}
Write-Host "Bundled MSVC CRT DLLs: $($copiedCrt -join ', ')"

$QtDirs = @(
    "generic", "iconengines", "imageformats", "networkinformation",
    "platforms", "qml", "qmltooling", "styles", "tls", "translations"
)
foreach ($dir in $QtDirs) {
    $src = Join-Path $AbsBuild $dir
    if (Test-Path $src) {
        Copy-Item $src (Join-Path $StageDir $dir) -Recurse -Force
    }
}

foreach ($doc in @("LICENSE", "README.md")) {
    $src = Join-Path $RepoRoot $doc
    if (Test-Path $src) { Copy-Item $src $StageDir }
}

$FfmpegCandidates = @()
if ($FfmpegBinDir) { $FfmpegCandidates += $FfmpegBinDir }
$cacheFile = Join-Path $AbsBuild "CMakeCache.txt"
if (Test-Path $cacheFile) {
    $ffLine = Select-String -Path $cacheFile -Pattern "^FFMPEG_INCLUDE_DIR:PATH=(.+)/include$" | Select-Object -First 1
    if ($ffLine) { $FfmpegCandidates += (Join-Path ($ffLine.Matches[0].Groups[1].Value -replace "/", "\") "bin") }
}
if ($env:FFMPEG_ROOT) { $FfmpegCandidates += (Join-Path $env:FFMPEG_ROOT "bin") }
$FfmpegCandidates += "D:\Dev\ffmpeg-dev\bin"

$ResolvedFfmpegBin = $FfmpegCandidates | Where-Object { $_ -and (Test-Path (Join-Path $_ "ffmpeg.exe")) } | Select-Object -First 1
if ($ResolvedFfmpegBin) {
    $bundledTools = @()
    foreach ($tool in @("ffmpeg.exe", "ffprobe.exe")) {
        $srcTool = Join-Path $ResolvedFfmpegBin $tool
        if (Test-Path $srcTool) {
            Copy-Item $srcTool $StageDir -Force
            $bundledTools += $tool
        }
    }
    Write-Host "Bundled FFmpeg CLI tools from ${ResolvedFfmpegBin}: $($bundledTools -join ', ')"
} else {
    Write-Warning "ffmpeg.exe not found in FFMPEG_ROOT/bin; Media Tools Compress/Convert will require PATH ffmpeg."
}

$YtDlpCandidates = @()
if ($YtDlpPath) { $YtDlpCandidates += $YtDlpPath }
$YtDlpCandidates += (Join-Path $RepoRoot "out\tools\yt-dlp.exe")
$ResolvedYtDlp = $YtDlpCandidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if ($ResolvedYtDlp) {
    Copy-Item $ResolvedYtDlp (Join-Path $StageDir "yt-dlp.exe") -Force
    Write-Host "Bundled standalone yt-dlp.exe from $ResolvedYtDlp"
} else {
    Write-Warning "Standalone yt-dlp.exe not found; Media Tools Download will show 'yt-dlp missing'."
}

$RequiredFiles = @(
    "cernia.exe",
    "d3dcompiler_47.dll",
    "dxcompiler.dll",
    "dxil.dll",
    "Qt6Core.dll",
    "Qt6Gui.dll",
    "Qt6Quick.dll",
    "Qt6Network.dll",
    "Qt6Svg.dll",
    "vcruntime140.dll",
    "vcruntime140_1.dll",
    "msvcp140.dll",
    "msvcp140_1.dll",
    "msvcp140_2.dll",
    "platforms\qwindows.dll",
    "tls\qschannelbackend.dll",
    "iconengines\qsvgicon.dll",
    "imageformats\qjpeg.dll",
    "imageformats\qsvg.dll"
)
$missing = @()
foreach ($rel in $RequiredFiles) {
    if (-not (Test-Path (Join-Path $StageDir $rel))) { $missing += $rel }
}
foreach ($pat in @("avcodec-*.dll", "avformat-*.dll", "avutil-*.dll", "swscale-*.dll", "swresample-*.dll")) {
    if (-not (Get-ChildItem -Path $StageDir -Filter $pat -ErrorAction SilentlyContinue)) { $missing += $pat }
}
if ($missing.Count -gt 0) {
    throw "Staging incomplete! Missing required runtime files: $($missing -join ', ')"
}
Write-Host "Verified all required runtime files in $StageDir"

Compress-Archive -Path $StageDir -DestinationPath $ZipPath -CompressionLevel Optimal
$zipSizeMb = [Math]::Round((Get-Item $ZipPath).Length / 1MB, 2)
Write-Host "Packaged portable ZIP: $ZipPath ($zipSizeMb MB)"

if (-not $SkipInstaller) {
    $IsccCandidates = @(
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
        "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
        "C:\Program Files\Inno Setup 6\ISCC.exe"
    )
    $isccCmd = Get-Command ISCC -ErrorAction SilentlyContinue
    if ($isccCmd) { $IsccCandidates = @($isccCmd.Source) + $IsccCandidates }

    $iscc = $IsccCandidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    $issFile = Join-Path $RepoRoot "installer\cernia.iss"

    if ($iscc -and (Test-Path $issFile)) {
        Write-Host "Compiling Windows Setup installer via $iscc ..."
        & $iscc "/DAppVersion=$Version" "/DStageDir=$StageDir" $issFile
        if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE" }
        $setupExe = Join-Path $AbsOut "Cernia-Desktop-v$Version-Setup-x64.exe"
        if (Test-Path $setupExe) {
            $exeSizeMb = [Math]::Round((Get-Item $setupExe).Length / 1MB, 2)
            Write-Host "Packaged Windows Installer: $setupExe ($exeSizeMb MB)"
        }
    } else {
        Write-Host "Inno Setup 6 (ISCC.exe) not found; skipped Setup .exe build."
    }
}
