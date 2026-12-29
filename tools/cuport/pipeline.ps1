# tools/cuport/pipeline.ps1 - CuPort: parity pipeline for scalar-control functions.
#
# Orchestrates the M2 -> M3 -> M5 (ledger) loop for a set of harness-handleable
# scalar-control reference functions:
#   generate.ps1  -> C++ candidate + reference C (staged under build/cuport/)
#   difftest.ps1  -> separate ref/gen executables, byte-exact corpus compare
#   ledger.ps1    -> one JSONL row per reference function
#   audit.ps1     -> honesty invariant check
#
# Only functions whose signature the difftest harness can handle (scalar
# integer/unsigned parameter types, 1..4 params, integer-ish return) are
# attempted; the rest stay "untested" in the ledger, never claimed.
#
# A function becomes "verified" only when difftest.ps1 returns MATCH.
# ASCII-only. Standalone instrument; not a gate; never touches src/.
param(
    [switch]$SelfTest,
    [string]$Function = '',
    [string]$ListFile = '',
    [string]$Class = 'scalar-control',
    [int]$Seed = 20261222,
    [int]$RandomCount = 500,
    [int]$MaxFunctions = 0,
    [string]$DomainSpecs = '',
    [switch]$NoLedger
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root

$script:AllowedParamTypes = @('int','int8_t','int16_t','int32_t','int64_t',
    'uint8_t','uint16_t','uint32_t','uint64_t','size_t')
$script:AllowedReturnTypes = @('int','int8_t','int16_t','int32_t','int64_t',
    'uint8_t','uint16_t','uint32_t','uint64_t','size_t')

# Test whether difftest.ps1's signature parser can handle the reference fn:
# scalar integer return, 1..4 scalar integer params, no arrays/pointers/structs.
function Get-SignatureText {
    param([string]$SrcPath, [int]$StartLine, [int]$EndLine)
    $lines = [IO.File]::ReadAllLines($SrcPath)
    $sig = ''
    for ($i = $StartLine - 1; $i -lt $EndLine -and $i -lt $lines.Count; $i++) {
        $t = $lines[$i].Trim()
        if ($sig.Length -eq 0) { $sig = $t } else { $sig = $sig + ' ' + $t }
        if ($sig -match '\{') { break }
    }
    return $sig.Trim()
}

# Returns $true if difftest.ps1 will accept this signature.
function Test-HarnessHandleable {
    param([string]$Signature)
    $m = [regex]::Match($Signature, '^(?:static\s+)?(?:const\s+)?(?<ret>[A-Za-z_]\w*)\s+(?<name>\w+)\s*\((?<params>[^{]*)\)\s*\{')
    if (-not $m.Success) { return $false }
    if ($m.Groups['ret'].Value -notin $script:AllowedReturnTypes) { return $false }
    $paramsRaw = $m.Groups['params'].Value.Trim()
    if ($paramsRaw.Length -eq 0) { return $false }
    $params = @($paramsRaw -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })
    if ($params.Count -lt 1 -or $params.Count -gt 4) { return $false }
    foreach ($p in $params) {
        $pm = [regex]::Match($p, '^(?<t>[A-Za-z_]\w*)\s+(?<n>\w+)$')
        if (-not $pm.Success) { return $false }
        if ($pm.Groups['t'].Value -notin $script:AllowedParamTypes) { return $false }
    }
    return $true
}

