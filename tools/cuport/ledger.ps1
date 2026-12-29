# tools/cuport/ledger.ps1 - CuPort M3 ledger (stage 5).
#
# Emits one JSONL row per reference function covering the M2/M3 pipeline:
# what is verified, what failed, and what is untested. The row is derived
# from measured evidence under build/cuport/evidence/<function>/ (the M3
# checker's retained outputs), never from claims; functions without evidence
# are recorded as untested. A function is "verified" ONLY on a full byte-exact
# differential match across the full corpus. Compilation or passing a
# smoke test is never sufficient.
#
# ASCII-only. Standalone instrument; not a gate; never touches src/.
param(
    [switch]$SelfTest,
    [string]$Output = 'build\cuport\ledger.jsonl'
)

$ErrorActionPreference = 'Stop'

function Get-EvidenceRecord {
    param([string]$Name)
    $dir = Join-Path 'build\cuport\evidence' $Name
    $file = Join-Path $dir 'result.txt'
    if (-not (Test-Path $file)) { return $null }
    $text = Get-Content $file -Raw
    $rec = [ordered]@{ Name = $Name; Verdict = $null; Seed = $null; CorpusSize = $null; Compiler = $null; FirstMismatch = $null }
    foreach ($key in @('verdict', 'seed', 'corpus_size', 'compiler', 'first_mismatch_input', 'first_mismatch_ref', 'first_mismatch_gen', 'first_mismatch_line')) {
        $m = [regex]::Match($text, '(?m)^' + $key + ':\s*(.+)$')
        if ($m.Success) {
            $rec[$key] = $m.Groups[1].Value.Trim()
        }
    }
    return [PSCustomObject]$rec
}

# Candidate manifests written by the M4 (CUDA) and M5 (hybrid) batch drivers:
# build/cuport/cuda_manifest.jsonl and build/cuport/hybrid_manifest.jsonl.
# A manifest row with status=generated names a staged candidate .cu file.
# These rows NEVER change parity_status: a generated candidate is untested
# until a differential harness has run against it.
$script:ManifestCandidates = @{}

function Load-CandidateManifests {
    $script:ManifestCandidates = @{}
    foreach ($pair in @(@('build\cuport\cuda_manifest.jsonl', 'CUDA'), @('build\cuport\hybrid_manifest.jsonl', 'hybrid'))) {
        $mPath = $pair[0]; $kind = $pair[1]
        if (-not (Test-Path -LiteralPath $mPath)) { continue }
        foreach ($l in Get-Content -LiteralPath $mPath) {
            if ([string]::IsNullOrWhiteSpace($l)) { continue }
            $m = $l | ConvertFrom-Json
            if ([string]$m.status -ne 'generated') { continue }
            $script:ManifestCandidates[[string]$m.name] = [PSCustomObject]@{ Kind = $kind; Output = [string]$m.output }
        }
    }
}

function New-LedgerRow {
    param(
        [Parameter(Mandatory = $true)][object]$Rec,
        [object]$Evidence,
        [Parameter(Mandatory = $true)][object]$EvidenceDir
    )
    $status = 'untested'
    $notes = ''
    $ev = [PSCustomObject]@{ corpus_size = $null; seed = $null; compiler = $null; evidence = $null; first_mismatch = $null }
    if ($Evidence) {
        $verdict = $Evidence.verdict
        $status = 'failed'
        if ($verdict -eq 'MATCH') { $status = 'verified' }
        elseif ($verdict -eq 'COMPILE_FAILED') { $notes = 'candidate failed to compile under the checker' }
        elseif ($verdict -eq 'REF_EXECUTION_FAILURE') { $notes = 'reference raised an execution failure under the generic corpus (domain constraint)' }
        elseif ($verdict -eq 'GEN_EXECUTION_FAILURE') { $notes = 'candidate raised an execution failure under the generic corpus (domain constraint)' }
        $ev.corpus_size = $Evidence.corpus_size
        $ev.seed = $Evidence.seed
        $ev.compiler = $Evidence.compiler
        $ev.evidence = $EvidenceDir
        if ($Evidence.first_mismatch_input) {
            $ev.first_mismatch = [PSCustomObject]@{
                line = $Evidence.first_mismatch_line
                input = $Evidence.first_mismatch_input
                ref = $Evidence.first_mismatch_ref
                gen = $Evidence.first_mismatch_gen
            }
        }
    }
    else {
        $notes = 'no differential evidence recorded; run the M3 checker first'
    }

    # Candidate mapping from the M4/M5 manifests. Never overrides a verdict
    # row: a verified C++ row keeps target C++ and its generated function; a
    # CUDA/hybrid candidate row stays untested unless there is evidence.
    $target = 'C++'
    $generated = $null
    if ($status -ne 'verified' -and $script:ManifestCandidates.ContainsKey([string]$Rec.name)) {
        $ci = $script:ManifestCandidates[[string]$Rec.name]
        $target = $ci.Kind
        if ($ci.Kind -eq 'CUDA') {
            $generated = [string]$Rec.name + '_kernel (device) + ' + [string]$Rec.name + '_host (host wrapper)'
            $notes = 'CUDA candidate staged, NOT parity-verified: ' + $ci.Output
        } else {
            $generated = [string]$Rec.name + '_kernel (device) + ' + [string]$Rec.name + '_host (host wrapper)'
            $notes = 'hybrid candidate staged, NOT parity-verified: ' + $ci.Output
        }
    }

    return [PSCustomObject]@{
        reference_function = [PSCustomObject]@{ name = $Rec.name; file = [string]$Rec.file; line = $Rec.line }
        generated_function = $generated
        target = $target
        classification = $Rec.classification
        dependencies = [PSCustomObject]@{
            externalCalls = @($Rec.externalCalls)
            referenceCallees = @($Rec.referenceCallees)
        }
        parity_status = $status
        evidence = $ev
        notes = $notes
    }
}

