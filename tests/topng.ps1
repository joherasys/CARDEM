# Converts the test screenshots in build\ from BMP to PNG.
Add-Type -A System.Drawing
Get-ChildItem "$PSScriptRoot\..\build\*.bmp" | ForEach-Object {
  $i = [Drawing.Image]::FromFile($_.FullName)
  $i.Save(($_.FullName -replace 'bmp$', 'png'), [Drawing.Imaging.ImageFormat]::Png); $i.Dispose(); Remove-Item $_.FullName }
