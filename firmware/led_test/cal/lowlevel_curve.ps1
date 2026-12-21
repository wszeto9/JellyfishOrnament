# Response curve of each colour channel from a lowlevel.ps1 run: light at each
# drive level, relative to the highest level measured, for R, G and B.
# The camera's exposure steps are not exact powers of 2, so each exposure's gain
# is fitted from levels that are unclipped in two exposures, and readings are
# only used while they are well above the noise.
#   lowlevel_curve.ps1 -Dir <run folder> [-Roi x,y,w,h] [-MinSignal 20]
param([string]$Dir, [int[]]$Roi = @(520, 400, 720, 520), [double]$MinSignal = 20)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'lowlevel_analyze.ps1') -Dir $Dir -Roi $Roi | Out-Null   # loads the LowLevel type
$exps = Get-ChildItem $Dir -Filter 'e*_dark.jpg' | ForEach-Object { [int]($_.Name -replace '^e(\d+)_dark\.jpg$', '$1') } | Sort-Object -Descending
$states = Get-Content (Join-Path $Dir 'states.csv') | Where-Object { $_.Trim() -and -not $_.StartsWith('#') } | ForEach-Object { , ($_.Split(',') | ForEach-Object { $_.Trim() }) }

$curves = @{}
foreach ($ch in 'r', 'g', 'b') {
    $idx = @{ r = 0; g = 1; b = 2 }[$ch]
    # readings[level][exposure] = own-channel light
    $read = @{}
    foreach ($s in $states | Where-Object { $_[0] -match "^$ch(\d+)$" }) {
        $lvl = [int]($s[0].Substring(1)); $read[$lvl] = @{}
        foreach ($e in $exps) {
            $m = [LowLevel]::Measure((Join-Path $Dir ("e{0}_{1}.jpg" -f $e, $s[0])), (Join-Path $Dir "e${e}_dark.jpg"), $Roi[0], $Roi[1], $Roi[2], $Roi[3])
            if ($m[3] -eq 0 -and $m[$idx] -ge $MinSignal) { $read[$lvl][$e] = $m[$idx] }
        }
    }
    # Gain of each exposure relative to the shortest, from the median ratio over shared levels.
    $gain = @{ $exps[0] = 1.0 }
    for ($k = 1; $k -lt $exps.Count; $k++) {
        $a = $exps[$k - 1]; $b = $exps[$k]
        $r = @($read.Keys | Where-Object { $read[$_].ContainsKey($a) -and $read[$_].ContainsKey($b) } | ForEach-Object { $read[$_][$b] / $read[$_][$a] } | Sort-Object)
        if (-not $r.Count) { Write-Warning "$ch : no shared level between exposures -$a and -$b"; break }
        $gain[$b] = $gain[$a] * $r[[int][math]::Floor($r.Count / 2)]
    }
    # Each level: average of its usable readings, in shortest-exposure units.
    $pts = foreach ($lvl in ($read.Keys | Sort-Object)) {
        $vals = @($read[$lvl].Keys | Where-Object { $gain.ContainsKey($_) } | ForEach-Object { $read[$lvl][$_] / $gain[$_] })
        if ($vals.Count) { [pscustomobject]@{ level = $lvl; light = ($vals | Measure-Object -Average).Average; n = $vals.Count } }
    }
    $top = ($pts | Sort-Object level | Select-Object -Last 1).light
    foreach ($p in $pts) { $p | Add-Member rel ($p.light / $top) }
    $curves[$ch] = $pts
    "== $ch  (exposure gains: " + (($gain.Keys | Sort-Object -Descending | ForEach-Object { "-$_=" + ('{0:N1}' -f $gain[$_]) }) -join ' ') + ')'
    $pts | Format-Table level, @{n='rel';e={'{0:N5}' -f $_.rel}}, n -AutoSize | Out-String
}
