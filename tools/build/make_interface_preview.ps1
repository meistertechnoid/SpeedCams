# Compose the 0.7.8 Havanna Metallic UI icon preview from the real generated PNGs.
Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path))
$icons = Join-Path $root 'assets\icons'
$outDir = Join-Path $root 'build\design'
if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }

function C([string]$hex) { return [System.Drawing.ColorTranslator]::FromHtml($hex) }
function Brush([string]$hex) { return New-Object System.Drawing.SolidBrush((C $hex)) }
function Pen([string]$hex, [double]$w) { return New-Object System.Drawing.Pen((C $hex), [single]$w) }
function PenA([int]$a, [string]$hex, [double]$w) { return New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb($a, (C $hex)), [single]$w) }
function Font([double]$size, [bool]$bold = $false) {
    $style = if ($bold) { [System.Drawing.FontStyle]::Bold } else { [System.Drawing.FontStyle]::Regular }
    return New-Object System.Drawing.Font('Segoe UI', [single]$size, $style, [System.Drawing.GraphicsUnit]::Pixel)
}
function RoundPath([double]$x, [double]$y, [double]$w, [double]$h, [double]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = [Math]::Min($r * 2, [Math]::Min($w, $h))
    $p.AddArc([single]$x, [single]$y, [single]$d, [single]$d, 180, 90)
    $p.AddArc([single]($x + $w - $d), [single]$y, [single]$d, [single]$d, 270, 90)
    $p.AddArc([single]($x + $w - $d), [single]($y + $h - $d), [single]$d, [single]$d, 0, 90)
    $p.AddArc([single]$x, [single]($y + $h - $d), [single]$d, [single]$d, 90, 90)
    $p.CloseFigure()
    return $p
}
function FillRoundGrad($g, [double]$x, [double]$y, [double]$w, [double]$h, [double]$r, [string]$c1, [string]$c2, [double]$angle) {
    $p = RoundPath $x $y $w $h $r
    $rect = New-Object System.Drawing.RectangleF($x, $y, $w, $h)
    $b = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect, (C $c1), (C $c2), [single]$angle)
    $g.FillPath($b, $p); $b.Dispose(); $p.Dispose()
}
function StrokeRound($g, [double]$x, [double]$y, [double]$w, [double]$h, [double]$r, [string]$color, [double]$width) {
    $p = RoundPath $x $y $w $h $r
    $pen = Pen $color $width
    $g.DrawPath($pen, $p); $pen.Dispose(); $p.Dispose()
}
function Txt($g, [string]$text, [double]$size, [bool]$bold, [string]$color, [double]$x, [double]$y, [double]$w, [double]$h, [string]$align = 'Near', [string]$valign = 'Near') {
    $font = Font $size $bold
    $b = Brush $color
    $sf = New-Object System.Drawing.StringFormat
    $sf.Alignment = [System.Drawing.StringAlignment]$align
    $sf.LineAlignment = [System.Drawing.StringAlignment]$valign
    $sf.FormatFlags = [System.Drawing.StringFormatFlags]::NoWrap
    $rect = New-Object System.Drawing.RectangleF -ArgumentList $x, $y, $w, $h
    $g.DrawString($text, $font, $b, $rect, $sf)
    $sf.Dispose(); $b.Dispose(); $font.Dispose()
}
function Image($g, [string]$file, [double]$x, [double]$y, [double]$w, [double]$h) {
    $img = [System.Drawing.Image]::FromFile((Join-Path $icons $file))
    $g.DrawImage($img, [single]$x, [single]$y, [single]$w, [single]$h)
    $img.Dispose()
}

$havDark = '#3A2A20'; $havDeep = '#5A4030'; $havMid = '#8A6444'; $havLight = '#C79A63'; $havHi = '#E3BD8A'
$bg = '#0A0F13'; $panel = '#121A20'; $panel2 = '#182229'; $text = '#E8EEF4'; $muted = '#8FA0AD'

