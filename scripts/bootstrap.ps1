param([switch]$Offline)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$lock = Get-Content (Join-Path $root 'dependencies.lock.json') -Raw | ConvertFrom-Json
$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'Visual Studio 2022 C++ x64 tools are required.' }
& (Join-Path $vs 'Common7\Tools\Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation

function Get-Locked($url, $dest, $sha) {
    $dir = Split-Path $dest -Parent
    New-Item -ItemType Directory -Force $dir | Out-Null
    if (-not (Test-Path $dest)) {
        if ($Offline) { throw "Missing $dest" }
        Invoke-WebRequest -Uri $url -OutFile $dest
    }
    $hash = (Get-FileHash $dest -Algorithm SHA256).Hash
    if ($hash -ne $sha) { throw "SHA256 mismatch for $dest" }
}

$qtArchive = Join-Path $root 'dependencies\downloads\qtbase.7z'
Get-Locked $lock.qt.url $qtArchive $lock.qt.sha256
$qt = Join-Path $root 'dependencies\qt'
if (-not (Test-Path (Join-Path $qt 'lib\cmake\Qt6\Qt6Config.cmake'))) {
    New-Item -ItemType Directory -Force $qt | Out-Null
    Push-Location $qt
    try { cmake -E tar xf $qtArchive } finally { Pop-Location }
}
$ffArchive = Join-Path $root 'dependencies\downloads\ffmpeg-lgpl-shared.zip'
Get-Locked $lock.ffmpeg.url $ffArchive $lock.ffmpeg.sha256
$ff = Join-Path $root 'dependencies\ffmpeg'
if (-not (Test-Path (Join-Path $ff 'ffmpeg-master-latest-win64-lgpl-shared\include\libavcodec\avcodec.h'))) {
    New-Item -ItemType Directory -Force $ff | Out-Null
    tar -xf $ffArchive -C $ff
}
$json = Join-Path $root 'third_party\nlohmann\json.hpp'
Get-Locked $lock.nlohmann_json.url $json $lock.nlohmann_json.sha256
Write-Host "Ready: Qt $($lock.qt.version), FFmpeg $($lock.ffmpeg.version)"
