# tools/cuport/generate.ps1 - CuPort M2: C++ candidate generator (scalar-control).
#
# Stages a C++ transcription of ONE pinned reference function under
# build/cuport/generated/. This is a CANDIDATE producer, never a verifier:
# a candidate counts as ported only after the M3 differential harness proves
# a bit-exact match against the reference on a seeded + boundary corpus.
# A candidate that merely compiles is NOT verified.
#
# ASCII-only. Standalone instrument; not a gate; never touches src/.
param(
    [switch]$SelfTest,
    [string]$Function,
    [string]$Output
)

$ErrorActionPreference = 'Stop'

function Generate-CppCandidate {
    param([Parameter(Mandatory = $true)][string]$Name)

    $invPath = 'build\cuport\inventory.jsonl'
    if (-not (Test-Path $invPath)) {
        throw "inventory not found: $invPath - run tools\cuport\inventory.ps1 first"
    }
    $rec = $null
    foreach ($line in Get-Content $invPath) {
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        $j = $line | ConvertFrom-Json
        if ($j.name -eq $Name) { $rec = $j; break }
    }
    if ($null -eq $rec) { throw "function '$Name' not found in inventory" }

    $srcRel = [string]$rec.file
    $srcPath = Join-Path 'third_party\SVT-AV1\Source\Lib' $srcRel
    if (-not (Test-Path $srcPath)) { throw "reference source not found: $srcPath" }
    $srcLines = Get-Content $srcPath
    $start = [int]$rec.line
    $end = [int]$rec.endLine
    if ($start -lt 1 -or $end -lt $start -or $end -gt $srcLines.Count) {
        throw "bad body range for '$Name': $start-$end"
    }
    $bodyLines = @($srcLines[($start - 1)..($end - 1)])
    $bodyText = $bodyLines -join "`n"

    # Resolve object-like macros (all-caps identifiers) used in the body by
    # searching the pinned reference Source for '#define <ID>'.
    $macroIds = New-Object System.Collections.Generic.SortedSet[string]
    foreach ($mm in [regex]::Matches($bodyText, '\b[A-Z][A-Z0-9_]{2,}\b')) {
        [void]$macroIds.Add($mm.Value)
    }
    $constLines = @()
    $defFiles = Get-ChildItem -Path 'third_party\SVT-AV1\Source' -Recurse -Include '*.h', '*.c' -File
    foreach ($m in $macroIds) {
        $hit = $null
        $pat = '#\s*define\s+' + [regex]::Escape($m) + '\b'
        foreach ($df in $defFiles) {
            $found = Select-String -Path $df.FullName -Pattern $pat | Select-Object -First 1
            if ($found) { $hit = $found; break }
        }
        if ($null -ne $hit) {
            $val = ($hit.Line.Trim() -replace ('#\s*define\s+' + [regex]::Escape($m) + '\s*'), '').Trim()
            $leaf = Split-Path $hit.Path -Leaf
            $constLines += ('constexpr int {0} = {1};  // defined in {2}:{3}' -f $m, $val, $leaf, $hit.LineNumber)
        }
        else {
            $constLines += ('// UNRESOLVED object-like macro: {0}' -f $m)
        }
    }

    # Strip a leading 'static' from the signature so the candidate has external
    # linkage for the harness driver. Only the signature line is touched.
    $fnLines = @($bodyLines)
    $fnLines[0] = $fnLines[0] -replace '^(\s*)static\s+', '$1'

    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine('// CuPort M2 candidate - generated, NOT verified.')
    [void]$sb.AppendLine('// Source: third_party/SVT-AV1/Source/Lib/' + $srcRel + ':' + $start + '-' + $end)
    [void]$sb.AppendLine('// Reference: SVT-AV1, BSD 3-Clause Clear, pinned commit fd116158.')
    [void]$sb.AppendLine('// Counts as ported only when the M3 differential harness proves a')
    [void]$sb.AppendLine('// bit-exact match against the reference on a seeded + boundary corpus.')
    [void]$sb.AppendLine('#include <cstdint>')
    foreach ($c in $constLines) { [void]$sb.AppendLine($c) }
    foreach ($bl in $fnLines) { [void]$sb.AppendLine($bl) }
    return $sb.ToString()
}

if ($SelfTest) {
    $out = Generate-CppCandidate -Name 'av1_get_upscale_convolve_step'
    $fail = $null
    if ($null -eq $out -or $out.Length -lt 10) {
        $fail = 'generator produced no candidate'
    }
    elseif ($out -notmatch [regex]::Escape('av1_get_upscale_convolve_step')) {
        $fail = 'candidate does not mention the function name'
    }
    elseif ($out -notmatch 'RS_SCALE_SUBPEL_BITS\s*=\s*14\b') {
        $fail = 'candidate did not resolve RS_SCALE_SUBPEL_BITS to 14'
    }
    elseif ($out -match '(?m)^\s*static\s+\w') {
        $fail = 'candidate signature still carries static linkage'
    }
    if ($fail) {
        Write-Host "SELFTEST FAIL: $fail"
        exit 1
    }
    Write-Host 'SELFTEST PASS'
    exit 0
}

if ($Function) {
    $cpp = Generate-CppCandidate -Name $Function
    if ($Output) {
        $dir = Split-Path $Output -Parent
        if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
        [IO.File]::WriteAllText((Join-Path $PWD $Output), $cpp, (New-Object Text.UTF8Encoding $false))
        Write-Host "wrote candidate: $Output"
    }
    else {
        Write-Host $cpp
    }
    exit 0
}

Write-Host 'generate.ps1: CuPort M2 candidate generator. Use -SelfTest, or -Function <name> [-Output <path>].'
exit 1