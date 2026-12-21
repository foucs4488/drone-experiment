# Rebuild the same vector mark at the actual pixel sizes used by the shell.
# Windows PowerShell, System.Drawing. No fonts or third-party graphics required.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$sizes = @(16, 20, 24, 32, 40, 48, 64, 128, 256)
$images = @()
foreach ($size in $sizes) {
    $bitmap = [Drawing.Bitmap]::new($size, $size)
    $g = [Drawing.Graphics]::FromImage($bitmap)
    $g.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::Half
    $g.ScaleTransform($size/128.0, $size/128.0)
    $tile = [Drawing.Drawing2D.GraphicsPath]::new()
    $tile.AddArc(2,2,46,46,180,90)
    $tile.AddArc(80,2,46,46,270,90)
    $tile.AddArc(80,80,46,46,0,90)
    $tile.AddArc(2,80,46,46,90,90)
    $tile.CloseFigure()
    $base = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#101527'))
    $g.FillPath($base,$tile)
    $g.SetClip($tile)
    $band = [Drawing.Drawing2D.LinearGradientBrush]::new(
        [Drawing.Point]::new(0,0),[Drawing.Point]::new(118,90),
        [Drawing.ColorTranslator]::FromHtml('#23F1E2'),[Drawing.ColorTranslator]::FromHtml('#6154FF'))
    $violet = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#A35AFF'))
    $g.FillPolygon($band, [Drawing.Point[]]@('0,0','128,0','128,24','74,13','13,45','0,104'))
    $g.FillPolygon($violet, [Drawing.Point[]]@('66,128','128,70','128,128'))
    $g.FillPolygon($band, [Drawing.Point[]]@('0,103','32,128','92,128','102,112','62,117'))
    $g.ResetClip()
    $pen = [Drawing.Pen]::new([Drawing.Color]::White, $(if ($size -le 24) {10} else {7}))
    $g.DrawLine($pen,42,42,86,86)
    $g.DrawLine($pen,42,86,86,42)
    foreach ($x in 36,92) {
        foreach ($y in 36,92) {
            $g.FillEllipse($base,$x-14,$y-14,28,28)
            $g.DrawEllipse($pen,$x-13,$y-13,26,26)
        }
    }
    $g.FillEllipse([Drawing.Brushes]::White,50,50,28,28)
    if ($size -ge 32) { $g.FillEllipse($base,57,57,14,14) }
    $stream = [IO.MemoryStream]::new()
    $bitmap.Save($stream,[Drawing.Imaging.ImageFormat]::Png)
    $images += ,$stream.ToArray()
    foreach ($resource in @($stream,$pen,$base,$band,$violet,$tile,$g,$bitmap)) { $resource.Dispose() }
}
[IO.File]::WriteAllBytes((Join-Path $root 'packaging/linux/ouc-radar-workbench.png'), $images[-1])
$file = [IO.BinaryWriter]::new([IO.File]::Create((Join-Path $root 'packaging/windows/radar-workbench.ico')))
try {
    $file.Write([uint16]0)
    $file.Write([uint16]1)
    $file.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i = 0; $i -lt $sizes.Count; $i++) {
        $file.Write([byte]($sizes[$i] % 256))
        $file.Write([byte]($sizes[$i] % 256))
        $file.Write([uint16]0)
        $file.Write([uint16]1)
        $file.Write([uint16]32)
        $file.Write([int]$images[$i].Length)
        $file.Write([int]$offset)
        $offset += $images[$i].Length
    }
    foreach ($bytes in $images) { $file.Write([byte[]]$bytes) }
} finally { $file.Dispose() }

foreach ($direction in 'up','down') {
    $glyph = [Drawing.Bitmap]::new(30,18)
    $g = [Drawing.Graphics]::FromImage($glyph)
    $g.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $pen = [Drawing.Pen]::new([Drawing.ColorTranslator]::FromHtml('#7B91AF'),4)
    $g.DrawLines($pen, [Drawing.Point[]]@('3,3','15,15','27,3'))
    $g.Dispose()
    $pen.Dispose()
    if ($direction -eq 'up') { $glyph.RotateFlip([Drawing.RotateFlipType]::Rotate180FlipNone) }
    $glyph.Save((Join-Path $root "packaging/$direction.png"),[Drawing.Imaging.ImageFormat]::Png)
    $glyph.Dispose()
}
