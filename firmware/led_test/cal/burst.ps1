# Takes photos as fast as the webcam allows for a while, at a locked exposure,
# and logs when each was taken (ms since start) to times.csv.
#   burst.ps1 -OutDir <dir> -Seconds 90 [-Exposure -4] [-ReadyFile <path>]
# -ReadyFile is created once the camera is running, so another script can wait for it.
param([string]$OutDir, [int]$Seconds = 90, [int]$Exposure = -4, [string]$ReadyFile, [string]$Camera = 'FHD')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime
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
$set = New-Object Windows.Media.Capture.MediaCaptureInitializationSettings
$set.VideoDeviceId = $dev.Id; $set.StreamingCaptureMode = 'Video'
$cap = New-Object Windows.Media.Capture.MediaCapture
WA ($cap.InitializeAsync($set))
$v = $cap.VideoDeviceController
[void]$v.Exposure.TrySetAuto($false); if (-not $v.Exposure.TrySetValue($Exposure)) { throw "Cannot set exposure $Exposure" }
[void]$v.WhiteBalance.TrySetAuto($false); [void]$v.WhiteBalance.TrySetValue(4600)
New-Item -ItemType Directory -Force $OutDir | Out-Null
$folder = WO ([Windows.Storage.StorageFolder]::GetFolderFromPathAsync((Resolve-Path $OutDir).Path)) ([Windows.Storage.StorageFolder])
$jpeg = [Windows.Media.MediaProperties.ImageEncodingProperties]::CreateJpeg()
$f = WO ($folder.CreateFileAsync('warmup.jpg', 'ReplaceExisting')) ([Windows.Storage.StorageFile]); WA ($cap.CapturePhotoToStorageFileAsync($jpeg, $f))
$clock = [Diagnostics.Stopwatch]::StartNew()
if ($ReadyFile) { Set-Content $ReadyFile 'ready' }
$log = New-Object System.Collections.Generic.List[string]; $log.Add('name,ms')
$n = 0
while ($clock.Elapsed.TotalSeconds -lt $Seconds) {
    $name = 'f{0:D4}.jpg' -f $n
    $t = $clock.ElapsedMilliseconds
    $f = WO ($folder.CreateFileAsync($name, 'ReplaceExisting')) ([Windows.Storage.StorageFile])
    WA ($cap.CapturePhotoToStorageFileAsync($jpeg, $f))
    $log.Add("$name,$([int](($t + $clock.ElapsedMilliseconds) / 2))"); $n++
}
$log | Set-Content (Join-Path $OutDir 'times.csv')
$cap.Dispose(); Remove-Item (Join-Path $OutDir 'warmup.jpg') -ErrorAction SilentlyContinue
"$n photos in $Seconds s"
