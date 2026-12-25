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
    [string]$Output,
    [string]$ReferenceC
)

$ErrorActionPreference = 'Stop'

function Resolve-FunctionSource {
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

    # Resolve macros used in the body, expanding nested macro references to a
    # fixed point, then emit them in dependency order (topological).
    $defFiles = Get-ChildItem -Path 'third_party\SVT-AV1\Source' -Recurse -Include '*.h', '*.c' -File

    function Resolve-MacroDef([string]$id) {
        $pat = '#\s*define\s+' + [regex]::Escape($id) + '\b'
        $hit = $null
        foreach ($df in $defFiles) {
            # Macro names are case-sensitive in C: an unqualified Select-String
            # matched `#define inline __inline` for the lookup of `INLINE`.
            $found = Select-String -CaseSensitive -Path $df.FullName -Pattern $pat | Select-Object -First 1
            if ($found) { $hit = $found; break }
        }
        if ($null -eq $hit) {
            $enumPat = '^\s*' + [regex]::Escape($id) + '\s*=\s*(-?\d+)\s*,?\s*(?://|$)'
            foreach ($df in $defFiles) {
                $enumHit = Select-String -CaseSensitive -Path $df.FullName -Pattern $enumPat | Select-Object -First 1
                if ($enumHit) {
                    $leaf = Split-Path $enumHit.Path -Leaf
                    $val = [regex]::Match($enumHit.Line, '=\s*(-?\d+)').Groups[1].Value
                    return [PSCustomObject]@{ Name = $id; Kind = 'enum-constant'; Value = $val; File = $leaf; Line = $enumHit.LineNumber; Resolved = $true }
                }
            }
            return [PSCustomObject]@{ Name = $id; Kind = $null; Value = $null; File = $null; Line = $null; Resolved = $false }
        }
        $leaf = Split-Path $hit.Path -Leaf
        $allLines = Get-Content $hit.Path
        $raw = $hit.Line.Trim()
        $hitLineNo = $hit.LineNumber
        while ($raw -match '\\$' -and $hitLineNo -lt $allLines.Count) {
            $raw = $raw.TrimEnd('\') + ' ' + $allLines[$hitLineNo].Trim()
            $hitLineNo++
        }
        if ($raw -match '^#\s*define\s+' + [regex]::Escape($id) + '\s*\(') {
            $line = ($raw -replace '^#\s*define\s+', '#define ')
            return [PSCustomObject]@{ Name = $id; Kind = 'function-like'; Value = $line; File = $leaf; Line = $hitLineNo; Resolved = $true }
        }
        else {
            $val = ($raw -replace ('#\s*define\s+' + [regex]::Escape($id) + '\s*'), '').Trim()
            # A trailing // comment belongs to the #define line, not to the
            # macro value: carrying it into a constexpr swallowed the
            # terminator (and emitted a second, orphaned comment).
            $val = ($val -replace '\s+//.*$', '').Trim()
            return [PSCustomObject]@{ Name = $id; Kind = 'object-like'; Value = $val; File = $leaf; Line = $hitLineNo; Resolved = $true }
        }
    }

    $macroIds = New-Object System.Collections.Generic.SortedSet[string]
    foreach ($mm in [regex]::Matches($bodyText, '\b[A-Z][A-Z0-9_]{2,}\b')) { [void]$macroIds.Add($mm.Value) }

    $allDefs = @{}
    $frontier = New-Object System.Collections.Generic.SortedSet[string]
    foreach ($m in $macroIds) { [void]$frontier.Add($m) }
    $seen = New-Object System.Collections.Generic.SortedSet[string]
    $guard = 0
    while ($frontier.Count -gt 0 -and $guard -lt 40) {
        $guard++
        $next = New-Object System.Collections.Generic.SortedSet[string]
        foreach ($m in $frontier) {
            if ($seen.Contains($m)) { continue }
            [void]$seen.Add($m)
            $def = Resolve-MacroDef $m
            $allDefs[$m] = $def
            if (-not $def.Resolved) { continue }
            foreach ($mm in [regex]::Matches($def.Value, '\b[A-Z][A-Z0-9_]{2,}\b')) {
                $id = $mm.Value
                if ($id -ne $m -and -not $seen.Contains($id)) { [void]$next.Add($id) }
            }
        }
        $frontier = $next
    }

    # Emit in dependency order (deps before dependents), alphabetical within
    # levels, to tolerate cycles without looping forever.
    $deps = @{}
    foreach ($k in $allDefs.Keys) {
        $d = [System.Collections.Generic.HashSet[string]]::new()
        if ($allDefs[$k].Resolved) {
            foreach ($mm in [regex]::Matches($allDefs[$k].Value, '\b[A-Z][A-Z0-9_]{2,}\b')) {
                $id = $mm.Value
                if ($id -ne $k -and $allDefs.ContainsKey($id)) { [void]$d.Add($id) }
            }
        }
        $deps[$k] = $d
    }
    $ordered = @()
    $emitted = New-Object System.Collections.Generic.HashSet[string]
    $done = @{}
    foreach ($k in @($allDefs.Keys | Sort-Object)) {
        $stack = @($k); $seenTmp = New-Object System.Collections.Generic.HashSet[string]
        while ($stack.Count -gt 0) {
            $cur = $stack[$stack.Count - 1]
            if ($seenTmp.Contains($cur)) { $stack = @($stack | Where-Object { $_ -ne $cur }); break }
            if ($emitted.Contains($cur)) { $stack = @($stack | Where-Object { $_ -ne $cur }); continue }
            [void]$seenTmp.Add($cur)
            $found = $false
            foreach ($d in $deps[$cur]) {
                if (-not $emitted.Contains($d)) { $stack += $d; $found = $true; break }
            }
            if (-not $found) { $ordered += $allDefs[$cur]; [void]$emitted.Add($cur); $stack = @($stack | Where-Object { $_ -ne $cur }) }
        }
    }
    # Defensive: any unemitted (cycle) items still land, alphabetical.
    foreach ($k in @($allDefs.Keys | Sort-Object)) {
        if (-not $emitted.Contains($k)) { $ordered += $allDefs[$k]; [void]$emitted.Add($k) }
    }
    $macroDefs = @($ordered)

    # Strip a leading 'static' from the signature so the output has external
    # linkage for the harness driver. Only the signature line is touched.
    $fnLines = @($bodyLines)
    $fnLines[0] = $fnLines[0] -replace '^(\s*)static\s+', '$1'

    return [PSCustomObject]@{
        Name      = $Name
        SrcRel    = $srcRel
        Start     = $start
        End       = $end
        BodyLines = @($bodyLines)
        FnLines   = @($fnLines)
        Macros    = @($macroDefs)
    }
}

function Generate-CppCandidate {
    param([Parameter(Mandatory = $true)][string]$Name)

    $src = Resolve-FunctionSource -Name $Name

    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine('// CuPort M2 candidate - generated, NOT verified.')
    [void]$sb.AppendLine('// Source: third_party/SVT-AV1/Source/Lib/' + $src.SrcRel + ':' + $src.Start + '-' + $src.End)
    [void]$sb.AppendLine('// Reference: SVT-AV1, BSD 3-Clause Clear, pinned commit fd116158.')
    [void]$sb.AppendLine('// Counts as ported only when the M3 differential harness proves a')
    [void]$sb.AppendLine('// bit-exact match against the reference on a seeded + boundary corpus.')
    [void]$sb.AppendLine('#include <cstdint>')
    foreach ($md in $src.Macros) {
        if ($md.Resolved) {
            if ($md.Kind -eq 'function-like') {
                [void]$sb.AppendLine('// defined in ' + $md.File + ':' + $md.Line)
                [void]$sb.AppendLine($md.Value)
            }
            elseif ($md.Kind -eq 'enum-constant') {
                [void]$sb.AppendLine(('constexpr int {0} = {1};  // defined in {2}:{3}' -f $md.Name, $md.Value, $md.File, $md.Line))
            }
            else {
                # Object-like macros: if the value is an integer constant, emit
                # a constexpr; otherwise (a C keyword like `inline`, or any
                # non-constant), emit a #define directive verbatim.
                if ($md.Value -match '^-?\d+$') {
                    [void]$sb.AppendLine(('constexpr int {0} = {1};  // defined in {2}:{3}' -f $md.Name, $md.Value, $md.File, $md.Line))
                } else {
                    [void]$sb.AppendLine(('#define {0} {1}  // defined in {2}:{3}' -f $md.Name, $md.Value, $md.File, $md.Line))
                }
            }
        }
        else {
            [void]$sb.AppendLine(('// UNRESOLVED object-like macro: {0}' -f $md.Name))
        }
    }
    foreach ($bl in $src.FnLines) { [void]$sb.AppendLine($bl) }
    return $sb.ToString()
}

function Generate-ReferenceC {
    param([Parameter(Mandatory = $true)][string]$Name)

    $src = Resolve-FunctionSource -Name $Name

    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine('/* Reference: third_party/SVT-AV1/Source/Lib/' + $src.SrcRel + ':' + $src.Start + '-' + $src.End)
    [void]$sb.AppendLine(' * (extracted verbatim, minus static for external linkage)')
    [void]$sb.AppendLine(' * Reference: SVT-AV1, BSD 3-Clause Clear, pinned commit fd116158.')
    [void]$sb.AppendLine(' */')
    [void]$sb.AppendLine('#include <stdint.h>')
    foreach ($md in $src.Macros) {
        if ($md.Resolved) {
            if ($md.Kind -eq 'function-like') {
                [void]$sb.AppendLine('/* defined in ' + $md.File + ':' + $md.Line + ' */')
                [void]$sb.AppendLine($md.Value)
            }
            else {
                [void]$sb.AppendLine(('#define {0} {1} /* {2}:{3} */' -f $md.Name, $md.Value, $md.File, $md.Line))
            }
        }
        else {
            [void]$sb.AppendLine(('/* UNRESOLVED object-like macro: {0} */' -f $md.Name))
        }
    }
    foreach ($bl in $src.FnLines) { [void]$sb.AppendLine($bl) }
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
    if ($null -eq $fail) {
        $ref = Generate-ReferenceC -Name 'av1_get_upscale_convolve_step'
        if ($null -eq $ref -or $ref.Length -lt 10) {
            $fail = 'generator produced no reference C'
        }
        elseif ($ref -notmatch [regex]::Escape('av1_get_upscale_convolve_step')) {
            $fail = 'reference C does not mention the function name'
        }
        elseif ($ref -notmatch '#\s*define\s+RS_SCALE_SUBPEL_BITS\s+14\b') {
            $fail = 'reference C did not resolve RS_SCALE_SUBPEL_BITS to 14'
        }
        elseif ($ref -match '(?m)^\s*static\s+\w') {
            $fail = 'reference C still carries static linkage'
        }
    }
    if ($null -eq $fail) {
        # Function-like macro handling (count_units_in_tile uses AOMMAX(x, y)):
        # it must be emitted verbatim as a #define, never as a broken constexpr.
        $fn = Generate-CppCandidate -Name 'count_units_in_tile'
        if ($null -eq $fn -or $fn.Length -lt 10) {
            $fail = 'generator produced no candidate for count_units_in_tile'
        }
        elseif ($fn -match 'constexpr int AOMMAX\s*=\s*\(') {
            $fail = 'function-like macro AOMMAX emitted as a broken constexpr'
        }
        elseif ($fn -notmatch '#\s*define\s+AOMMAX\s*\(') {
            $fail = 'function-like macro AOMMAX not emitted verbatim as #define'
        }
    }
    if ($null -eq $fail) {
        # Enum constant resolution (svt_aom_get_tpl_group_level uses ENC_M5/M8):
        # must emit the constant as a constexpr int, not an unresolved comment.
        $enumOut = Generate-CppCandidate -Name 'svt_aom_get_tpl_group_level'
        if ($null -eq $enumOut -or $enumOut.Length -lt 10) {
            $fail = 'generator produced no candidate for svt_aom_get_tpl_group_level'
        }
        elseif ($enumOut -notmatch 'constexpr int ENC_M5 = 5\b') {
            $fail = 'enum constant ENC_M5 not emitted as constexpr int = 5'
        }
    }
    if ($null -eq $fail) {
        # Macro name lookup is case-sensitive: INLINE is `#define INLINE inline`
        # (definitions.h:36), NOT the lowercase `#define inline __inline`
        # (definitions.h:29). The lookup used a case-insensitive Select-String,
        # so INLINE resolved to __inline before this check existed.
        $inlineOut = Generate-CppCandidate -Name 'derive_ssim_threshold_factor_for_tx_type_search'
        if ($null -eq $inlineOut -or $inlineOut.Length -lt 10) {
            $fail = 'generator produced no candidate for derive_ssim_threshold_factor_for_tx_type_search'
        }
        elseif ($inlineOut -match '(?m)^\s*constexpr\s+int\s+INLINE\s*=') {
            $fail = 'INLINE object-like macro emitted as constexpr int'
        }
        elseif ($inlineOut -notmatch '(?m)^#\s*define\s+INLINE\s+inline\b') {
            $fail = 'INLINE did not resolve case-sensitively to the definitions.h:36 value'
        }
        # An object-like macro whose value has a trailing // comment must
        # still emit a parseable constant (the comment cannot swallow the ';').
        $rateOut = Generate-CppCandidate -Name 'av1_txt_rate_est'
        if ($rateOut -match '(?m)^\s*constexpr\s+int\s+EXT_TX_SIZES\s*=[^;]*//') {
            $fail = 'EXT_TX_SIZES constexpr swallowed its terminator by a trailing // comment'
        }
        if ($rateOut -notmatch '(?m)^(?:constexpr\s+int\s+EXT_TX_SIZES\s*=\s*4\s*;|#\s*define\s+EXT_TX_SIZES\s+4\b)') {
            $fail = 'EXT_TX_SIZES did not resolve to 4 as a parseable constant'
        }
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
    if ($ReferenceC) {
        $c = Generate-ReferenceC -Name $Function
        $dir = Split-Path $ReferenceC -Parent
        if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
        [IO.File]::WriteAllText((Join-Path $PWD $ReferenceC), $c, (New-Object Text.UTF8Encoding $false))
        Write-Host "wrote reference C: $ReferenceC"
    }
    exit 0
}

Write-Host 'generate.ps1: CuPort M2 candidate generator. Use -SelfTest, or -Function <name> [-Output <path>] [-ReferenceC <path>].'
exit 1
