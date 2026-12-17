# Render seal.svg geometry (hard-coded, viewBox 48x48) to build\seal.png and build\app.ico.
# If seal.svg changes, update the shapes below.
Add-Type -AssemblyName System.Drawing
$root = Join-Path $PSScriptRoot '..'
$out = Join-Path $root 'build'
New-Item -ItemType Directory -Force $out | Out-Null

function RoundRect($x, $y, $w, $h, $r) {
    $p = New-Object Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure(); $p
}
function Render([int]$S) {
    $bmp = New-Object Drawing.Bitmap $S, $S, ([Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.Clear([Drawing.Color]::Transparent)
    $g.ScaleTransform($S / 48, $S / 48)
    $blue = New-Object Drawing.SolidBrush ([Drawing.ColorTranslator]::FromHtml('#2F88FF'))
    $pen = New-Object Drawing.Pen ([Drawing.ColorTranslator]::FromHtml('#333333')), 4
    $pen.LineJoin = 'Round'
    $p1 = RoundRect 5 35 38 9 2; $g.FillPath($blue, $p1); $g.DrawPath($pen, $p1)
    $g.DrawPath($pen, (RoundRect 5 29 38 15 2))
    $t = New-Object Drawing.Drawing2D.GraphicsPath
    $t.AddPolygon(@((New-Object Drawing.PointF 18.76, 15.66), (New-Object Drawing.PointF 29.24, 15.66), (New-Object Drawing.PointF 34, 29), (New-Object Drawing.PointF 14, 29)))
    $g.DrawPath($pen, $t)
    $p4 = RoundRect 15 4 18 10.8 5.4; $g.FillPath($blue, $p4); $g.DrawPath($pen, $p4)
    $g.Dispose(); $bmp
}
$sizes = 16, 32, 48, 64, 128, 256
$png = @{}
foreach ($s in $sizes) {
    $b = Render $s; $ms = New-Object IO.MemoryStream
    $b.Save($ms, [Drawing.Imaging.ImageFormat]::Png); $png[$s] = $ms.ToArray()
    if ($s -eq 256) { $b.Save((Join-Path $out 'seal.png'), [Drawing.Imaging.ImageFormat]::Png) }
    $b.Dispose()
}
$fs = [IO.File]::Create((Join-Path $out 'app.ico')); $bw = New-Object IO.BinaryWriter $fs
$bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$sizes.Count)
$off = 6 + 16 * $sizes.Count
foreach ($s in $sizes) {
    $dim = if ($s -ge 256) { 0 } else { $s }
    $bw.Write([byte]$dim); $bw.Write([byte]$dim); $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([uint16]1); $bw.Write([uint16]32); $bw.Write([uint32]$png[$s].Length); $bw.Write([uint32]$off)
    $off += $png[$s].Length
}
foreach ($s in $sizes) { $bw.Write($png[$s]) }
$bw.Close()
