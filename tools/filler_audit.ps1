# filler_audit.ps1 - mechanical audit of filler/fake/bad/mock code and tests.
#
# PURPOSE (AGENTS.md + docs/todo.md lesson register): the repo's discipline is
# "no filler, no fake code" - but the hard cases live in places a visual scan
# misses: tests whose expected value is computed by calling the SAME function
# the port calls (circular oracle), harness files that assert nothing, and
# production sites that keep a no-op/park that is not named in the docs. This
# script is the mechanical instrument for those, in the house style of
# cite_check.ps1 / doc_audit.ps1: it does NOT judge - it reports FACTS with
# file:line anchors so a reviewer can diff.
#
# THREE CHECKS (the order of the findings list):
#   1. CIRCULAR ORACLE (test-side). In a TEST file, an `expected`/`want`/
#      `oracle`/`want_value` binding whose RHS calls a production function
#      from the same layer (e.g. `motion::mvErrCostLight(...)`,
#      `rc::calculateBoostBits(...)`). The test then asserts the port output
#      equals an expression over the same function - a self-consistency check,
#      not a conformance check. (Non-issue when the value is ALSO pinned by an
#      absolute literal elsewhere in the same TEST_CASE - the audit reports
#      the absolute pins as context, does not judge.)
#   2. SMOKE/FAKE TESTS. `CHECK(true)` / `REQUIRE(true)` in a test file other
#      than the sanctioned per-layer harness smoke mains (every layer has one
#      test_harness.cpp with TEST_CASE("... runner boots") { CHECK(true); }).
#      Any CHECK(true) outside those mains is filler.
#   3. PRODUCTION PARK/NO-OP MARKERS. Comments in production (non-test) code
#      that carry the house park-language ("parked", "no-op", "stand-in",
#      "no error channel", "silent no-op", "TODO", "FIXME", "hack", "stand in",
#      "not implemented"). These are NAMED DEVIATIONS BY DESIGN, not defects;
#      the audit reports them so a reviewer can decide which are legitimate
#     parks vs which are silent gaps. Nothing is auto-marked clean.
#
# USAGE (repo root):
#   powershell -File tools\filler_audit.ps1                  # full audit
#   powershell -File tools\filler_audit.ps1 -Quiet           # summary only
#   powershell -File tools\filler_audit.ps1 -Check Circular  # only check 1
#   powershell -File tools\filler_audit.ps1 -Check Smoke     # only check 2
#   powershell -File tools\filler_audit.ps1 -Check Park      # only check 3
#
# OUTPUT: a report on stdout. Exit code 0 always (advisory, like doc_audit.ps1).
# A nonzero EXIT is NOT used to fail CI; this is a review instrument.
#
# NOT wired into the GATE or CI. It is a read-only audit and changes nothing.

[CmdletBinding()]
param(
    [ValidateSet('Circular', 'Smoke', 'Park', 'All')]
    [string]$Check = 'All',
    [switch]$Quiet
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$srcRoot = Join-Path $root 'src'

# ---------------------------------------------------------------- helpers
function Test-File { param($path) return $path -like '*\tests\*\*.cpp' -or $path -like '*\tests\*.cpp' }

function Get-ProductionFiles {
    return Get-ChildItem -LiteralPath $srcRoot -Recurse -File -Include *.cpp,*.h -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -notmatch '\\tests\\' -and $_.FullName -notmatch '\\build\\' }
}

function Get-TestFiles {
    return Get-ChildItem -LiteralPath $srcRoot -Recurse -File -Include *.cpp -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -like '*\tests\*.cpp' }
}

function Get-SmokeMainFileName($path) {
    # A per-layer test_harness.cpp whose only content is the doctest Main + a
    # boot check. These are sanctioned.
    return ([System.IO.Path]::GetFileName($path) -eq 'test_harness.cpp')
}

function Detect-Circular($path) {
    # Returns an array of rows: LineNumber, Line, Hit
    $lines = Get-Content -LiteralPath $path
    $rows = @()
    for ($i = 0; $i -lt $lines.Count; $i++) {
        $line = $lines[$i]
        # Match binding: <type> expected =|want =|oracle = ... ; record line.
        if ($line -notmatch '\b(expected|want|oracle|want_value|oExpected|expected_value)\s*=') { continue }
        # RHS must contain a QUALIFIED call: <namespace>::<function>(
        if ($line -match '([A-Za-z_][A-Za-z0-9_]*)\s*::\s*([A-Za-z_][A-Za-z0-9_]*)\s*\(') {
            $ns = $Matches[1]
            $callName = $Matches[2]
            # Skip test-side helpers whose names match the oracle family.
            $testHelperPattern = '^(oracle|oracleMv|oracleObmc|oracleRound|oracleR|oracle[A-Z]|flatSse|flatSse16|checkHit|oracleCss|ii\w+)$'
            if ($callName -match $testHelperPattern) { continue }
            $prodNs = @('motion','rc','l15_rc','l14_utility','l13_palette','l11_resize','l10_filters','l9_analysis','l8_bitstream','l7_entropy','l6_pipeline','l5_motion','l4_intra','l3_transforms','l2_gpurt','l1_pixels','l0_core','l18_picmgmt','l17_inter','l16_rdo','transforms','entropy','intra','pipeline','analysis','pkt','picops','srcops','cl','convolve','seg','pre','internals','exp')
            if ($prodNs -notcontains $ns) { continue }
            $rows += [PSCustomObject]@{
                LineNumber = $i + 1
                Line = $line.Trim()
                Hit = "$ns::$callName(...)"
            }
        }
    }
    return $rows
}

