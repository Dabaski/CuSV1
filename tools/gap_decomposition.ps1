# gap_decomposition.ps1 - per-file remaining-gap estimate for the 100% campaign.
# For every file in the coverage surface (Codec/ + C_DEFAULT/, non-recursive,
# .c/.h), computes non-blank lines x (1 - owning-area fraction) using the SAME
# counting rule as coverage.ps1 (ReadAllLines + Trim filter) and the SAME exact
# glob ownership (Globs -contains Rel). Prints a descending ranking plus a
# per-area subtotal. This is an ESTIMATE under the area-fraction model (the
# areas file judges fractions per area, not per file); it exists to order
# slices, not to gate anything.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$lib = Join-Path $root 'third_party\SVT-AV1\Source\Lib'

function Count-NonBlank([string]$path) {
    $n = 0
    foreach ($l in [IO.File]::ReadAllLines($path)) { if ($l.Trim().Length -gt 0) { $n++ } }
    return $n
}

# parse areas
$areas = @()
foreach ($raw in [IO.File]::ReadAllLines((Join-Path $root 'tools\coverage_areas.txt'))) {
    $line = $raw.Trim()
    if ($line.Length -eq 0 -or $line.StartsWith('#')) { continue }
    $p = $line -split '\|'
    if ($p.Count -lt 5) { continue }
    $globs = @()
    foreach ($g in $p[4].Split(';')) { if ($g.Trim().Length -gt 0) { $globs += $g.Trim() } }
    $areas += [PSCustomObject]@{
        Id = $p[0].Trim(); Name = $p[1].Trim()
        Covered = [double]$p[2]
        Globs = $globs
    }
}

$surface = New-Object System.Collections.ArrayList
foreach ($d in @('Codec', 'C_DEFAULT')) {
    $dir = Join-Path $lib $d
    if (-not (Test-Path -LiteralPath $dir)) { continue }
    Get-ChildItem -LiteralPath $dir -File | Where-Object { $_.Extension -in '.c', '.h' } | ForEach-Object {
        if ($_.Name -match '_rtcd\.[ch]$') { return }
        [void]$surface.Add([PSCustomObject]@{
            Rel  = "$d/$($_.Name)"
            Full = $_.FullName
        })
    }
}

$rows = New-Object System.Collections.ArrayList
foreach ($f in $surface) {
    $lines = Count-NonBlank $f.Full
    $owner = $null; $frac = $null
    foreach ($a in $areas) { if ($a.Globs -contains $f.Rel) { $owner = $a.Id; $frac = $a.Covered; break } }
    if ($null -eq $owner) { $owner = 'UNASSIGNED'; $frac = 0.0 }
    $gap = [math]::Round($lines * (1.0 - $frac), 0)
    [void]$rows.Add([PSCustomObject]@{
        Area = $owner; File = $f.Rel; Lines = $lines
        Frac = [math]::Round($frac * 100, 1); Gap = $gap
    })
}

Write-Output '=== PER-FILE REMAINING GAP (lines x (1 - area fraction)), descending ==='
$rows | Sort-Object Gap -Descending | Where-Object { $_.Gap -gt 0 } | ForEach-Object {
    '{0,-4} {1,-44} lines={2,6} frac={3,5}% gap={4,6}' -f $_.Area, $_.File, $_.Lines, $_.Frac, $_.Gap
}
Write-Output ''
Write-Output '=== PER-AREA SUBTOTALS ==='
$rows | Group-Object Area | ForEach-Object {
    $g = ($_.Group | Measure-Object Gap -Sum).Sum
    $l = ($_.Group | Measure-Object Lines -Sum).Sum
    '{0,-12} files={1,3} lines={2,6} gap={3,6}' -f $_.Name, $_.Count, $l, $g
} | Sort-Object
$totalGap = ($rows | Measure-Object Gap -Sum).Sum
Write-Output ("TOTAL GAP: {0}" -f $totalGap)