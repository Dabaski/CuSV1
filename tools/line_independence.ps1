# line_independence.ps1 - the line-share independence number.
#
# The test-file share (independence.ps1) counts test files. This script
# estimates the LINE share: for each reference file, which oracle type backs
# the test(s) that cite it, then weight by the file's non-blank lines and the
# area's covered fraction.
#
# DEFINITION (state it whenever the number is quoted):
#   A reference file is "independent" if at least one test file that cites it
#   (by basename in its comments/source) has a golden (compiled SVT C) or
#   committed-fixture oracle. The line share is the covered-line-weighted
#   share of independent reference files.
#
# LIMITATIONS (named, not hidden):
#   - The file->test mapping is a citation heuristic (basename mentions in the
#     test source), not a per-slice register. A test that cites a file it does
#     not actually cover inflates the share; a test that covers a file without
#     citing it deflates it.
#   - The area fraction is uniform per area, so the covered-line weighting is
#     an estimate, not a per-line measurement.
#   - This is an ADVISORY instrument. It does not gate a commit.
#
# USAGE: powershell -File tools\line_independence.ps1

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$lib = Join-Path $root 'third_party\SVT-AV1\Source\Lib'
$areasFile = Join-Path $PSScriptRoot 'coverage_areas.txt'
$mapFile = Join-Path $PSScriptRoot 'test_map.txt'

function Count-NonBlank([string]$path) {
    $n = 0
    foreach ($l in [IO.File]::ReadAllLines($path)) { if ($l.Trim().Length -gt 0) { $n++ } }
    return $n
}

# ---------------------------------------------------------------- test map
$oracleRank = @{ 'self' = 1; 'runtime-parse' = 2; 'committed' = 3; 'golden' = 4 }
$testOracle = @{}
$testGoldenFiles = @{}
foreach ($raw in [IO.File]::ReadAllLines($mapFile)) {
    $line = $raw.Trim()
    if ($line.Length -eq 0 -or $line.StartsWith('#')) { continue }
    $p = $line.Split('|')
    if ($p.Count -ge 2) { $testOracle[$p[0]] = $p[1] }
    if ($p.Count -ge 5 -and $p[4].Trim().Length -gt 0) {
        $testGoldenFiles[$p[0]] = @($p[4].Split(';') | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })
    }
}

# ---------------------------------------------------------------- surface
$areas = @()
foreach ($raw in [IO.File]::ReadAllLines($areasFile)) {
    $line = $raw.Trim()
    if ($line.Length -eq 0 -or $line.StartsWith('#')) { continue }
    $p = $line.Split('|')
    if ($p.Count -lt 5) { continue }
    $globs = @()
    foreach ($g in $p[4].Split(';')) { if ($g.Trim().Length -gt 0) { $globs += $g.Trim() } }
    $areas += [PSCustomObject]@{ Id = $p[0]; Fraction = [double]$p[2]; Globs = $globs }
}

$fileLines = @{}
$fileArea = @{}
foreach ($a in $areas) {
    foreach ($g in $a.Globs) {
        $full = Join-Path $lib $g
        if (Test-Path -LiteralPath $full) {
            $base = Split-Path $full -Leaf
            $fileLines[$base] = Count-NonBlank $full
            $fileArea[$base] = $a.Id
        }
    }
}

# ------------------------------------------------- file -> best oracle type
$fileOracle = @{}
foreach ($base in $fileLines.Keys) { $fileOracle[$base] = 'self' }
foreach ($t in $testOracle.Keys) {
    $type = $testOracle[$t]
    if ($testGoldenFiles.ContainsKey($t)) {
        # Explicit per-test golden-file register (the 5th test_map field):
        # the test's independent oracle covers exactly these reference files.
        foreach ($base in $testGoldenFiles[$t]) {
            if ($fileLines.ContainsKey($base)) {
                if ($oracleRank[$type] -gt $oracleRank[$fileOracle[$base]]) { $fileOracle[$base] = $type }
            }
        }
        continue
    }
    $full = Join-Path $root $t
    if (-not (Test-Path -LiteralPath $full)) { continue }
    $all = [IO.File]::ReadAllLines($full)
    $head = ($all | Select-Object -First 60) -join "`n"
    $txt = $head
    foreach ($m in [regex]::Matches($txt, '\b([A-Za-z0-9_]+\.(?:c|h))\b')) {
        $base = $m.Groups[1].Value
        if ($fileLines.ContainsKey($base)) {
            if ($oracleRank[$type] -gt $oracleRank[$fileOracle[$base]]) { $fileOracle[$base] = $type }
        }
    }
}

# ---------------------------------------------------------------- report
$totalLines = 0
$coveredTotal = 0.0
$indepLines = 0
$goldenLines = 0
$indepCovered = 0.0
$goldenCovered = 0.0
$rows = @()
foreach ($a in $areas) {
    $aLines = 0; $aIndep = 0; $aGolden = 0
    foreach ($g in $a.Globs) {
        $base = Split-Path $g -Leaf
        if (-not $fileLines.ContainsKey($base)) { continue }
        $n = $fileLines[$base]
        $aLines += $n
        if ($fileOracle[$base] -in @('golden', 'committed')) { $aIndep += $n }
        if ($fileOracle[$base] -eq 'golden') { $aGolden += $n }
    }
    $aCovered = $aLines * $a.Fraction
    $totalLines += $aLines
    $coveredTotal += $aCovered
    $indepLines += $aIndep
    $goldenLines += $aGolden
    if ($aLines -gt 0) {
        $indepCovered += $aCovered * ($aIndep / $aLines)
        $goldenCovered += $aCovered * ($aGolden / $aLines)
    }
    $rows += [PSCustomObject]@{ Id = $a.Id; Lines = $aLines; Indep = $aIndep; Golden = $aGolden }
}

'LINE-SHARE INDEPENDENCE (advisory; citation-heuristic file mapping)'
'=============================================================================='
'{0,-5} {1,8} {2,10} {3,10}' -f 'id', 'lines', 'indep', 'golden'
foreach ($r in $rows) {
    '{0,-5} {1,8} {2,10} {3,10}' -f $r.Id, $r.Lines, $r.Indep, $r.Golden
}
''
'independent (golden+committed) surface share : {0:N1}%  ({1:N0} / {2:N0} lines)' -f (100.0 * $indepLines / $totalLines), $indepLines, $totalLines
'golden-only surface share                   : {0:N1}%  ({1:N0} / {2:N0} lines)' -f (100.0 * $goldenLines / $totalLines), $goldenLines, $totalLines
'independent covered-line share (estimated)  : {0:N1}%  ({1:N0} / {2:N0} covered)' -f (100.0 * $indepCovered / $coveredTotal), $indepCovered, $coveredTotal
'golden-only covered-line share (estimated)  : {0:N1}%  ({1:N0} / {2:N0} covered)' -f (100.0 * $goldenCovered / $coveredTotal), $goldenCovered, $coveredTotal
''
'CAVEAT: the file->test mapping is a basename-citation heuristic, not a'
'per-slice register; the covered-line weighting uses the uniform area'
'fraction. Quote this as an estimate, not a measurement.'
