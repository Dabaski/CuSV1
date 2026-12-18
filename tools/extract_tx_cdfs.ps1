# extract_tx_cdfs.ps1 - mechanical extract of the reference default tx CDF
# tables for P3-7.
#
# Reads the pinned vendored SVT-AV1 cabac_context_model.c and copies two
# static default tables verbatim (no hand-transcribed values):
#   default_txfm_partition_cdf[TXFM_PARTITION_CONTEXTS][CDF_SIZE(2)]
#   default_tx_size_cdf[MAX_TX_CATS][TX_SIZE_CONTEXTS][CDF_SIZE(MAX_TX_DEPTH + 1)]
#
# Outputs (UTF-8 no BOM, LF, ASCII only):
#   src/l7_entropy/txfm_partition_cdfs_default.inc  (inner rows)
#   src/l7_entropy/tx_size_cdfs_default.inc         (inner rows)
#   tools/golden_gen/tx_cdfs_ref.inc                (full declarations,
#                                                    reference names, for the
#                                                    golden_p3rd oracle rows)
#
# Usage: powershell -ExecutionPolicy Bypass -File tools\extract_tx_cdfs.ps1
param(
    [string]$RepoRoot = (Split-Path -Parent $PSScriptRoot)
)
$ErrorActionPreference = 'Stop'
$refPath = Join-Path $RepoRoot 'third_party\SVT-AV1\Source\Lib\Codec\cabac_context_model.c'
$text = [IO.File]::ReadAllText($refPath, [Text.Encoding]::ASCII)
$lines = $text -split "`n"

function Get-Block([string]$name, [string]$declSuffix, [string]$closeSuffix) {
    $start = $null
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i].StartsWith("static const AomCdfProb $name[$declSuffix]") -and $lines[$i].EndsWith("= {")) {
            $start = $i
            break
        }
    }
    if ($null -eq $start) { throw "declaration not found: $name" }
    $end = $null
    for ($j = $start + 1; $j -lt $lines.Count; $j++) {
        if ($lines[$j].Trim() -eq $closeSuffix) {
            $end = $j
            break
        }
    }
    if ($null -eq $end) { throw "terminator not found: $name" }
    return @{ start = $start; end = $end }
}

$tp = Get-Block 'default_txfm_partition_cdf' 'TXFM_PARTITION_CONTEXTS][CDF_SIZE(2)' '};'
$ts = Get-Block 'default_tx_size_cdf' 'MAX_TX_CATS][TX_SIZE_CONTEXTS][CDF_SIZE(MAX_TX_DEPTH + 1)' '};'

# Every content line of both tables must be a pure row initializer line (only
# AOM_CDFn(...) entries, braces, commas and whitespace; no comments).
$rowPattern = '^[A-Za-z0-9_{}(), \t]+$'
foreach ($b in @($tp, $ts)) {
    for ($i = $b.start + 1; $i -lt $b.end; $i++) {
        if ($lines[$i] -notmatch $rowPattern -or $lines[$i] -notmatch 'AOM_CDF') {
            throw "unexpected line content in table block at line $($i + 1): $($lines[$i])"
        }
    }
}

function Write-Lf([string]$path, [string]$content) {
    if ($content -match '[^\x00-\x7F]') { throw "non-ASCII content for $path" }
    $content = $content -replace "`r", ''
    if (-not $content.EndsWith("`n")) { $content += "`n" }
    [IO.File]::WriteAllText($path, $content, (New-Object Text.UTF8Encoding $false))
}

$tpRows = ($lines[($tp.start + 1)..($tp.end - 1)] -join "`n")
$tsRows = ($lines[($ts.start + 1)..($ts.end - 1)] -join "`n")

$hdrTp = @"
// mechanical extract: default_txfm_partition_cdf[TXFM_PARTITION_CONTEXTS][CDF_SIZE(2)]
// (cabac_context_model.c lines $($tp.start + 1)-$($tp.end + 1), pinned vendored
// SVT-AV1; P3-7 - no hand-transcribed values)
"@
$hdrTs = @"
// mechanical extract: default_tx_size_cdf[MAX_TX_CATS][TX_SIZE_CONTEXTS][CDF_SIZE(MAX_TX_DEPTH + 1)]
// (cabac_context_model.c lines $($ts.start + 1)-$($ts.end + 1), pinned vendored
// SVT-AV1; P3-7 - no hand-transcribed values)
"@

Write-Lf (Join-Path $RepoRoot 'src\l7_entropy\txfm_partition_cdfs_default.inc') ($hdrTp + "`n" + $tpRows)
Write-Lf (Join-Path $RepoRoot 'src\l7_entropy\tx_size_cdfs_default.inc') ($hdrTs + "`n" + $tsRows)

$refInc = @"
// mechanical extract for the golden_p3rd oracle (P3-7): the reference default
// tx CDF tables, copied verbatim from cabac_context_model.c lines
// $($tp.start + 1)-$($tp.end + 1) (txfm_partition) and $($ts.start + 1)-$($ts.end + 1) (tx_size),
// pinned vendored SVT-AV1. The generator hashes these reference bytes; the
// replay test hashes the l7 InterFc tables and the bridge-derived fac bits.
"@ + "`n" +
"static const AomCdfProb default_txfm_partition_cdf[TXFM_PARTITION_CONTEXTS][CDF_SIZE(2)] = {`n" + $tpRows + "`n};`n`n" +
"static const AomCdfProb default_tx_size_cdf[MAX_TX_CATS][TX_SIZE_CONTEXTS][CDF_SIZE(MAX_TX_DEPTH + 1)] = {`n" + $tsRows + "`n};`n"
Write-Lf (Join-Path $RepoRoot 'tools\golden_gen\tx_cdfs_ref.inc') $refInc

"txfm_partition_cdf: cabac_context_model.c:$($tp.start + 1)-$($tp.end + 1) ($($tp.end - $tp.start - 1) data lines, 21 entries)"
"tx_size_cdf: cabac_context_model.c:$($ts.start + 1)-$($ts.end + 1) ($($ts.end - $ts.start - 1) data lines, 4x3 entries)"
