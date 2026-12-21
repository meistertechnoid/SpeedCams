# Havanna Metallic UI icon set for SpeedCam (Windows PowerShell + System.Drawing).
# Generates only non-camera application icons:
#   55001 (entry, 63x54), 55030..55037 (status badges, 96x96),
#   55040 (radar background, 638x452), 55041 (selection ring, 64x64),
#   55042/55043 (caption plaques, 190x49).
# Camera icons 55020..55024, RadarBase avatars, speed-limit signs 55002..55014
# and 6WB camera artwork are intentionally not touched here.
Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path))
$out = Join-Path $root 'assets\icons'

function C([string]$hex) { return [System.Drawing.ColorTranslator]::FromHtml($hex) }
function Brush([string]$hex) { return New-Object System.Drawing.SolidBrush((C $hex)) }
function BrushA([int]$a, [string]$hex) { return New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb($a, (C $hex))) }
function Pen([string]$hex, [double]$w) { return New-Object System.Drawing.Pen((C $hex), [single]$w) }
function PenA([int]$a, [string]$hex, [double]$w) { return New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb($a, (C $hex)), [single]$w) }
function Font([double]$size, [bool]$bold = $false) {
    $style = if ($bold) { [System.Drawing.FontStyle]::Bold } else { [System.Drawing.FontStyle]::Regular }
    return New-Object System.Drawing.Font('Segoe UI', [single]$size, $style, [System.Drawing.GraphicsUnit]::Pixel)
}
function New-G([System.Drawing.Bitmap]$bmp) {
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.Clear([System.Drawing.Color]::FromArgb(0, 0, 0, 0))
    return $g
}
function RoundPath([double]$x, [double]$y, [double]$w, [double]$h, [double]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = [Math]::Min($r * 2, [Math]::Min($w, $h))
    if ($d -le 0) {
        $p.AddRectangle((New-Object System.Drawing.RectangleF($x, $y, $w, $h)))
        return $p
    }
    $p.AddArc([single]$x, [single]$y, [single]$d, [single]$d, 180, 90)
    $p.AddArc([single]($x + $w - $d), [single]$y, [single]$d, [single]$d, 270, 90)
    $p.AddArc([single]($x + $w - $d), [single]($y + $h - $d), [single]$d, [single]$d, 0, 90)
    $p.AddArc([single]$x, [single]($y + $h - $d), [single]$d, [single]$d, 90, 90)
    $p.CloseFigure()
    return $p
}
function MakeGrad([System.Drawing.RectangleF]$rect, [string]$c1, [string]$c2, [double]$angle, [string[]]$stops = @(), [double[]]$positions = @()) {
    $b = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect, (C $c1), (C $c2), [single]$angle)
    if ($stops.Count -gt 0) {
        $blend = New-Object System.Drawing.Drawing2D.ColorBlend($stops.Count)
        $colors = @()
        foreach ($s in $stops) { $colors += (C $s) }
        $blend.Colors = [System.Drawing.Color[]]$colors
        $blend.Positions = [single[]]$positions
        $b.InterpolationColors = $blend
    }
    return $b
}
function FillRound($g, [double]$x, [double]$y, [double]$w, [double]$h, [double]$r, [string]$color) {
    $p = RoundPath $x $y $w $h $r
    $b = Brush $color
    $g.FillPath($b, $p); $b.Dispose(); $p.Dispose()
}
function FillRoundGrad($g, [double]$x, [double]$y, [double]$w, [double]$h, [double]$r, [string]$c1, [string]$c2, [double]$angle, [string[]]$stops = @(), [double[]]$positions = @()) {
    $p = RoundPath $x $y $w $h $r
    $rect = New-Object System.Drawing.RectangleF($x, $y, $w, $h)
    $b = MakeGrad $rect $c1 $c2 $angle $stops $positions
    $g.FillPath($b, $p); $b.Dispose(); $p.Dispose()
}
function StrokeRound($g, [double]$x, [double]$y, [double]$w, [double]$h, [double]$r, [string]$color, [double]$width, [int]$alpha = 255) {
    $p = RoundPath $x $y $w $h $r
    $pen = if ($alpha -lt 255) { PenA $alpha $color $width } else { Pen $color $width }
    $g.DrawPath($pen, $p); $pen.Dispose(); $p.Dispose()
}
function FillCircleGrad($g, [double]$cx, [double]$cy, [double]$r, [string]$c1, [string]$c2, [double]$angle, [string[]]$stops = @(), [double[]]$positions = @()) {
    $rect = New-Object System.Drawing.RectangleF([single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]($r * 2))
    $b = MakeGrad $rect $c1 $c2 $angle $stops $positions
    $g.FillEllipse($b, [single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]($r * 2))
    $b.Dispose()
}
function Circle($g, [double]$cx, [double]$cy, [double]$r, [string]$fill, [string]$stroke = '', [double]$sw = 2) {
    if ($fill) {
        $b = Brush $fill
        $g.FillEllipse($b, [single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]($r * 2))
        $b.Dispose()
    }
    if ($stroke) {
        $p = Pen $stroke $sw
        $g.DrawEllipse($p, [single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]($r * 2))
        $p.Dispose()
    }
}
function CircleA($g, [double]$cx, [double]$cy, [double]$r, [int]$alpha, [string]$fill) {
    $b = BrushA $alpha $fill
    $g.FillEllipse($b, [single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]($r * 2))
    $b.Dispose()
}
function Arc($g, [double]$cx, [double]$cy, [double]$r, [double]$start, [double]$sweep, [string]$color, [double]$w, [int]$alpha = 255) {
    $p = if ($alpha -lt 255) { PenA $alpha $color $w } else { Pen $color $w }
    $p.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $p.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $g.DrawArc($p, [single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]($r * 2), [single]$start, [single]$sweep)
    $p.Dispose()
}
function Line($g, [double]$x1, [double]$y1, [double]$x2, [double]$y2, [string]$color, [double]$w, [int]$alpha = 255) {
    $p = if ($alpha -lt 255) { PenA $alpha $color $w } else { Pen $color $w }
    $p.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $p.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $g.DrawLine($p, [single]$x1, [single]$y1, [single]$x2, [single]$y2)
    $p.Dispose()
}
function Poly($g, [System.Drawing.PointF[]]$pts, [string]$fill) {
    $b = Brush $fill
    $g.FillPolygon($b, $pts)
    $b.Dispose()
}
function Dot($g, [double]$cx, [double]$cy, [double]$r, [string]$color) {
    $b = Brush $color
    $g.FillEllipse($b, [single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]($r * 2))
    $b.Dispose()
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

# BMW A17 Havanna Metallic accent palette (deep brown base, bronze highlight).
$havDark = '#3A2A20'
$havDeep = '#5A4030'
$havMid  = '#8A6444'
$havLight = '#C79A63'
$havHi   = '#E7C08A'
$ivory   = '#F2E4D0'
$night0  = '#0B1116'
$night1  = '#1E2A33'
$amber   = '#E8A94F'

# ---------------------------------------------------------------------------
# 55001: application entry icon, native 63x54, dark glass squircle with Havanna rim.
# ---------------------------------------------------------------------------
function Write-EntryIcon([string]$file) {
    $w = 63; $h = 54
    $bmp = New-Object System.Drawing.Bitmap($w, $h, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-G $bmp

    FillRoundGrad $g 2.5 2.5 58 49 12.5 $havHi $havDark 45 @($havHi, $havMid, $havDark) @(0.0, 0.45, 1.0)
    FillRoundGrad $g 5.75 5.75 51.5 42.5 9.6 '#1D2932' '#0A1015' 90
    StrokeRound $g 6.15 6.15 50.7 41.7 9.2 $havLight 0.85 95
    # Subtle top sheen inside the glass.
    Arc $g 31.5 27.0 23.5 202 136 '#F2E4D0' 0.9 55

    $cx = 31.5; $cy = 28.4
    # Radar reach arcs above the optic.
    Arc $g $cx $cy 18.2 204 132 $havLight 1.65 235
    Arc $g $cx $cy 13.6 214 112 $havHi 1.45 245
    # Central optic / lens.
    FillCircleGrad $g $cx $cy 7.6 $havDeep $havDark 90
    Circle $g $cx $cy 7.6 '' $havHi 1.45
    Circle $g $cx $cy 4.5 '#0C1319' $havMid 1.0
    CircleA $g ($cx - 1.9) ($cy - 2.0) 1.35 235 $ivory
    # Downward road pointer.
    Poly $g @(
        (New-Object System.Drawing.PointF(($cx - 3.1), ($cy + 11.4))),
        (New-Object System.Drawing.PointF(($cx + 3.1), ($cy + 11.4))),
        (New-Object System.Drawing.PointF($cx, ($cy + 16.2)))
    ) $havLight
    CircleA $g ($cx - 3.7) ($cy + 11.6) 0.9 160 $ivory
    CircleA $g ($cx + 3.7) ($cy + 11.6) 0.9 160 $ivory

    $g.Dispose()
    $bmp.Save((Join-Path $out $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

# ---------------------------------------------------------------------------
# 55030..55037: 96x96 status badges, Havanna metallic rim + semantic glyph.
# ---------------------------------------------------------------------------
function Write-Badge([string]$file, [string]$kind, [string]$accent) {
    $size = 96; $c = 48.0
    $bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-G $bmp

    # Soft drop shadow.
    CircleA $g 48 49.4 44.6 55 '#000000'
    # Metallic Havanna rim (3-stop bevel gradient).
    FillCircleGrad $g $c $c 45.5 $havHi $havDark 45 @($havHi, $havMid, $havDark) @(0.0, 0.45, 1.0)
    # Dark glass face.
    FillCircleGrad $g $c $c 41.4 $night1 '#0B1116' 90
    Circle $g $c $c 41.4 '' '#070C10' 1.0
    # Rim highlight along the upper-left edge.
    Arc $g $c $c 43.5 205 62 $ivory 1.0 120
    Arc $g $c $c 40.0 215 50 $ivory 0.8 42
    # Semantic accent ring with soft glow.
    $ring = if ($kind -eq 'normal') { $havLight } else { $accent }
    $p = PenA 34 $ring 4.4
    $g.DrawEllipse($p, [single]($c - 34.3), [single]($c - 34.3), [single]68.6, [single]68.6); $p.Dispose()
    $p = Pen $ring 1.65
    $g.DrawEllipse($p, [single]($c - 34.3), [single]($c - 34.3), [single]68.6, [single]68.6); $p.Dispose()

    switch ($kind) {
        'search' {
            # Compass ring and navigation needle.
            Circle $g $c $c 23.5 '' '#72B2F0' 2.2
            Poly $g @(
                (New-Object System.Drawing.PointF(48, 28.5)),
                (New-Object System.Drawing.PointF(55.0, 52.0)),
                (New-Object System.Drawing.PointF(48, 47.0)),
                (New-Object System.Drawing.PointF(41.0, 52.0))
            ) '#8AC6FF'
            Poly $g @(
                (New-Object System.Drawing.PointF(48, 28.5)),
                (New-Object System.Drawing.PointF(55.0, 52.0)),
                (New-Object System.Drawing.PointF(48, 47.0))
            ) '#5B9BDD'
            Dot $g 48 52.5 2.0 '#D9ECFF'
        }
        'lost' {
            Circle $g $c $c 23.5 '' '#ED7B7B' 2.6
            Dot $g 48 48 3.1 '#F08A8A'
            # Break the orbit cleanly around the slash.
            Line $g 32.0 64.0 64.0 32.0 '#0C1318' 6.4
            Line $g 32.0 64.0 64.0 32.0 '#F48B8B' 4.0
            # Broken signal ticks on the lower arc.
            Arc $g $c $c 29.2 38 22 '#ED7B7B' 1.8
            Arc $g $c $c 29.2 120 22 '#ED7B7B' 1.8
        }
        'base' {
            FillRoundGrad $g 26 27 30 24 4 '#21473A' '#173328' 90
            StrokeRound $g 26 27 30 24 4 '#5CBD8E' 1.9
            FillRoundGrad $g 37 35 32 27 4 '#2A5B49' '#1E4437' 90
            StrokeRound $g 37 35 32 27 4 '#7BE0AD' 2.1
            Line $g 46.0 49.5 52.5 56.0 '#9AF0C2' 3.6
            Line $g 52.5 56.0 64.5 41.5 '#9AF0C2' 3.6
        }
        'missing' {
            FillRoundGrad $g 26 27 30 24 4 '#3A2D1D' '#2A2116' 90
            StrokeRound $g 26 27 30 24 4 '#D59B47' 1.9
            FillRoundGrad $g 37 35 32 27 4 '#4A3922' '#35291A' 90
            StrokeRound $g 37 35 32 27 4 '#ECB45F' 2.1
            Line $g 46.0 49.0 60.0 49.0 '#F4C985' 3.4
        }
        'unknown' {
            FillRoundGrad $g 26 27 30 24 4 '#27343F' '#1C2730' 90
            StrokeRound $g 26 27 30 24 4 '#8196A9' 1.9
            FillRoundGrad $g 37 35 32 27 4 '#2F3E4C' '#232F3A' 90
            StrokeRound $g 37 35 32 27 4 '#A9BACB' 2.1
            $p = New-Object System.Drawing.Drawing2D.GraphicsPath
            $p.AddBezier([single]46.4, [single]43.6, [single]47.4, [single]38.8, [single]53.0, [single]37.6, [single]57.3, [single]40.8)
            $p.AddBezier([single]57.3, [single]40.8, [single]59.5, [single]43.0, [single]58.2, [single]45.8, [single]55.2, [single]47.3)
            $p.AddBezier([single]55.2, [single]47.3, [single]53.5, [single]48.2, [single]53.0, [single]49.4, [single]53.0, [single]50.8)
            $pen = Pen '#BCCBD9' 2.5
            $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
            $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
            $g.DrawPath($pen, $p)
            $pen.Dispose(); $p.Dispose()
            Dot $g 53.0 56.1 1.7 '#BCCBD9'
        }
        'disabled' {
            # Bell silhouette with dark glass fill and muted slate stroke.
            $p = New-Object System.Drawing.Drawing2D.GraphicsPath
            $p.AddLine([single]32.0, [single]55.0, [single]36.0, [single]47.0)
            $p.AddBezier([single]36.0, [single]47.0, [single]36.0, [single]37.5, [single]41.0, [single]31.5, [single]48.0, [single]30.0)
            $p.AddBezier([single]48.0, [single]30.0, [single]55.0, [single]31.5, [single]60.0, [single]37.5, [single]60.0, [single]47.0)
            $p.AddLine([single]60.0, [single]47.0, [single]64.0, [single]55.0)
            $p.CloseFigure()
            $fill = Brush '#25313C'
            $g.FillPath($fill, $p); $fill.Dispose()
            $pen = Pen '#A6B7C7' 2.4
            $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
            $g.DrawPath($pen, $p); $pen.Dispose(); $p.Dispose()
            Line $g 30.0 55.0 66.0 55.0 '#A6B7C7' 2.4
            Circle $g 48.0 27.5 2.7 '#A6B7C7'
            Circle $g 48.0 59.6 2.7 '#A6B7C7'
            Line $g 68.5 28.5 27.5 67.5 '#0B1116' 6.2
            Line $g 68.5 28.5 27.5 67.5 '#C4D1DD' 3.8
        }
        'warning' {
            $pts = @(
                (New-Object System.Drawing.PointF(48, 21.5)),
                (New-Object System.Drawing.PointF(79.5, 71.5)),
                (New-Object System.Drawing.PointF(16.5, 71.5))
            )
            $fill = Brush '#3E2023'
            $g.FillPolygon($fill, $pts); $fill.Dispose()
            $pen = Pen '#EE7A7A' 3.1
            $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
            $g.DrawPolygon($pen, $pts); $pen.Dispose()
            Line $g 48.0 34.0 48.0 54.5 '#F58E8E' 4.2
            Dot $g 48.0 63.3 2.6 '#F58E8E'
        }
        'normal' {
            $p = New-Object System.Drawing.Drawing2D.GraphicsPath
            $p.AddLine([single]48.0, [single]23.0, [single]67.0, [single]29.4)
            $p.AddBezier([single]67.0, [single]29.4, [single]67.0, [single]45.5, [single]63.2, [single]58.5, [single]48.0, [single]72.0)
            $p.AddBezier([single]48.0, [single]72.0, [single]32.8, [single]58.5, [single]29.0, [single]45.5, [single]29.0, [single]29.4)
            $p.CloseFigure()
            $fill = Brush '#37281D'
            $g.FillPath($fill, $p); $fill.Dispose()
            $pen = Pen '#E0B885' 2.8
            $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
            $g.DrawPath($pen, $p); $pen.Dispose(); $p.Dispose()
            Line $g 38.2 48.4 45.2 55.2 $ivory 3.7
            Line $g 45.2 55.2 59.2 39.2 $ivory 3.7
        }
    }

    $g.Dispose()
    $bmp.Save((Join-Path $out $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

# ---------------------------------------------------------------------------
# 55040..55043: radar background, selection ring and caption plaques.
# ---------------------------------------------------------------------------
function LabelPill($g, [string]$text, [double]$cx, [double]$y, [string]$fg, [string]$bg, [double]$size) {
    $font = Font $size $true
    $w = $g.MeasureString($text, $font).Width + 17
    $font.Dispose()
    $x = $cx - $w / 2
    FillRoundGrad $g $x ($y - 10) $w 21 10.5 '#2A221C' '#161C20' 90
    StrokeRound $g $x ($y - 10) $w 21 10.5 '#6F533A' 0.9 230
    Txt $g $text $size $true $fg ($x + 1) ($y - 10) ($w - 2) 21 'Center' 'Center'
}
function Semicircle($g, [double]$cx, [double]$cy, [double]$r, [string]$c1, [string]$c2) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $p.AddArc([single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]($r * 2), 180, 180)
    $p.AddLine([single]($cx - $r), [single]$cy, [single]($cx + $r), [single]$cy)
    $p.CloseFigure()
    $rect = New-Object System.Drawing.RectangleF([single]($cx - $r), [single]($cy - $r), [single]($r * 2), [single]$r)
    $b = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect, (C $c1), (C $c2), [single]90)
    $g.FillPath($b, $p)
    $b.Dispose(); $p.Dispose()
}
function Write-RadarBackground([string]$file) {
    $w = 638; $h = 452
    $bmp = New-Object System.Drawing.Bitmap($w, $h, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-G $bmp
    $cx = 319.0; $cy = 394.0; $R = 280.0
    $r300 = $R * 0.30; $r500 = $R * 0.50; $r1000 = $R
    Semicircle $g $cx $cy $r1000 '#151B20' '#0B1115'
    Semicircle $g $cx $cy $r500 '#1B242B' '#11181D'
    Semicircle $g $cx $cy $r300 '#212C34' '#161E24'
    Arc $g $cx $cy $r300 180 180 '#6B5039' 1.15 220
    Arc $g $cx $cy $r500 180 180 '#806144' 1.25 230
    Arc $g $cx $cy $r1000 180 180 $havLight 1.75 235
    $basePen = Pen '#4A392B' 1.35
    $g.DrawLine($basePen, [single]($cx - $R), [single]$cy, [single]($cx + $R), [single]$cy)
    $basePen.Dispose()

    $guide = PenA 72 '#7B634D' 1.0
    $guide.DashStyle = [System.Drawing.Drawing2D.DashStyle]::Dash
    foreach ($ang in -45, 45) {
        $rad = $ang * [Math]::PI / 180.0
        $g.DrawLine($guide, [single]($cx + 22 * [Math]::Sin($rad)), [single]($cy - 22 * [Math]::Cos($rad)),
            [single]($cx + $r1000 * [Math]::Sin($rad)), [single]($cy - $r1000 * [Math]::Cos($rad)))
    }
    $guide.Dispose()

    # Heading arrow.
    $arrowTop = $cy - $R + 18
    Line $g $cx ($cy - 22) $cx ($arrowTop + 8) $havHi 2.0 225
    Poly $g @(
        (New-Object System.Drawing.PointF($cx, ($arrowTop - 2))),
        (New-Object System.Drawing.PointF(($cx - 7), ($arrowTop + 11))),
        (New-Object System.Drawing.PointF(($cx + 7), ($arrowTop + 11)))
    ) $havHi

    $metre = [string][char]0x043C
    LabelPill $g ("300 " + $metre) ($cx + $r300 * [Math]::Sin(34 * [Math]::PI / 180)) ($cy - $r300 * [Math]::Cos(34 * [Math]::PI / 180)) '#E4C291' '#1D211F' 11.5
    LabelPill $g ("500 " + $metre) ($cx - $r500 * [Math]::Sin(24 * [Math]::PI / 180)) ($cy - $r500 * [Math]::Cos(24 * [Math]::PI / 180)) '#E9CBA0' '#1D211F' 11.5
    LabelPill $g ("1000 " + $metre) ($cx + $r1000 * [Math]::Sin(32 * [Math]::PI / 180)) ($cy - $r1000 * [Math]::Cos(32 * [Math]::PI / 180)) '#F4DFBF' '#262019' 12

    # Car at the base centre, heading straight up.
    Dot $g $cx $cy 21 '#111A20'
    $carRing = Pen $havLight 2.2
    $g.DrawEllipse($carRing, [single]($cx - 21), [single]($cy - 21), [single]42, [single]42); $carRing.Dispose()
    FillRoundGrad $g ($cx - 7) ($cy - 14) 14 27 5 '#F6E9D8' '#D8C2A5' 90
    FillRound $g ($cx - 5) ($cy - 9) 10 6 2 '#4A3A2E'
    FillRound $g ($cx - 4) ($cy + 5) 8 4 2 '#4A3A2E'
    Dot $g ($cx - 9) ($cy - 9) 2.2 '#B99A79'
    Dot $g ($cx + 9) ($cy - 9) 2.2 '#B99A79'
    Dot $g ($cx - 9) ($cy + 8) 2.2 '#B99A79'
    Dot $g ($cx + 9) ($cy + 8) 2.2 '#B99A79'

    $g.Dispose()
    $bmp.Save((Join-Path $out $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}
function Write-SelectionRing([string]$file) {
    $size = 64
    $bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-G $bmp
    $c = 32.0
    # Soft Havanna glow outside the camera marker.
    $glow = PenA 78 $havLight 4.2
    $g.DrawEllipse($glow, [single]($c - 27.3), [single]($c - 27.3), [single]54.6, [single]54.6); $glow.Dispose()
    # Metallic outer ring and fine ivory inner ring (kept at the icon edge).
    $outer = Pen $havHi 1.9
    $g.DrawEllipse($outer, [single]($c - 26.1), [single]($c - 26.1), [single]52.2, [single]52.2); $outer.Dispose()
    $inner = PenA 225 $ivory 1.0
    $g.DrawEllipse($inner, [single]($c - 23.5), [single]($c - 23.5), [single]47.0, [single]47.0); $inner.Dispose()
    # Four cardinal ticks outside the ring.
    foreach ($ang in 0, 90, 180, 270) {
        $rad = $ang * [Math]::PI / 180.0
        Line $g ($c + 26.8 * [Math]::Cos($rad)) ($c + 26.8 * [Math]::Sin($rad)) ($c + 30.4 * [Math]::Cos($rad)) ($c + 30.4 * [Math]::Sin($rad)) $havHi 2.2
    }
    $g.Dispose()
    $bmp.Save((Join-Path $out $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}
function Write-CaptionBadge([string]$file, [int]$pillW, [string]$accent) {
    $bw = 190; $bh = 49
    $bmp = New-Object System.Drawing.Bitmap($bw, $bh, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-G $bmp
    $px = ($bw - $pillW) / 2.0
    $py = 4.0; $ph = 41.0; $radius = 20.5
    FillRoundGrad $g $px $py $pillW $ph $radius '#1C2630' '#0D1318' 90
    StrokeRound $g $px $py $pillW $ph $radius $havMid 1.25 235
    # Subtle upper glass highlight.
    $p = RoundPath $px $py $pillW $ph $radius
    $pen = PenA 68 $ivory 0.9
    $g.DrawPath($pen, $p); $pen.Dispose(); $p.Dispose()
    # Accent bar at the left edge of the plaque.
    FillRoundGrad $g ($px + 6.5) ($py + 12) 3.5 17 1.75 $accent '#8A6444' 90
    $g.Dispose()
    $bmp.Save((Join-Path $out $file), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

$outFull = $out
if (-not (Test-Path $outFull)) { New-Item -ItemType Directory -Path $outFull | Out-Null }

Write-EntryIcon '55001.png'
Write-Badge '55030.png' 'search'   '#72B2F0'
Write-Badge '55031.png' 'lost'     '#ED7B7B'
Write-Badge '55032.png' 'base'     '#71D3A2'
Write-Badge '55033.png' 'disabled' '#A7B4C2'
Write-Badge '55034.png' 'warning'  '#F07B7B'
Write-Badge '55035.png' 'normal'   '#D9AE78'
Write-Badge '55036.png' 'missing'  '#F0B45C'
Write-Badge '55037.png' 'unknown'  '#A7B9CA'
Write-RadarBackground '55040.png'
Write-SelectionRing '55041.png'
Write-CaptionBadge '55042.png' 122 $havLight
Write-CaptionBadge '55043.png' 186 $amber

Write-Output (Join-Path $outFull '55001.png')
Write-Output (Join-Path $outFull '55030.png .. 55037.png')
Write-Output (Join-Path $outFull '55040.png')
Write-Output (Join-Path $outFull '55041.png')
Write-Output (Join-Path $outFull '55042.png .. 55043.png')