function Invoke-Pipeline {
    param(
        [string]$OnlyFunction = '',
        [string]$ListFile = '',
        [string]$Class = 'scalar-control',
        [int]$Seed = 20261222,
        [int]$RandomCount = 500,
        [int]$MaxFunctions = 0,
        [string]$DomainSpecs = ''
    )

    $invPath = Join-Path $root 'build\cuport\inventory.jsonl'
    if (-not (Test-Path -LiteralPath $invPath)) { throw "inventory not found: $invPath - run inventory.ps1 first" }
    $inv = @([IO.File]::ReadAllLines($invPath) | Where-Object { $_.Trim().Length -gt 0 } | ForEach-Object { $_ | ConvertFrom-Json })

    $names = $null
    if ($ListFile) {
        $names = @([IO.File]::ReadAllLines($ListFile) | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })
    }

    $selected = New-Object System.Collections.ArrayList
    foreach ($rec in $inv) {
        if ($OnlyFunction) { if ($rec.name -ne $OnlyFunction) { continue } }
        elseif ($names) { if ($names -notcontains $rec.name) { continue } }
        elseif ($Class) { if ($rec.classification -ne $Class) { continue } }
        [void]$selected.Add($rec)
    }

    # Relative paths: generate.ps1 does Join-Path $PWD $Output, so an absolute
    # Output would break. The pipeline cwd is the repo root (Set-Location above).
    $genDir = 'build\cuport\generated'
    $refDir = 'build\cuport\reference'
    New-Item -ItemType Directory -Path (Join-Path $root $genDir) -Force | Out-Null
    New-Item -ItemType Directory -Path (Join-Path $root $refDir) -Force | Out-Null
    $results = New-Object System.Collections.ArrayList
    $attempted = 0; $matched = 0; $mismatched = 0; $compileFailed = 0; $skipped = 0; $otherFail = 0

    foreach ($rec in $selected) {
        $name = [string]$rec.name
        if ($rec.classification -ne 'scalar-control') { $skipped++; continue }
        $srcPath = Join-Path (Join-Path $root 'third_party\SVT-AV1\Source\Lib') ([string]$rec.file)
        if (-not (Test-Path -LiteralPath $srcPath)) { $skipped++; continue }
        $sig = Get-SignatureText -SrcPath $srcPath -StartLine ([int]$rec.line) -EndLine ([int]$rec.endLine)
        if (-not (Test-HarnessHandleable -Signature $sig)) { $skipped++; continue }
        if ($MaxFunctions -gt 0 -and $attempted -ge $MaxFunctions) { break }

        $attempted++
        $genOut = Join-Path $genDir ($name + '.cpp')
        $refOut = Join-Path $refDir ($name + '.c')
        $genLog = & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\cuport\generate.ps1') -Function $name -Output $genOut -ReferenceC $refOut 2>&1 | Out-String
        if (-not (Test-Path -LiteralPath $genOut)) {
            [void]$results.Add([PSCustomObject]@{ name = $name; status = 'GENERATE_FAILED'; detail = $genLog.Trim() })
            $otherFail++
            continue
        }
        $evDir = Join-Path 'build\cuport\evidence' $name
        $diffArgs = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $root 'tools\cuport\difftest.ps1'),
            '-FunctionName', $name, '-ReferenceC', $refOut, '-CandidateCpp', $genOut,
            '-Seed', [string]$Seed, '-RandomCount', [string]$RandomCount, '-EvidenceDir', $evDir)
        if ($DomainSpecs) { $diffArgs += @('-DomainSpecs', $DomainSpecs) }
        $diffLog = & powershell @diffArgs 2>&1 | Out-String
        $verdict = 'UNKNOWN'
        $resultFile = Join-Path $evDir 'result.txt'
        if (Test-Path -LiteralPath $resultFile) {
            $rm = [regex]::Match([IO.File]::ReadAllText($resultFile), '(?m)^verdict:\s*(.+)$')
            if ($rm.Success) { $verdict = $rm.Groups[1].Value.Trim() }
        }
        if ($verdict -eq 'MATCH') { $matched++ }
        elseif ($verdict -eq 'MISMATCH') { $mismatched++ }
        elseif ($verdict -eq 'COMPILE_FAILED') { $compileFailed++ }
        else { $otherFail++ }
        $short = ($diffLog -split "`r?`n" | Where-Object { $_.Trim().Length -gt 0 } | Select-Object -First 2) -join ' | '
        [void]$results.Add([PSCustomObject]@{ name = $name; status = $verdict; detail = $short.Trim() })
        Write-Host ("[{0}] {1}" -f $verdict, $name)
    }

    $outJson = Join-Path $root 'build\cuport\pipeline_scalar_results.jsonl'
    # Merge by function name with any prior results file, so a single-function
    # re-run (e.g. a domain-constrained re-verify) does not erase the batch
    # manifest.
    $merged = [ordered]@{}
    if (Test-Path -LiteralPath $outJson) {
        foreach ($l in [IO.File]::ReadAllLines($outJson)) {
            if ([string]::IsNullOrWhiteSpace($l)) { continue }
            $j = $l | ConvertFrom-Json
            $merged[[string]$j.name] = $j
        }
    }
    foreach ($r in $results) { $merged[[string]$r.name] = $r }
    [IO.File]::WriteAllText($outJson, ((@($merged.Values | ForEach-Object { $_ | ConvertTo-Json -Compress -Depth 5 })) -join "`n") + "`n", (New-Object Text.UTF8Encoding $false))

    Write-Host ''
    Write-Host ("pipeline: attempted {0}; MATCH {1}; MISMATCH {2}; COMPILE_FAILED {3}; other fail {4}; skipped (not harness-handleable) {5}" -f $attempted, $matched, $mismatched, $compileFailed, $otherFail, $skipped)
    Write-Host "results: $outJson"
    return [PSCustomObject]@{ Attempted = $attempted; Matched = $matched; Mismatched = $mismatched; CompileFailed = $compileFailed; OtherFail = $otherFail; Skipped = $skipped }
}

if ($SelfTest) {
    # Self-test of the signature gate only (the full pipeline is exercised by
    # the real batch). Discriminating: a pointer/struct/float signature must be
    # rejected, a scalar integer signature accepted.
    $ok1 = Test-HarnessHandleable -Signature 'void f(int a, int b) {'
    $ok2 = Test-HarnessHandleable -Signature 'int32_t f(const int32_t* input, int32_t* output, int32_t n) {'
    $ok3 = Test-HarnessHandleable -Signature 'int f(uint16_t a, size_t b) {'
    $ok4 = Test-HarnessHandleable -Signature 'int f(float x) {'
    $ok5 = Test-HarnessHandleable -Signature 'int f(int a) {'
    $t1 = $ok1 -eq $false -and $ok2 -eq $false -and $ok3 -eq $true -and $ok4 -eq $false -and $ok5 -eq $true
    Write-Host ('{0}  T1: harness signature gate: scalar int accepted, pointer/void/float rejected' -f $(if ($t1) { 'PASS' } else { 'FAIL' }))
    $t2 = (Get-SignatureText -SrcPath (Join-Path $PSScriptRoot 'gencuda.ps1') -StartLine 1 -EndLine 5).Length -gt 0
    Write-Host ('{0}  T2: signature text reader works on a real file' -f $(if ($t2) { 'PASS' } else { 'FAIL' }))
    if ($t1 -and $t2) { Write-Host 'SELFTEST: PASS'; exit 0 } else { Write-Host 'SELFTEST: FAIL'; exit 1 }
}

$r = Invoke-Pipeline -OnlyFunction $Function -ListFile $ListFile -Class $Class -Seed $Seed -RandomCount $RandomCount -MaxFunctions $MaxFunctions -DomainSpecs $DomainSpecs
if (-not $NoLedger) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\cuport\ledger.ps1') 2>&1 | Select-Object -First 14 | Out-String | Write-Host
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\cuport\audit.ps1') 2>&1 | Select-Object -First 30 | Out-String | Write-Host
}
exit 0
