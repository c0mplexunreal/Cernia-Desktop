param(
    [string]$BuildDir = "out\build\x64-release",
    [string]$OutDir = "dist",
    [string]$Version = "1.0.0-beta",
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

# 1. Copy executable and runtime DLLs deployed by CMake/windeployqt
Copy-Item $ExePath $StageDir
Get-ChildItem -Path $AbsBuild -Filter "*.dll" | ForEach-Object {
    Copy-Item $_.FullName $StageDir
}

# 2. Bundle app-local MSVC x64 C++ Runtime DLLs so fresh Windows PCs run without extra VC++ Redist install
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

# 3. Copy Qt plugin and QML runtime directories deployed by windeployqt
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

# 4. Copy license and documentation
foreach ($doc in @("LICENSE", "README.md")) {
    $src = Join-Path $RepoRoot $doc
    if (Test-Path $src) { Copy-Item $src $StageDir }
}

# 5. Build Portable ZIP
Compress-Archive -Path $StageDir -DestinationPath $ZipPath -CompressionLevel Optimal
$zipSizeMb = [Math]::Round((Get-Item $ZipPath).Length / 1MB, 2)
Write-Host "Packaged portable ZIP: $ZipPath ($zipSizeMb MB)"

# 6. Build Inno Setup x64 Installer (.exe) if ISCC.exe is installed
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