function New-Ledger {
    param([string]$OutputPath)

    $invPath = 'build\cuport\inventory.jsonl'
    if (-not (Test-Path $invPath)) { throw "inventory not found: $invPath - run tools\cuport\inventory.ps1 first" }
    Load-CandidateManifests

    $rows = @()
    foreach ($line in Get-Content $invPath) {
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        $rec = $line | ConvertFrom-Json
        $evDir = Join-Path 'build\cuport\evidence' ([string]$rec.name)
        $ev = Get-EvidenceRecord ([string]$rec.name)
        $row = New-LedgerRow -Rec $rec -Evidence $ev -EvidenceDir $evDir
        $rows += $row
    }

    $dir = Split-Path $OutputPath -Parent
    if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
    $jsonLines = @($rows | ForEach-Object { $_ | ConvertTo-Json -Compress -Depth 6 })
    [IO.File]::WriteAllText((Join-Path $PWD $OutputPath), ($jsonLines -join "`n") + "`n", (New-Object Text.UTF8Encoding $false))
    return [PSCustomObject]@{ Total = $rows.Count; Verified = @($rows | Where-Object { $_.parity_status -eq 'verified' }).Count }
}

if ($SelfTest) {
    # RED first: no implementation yet -> the self-test must fail.
    $tmpOut = 'build\cuport\_selftest_ledger.jsonl'
    $result = New-Ledger -OutputPath $tmpOut
    if ($result.Total -lt 1) {
        Write-Host "SELFTEST FAIL: ledger emitted $($result.Total) rows (expected >= 1)"
        exit 1
    }
    $rows = @(Get-Content (Join-Path $PWD $tmpOut) | ForEach-Object { $_ | ConvertFrom-Json })
    if ($rows.Count -lt 1) { Write-Host 'SELFTEST FAIL: ledger has no rows'; exit 1 }
    # Honesty invariant: every verified row must (a) carry an evidence dir
    # that exists, and (b) have a MATCH verdict in that evidence.
    foreach ($row in $rows) {
        if ($row.parity_status -eq 'verified') {
            if (-not $row.evidence.evidence -or -not (Test-Path (Join-Path $PWD $row.evidence.evidence))) {
                Write-Host "SELFTEST FAIL: verified row '$($row.reference_function.name)' has no live evidence dir"
                exit 1
            }
            $evText = Get-Content (Join-Path (Join-Path $PWD $row.evidence.evidence) 'result.txt') -Raw -ErrorAction SilentlyContinue
            $em = [regex]::Match($evText, '(?m)^verdict:\s*(.+)$')
            if (-not $em.Success -or $em.Groups[1].Value.Trim() -ne 'MATCH') {
                Write-Host "SELFTEST FAIL: verified row '$($row.reference_function.name)' is not MATCH in its evidence"
                exit 1
            }
        }
    }
    Write-Host "SELFTEST PASS: $($result.Total) rows, $($result.Verified) verified"
    exit 0
}

$result = New-Ledger -OutputPath $Output
$rows = @(Get-Content (Join-Path $PWD $Output) | ForEach-Object { $_ | ConvertFrom-Json })
$verified = @($rows | Where-Object { $_.parity_status -eq 'verified' })
$failed = @($rows | Where-Object { $_.parity_status -eq 'failed' })
Write-Host "ledger: $($result.Total) rows, $($verified.Count) verified, $($failed.Count) failed, $($result.Total - $verified.Count - $failed.Count) untested"
Write-Host ""
Write-Host "per-classification breakdown (population):"
$pops = @($rows | Group-Object -Property classification | Sort-Object Name)
foreach ($p in $pops) {
    $ps = @($p.Group | Where-Object { $_.parity_status -eq 'verified' })
    $pf = @($p.Group | Where-Object { $_.parity_status -eq 'failed' })
    Write-Host ("  {0,-18} {1,6} rows   {2,3} verified   {3,3} failed   {4,6} untested" -f $p.Name, $p.Count, $ps.Count, $pf.Count, ($p.Count - $ps.Count - $pf.Count))
}
Write-Host ""
Write-Host "note: 'untested' rows span both classes the checker deliberately skips"
Write-Host "      (data-parallel, memory-ops, simd-intrinsic, platform-specific) and"
Write-Host "      scalar-control rows that are simply not yet generated or checked."
Write-Host ""
foreach ($v in $verified) {
    Write-Host ("  [verified] {0,-46} {1}:{2}" -f $v.reference_function.name, $v.reference_function.file, $v.reference_function.line)
}
exit 0
