Add-Type -AssemblyName System.Drawing
$chars=' 0123456789/!.-АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдежзийклмнопрстуфхцчшщъыьэюя'
$font=New-Object System.Drawing.Font('Arial',24,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
$canvas=New-Object Drawing.Bitmap(40,40)
$g=[Drawing.Graphics]::FromImage($canvas)
$g.TextRenderingHint=[Drawing.Text.TextRenderingHint]::AntiAliasGridFit
$out=New-Object Text.StringBuilder
[void]$out.AppendLine('static const struct Glyph { unsigned code,width; unsigned char mask[30][28]; } glyphs[]={')
foreach($ch in $chars.ToCharArray()){
 $g.Clear([Drawing.Color]::Black)
 $g.DrawString([string]$ch,$font,[Drawing.Brushes]::White,0,0,[Drawing.StringFormat]::GenericTypographic)
 $width=if($ch -eq ' '){7}else{[Math]::Min(28,[Math]::Ceiling($g.MeasureString([string]$ch,$font,40,[Drawing.StringFormat]::GenericTypographic).Width))}
 [void]$out.AppendLine('{'+[int]$ch+','+$width+',{')
 for($y=0;$y -lt 30;$y++){
  $row=for($x=0;$x -lt $width;$x++){ $canvas.GetPixel($x,$y).R }
  [void]$out.AppendLine('{'+($row -join ',')+'},')
 }
 [void]$out.AppendLine('}},')
}
[void]$out.AppendLine('};')
[IO.File]::WriteAllText((Join-Path $PWD 'daemon/glyphs.inc'),$out.ToString(),[Text.Encoding]::ASCII)
$g.Dispose()
$canvas.Dispose()
$font.Dispose()
