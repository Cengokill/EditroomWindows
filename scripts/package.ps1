$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release --target Editroom --parallel 4
$stage = Join-Path $root 'dist\Editroom'
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item (Join-Path $root 'build\release\Release\*') $stage -Recurse
$zip = Join-Path $root 'dist\Editroom-windows-x64.zip'
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path $stage -DestinationPath $zip
Write-Host "Wrote $zip"
