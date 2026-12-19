# Capture one photo per LED state at a locked exposure.
#   calcap.ps1 -OutDir <dir> -States <csv: name,mask,rgb> [-Exposure -8] [-Frames 2] [-Camera FHD]
# Needs the calibration build running on the board (..\build.ps1 -Cal -Flash).
# Each state is written to it over SWD, then photographed.
#   mask: bit i lights tentacle LED U13+i (4 = U15, 8 = U16, 16 = U17)
#   rgb:  0xBBGGRR, raw PWM values, no trim
param([string]$OutDir, [string]$States, [int]$Exposure = -8, [int]$Frames = 2, [int]$SettleMs = 300, [string]$Camera = 'FHD')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime

$ide = Get-ChildItem 'C:\ST' -Directory -Filter 'STM32CubeIDE_*' | Sort-Object Name | Select-Object -Last 1
$plugins = Join-Path $ide.FullName 'STM32CubeIDE\plugins'
$cli = (Get-ChildItem $plugins -Directory -Filter '*cubeprogrammer*' | Select-Object -Last 1).FullName + '\tools\bin\STM32_Programmer_CLI.exe'
$nm  = (Get-ChildItem $plugins -Directory -Filter '*gnu-tools-for-stm32*' | Select-Object -Last 1).FullName + '\tools\bin\arm-none-eabi-nm.exe'

# The SWD addresses of cal_mask and cal_rgb come from the calibration build.
$elf = Join-Path $PSScriptRoot '..\build\led_cal.elf'
if (-not (Test-Path $elf)) { throw "No calibration build. Run ..\build.ps1 -Cal -Flash first." }
$syms = & $nm $elf
$ADDR_MASK = '0x' + (($syms | Select-String ' cal_mask$').Line -split ' ')[0]
$ADDR_RGB  = '0x' + (($syms | Select-String ' cal_rgb$').Line -split ' ')[0]
if ($ADDR_MASK -eq '0x' -or $ADDR_RGB -eq '0x') { throw "cal_mask / cal_rgb not found in $elf" }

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
if (-not $dev) { throw "No camera matching '$Camera'. Found: $(($devs | ForEach-Object Name) -join ', ')" }
$set = New-Object Windows.Media.Capture.MediaCaptureInitializationSettings
$set.VideoDeviceId = $dev.Id; $set.StreamingCaptureMode = 'Video'
$cap = New-Object Windows.Media.Capture.MediaCapture
WA ($cap.InitializeAsync($set))
$v = $cap.VideoDeviceController
if (-not $v.Exposure.TrySetAuto($false))      { throw 'Cannot turn off auto exposure' }
if (-not $v.Exposure.TrySetValue($Exposure))  { throw "Cannot set exposure $Exposure" }
[void]$v.WhiteBalance.TrySetAuto($false); [void]$v.WhiteBalance.TrySetValue(4600)
$e = 0; [void]$v.Exposure.TryGetValue([ref]$e); "Exposure locked at $e (2^$e s)"

New-Item -ItemType Directory -Force $OutDir | Out-Null
$folder = WO ([Windows.Storage.StorageFolder]::GetFolderFromPathAsync((Resolve-Path $OutDir).Path)) ([Windows.Storage.StorageFolder])
$jpeg = [Windows.Media.MediaProperties.ImageEncodingProperties]::CreateJpeg()
function Snap($name) {
    $f = WO ($folder.CreateFileAsync($name, [Windows.Storage.CreationCollisionOption]::ReplaceExisting)) ([Windows.Storage.StorageFile])
    WA ($cap.CapturePhotoToStorageFileAsync($jpeg, $f))
}
Snap 'warmup.jpg'; Start-Sleep -Milliseconds 1000

foreach ($line in (Get-Content $States)) {
    if (-not $line.Trim() -or $line.StartsWith('#')) { continue }
    $name, $mask, $rgb = $line.Split(',') | ForEach-Object { $_.Trim() }
    $out = & $cli -c port=SWD mode=HOTPLUG -w32 $ADDR_MASK $mask -w32 $ADDR_RGB $rgb 2>&1
    if ($LASTEXITCODE) { throw "SWD write failed for $name`n$out" }
    Start-Sleep -Milliseconds $SettleMs
    for ($k = 1; $k -le $Frames; $k++) { Snap ("{0}_{1}.jpg" -f $name, $k) }
    "captured $name"
}
& $cli -c port=SWD mode=HOTPLUG -w32 $ADDR_MASK 0 | Out-Null
$cap.Dispose()
Remove-Item (Join-Path $OutDir 'warmup.jpg') -ErrorAction SilentlyContinue
