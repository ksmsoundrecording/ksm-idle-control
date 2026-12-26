# Draws the logo of KSM's idle control:
#   assets\emblem.png   1024 px, the rev counter badge
#   assets\logo.png     wide lock-up (badge + official KSM letters + name) for the installer and readme
#   assets\idle.ico     256..16 px; the small sizes are drawn simpler so they stay readable
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$dst = Join-Path $PSScriptRoot 'assets'; New-Item -ItemType Directory -Force $dst | Out-Null
$ksmPng = Join-Path $PSScriptRoot 'brand\ksm_primair.png'

function C([int]$r, [int]$g, [int]$b) { [System.Drawing.Color]::FromArgb(255, $r, $g, $b) }
$navy = C 21 0 124; $navyLight = C 44 24 170; $blue = C 10 122 255; $white = C 255 255 255; $dim = C 150 150 225

function New-Canvas($w, $h) {
    $b = New-Object System.Drawing.Bitmap($w, $h, 'Format32bppArgb'); $g = [System.Drawing.Graphics]::FromImage($b)
    $g.SmoothingMode = 'AntiAlias'; $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; $g.TextRenderingHint = 'AntiAliasGridFit'; $g.Clear([System.Drawing.Color]::Transparent)
    , @($b, $g)
}
function RoundRect($x, $y, $w, $h, $r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath; $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90); $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90); $p.CloseFigure(); $p
}
function Pt($cx, $cy, $r, $deg) { $a = $deg * [Math]::PI / 180; New-Object System.Drawing.PointF([single]($cx + $r * [Math]::Cos($a)), [single]($cy + $r * [Math]::Sin($a))) }

# the badge, drawn in a 1024 grid and scaled to $size
function Draw-Emblem($g, $size, $simple) {
    $k = $size / 1024.0; $g.ScaleTransform($k, $k)
    $bg = New-Object System.Drawing.Drawing2D.LinearGradientBrush((New-Object System.Drawing.Point(0, 0)), (New-Object System.Drawing.Point(0, 1024)), $navyLight, $navy)
    $g.FillPath($bg, (RoundRect 16 16 992 992 220)); $bg.Dispose()
    $cx = 512; $cy = if ($simple) { 548 } else { 500 }; $r = if ($simple) { 340 } else { 330 }
    $start = 150; $sweep = 240
    # scale arc, with the low range (where you set the idle) in blue
    $w = if ($simple) { 110 } else { 62 }
    $pen = New-Object System.Drawing.Pen($white, $w); $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
    $rect = New-Object System.Drawing.RectangleF([single]($cx - $r), [single]($cy - $r), [single](2 * $r), [single](2 * $r))
    $g.DrawArc($pen, $rect, $start, $sweep)
    $pen.Color = $blue; $g.DrawArc($pen, $rect, $start, 96); $pen.Dispose()
    if (-not $simple) {
        for ($i = 0; $i -le 12; $i++) {
            $deg = $start + $sweep * $i / 12; $long = ($i % 2 -eq 0)
            $tp = New-Object System.Drawing.Pen($(if ($i -le 4) { $blue } else { $dim }), $(if ($long) { 18 } else { 10 })); $tp.StartCap = 'Round'; $tp.EndCap = 'Round'
            $g.DrawLine($tp, (Pt $cx $cy ($r - 74) $deg), (Pt $cx $cy ($r - $(if ($long) { 126 } else { 106 })) $deg)); $tp.Dispose()
        }
    }
    # needle, just above idle
    $deg = 258; $len = if ($simple) { 300 } else { 262 }; $half = if ($simple) { 58 } else { 34 }
    $needle = [System.Drawing.PointF[]]@((Pt $cx $cy $len $deg), (Pt $cx $cy $half ($deg + 90)), (Pt $cx $cy ($half * 2.1) ($deg + 180)), (Pt $cx $cy $half ($deg - 90)))
    $br = New-Object System.Drawing.SolidBrush($white); $g.FillPolygon($br, $needle)
    $hub = if ($simple) { 104 } else { 72 }
    $g.FillEllipse($br, $cx - $hub, $cy - $hub, 2 * $hub, 2 * $hub)
    $in = New-Object System.Drawing.SolidBrush($blue); $g.FillEllipse($in, $cx - $hub * 0.5, $cy - $hub * 0.5, $hub, $hub)
    if (-not $simple) {
        # cruise - and + buttons in the gap of the arc
        foreach ($b in @(@(352, $false), @(672, $true))) {
            $bx = $b[0]; $by = 790; $br2 = 92
            $g.FillEllipse($br, $bx - $br2, $by - $br2, 2 * $br2, 2 * $br2)
            $sp = New-Object System.Drawing.Pen($navy, 30); $sp.StartCap = 'Round'; $sp.EndCap = 'Round'
            $g.DrawLine($sp, $bx - 40, $by, $bx + 40, $by)
            if ($b[1]) { $g.DrawLine($sp, $bx, $by - 40, $bx, $by + 40) }
            $sp.Dispose()
        }
    }
    $br.Dispose(); $in.Dispose(); $g.ResetTransform()
}
function Emblem($size, $simple) { $c = New-Canvas $size $size; Draw-Emblem $c[1] $size $simple; $c[1].Dispose(); $c[0] }

