# Photograph the ornament at low drive levels, through the jellyfish firmware's
# serial commands (no ST-Link needed), at several locked exposures.
#   lowlevel.ps1 -OutDir <dir> -States <csv: name,RRGGBB> [-U17] [-Port COM3] [-Exposures -8,-6,-4]
# Each state lights the 12 SK6812-EC20s (U5-U16) with that raw colour, or with -U17
# only the SK6805-EC14 at the tip. Lay white paper over the ornament: seen directly,
# the LEDs clip even at level 2. BRIGHT is set to 255 so the raw colour is what the
# LEDs get. It is put back afterwards.
param([string]$OutDir, [string]$States, [switch]$U17, [string]$Port = 'COM3', [int[]]$Exposures = @(-8, -6, -4), [int]$SettleMs = 250, [string]$Camera = 'FHD')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime

$sp = New-Object System.IO.Ports.SerialPort $Port, 115200
$sp.NewLine = "`n"; $sp.ReadTimeout = 3000; $sp.DtrEnable = $true; $sp.RtsEnable = $true
$sp.Open()
function Send([string]$line) {
    $sp.WriteLine($line)
    $got = @()
    while ($true) { $l = $sp.ReadLine().Trim(); $got += $l; if ($l -like 'OK*') { return $got }; if ($l -like 'ERR*') { throw "$line -> $l" } }
}
$sp.WriteLine(''); Start-Sleep -Milliseconds 200; $sp.DiscardInBuffer()
$info = @(Send 'INFO')[-1]
if ($info -notlike 'OK jellyfish*') { throw "Not the jellyfish firmware: $info" }
$oldBright = ([regex]'bright=(\d+)').Match($info).Groups[1].Value
Send 'BRIGHT 255' | Out-Null
function Show([string]$rgb) {
    $frame = if ($U17) { ('000000' * 12) + $rgb } else { ($rgb * 12) + '000000' }
    Send "SHOW $frame" | Out-Null
}

$ext = [System.WindowsRuntimeSystemExtensions].GetMethods()
$op  = $ext | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
$act = $ext | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncAction' } | Select-Object -First 1
function WO($o, [Type]$t) { $k = $op.MakeGenericMethod($t).Invoke($null, @($o)); $k.Wait(-1) | Out-Null; $k.Result }
function WA($a) { $k = $act.Invoke($null, @($a)); $k.Wait(-1) | Out-Null }
[void][Windows.Devices.Enumeration.DeviceInformation, Windows.Devices.Enumeration, ContentType = WindowsRuntime]
[void][Windows.Media.Capture.MediaCapture, Windows.Media.Capture, ContentType = WindowsRuntime]
[void][Windows.Media.MediaProperties.ImageEncodingProperties, Windows.Media.MediaProperties, ContentType = WindowsRuntime]
[void][Windows.Storage.StorageFolder, Windows.Storage, ContentType = WindowsRuntime]

$devs = WO ([Windows.Devices.Enumeration.DeviceInformation]::FindAllAsync([Windows.Devices.Enumeration.DeviceClass]::VideoCapture)) ([Windows.Devices.Enumeration.DeviceInformationCollection])
$dev = $devs | Where-Object { $_.Name -match $Camera } | Select-Object -First 1
if (-not $dev) { throw "No camera matching '$Camera'" }
$set = New-Object Windows.Media.Capture.MediaCaptureInitializationSettings
$set.VideoDeviceId = $dev.Id; $set.StreamingCaptureMode = 'Video'
$cap = New-Object Windows.Media.Capture.MediaCapture
WA ($cap.InitializeAsync($set))
$v = $cap.VideoDeviceController
if (-not $v.Exposure.TrySetAuto($false)) { throw 'Cannot turn off auto exposure' }
[void]$v.WhiteBalance.TrySetAuto($false); [void]$v.WhiteBalance.TrySetValue(4600)

New-Item -ItemType Directory -Force $OutDir | Out-Null
Copy-Item $States (Join-Path $OutDir 'states.csv') -Force
$folder = WO ([Windows.Storage.StorageFolder]::GetFolderFromPathAsync((Resolve-Path $OutDir).Path)) ([Windows.Storage.StorageFolder])
$jpeg = [Windows.Media.MediaProperties.ImageEncodingProperties]::CreateJpeg()
function Snap($name) {
    $f = WO ($folder.CreateFileAsync($name, [Windows.Storage.CreationCollisionOption]::ReplaceExisting)) ([Windows.Storage.StorageFile])
    WA ($cap.CapturePhotoToStorageFileAsync($jpeg, $f))
}

$list = Get-Content $States | Where-Object { $_.Trim() -and -not $_.StartsWith('#') } | ForEach-Object { , ($_.Split(',') | ForEach-Object { $_.Trim() }) }
try {
    foreach ($e in $Exposures) {
        # Exposure 0 means automatic: each photo is brightened to suit, which is
        # useful for comparing colours at very different levels by eye.
        if ($e -eq 0) { [void]$v.Exposure.TrySetAuto($true) }
        elseif (-not $v.Exposure.TrySetValue($e)) { throw "Cannot set exposure $e" }
        Show '000000'; Start-Sleep -Milliseconds 800; Snap 'warmup.jpg'
        Snap ("e{0}_dark.jpg" -f (-$e))
        foreach ($s in $list) {
            Show $s[1]; Start-Sleep -Milliseconds $(if ($e -eq 0) { 1500 } else { $SettleMs })
            Snap ("e{0}_{1}.jpg" -f (-$e), $s[0])
        }
        "exposure $e done"
    }
} finally {
    Send "BRIGHT $oldBright" | Out-Null
    Send 'PLAY' | Out-Null
    $sp.Close(); $cap.Dispose()
    Remove-Item (Join-Path $OutDir 'warmup.jpg') -ErrorAction SilentlyContinue
}
