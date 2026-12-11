param(
    [string]$RepositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$sourcePath = Join-Path $RepositoryRoot 'resources\icons\qgroundcontrol.png'
if (-not (Test-Path -LiteralPath $sourcePath)) {
    throw "Canonical TTGroundControl logo was not found: $sourcePath"
}

function Save-PngSize([System.Drawing.Image]$Source, [string]$Path, [int]$Size) {
    $bitmap = New-Object System.Drawing.Bitmap($Size, $Size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.Clear([System.Drawing.Color]::Transparent)
    $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $graphics.DrawImage($Source, 0, 0, $Size, $Size)
    $directory = Split-Path -Parent $Path
    if (-not (Test-Path -LiteralPath $directory)) { New-Item -ItemType Directory -Path $directory | Out-Null }
    $bitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose()
    $bitmap.Dispose()
}

function Write-PngIcon([System.Drawing.Image]$Source, [string]$Path, [int[]]$Sizes) {
    $frames = @()
    foreach ($size in $Sizes) {
        $bitmap = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $graphics.Clear([System.Drawing.Color]::Transparent)
        $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
        $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $graphics.DrawImage($Source, 0, 0, $size, $size)
        $graphics.Dispose()
        $stream = New-Object System.IO.MemoryStream
        $bitmap.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
        $frames += ,([pscustomobject]@{ Size = $size; Bytes = $stream.ToArray() })
        $stream.Dispose()
        $bitmap.Dispose()
    }

    $directory = Split-Path -Parent $Path
    if (-not (Test-Path -LiteralPath $directory)) { New-Item -ItemType Directory -Path $directory | Out-Null }
    $stream = [System.IO.File]::Open($Path, [System.IO.FileMode]::Create)
    $writer = New-Object System.IO.BinaryWriter($stream)
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$frames.Count)
    $offset = 6 + (16 * $frames.Count)
    foreach ($frame in $frames) {
        $edge = if ($frame.Size -eq 256) { [byte]0 } else { [byte]$frame.Size }
        $writer.Write($edge)
        $writer.Write($edge)
        $writer.Write([byte]0)
        $writer.Write([byte]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([uint32]$frame.Bytes.Length)
        $writer.Write([uint32]$offset)
        $offset += $frame.Bytes.Length
    }
    foreach ($frame in $frames) { $writer.Write([byte[]]$frame.Bytes) }
    $writer.Dispose()
    $stream.Dispose()
}

$logo = [System.Drawing.Image]::FromFile($sourcePath)
try {
    if ($logo.Width -ne $logo.Height) { throw 'Canonical logo must be square.' }

    # Unused legacy 512px exports are updated too, so an old brand image cannot be reused by mistake.
    foreach ($name in @('android_512x512.png', 'android_dev_512x512.png')) {
        Save-PngSize $logo (Join-Path $RepositoryRoot "resources\icons\$name") 512
    }

    Save-PngSize $logo (Join-Path $RepositoryRoot 'android\res\drawable\icon.png') 512
    $densityAssets = @(
        @{ Folder = 'drawable-ldpi'; Size = 36 },
        @{ Folder = 'drawable-mdpi'; Size = 48 },
        @{ Folder = 'drawable-hdpi'; Size = 72 },
        @{ Folder = 'drawable-xhdpi'; Size = 96 },
        @{ Folder = 'drawable-xxhdpi'; Size = 144 },
        @{ Folder = 'drawable-xxxhdpi'; Size = 192 },
        @{ Folder = 'mipmap-ldpi'; Size = 36 },
        @{ Folder = 'mipmap-mdpi'; Size = 48 },
        @{ Folder = 'mipmap-hdpi'; Size = 72 },
        @{ Folder = 'mipmap-xhdpi'; Size = 96 },
        @{ Folder = 'mipmap-xxhdpi'; Size = 144 },
        @{ Folder = 'mipmap-xxxhdpi'; Size = 192 }
    )
    foreach ($asset in $densityAssets) {
        $fileName = if ($asset.Folder.StartsWith('mipmap-')) { 'ic_launcher.png' } else { 'icon.png' }
        Save-PngSize $logo (Join-Path $RepositoryRoot "android\res\$($asset.Folder)\$fileName") $asset.Size
    }

    Write-PngIcon $logo (Join-Path $RepositoryRoot 'resources\icons\qgroundcontrol.ico') @(256, 128, 64, 48, 32, 16)
    Write-PngIcon $logo (Join-Path $RepositoryRoot 'deploy\windows\WindowsQGC.ico') @(256, 128, 64, 48, 32, 16)
}
finally {
    $logo.Dispose()
}

Write-Output 'Synchronized app icons from resources/icons/qgroundcontrol.png'