function Detect-Smoke($path) {
    # CHECK(true) outside the sanctioned harness mains.
    $lines = Get-Content -LiteralPath $path
    $rows = @()
    $harness = Get-SmokeMainFileName $path
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match '\bCHECK\(true\)|\bREQUIRE\(true\)') {
            $rows += [PSCustomObject]@{
                LineNumber = $i + 1
                Line = $lines[$i].Trim()
                Harness = $harness
            }
        }
    }
    return $rows
}

function Detect-ChosenParkWords($path) {
    # Production no-op/park/stand-in markers; report, don't judge.
    $lines = Get-Content -LiteralPath $path
    $words = @(
        'parked', 'no-op', 'noop', 'stand-in', 'stand in', 'stub',
        'not implemented', 'unimplemented', 'silent no-op', 'no error channel',
        'TODO', 'FIXME', 'HACK', 'XXX', 'hardcoded', 'hack', 'placeholder',
        'mock', 'fake', 'stub'
    )
    $rows = @()
    for ($i = 0; $i -lt $lines.Count; $i++) {
        $l = $lines[$i]
        foreach ($w in $words) {
            if ($l -match [regex]::Escape($w)) {
                $rows += [PSCustomObject]@{
                    LineNumber = $i + 1
                    Line = $l.Trim()
                    Word = $w
                }
                break
            }
        }
    }
    return $rows
}

# ---------------------------------------------------------------- run
$totalCircular = 0
$totalSmoke = 0
$totalPark = 0

if ($Check -eq 'All' -or $Check -eq 'Circular') {
    if (-not $Quiet) { Write-Output "==== 1. CIRCULAR ORACLES (test-side) ====" }
    $testFiles = Get-TestFiles
    foreach ($f in $testFiles) {
        $rows = Detect-Circular $f.FullName
        foreach ($r in $rows) {
            Write-Output ("  {0}:{1}  RHS calls {2}" -f ($f.FullName.Replace($root + '\', '')), $r.LineNumber, $r.Hit)
            $totalCircular++
        }
    }
    if (-not $Quiet) { Write-Output "($totalCircular hits - expected computed via a same-namespace production fn call)" }
}

if ($Check -eq 'All' -or $Check -eq 'Smoke') {
    if (-not $Quiet) { Write-Output ""; Write-Output "==== 2. SMOKE / FAKE TESTS (CHECK(true) outside sanctioned harness mains) ====" }
    $testFiles = Get-TestFiles
    foreach ($f in $testFiles) {
        $rows = Detect-Smoke $f.FullName
        foreach ($r in $rows) {
            $flag = if ($r.Harness) { 'SANCTIONED (harness smoke)' } else { 'FILLER' }
            Write-Output ("  {0}:{1}  {2}  [{3}]" -f ($f.FullName.Replace($root + '\', '')), $r.LineNumber, $flag, $r.Line.Substring(0, [Math]::Min(120, $r.Line.Length)))
            $totalSmoke++
        }
    }
    if (-not $Quiet) { Write-Output "($totalSmoke hits)" }
}

if ($Check -eq 'All' -or $Check -eq 'Park') {
    if (-not $Quiet) { Write-Output ""; Write-Output "==== 3. PRODUCTION PARK / NO-OP / MOCK MARKERS (report, do NOT auto-judge) ====" }
    $prodFiles = Get-ProductionFiles
    foreach ($f in $prodFiles) {
        $rows = Detect-ChosenParkWords $f.FullName
        foreach ($r in $rows) {
            Write-Output ("  {0}:{1}  [{2}] {3}" -f ($f.FullName.Replace($root + '\', '')), $r.LineNumber, $r.Word, $r.Line.Substring(0, [Math]::Min(120, $r.Line.Length)))
            $totalPark++
        }
    }
    if (-not $Quiet) { Write-Output "($totalPark hits)" }
}

Write-Output ""
$totalParts = @()
if ($Check -eq 'All' -or $Check -eq 'Circular') { $totalParts += "circular=$totalCircular" }
if ($Check -eq 'All' -or $Check -eq 'Smoke') { $totalParts += "smoke=$totalSmoke" }
if ($Check -eq 'All' -or $Check -eq 'Park') { $totalParts += "park=$totalPark" }
Write-Output ("TOTAL: " + ($totalParts -join " "))