$W = 1440; $H = 980
$bmp = New-Object System.Drawing.Bitmap($W, $H, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
$g.Clear((C $bg))

Txt $g 'SpeedCam - Havanna Metallic (BMW A17)' 30 $true $text 48 26 900 40
Txt $g '0.7.8 application UI icons - generated PNG preview - camera icons, speed-limit signs and RadarBase assets unchanged' 13.5 $false $muted 50 66 920 24

# Palette swatches with the same 3-stop metallic gradient as the icon rims.
$sw = @('#3A2A20', '#5A4030', '#8A6444', '#C79A63')
$swNames = @('DEEP', 'BASE', 'MID', 'HIGHLIGHT')
for ($i = 0; $i -lt 4; $i++) {
    $x = 1010 + $i * 98
    FillRoundGrad $g $x 32 82 44 10 $sw[$i] '#E3BD8A' 45
    StrokeRound $g $x 32 82 44 10 $havHi 0.9
    Txt $g $sw[$i].ToUpper() 11 $true $text ($x - 4) 80 90 18 'Center' 'Near'
    Txt $g $swNames[$i] 9 $true $muted ($x - 4) 96 90 14 'Center' 'Near'
}
Txt $g 'MAIN ACCENT' 10 $true $havHi 1010 13 180 16
Txt $g 'BMW A17 Havanna Metallic: deep brown base + bronze highlight' 11.5 $false $muted 1010 113 400 18

# App entry card.
FillRoundGrad $g 48 138 300 250 18 $panel $panel2 90
StrokeRound $g 48 138 300 250 18 '#26323A' 1.2
Txt $g 'APP ENTRY ICON' 12 $true $havHi 68 154 260 18
Txt $g '55001 - 63x54 native, shown enlarged' 11.5 $false $muted 68 172 260 18
Image $g '55001.png' 103.5 196 189 162
Txt $g 'Havanna rim - graphite glass - ivory optic' 11 $false $muted 62 366 272 18 'Center'

# Status badges card.
FillRoundGrad $g 372 138 1020 250 18 $panel $panel2 90
StrokeRound $g 372 138 1020 250 18 '#26323A' 1.2
Txt $g 'STATUS ICONS' 12 $true $havHi 394 154 320 18
Txt $g '55030-55037 - 96x96 glass badges, semantic glyph + Havanna rim' 11.5 $false $muted 394 172 920 18
$labels = @('GPS SEARCH', 'GPS LOST', 'BASE OK', 'WARNINGS OFF', 'WARNING', 'NORMAL', 'BASE MISSING', 'BASE UNKNOWN')
$ids = @('55030', '55031', '55032', '55033', '55034', '55035', '55036', '55037')
for ($i = 0; $i -lt 8; $i++) {
    $x = 410 + $i * 118
    Image $g ($ids[$i] + '.png') $x 205 96 96
    Txt $g $labels[$i] 10.5 $true $text ($x - 10) 314 116 18 'Center' 'Near'
    Txt $g $ids[$i] 9.5 $false $muted ($x - 10) 330 116 16 'Center' 'Near'
}

# Radar UI card.
FillRoundGrad $g 48 412 900 532 18 $panel $panel2 90
StrokeRound $g 48 412 900 532 18 '#26323A' 1.2
Txt $g 'RADAR UI' 12 $true $havHi 70 428 400 18
Txt $g '55040-55043 - Havanna bronze rings, glass pills; camera markers are not drawn in this preview' 11.5 $false $muted 70 446 850 18
Image $g '55040.png' 179 474 638 452

# Selection ring and captions card.
FillRoundGrad $g 972 412 420 532 18 $panel $panel2 90
StrokeRound $g 972 412 420 532 18 '#26323A' 1.2
Txt $g 'SELECTION + CAPTIONS' 12 $true $havHi 994 428 360 18
Txt $g '55041 / 55042 / 55043 - native PNG sizes' 11.5 $false $muted 994 446 360 18

Txt $g '55041 - 64x64, shown 2x' 10.5 $false $muted 1004 494 190 16 'Center'
Image $g '55041.png' 1012 518 128 128
Txt $g '55042 - single (122 px plaque)' 10.5 $false $muted 1144 476 220 16 'Center'
Image $g '55042.png' 1159 498 190 49
Txt $g '350 m' 16 $true $text 1159 498 190 49 'Center' 'Center'
Txt $g '55043 - group (186 px plaque)' 10.5 $false $muted 1144 558 220 16 'Center'
Image $g '55043.png' 1159 580 190 49
Txt $g 'x3 - 350 m' 16 $true $text 1159 580 190 49 'Center' 'Center'

Txt $g '55040 - 638x452 radar field' 10.5 $false $muted 994 682 360 16
Image $g '55040.png' 1094 706 190 135
Txt $g 'No camera pictograms, speed-limit signs or' 11.5 $false $muted 994 868 370 18
Txt $g 'RadarBase avatars were changed.' 11.5 $false $muted 994 886 370 18

$out = Join-Path $outDir '0.7.8-havanna-icons-preview.png'
$bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()
Copy-Item $out (Join-Path $outDir 'havanna-icons-preview.png') -Force
Write-Output $out
