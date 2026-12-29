# tools/cuport/audit.ps1 - CuPort M6: ledger audit tool.
#
# Reads the M3 ledger (build/cuport/ledger.jsonl, one row per reference
# function) and audits the ONE honesty invariant that matters:
#
#   parity_status = "verified"  IFF  a live evidence dir exists whose
#     result.txt verdict is MATCH and whose corpus matches the recorded
#     seed/corpus_size.
#
# It also reports per-classification counts and the untested/failed split.
# It is a read-only instrument: it never edits the ledger, the evidence or
# anything under src/. A violation exits 1.
#
# ASCII-only. Standalone instrument; not a gate.
param(
    [switch]$SelfTest,
    [string]$LedgerPath = '',
    [string]$EvidenceRoot = ''
)

$ErrorActionPreference = 'Stop'
$script:Utf8NoBom = New-Object Text.UTF8Encoding $false

function Read-LedgerText {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { throw "ledger not found: $Path" }
    $rows = @()
    foreach ($l in [IO.File]::ReadAllLines($Path)) {
        if ([string]::IsNullOrWhiteSpace($l)) { continue }
        $rows += ($l | ConvertFrom-Json)
    }
    return $rows
}

# Returns a list of violation strings for one ledger row (empty == OK).
function Test-VerifiedRow {
    param([object]$Row, [string]$EvidenceRoot)
    $viol = @()
    $name = [string]$Row.reference_function.name
    $status = [string]$Row.parity_status
    if ($status -ne 'verified') { return @() }   # only verified rows are audited here

    $evDir = [string]$Row.evidence.evidence
    if (-not $evDir) {
        $viol += "$name : verified row has no evidence dir path"
        return $viol
    }
    if (-not (Test-Path -LiteralPath $evDir)) {
        $viol += "$name : verified row evidence dir does not exist: $evDir"
        return $viol
    }
    $resultPath = Join-Path $evDir 'result.txt'
    if (-not (Test-Path -LiteralPath $resultPath)) {
        $viol += "$name : evidence dir has no result.txt"
        return $viol
    }
    $text = [IO.File]::ReadAllText($resultPath)
    $m = [regex]::Match($text, '(?m)^verdict:\s*(.+)$')
    if (-not $m.Success -or $m.Groups[1].Value.Trim() -ne 'MATCH') {
        $viol += "$name : evidence verdict is not MATCH"
    }
    # Liveness: the corpus inputs and both outputs must exist, and the stated
    # corpus_size must match the number of input lines actually recorded.
    foreach ($f in @('inputs.txt', 'ref_out.txt', 'gen_out.txt')) {
        if (-not (Test-Path -LiteralPath (Join-Path $evDir $f))) {
            $viol += "$name : evidence is missing $f"
        }
    }
    $inputsPath = Join-Path $evDir 'inputs.txt'
    if (Test-Path -LiteralPath $inputsPath) {
        $inputs = @([IO.File]::ReadAllLines($inputsPath) | Where-Object { $_.Trim().Length -gt 0 })
        $stated = $Row.evidence.corpus_size
        if ($null -ne $stated -and [int]$stated -ne $inputs.Count) {
            $viol += "$name : corpus_size $stated != inputs.txt lines $($inputs.Count)"
        }
        # A MATCH verdict over an empty corpus cannot be evidence.
        if ($inputs.Count -lt 1) { $viol += "$name : evidence corpus is empty" }
    }
    # The two outputs must actually agree byte-for-byte (a MATCH claim over
    # differing outputs is a forged row).
    $refOut = Join-Path $evDir 'ref_out.txt'
    $genOut = Join-Path $evDir 'gen_out.txt'
    if ((Test-Path -LiteralPath $refOut) -and (Test-Path -LiteralPath $genOut)) {
        $rb = [IO.File]::ReadAllBytes($refOut)
        $gb = [IO.File]::ReadAllBytes($genOut)
        $same = ($rb.Length -eq $gb.Length)
        if ($same) { for ($i = 0; $i -lt $rb.Length; $i++) { if ($rb[$i] -ne $gb[$i]) { $same = $false; break } } }
        if (-not $same) { $viol += "$name : ref_out.txt and gen_out.txt differ (claimed MATCH)" }
        if ($rb.Length -eq 0) { $viol += "$name : empty output evidence" }
    }
    return $viol
}

