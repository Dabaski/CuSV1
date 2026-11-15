# independence.ps1 - the second number: how independent is the test suite?
#
# The coverage number (coverage.ps1) measures PORTED SURFACE. It does not
# measure whether the tests that cover that surface are independent of the
# port. This script reports the test-file share by oracle type from
# tools/test_map.txt, plus the mutation-evidence share. It is a TEST-FILE
# count, not a line count: a line-share would need a per-slice mapping from
# test files to reference spans, which this repo does not yet carry.
#
# ORACLE TYPES (tools/test_map.txt):
#   golden        - expected values from compiled SVT C (tools/golden_gen /
#                   expected_primitives.txt)
#   committed     - a committed .obu fixture decoded by a real decoder
#   runtime-parse - the test parses the pinned SVT source at runtime (tables)
#   self          - the author's own transcription/oracle (same-author risk)
#   stub          - control-flow only
#
# USAGE: powershell -File tools\independence.ps1
# This is an ADVISORY instrument. It does not gate a commit.

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$map = Join-Path $PSScriptRoot 'test_map.txt'
if (-not (Test-Path -LiteralPath $map)) { throw "missing $map" }

$rows = @()
foreach ($raw in [IO.File]::ReadAllLines($map)) {
    $line = $raw.Trim()
    if ($line.Length -eq 0 -or $line.StartsWith('#')) { continue }
    $p = $line.Split('|')
    if ($p.Count -lt 3) { throw "malformed test_map line: $raw" }
    $rows += [PSCustomObject]@{ Path = $p[0]; Oracle = $p[1]; Mutation = $p[2] }
}

$total = $rows.Count
$byOracle = $rows | Group-Object Oracle | Sort-Object Name
$byMut = $rows | Group-Object Mutation | Sort-Object Name
$independent = @($rows | Where-Object { $_.Oracle -in @('golden', 'committed') }).Count
$mutYes = @($rows | Where-Object { $_.Mutation -eq 'yes' }).Count

'TEST INDEPENDENCE - the second number (test-file share, not line share)'
'=============================================================================='
'test files   : {0}' -f $total
'independent  : {0} ({1:N1}%) - golden or committed-fixture oracle' -f $independent, (100.0 * $independent / $total)
'by oracle    :'
foreach ($g in $byOracle) { '  {0,-14} {1,4}' -f $g.Name, $g.Count }
'mutation     : {0} yes / {1} unknown ({2:N1}% audited)' -f $mutYes, ($total - $mutYes), (100.0 * $mutYes / $total)
''
'CAVEAT: "self" and "runtime-parse" oracles are written by the same author as'
'the port; a shared misreading passes both. Only the golden/committed rows are'
'independent of the port. The coverage number must be quoted with this share.'
