# Builds resources/editroom.ico and resources/icons/editroom-<size>.png from resources/editroom-source.png
# (the official Editroom icon, docs/icon.png of the Mac version's README).
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'resources'
$src = [System.Drawing.Image]::FromFile((Join-Path $out 'editroom-source.png'))
New-Item -ItemType Directory -Force (Join-Path $out 'icons') | Out-Null
$sizes = 16, 24, 32, 48, 64, 128, 256
$png = @{}
foreach ($s in $sizes) {
    $b = New-Object System.Drawing.Bitmap $s, $s, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($b)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.SmoothingMode = 'HighQuality'; $g.PixelOffsetMode = 'HighQuality'
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.DrawImage($src, 0, 0, $s, $s); $g.Dispose()
    $f = Join-Path $out "icons/editroom-$s.png"
    $b.Save($f, [System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
    $png[$s] = [System.IO.File]::ReadAllBytes($f)
}
$src.Dispose()
$ms = New-Object System.IO.MemoryStream; $bw = New-Object System.IO.BinaryWriter $ms
$bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
foreach ($s in $sizes) {
    $dim = if ($s -ge 256) { 0 } else { $s }
    $bw.Write([byte]$dim); $bw.Write([byte]$dim); $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([uint16]1); $bw.Write([uint16]32); $bw.Write([uint32]$png[$s].Length); $bw.Write([uint32]$offset)
    $offset += $png[$s].Length
}
foreach ($s in $sizes) { $bw.Write($png[$s]) }
[System.IO.File]::WriteAllBytes((Join-Path $out 'editroom.ico'), $ms.ToArray())
Write-Host "Wrote $out/editroom.ico"