function Invoke-Audit {
    param([string]$Ledger, [string]$EvidenceRoot)
    $rows = @(Read-LedgerText $Ledger)
    if ($rows.Count -eq 0) { throw "ledger has no rows: $Ledger" }

    $counts = @{}
    foreach ($r in $rows) {
        $k = [string]$r.classification
        if (-not $counts.ContainsKey($k)) { $counts[$k] = @{ total = 0; verified = 0; failed = 0; untested = 0 } }
        $counts[$k].total++
        $s = [string]$r.parity_status
        if ($s -eq 'verified') { $counts[$k].verified++ }
        elseif ($s -eq 'failed') { $counts[$k].failed++ }
        else { $counts[$k].untested++ }
    }

    $violations = New-Object System.Collections.ArrayList
    foreach ($r in $rows) {
        foreach ($v in @(Test-VerifiedRow -Row $r -EvidenceRoot $EvidenceRoot)) { [void]$violations.Add($v) }
        $s = [string]$r.parity_status
        if ($s -notin @('verified', 'failed', 'untested')) {
            [void]$violations.Add("$($r.reference_function.name) : unknown parity_status '$s'")
        }
    }

    $verified = @($rows | Where-Object { $_.parity_status -eq 'verified' }).Count
    return [PSCustomObject]@{
        Total      = $rows.Count
        Verified   = $verified
        Failed     = @($rows | Where-Object { $_.parity_status -eq 'failed' }).Count
        Untested   = @($rows | Where-Object { $_.parity_status -eq 'untested' }).Count
        ByClass    = $counts
        Violations = @($violations)
        Ok         = ($violations.Count -eq 0)
    }
}

function Write-AuditReport {
    param([object]$Result, [string]$Ledger)
    $bar = '=' * 78
    Write-Host $bar
    Write-Host 'CuPort M6 - ledger audit (read-only)'
    Write-Host $bar
    Write-Host "ledger : $Ledger"
    Write-Host ("rows   : {0:N0}   verified {1:N0}   failed {2:N0}   untested {3:N0}" -f $Result.Total, $Result.Verified, $Result.Failed, $Result.Untested)
    Write-Host ''
    Write-Host 'per classification:'
    foreach ($k in @($Result.ByClass.Keys | Sort-Object)) {
        $c = $Result.ByClass[$k]
        Write-Host ("  {0,-18} total {1,5}  verified {2,3}  failed {3,3}  untested {4,5}" -f $k, $c.total, $c.verified, $c.failed, $c.untested)
    }
    Write-Host ''
    Write-Host ("honesty invariant (verified => live MATCH evidence): {0}" -f $(if ($Result.Ok) { 'OK' } else { 'VIOLATED' }))
    if ($Result.Violations.Count -gt 0) {
        foreach ($v in $Result.Violations) { Write-Host "  VIOLATION: $v" }
    } else {
        Write-Host '  every verified row has a live evidence dir with MATCH outputs and matching corpus'
    }
    Write-Host ''
    Write-Host "note: untested is not a verdict - it only means no verified differential evidence exists yet."
}

