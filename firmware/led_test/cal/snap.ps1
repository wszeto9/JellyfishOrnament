# Take JPEG stills from a webcam with the Windows MediaCapture API (Windows PowerShell 5.1).
#   snap.ps1 -OutDir <folder> [-Count 1] [-IntervalMs 1000] [-Match 'FHD']
param([string]$OutDir, [int]$Count = 1, [int]$IntervalMs = 1000, [string]$Match = 'FHD')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime

$ext = [System.WindowsRuntimeSystemExtensions].GetMethods()
$asTaskOp = $ext | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
$asTaskAct = $ext | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncAction' } | Select-Object -First 1
function Wait-Op($op, [Type]$t) { $task = $asTaskOp.MakeGenericMethod($t).Invoke($null, @($op)); $task.Wait(-1) | Out-Null; $task.Result }
function Wait-Act($a) { $task = $asTaskAct.Invoke($null, @($a)); $task.Wait(-1) | Out-Null }

[void][Windows.Devices.Enumeration.DeviceInformation, Windows.Devices.Enumeration, ContentType = WindowsRuntime]
[void][Windows.Media.Capture.MediaCapture, Windows.Media.Capture, ContentType = WindowsRuntime]
[void][Windows.Media.MediaProperties.ImageEncodingProperties, Windows.Media.MediaProperties, ContentType = WindowsRuntime]
[void][Windows.Storage.StorageFolder, Windows.Storage, ContentType = WindowsRuntime]

$devs = Wait-Op ([Windows.Devices.Enumeration.DeviceInformation]::FindAllAsync([Windows.Devices.Enumeration.DeviceClass]::VideoCapture)) ([Windows.Devices.Enumeration.DeviceInformationCollection])
$dev = $devs | Where-Object { $_.Name -match $Match } | Select-Object -First 1
if (-not $dev) { throw "No camera matching '$Match'. Found: $(($devs | ForEach-Object Name) -join ', ')" }
"Camera: $($dev.Name)"

$settings = New-Object Windows.Media.Capture.MediaCaptureInitializationSettings
$settings.VideoDeviceId = $dev.Id
$settings.StreamingCaptureMode = [Windows.Media.Capture.StreamingCaptureMode]::Video
$cap = New-Object Windows.Media.Capture.MediaCapture
Wait-Act ($cap.InitializeAsync($settings))

New-Item -ItemType Directory -Force $OutDir | Out-Null
$folder = Wait-Op ([Windows.Storage.StorageFolder]::GetFolderFromPathAsync((Resolve-Path $OutDir).Path)) ([Windows.Storage.StorageFolder])
$jpeg = [Windows.Media.MediaProperties.ImageEncodingProperties]::CreateJpeg()

# Throw-away frame so auto exposure and white balance settle.
$warm = Wait-Op ($folder.CreateFileAsync('warmup.jpg', [Windows.Storage.CreationCollisionOption]::ReplaceExisting)) ([Windows.Storage.StorageFile])
Wait-Act ($cap.CapturePhotoToStorageFileAsync($jpeg, $warm))
Start-Sleep -Milliseconds 1500

for ($i = 1; $i -le $Count; $i++) {
    $name = 'snap_{0:D2}.jpg' -f $i
    $file = Wait-Op ($folder.CreateFileAsync($name, [Windows.Storage.CreationCollisionOption]::ReplaceExisting)) ([Windows.Storage.StorageFile])
    Wait-Act ($cap.CapturePhotoToStorageFileAsync($jpeg, $file))
    "$(Get-Date -Format HH:mm:ss.fff) $($file.Path)"
    if ($i -lt $Count) { Start-Sleep -Milliseconds $IntervalMs }
}
$cap.Dispose()
Remove-Item (Join-Path $OutDir 'warmup.jpg') -ErrorAction SilentlyContinue
