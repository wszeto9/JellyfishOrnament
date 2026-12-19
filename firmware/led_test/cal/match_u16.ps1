# Find U16's trim so its light is halfway between U15 and U17 at full brightness.
#
#   .\match_u16.ps1 [-Flash] [-OutDir <dir>] [-Frames 2]
#
# Method (camera-independent, see README.md): photograph U15 + U17 both at 255,
# then U14 + U16 together at a range of levels. Same part pairs, same spacing,
# so when the two photos hold the same light, U14 and U16 are each at the
# average of U15 and U17. Light adds, so no camera linearity is assumed beyond
# "same picture = same light".
#
# -Flash builds and flashes the calibration firmware first (..\build.ps1 -Cal -Flash).
# -Analyze <dir> re-runs only the analysis on photos from an earlier run.
# Afterwards, put the printed row into tent_trim in main.c and run ..\build.ps1 -Flash.
param([switch]$Flash, [string]$OutDir, [string]$Analyze, [int[]]$Roi, [int]$Frames = 2, [int[]]$Levels = @(128, 144, 160, 176, 192, 208, 224))
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
if ($Analyze) { $OutDir = $Analyze }
if (-not $OutDir) { $OutDir = Join-Path $here ('runs\match_' + (Get-Date -Format 'yyyyMMdd_HHmmss')) }

$chans = [ordered]@{ r = 0; g = 8; b = 16 }   # bit shift of each colour in 0xBBGGRR

if (-not $Analyze) {
if ($Flash) { & (Join-Path $here '..\build.ps1') -Cal -Flash }

# States: dark, A (U15 + U17 at 255) and B (U14 + U16 at each level) per channel, dark again.
$lines = @('dark,0,0')
foreach ($c in $chans.Keys) {
    $lines += ('A_{0},20,0x{1:X6}' -f $c, (255 -shl $chans[$c]))
    foreach ($v in $Levels) { $lines += ('B_{0}_{1:D3},10,0x{2:X6}' -f $c, $v, ($v -shl $chans[$c])) }
}
$lines += 'dark2,0,0'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$states = Join-Path $OutDir 'states.csv'
$lines | Set-Content -Encoding ascii $states

& (Join-Path $here 'calcap.ps1') -OutDir $OutDir -States $states -Frames $Frames | Out-Host
}

# Load the measuring code, then find the LEDs: a box around the green A frame's
# green light (green only, so other lights in the room, such as a charger's
# blue LED, are not picked up). Override with -Roi x,y,w,h if it lands wrong.
& (Join-Path $here 'blob.ps1') -Images @()
$dark = Join-Path $OutDir 'dark_1.jpg'
if ($Roi) {
    $x0, $y0, $w, $h = $Roi
} else {
    $c0 = [Blob]::CentroidChannel((Join-Path $OutDir 'A_g_1.jpg'), $dark, 1, 20)
    $x0 = [Math]::Max(0, [int]$c0[0] - 280); $y0 = [Math]::Max(0, [int]$c0[1] - 180)
    $w = [Math]::Min(560, 1920 - $x0); $h = [Math]::Min(360, 1080 - $y0)
    'LEDs found around ({0:N0}, {1:N0})' -f $c0[0], $c0[1]
}
'Measuring box {0},{1} {2}x{3}' -f $x0, $y0, $w, $h

$drift = [Blob]::Measure((Join-Path $OutDir 'dark2_1.jpg'), $dark, $x0, $y0, $w, $h)
'Dark drift over the run: R {0:N2} G {1:N2} B {2:N2} (should be near 0)' -f $drift[0], $drift[1], $drift[2]

function Light($name, $ci) {
    $vals = for ($f = 1; $f -le $Frames; $f++) {
        $m = [Blob]::Measure((Join-Path $OutDir ('{0}_{1}.jpg' -f $name, $f)), $dark, $x0, $y0, $w, $h)
        if ($m[3] -gt 0) { Write-Warning "$name frame $f has $($m[3]) clipped pixels: add paper layers" }
        $m[$ci]
    }
    ($vals | Measure-Object -Average).Average
}

$trim = @()
$ci = 0
foreach ($c in $chans.Keys) {
    $a = Light "A_$c" $ci
    $pts = foreach ($v in $Levels) { [pscustomobject]@{ v = $v; s = (Light ('B_{0}_{1:D3}' -f $c, $v) $ci) } }
    "== $c : U15 + U17 at 255 = {0:N2}" -f $a
    $pts | ForEach-Object { '   U14 + U16 at {0,3} = {1:N2}' -f $_.v, $_.s }
    # Fit s = k * v^p through all B points (least squares in log-log), so one noisy
    # frame pair does not decide the answer, then solve for s = A.
    $use = @($pts | Where-Object { $_.s -gt 0 })
    if ($use.Count -lt 3) { throw "$c : too few usable B points" }
    $n = $use.Count; $sx = 0; $sy = 0; $sxx = 0; $sxy = 0
    foreach ($p in $use) { $x = [Math]::Log($p.v); $y = [Math]::Log($p.s); $sx += $x; $sy += $y; $sxx += $x * $x; $sxy += $x * $y }
    $slope = ($n * $sxy - $sx * $sy) / ($n * $sxx - $sx * $sx); $icpt = ($sy - $slope * $sx) / $n
    $match = [Math]::Exp(([Math]::Log($a) - $icpt) / $slope)
    $rms = [Math]::Sqrt((($use | ForEach-Object { [Math]::Pow([Math]::Log($_.s) - ($icpt + $slope * [Math]::Log($_.v)), 2) }) | Measure-Object -Sum).Sum / $n)
    '   fit: light ~ level^{0:N2}, scatter {1:P0}; match at {2:N1}' -f $slope, $rms, $match
    if ($match -lt $Levels[0] -or $match -gt $Levels[-1]) { Write-Warning "$c : match is outside $($Levels[0])-$($Levels[-1]); widen -Levels and rerun" }
    if ($match -gt 255) { $match = 255 }
    $trim += [int][Math]::Round($match)
    $ci++
}
''
'Put this in tent_trim in main.c:'
'    {{ {0}, {1}, {2} }},  /* U16: midpoint of U15 and U17 */' -f $trim[0], $trim[1], $trim[2]
"Photos: $OutDir"
