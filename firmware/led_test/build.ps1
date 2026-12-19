# Build the LED test with the GCC bundled in STM32CubeIDE, and flash it with -Flash.
#   .\build.ps1              build only
#   .\build.ps1 -Flash       build, then program over the ST-Link (SWD) and reset
#   .\build.ps1 -Cal -Flash  calibration build: tentacle colour set over SWD
param([switch]$Flash, [switch]$Cal)
$ErrorActionPreference = 'Stop'

$ide = Get-ChildItem 'C:\ST' -Directory -Filter 'STM32CubeIDE_*' | Sort-Object Name | Select-Object -Last 1
if (-not $ide) { throw 'STM32CubeIDE not found under C:\ST' }
$plugins = Join-Path $ide.FullName 'STM32CubeIDE\plugins'
$gccBin  = (Get-ChildItem $plugins -Directory -Filter '*gnu-tools-for-stm32*' | Select-Object -Last 1).FullName + '\tools\bin'
$progCli = (Get-ChildItem $plugins -Directory -Filter '*cubeprogrammer*' | Select-Object -Last 1).FullName + '\tools\bin\STM32_Programmer_CLI.exe'

$gcc  = Join-Path $gccBin 'arm-none-eabi-gcc.exe'
$size = Join-Path $gccBin 'arm-none-eabi-size.exe'
$copy = Join-Path $gccBin 'arm-none-eabi-objcopy.exe'
$nm   = Join-Path $gccBin 'arm-none-eabi-nm.exe'

Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force build | Out-Null

$name = if ($Cal) { 'led_cal' } else { 'led_test' }
$flags = @('-mcpu=cortex-m0plus', '-mthumb', '-Os', '-g3', '-std=c11',
           '-Wall', '-Wextra', '-ffreestanding', '-ffunction-sections', '-fdata-sections',
           '-fno-tree-loop-distribute-patterns',
           '-nostdlib', '-T', 'stm32c071g8.ld',
           '-Wl,--gc-sections', "-Wl,-Map=build/$name.map", '-Wl,--no-warn-rwx-segments')
if ($Cal) { $flags += '-DLED_CAL' }
& $gcc @flags main.c sk6812.S -lgcc -o "build/$name.elf"
if ($LASTEXITCODE) { throw 'Build failed' }
& $copy -O binary "build/$name.elf" "build/$name.bin"
& $size "build/$name.elf"
if ($Cal) { & $nm "build/$name.elf" | Select-String ' cal_' }

if ($Flash) {
    # The board has only SWDIO/SWCLK test points (no NRST), so no hardware reset.
    & $progCli -c port=SWD -w "build/$name.elf" -v -rst
    if ($LASTEXITCODE) { throw 'Flashing failed' }
}