$big = Emblem 1024 $false; $big.Save((Join-Path $dst 'emblem.png'), [System.Drawing.Imaging.ImageFormat]::Png)

# lock-up: badge, the official KSM letters (top part of the logo, without "soundrecording"), "idle control"
$ksm = $null
if (Test-Path $ksmPng) {
$ksm = New-Object System.Drawing.Bitmap($ksmPng)
function Find-Box($img, $y0, $y1) {
    $minX = $img.Width; $minY = $img.Height; $maxX = 0; $maxY = 0
    for ($y = $y0; $y -lt $y1; $y += 2) { for ($x = 0; $x -lt $img.Width; $x += 2) { $p = $img.GetPixel($x, $y); if ($p.A -gt 40 -and $p.B -gt $p.R) { if ($x -lt $minX) { $minX = $x }; if ($x -gt $maxX) { $maxX = $x }; if ($y -lt $minY) { $minY = $y }; if ($y -gt $maxY) { $maxY = $y } } } }
    New-Object System.Drawing.Rectangle($minX, $minY, ($maxX - $minX + 2), ($maxY - $minY + 2))
}
$all = Find-Box $ksm 0 $ksm.Height
# the letters end where the first empty row appears below them
$gap = $all.Bottom
for ($y = $all.Top + 40; $y -lt $all.Bottom; $y++) { $empty = $true; for ($x = $all.Left; $x -lt $all.Right; $x += 3) { if ($ksm.GetPixel($x, $y).A -gt 40) { $empty = $false; break } }; if ($empty) { $gap = $y; break } }
$letters = Find-Box $ksm $all.Top $gap

}
$c = New-Canvas 730 300; $lock = $c[0]; $g = $c[1]
$g.DrawImage((Emblem 270 $false), 10, 15, 270, 270)
if ($ksm) {
$h = 150.0; $wl = $letters.Width * $h / $letters.Height
$g.DrawImage($ksm, (New-Object System.Drawing.Rectangle(320, 36, [int]$wl, [int]$h)), $letters, [System.Drawing.GraphicsUnit]::Pixel)
} else {
    $plain = New-Object System.Drawing.Font('Segoe UI', 150, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
    $g.DrawString('KSM', $plain, (New-Object System.Drawing.SolidBrush($navy)), (New-Object System.Drawing.PointF(316, 16)), [System.Drawing.StringFormat]::GenericTypographic)
}
$fontName = if ((New-Object System.Drawing.FontFamily('Segoe UI')) -and (Test-Path "$env:WINDIR\Fonts\ROCK.TTF")) { 'Rockwell' } else { 'Segoe UI' }
$font = New-Object System.Drawing.Font($fontName, 78, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
$fmt = [System.Drawing.StringFormat]::GenericTypographic
$g.DrawString('idle control', $font, (New-Object System.Drawing.SolidBrush($blue)), (New-Object System.Drawing.PointF(320, 196)), $fmt)
$g.Dispose(); $lock.Save((Join-Path $dst 'logo.png'), [System.Drawing.Imaging.ImageFormat]::Png)

# icon
$sizes = 256, 128, 64, 48, 32, 16; $pngs = @()
foreach ($s in $sizes) {
    $simple = $s -le 48
    if ($simple) { $bmp = Emblem $s $true }
    else { $cc = New-Canvas $s $s; $cc[1].DrawImage($big, 0, 0, $s, $s); $cc[1].Dispose(); $bmp = $cc[0] }
    $ms = New-Object System.IO.MemoryStream; $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png); $pngs += , $ms.ToArray(); $bmp.Dispose(); $ms.Dispose()
}
$ico = New-Object System.IO.MemoryStream; $bw = New-Object System.IO.BinaryWriter($ico)
$bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$sizes.Count); $offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) { $s = $sizes[$i]; $b = [byte]($(if ($s -ge 256) { 0 } else { $s })); $bw.Write($b); $bw.Write($b); $bw.Write([byte]0); $bw.Write([byte]0); $bw.Write([uint16]1); $bw.Write([uint16]32); $bw.Write([uint32]$pngs[$i].Length); $bw.Write([uint32]$offset); $offset += $pngs[$i].Length }
foreach ($p in $pngs) { $bw.Write($p) }
$bw.Flush(); [System.IO.File]::WriteAllBytes((Join-Path $dst 'idle.ico'), $ico.ToArray()); $bw.Dispose()
$big.Dispose(); if ($ksm) { $ksm.Dispose() }
Get-ChildItem $dst -File | ForEach-Object { "$($_.Name) $($_.Length)" }