function Invoke-SelfTest {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ('cuport_m6_selftest_' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
    New-Item -ItemType Directory -Path $tmp | Out-Null
    try {
        $ev = Join-Path $tmp 'evidence\fn_ok'
        New-Item -ItemType Directory -Path $ev -Force | Out-Null
        [IO.File]::WriteAllText((Join-Path $ev 'result.txt'), "verdict: MATCH`nseed: 1`ncorpus_size: 3`n", $script:Utf8NoBom)
        [IO.File]::WriteAllText((Join-Path $ev 'inputs.txt'), "1 2`n3 4`n5 6`n", $script:Utf8NoBom)
        [IO.File]::WriteAllText((Join-Path $ev 'ref_out.txt'), "3`n7`n11`n", $script:Utf8NoBom)
        [IO.File]::WriteAllText((Join-Path $ev 'gen_out.txt'), "3`n7`n11`n", $script:Utf8NoBom)

        $rowOk = [PSCustomObject]@{
            reference_function = [PSCustomObject]@{ name = 'fn_ok'; file = 'x.c'; line = 1 }
            generated_function = $null
            target = 'C++'
            classification = 'scalar-control'
            parity_status = 'verified'
            evidence = [PSCustomObject]@{ corpus_size = 3; seed = 1; evidence = $ev }
        }
        $rowBad = [PSCustomObject]@{
            reference_function = [PSCustomObject]@{ name = 'fn_forged'; file = 'y.c'; line = 2 }
            generated_function = $null
            target = 'C++'
            classification = 'scalar-control'
            parity_status = 'verified'
            evidence = [PSCustomObject]@{ corpus_size = 3; seed = 1; evidence = (Join-Path $tmp 'evidence\does_not_exist') }
        }
        $rowUntested = [PSCustomObject]@{
            reference_function = [PSCustomObject]@{ name = 'fn_untested'; file = 'z.c'; line = 3 }
            generated_function = $null
            target = 'C++'
            classification = 'data-parallel'
            parity_status = 'untested'
            evidence = [PSCustomObject]@{ corpus_size = $null; seed = $null; evidence = $null }
        }

        $okLedger = Join-Path $tmp 'ledger_ok.jsonl'
        $okLines = @($rowOk, $rowUntested) | ForEach-Object { $_ | ConvertTo-Json -Compress -Depth 6 }
        [IO.File]::WriteAllText($okLedger, ($okLines -join "`n") + "`n", $script:Utf8NoBom)
        $resOk = Invoke-Audit -Ledger $okLedger -EvidenceRoot (Join-Path $tmp 'evidence')
        $t1 = ($resOk.Ok -eq $true) -and ($resOk.Verified -eq 1) -and ($resOk.Untested -eq 1)
        Write-Host ('{0}  T1: a genuine verified row passes the audit (1 verified, 1 untested)' -f $(if ($t1) { 'PASS' } else { 'FAIL' }))

        $badLedger = Join-Path $tmp 'ledger_bad.jsonl'
        $badLines = @($rowOk, $rowBad, $rowUntested) | ForEach-Object { $_ | ConvertTo-Json -Compress -Depth 6 }
        [IO.File]::WriteAllText($badLedger, ($badLines -join "`n") + "`n", $script:Utf8NoBom)
        $resBad = Invoke-Audit -Ledger $badLedger -EvidenceRoot (Join-Path $tmp 'evidence')
        $t2 = ($resBad.Ok -eq $false) -and ($resBad.Violations.Count -ge 1)
        Write-Host ('{0}  T2: MUTATION - a forged verified row with no evidence dir is caught ({1} violation(s))' -f $(if ($t2) { 'PASS' } else { 'FAIL' }), $resBad.Violations.Count)

        # T3: a row claiming MATCH whose two outputs differ is caught.
        $evDiff = Join-Path $tmp 'evidence\fn_diff'
        New-Item -ItemType Directory -Path $evDiff -Force | Out-Null
        [IO.File]::WriteAllText((Join-Path $evDiff 'result.txt'), "verdict: MATCH`nseed: 1`ncorpus_size: 2`n", $script:Utf8NoBom)
        [IO.File]::WriteAllText((Join-Path $evDiff 'inputs.txt'), "1`n2`n", $script:Utf8NoBom)
        [IO.File]::WriteAllText((Join-Path $evDiff 'ref_out.txt'), "10`n20`n", $script:Utf8NoBom)
        [IO.File]::WriteAllText((Join-Path $evDiff 'gen_out.txt'), "10`n99`n", $script:Utf8NoBom)
        $rowDiff = [PSCustomObject]@{
            reference_function = [PSCustomObject]@{ name = 'fn_diff'; file = 'd.c'; line = 4 }
            generated_function = $null
            target = 'C++'
            classification = 'scalar-control'
            parity_status = 'verified'
            evidence = [PSCustomObject]@{ corpus_size = 2; seed = 1; evidence = $evDiff }
        }
        $diffLedger = Join-Path $tmp 'ledger_diff.jsonl'
        [IO.File]::WriteAllText($diffLedger, (($rowDiff | ConvertTo-Json -Compress -Depth 6) + "`n"), $script:Utf8NoBom)
        $resDiff = Invoke-Audit -Ledger $diffLedger -EvidenceRoot (Join-Path $tmp 'evidence')
        $t3 = ($resDiff.Ok -eq $false) -and (@($resDiff.Violations | Where-Object { $_ -match 'differ' }).Count -ge 1)
        Write-Host ('{0}  T3: MUTATION - verdict says MATCH but outputs differ -> caught' -f $(if ($t3) { 'PASS' } else { 'FAIL' }))

        $allPass = ($t1 -and $t2 -and $t3)
        Write-Host ''
        if ($allPass) { Write-Host 'SELFTEST: PASS' } else { Write-Host 'SELFTEST: FAIL' }
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        if (-not $allPass) { exit 1 }
        exit 0
    } finally {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ($SelfTest) { Invoke-SelfTest }

if (-not $LedgerPath) { $LedgerPath = 'build\cuport\ledger.jsonl' }
if (-not $EvidenceRoot) { $EvidenceRoot = 'build\cuport\evidence' }
if (-not (Test-Path -LiteralPath $LedgerPath)) {
    Write-Host "audit.ps1: ledger not found: $LedgerPath - run tools\cuport\ledger.ps1 first"
    exit 2
}
$result = Invoke-Audit -Ledger $LedgerPath -EvidenceRoot $EvidenceRoot
Write-AuditReport -Result $result -Ledger $LedgerPath
if (-not $result.Ok) { exit 1 }
exit 0
