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
    [string]$ReferenceC,
    [string]$ListFile,
    [string]$OutputDir,
    [string]$ReferenceDir,
    [string]$Manifest,
    [switch]$WithDependencies,
    [int]$DependencyDepth = 1
)

$ErrorActionPreference = 'Stop'
$script:VendorDefFiles = $null
$script:MacroDefCache = @{}
$script:VendorIndex = $null
$script:InventoryRecords = $null

function Get-VendorIndex {
    if ($null -ne $script:VendorIndex) { return $script:VendorIndex }
    $defines = [System.Collections.Generic.Dictionary[string, object]]::new([System.StringComparer]::Ordinal)
    $enums = [System.Collections.Generic.Dictionary[string, object]]::new([System.StringComparer]::Ordinal)
    $enumKnown = [System.Collections.Generic.Dictionary[string, object]]::new([System.StringComparer]::Ordinal)
    $files = @(Get-ChildItem -Path 'third_party\SVT-AV1\Source' -Recurse -Include '*.h', '*.c' -File)
    foreach ($df in $files) {
        $text = [IO.File]::ReadAllText($df.FullName)
        $leaf = Split-Path $df.FullName -Leaf
        $fileLines = $text -split "`r?`n"
        foreach ($m in [regex]::Matches($text, '(?m)^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)\b')) {
            $id = $m.Groups[1].Value
            if ($defines.ContainsKey($id)) { continue }
            $lineNo = ($text.Substring(0, $m.Index) -split "`n").Count
            $defines[$id] = [PSCustomObject]@{ Path = $df.FullName; Leaf = $leaf; LineNumber = $lineNo; Line = $fileLines[$lineNo - 1] }
        }
        foreach ($em in [regex]::Matches($text, '(?s)\benum\b[^{;]*\{(?<body>[^}]*)\}')) {
            $body = $em.Groups['body'].Value
            $bodyLineStart = ($text.Substring(0, $em.Groups['body'].Index) -split "`n").Count
            $next = [long]0
            $known = $true
            $rows = $body -split "`r?`n"
            for ($bi = 0; $bi -lt $rows.Count; $bi++) {
                $clean = ($rows[$bi] -replace '/\*.*?\*/', '' -replace '//.*$', '').Trim()
                if (-not $clean) { continue }
                foreach ($part in ($clean -split ',')) {
                    $item = $part.Trim()
                    if (-not $item) { continue }
                    $name = ''
                    $hasVal = $false
                    $expr = ''
                    if ($item -match '^([A-Za-z_]\w*)\s*=\s*(.+)$') {
                        $name = $Matches[1]
                        $expr = $Matches[2].Trim()
                        $hasVal = $true
                    } elseif ($item -match '^([A-Za-z_]\w*)$') {
                        $name = $Matches[1]
                    } else {
                        continue
                    }
                    $resolved = $false
                    $num = [long]0
                    if ($hasVal) {
                        if ($expr -match '^(-?\d+)$') {
                            $num = [long]$Matches[1]
                            $resolved = $true
                        } elseif ($expr -match '^([A-Za-z_]\w*)$' -and $enumKnown.ContainsKey($Matches[1])) {
                            $num = [long]$enumKnown[$Matches[1]]
                            $resolved = $true
                        } elseif ($expr -match '^([A-Za-z_]\w*)\s*\+\s*(-?\d+)$' -and $enumKnown.ContainsKey($Matches[1])) {
                            $num = [long]$enumKnown[$Matches[1]] + [long]$Matches[2]
                            $resolved = $true
                        }
                    } elseif ($known) {
                        $num = $next
                        $resolved = $true
                    }
                    if ($resolved) {
                        $known = $true
                        $next = $num + 1
                        $enumKnown[$name] = $num
                        if (-not $enums.ContainsKey($name)) {
                            $enums[$name] = [PSCustomObject]@{ Value = [string]$num; File = $leaf; LineNumber = ($bodyLineStart + $bi) }
                        }
                    } else {
                        $known = $false
                    }
                }
            }
        }
    }
    $script:VendorIndex = @{ Defines = $defines; Enums = $enums }
    return $script:VendorIndex
}

function Resolve-FunctionSource {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [string]$WantFile = '',
        [int]$WantLine = 0
    )

    $invPath = 'build\cuport\inventory.jsonl'
    if (-not (Test-Path $invPath)) {
        throw "inventory not found: $invPath - run tools\cuport\inventory.ps1 first"
    }
    if ($null -eq $script:InventoryRecords) {
        $script:InventoryRecords = @(Get-Content $invPath | Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | ForEach-Object { $_ | ConvertFrom-Json })
    }
    $rec = $null
    foreach ($j in $script:InventoryRecords) {
        if ($j.name -ne $Name) { continue }
        if ($WantFile -and ([string]$j.file -ne $WantFile)) { continue }
        if ($WantLine -gt 0 -and ([int]$j.line -ne $WantLine)) { continue }
        $rec = $j
        break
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
    # fixed point, then emit them in dependency order (topological). The vendor
    # define/enum index is built once per process (see Get-VendorIndex).
    function Resolve-MacroDef([string]$id) {
        if ($script:MacroDefCache.ContainsKey($id)) { return $script:MacroDefCache[$id] }
        $idx = Get-VendorIndex
        if ($idx.Defines.ContainsKey($id)) {
            $hit = $idx.Defines[$id]
            $leaf = $hit.Leaf
            $allLines = Get-Content $hit.Path
            $raw = $hit.Line.Trim()
            $hitLineNo = $hit.LineNumber
            while ($raw -match '\\$' -and $hitLineNo -lt $allLines.Count) {
                $raw = $raw.TrimEnd('\') + ' ' + $allLines[$hitLineNo].Trim()
                $hitLineNo++
            }
            if ($raw -match '^#\s*define\s+' + [regex]::Escape($id) + '\s*\(') {
                $line = ($raw -replace '^#\s*define\s+', '#define ')
                $def = [PSCustomObject]@{ Name = $id; Kind = 'function-like'; Value = $line; File = $leaf; Line = $hitLineNo; Resolved = $true }
                $script:MacroDefCache[$id] = $def
                return $def
            } else {
                $val = ($raw -replace ('#\s*define\s+' + [regex]::Escape($id) + '\s*'), '').Trim()
                # A trailing // comment belongs to the #define line, not to the
                # macro value: carrying it into a constexpr swallowed the
                # terminator (and emitted a second, orphaned comment).
                $val = ($val -replace '\s+//.*$', '').Trim()
                $def = [PSCustomObject]@{ Name = $id; Kind = 'object-like'; Value = $val; File = $leaf; Line = $hitLineNo; Resolved = $true }
                $script:MacroDefCache[$id] = $def
                return $def
            }
        }
        if ($idx.Enums.ContainsKey($id)) {
            $enumHit = $idx.Enums[$id]
            $def = [PSCustomObject]@{ Name = $id; Kind = 'enum-constant'; Value = $enumHit.Value; File = $enumHit.File; Line = $enumHit.LineNumber; Resolved = $true }
            $script:MacroDefCache[$id] = $def
            return $def
        }
        $def = [PSCustomObject]@{ Name = $id; Kind = $null; Value = $null; File = $null; Line = $null; Resolved = $false }
        $script:MacroDefCache[$id] = $def
        return $def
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

function Get-DependencyBundle {
    param(
        [Parameter(Mandatory = $true)][object]$Target,
        [int]$Depth = 1
    )
    if ($Depth -le 0) { return @($Target) }
    $byKey = [System.Collections.Generic.Dictionary[string, object]]::new([System.StringComparer]::Ordinal)
    $byName = [System.Collections.Generic.Dictionary[string, object]]::new([System.StringComparer]::Ordinal)
    foreach ($j in $script:InventoryRecords) {
        $k = [string]$j.file + '|' + [string]$j.line
        $byKey[$k] = $j
        if (-not $byName.ContainsKey([string]$j.name)) { $byName[[string]$j.name] = $j }
    }
    $rootKey = [string]$Target.SrcRel + '|' + [string]$Target.Start
    if (-not $byKey.ContainsKey($rootKey)) { return @($Target) }
    $visited = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::Ordinal)
    $result = New-Object System.Collections.ArrayList
    $stack = New-Object System.Collections.ArrayList
    [void]$stack.Add([PSCustomObject]@{ Rec = $byKey[$rootKey]; Depth = 0; Expanded = $false })
    while ($stack.Count -gt 0) {
        $top = $stack[$stack.Count - 1]
        $key = [string]$top.Rec.file + '|' + [string]$top.Rec.line
        if (-not $top.Expanded) {
            if ($visited.Contains($key)) { $stack.RemoveAt($stack.Count - 1); continue }
            [void]$visited.Add($key)
            $top.Expanded = $true
            if ($top.Depth -lt $Depth) {
                foreach ($callee in @($top.Rec.referenceCallees)) {
                    if (-not $byName.ContainsKey([string]$callee)) { continue }
                    $child = $byName[[string]$callee]
                    $ck = [string]$child.file + '|' + [string]$child.line
                    if (-not $visited.Contains($ck)) {
                        [void]$stack.Add([PSCustomObject]@{ Rec = $child; Depth = ($top.Depth + 1); Expanded = $false })
                    }
                }
            }
        } else {
            if ($key -eq $rootKey) {
                [void]$result.Add($Target)
            } else {
                [void]$result.Add((Resolve-FunctionSource -Name ([string]$top.Rec.name) -WantFile ([string]$top.Rec.file) -WantLine ([int]$top.Rec.line)))
            }
            $stack.RemoveAt($stack.Count - 1)
        }
    }
    return $result.ToArray()
}

function Generate-CppCandidate {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [object]$Resolved = $null
    )

    $src = if ($null -ne $Resolved) { $Resolved } else { Resolve-FunctionSource -Name $Name }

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
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [object]$Resolved = $null,
        [object[]]$Bundle = $null
    )

    $sources = @()
    if ($null -ne $Bundle -and $Bundle.Count -gt 0) {
        $sources = @($Bundle)
    } else {
        $sources = @(if ($null -ne $Resolved) { $Resolved } else { Resolve-FunctionSource -Name $Name })
    }
    $src = $sources[$sources.Count - 1]

    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine('/* Reference: third_party/SVT-AV1/Source/Lib/' + $src.SrcRel + ':' + $src.Start + '-' + $src.End)
    [void]$sb.AppendLine(' * (extracted verbatim, minus static for external linkage)')
    if ($sources.Count -gt 1) {
        [void]$sb.AppendLine(' * Dependency bundle: ' + $sources.Count + ' reference functions, dependencies first.')
    }
    [void]$sb.AppendLine(' * Reference: SVT-AV1, BSD 3-Clause Clear, pinned commit fd116158.')
    [void]$sb.AppendLine(' */')
    [void]$sb.AppendLine('#include <stdint.h>')
    $seenMacros = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::Ordinal)
    foreach ($s in $sources) {
        foreach ($md in $s.Macros) {
            if (-not $seenMacros.Add([string]$md.Name)) { continue }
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
    }
    foreach ($s in $sources) {
        [void]$sb.AppendLine(('/* function {0}: {1}:{2}-{3} */' -f $s.Name, $s.SrcRel, $s.Start, $s.End))
        foreach ($bl in $s.FnLines) { [void]$sb.AppendLine($bl) }
    }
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
    if ($null -eq $fail) {
        # Direct reference dependencies are bundled before the target.
        $targetSrc = Resolve-FunctionSource -Name 'svt_av1_add_film_grain'
        $bundle = @(Get-DependencyBundle -Target $targetSrc -Depth 1)
        $bundleOut = Generate-ReferenceC -Name 'svt_av1_add_film_grain' -Resolved $targetSrc -Bundle $bundle
        if ($bundle.Count -lt 3 -or
            $bundleOut -notmatch 'svt_aom_fgn_copy_rect\(' -or
            $bundleOut -notmatch 'svt_av1_add_film_grain_run\(' -or
            $bundleOut.IndexOf('svt_aom_fgn_copy_rect(', [System.StringComparison]::Ordinal) -ge
                $bundleOut.LastIndexOf('void svt_av1_add_film_grain(', [System.StringComparison]::Ordinal)) {
            $fail = 'dependency bundle did not place direct callees before the target'
        }
    }
    if ($null -eq $fail) {
        # Same-name reference functions must be disambiguated by file + line
        # when a batch target names the occurrence explicitly.
        $invRecs = @(Get-Content 'build\cuport\inventory.jsonl' | Where-Object { $_.Trim() } | ForEach-Object { $_ | ConvertFrom-Json })
        $dup = $invRecs | Group-Object name | Where-Object { $_.Count -gt 1 } | Sort-Object Name | Select-Object -First 1
        if ($null -ne $dup) {
            $rec = $dup.Group[$dup.Group.Count - 1]
            $resolved = Resolve-FunctionSource -Name $dup.Name -WantFile ([string]$rec.file) -WantLine ([int]$rec.line)
            if ($resolved.SrcRel -ne [string]$rec.file -or $resolved.Start -ne [int]$rec.line) {
                $fail = "file+line resolution chose the wrong duplicate for $($dup.Name)"
            }
        }
    }
    if ($fail) {
        Write-Host "SELFTEST FAIL: $fail"
        exit 1
    }
    Write-Host 'SELFTEST PASS'
    exit 0
}

if ($ListFile) {
    if (-not $OutputDir) { $OutputDir = 'build\cuport\generated' }
    if (-not $ReferenceDir) { $ReferenceDir = 'build\cuport\reference' }
    if (-not $Manifest) { $Manifest = 'build\cuport\generation_manifest.jsonl' }
    foreach ($dir in @($OutputDir, $ReferenceDir, (Split-Path -Parent $Manifest))) {
        if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
    }
    $rows = New-Object System.Collections.ArrayList
    $okCount = 0
    $failCount = 0
    foreach ($raw in [IO.File]::ReadAllLines($ListFile)) {
        $line = $raw.Trim()
        if ($line.Length -eq 0 -or $line.StartsWith('#')) { continue }
        $parts = @($line -split '\|')
        $name = $parts[0].Trim()
        $wantFile = if ($parts.Count -gt 1) { $parts[1].Trim() } else { '' }
        $wantLine = if ($parts.Count -gt 2) { [int]$parts[2].Trim() } else { 0 }
        try {
            $src = Resolve-FunctionSource -Name $name -WantFile $wantFile -WantLine $wantLine
            $stem = ($name -replace '[^A-Za-z0-9_]', '_') + '__' + $src.Start
            $cppRel = Join-Path $OutputDir ($stem + '.cpp')
            $refRel = Join-Path $ReferenceDir ($stem + '.c')
            $cpp = Generate-CppCandidate -Name $name -Resolved $src
            $bundle = @($src)
            if ($WithDependencies) { $bundle = @(Get-DependencyBundle -Target $src -Depth $DependencyDepth) }
            $c = Generate-ReferenceC -Name $name -Resolved $src -Bundle $bundle
            $depNames = @()
            if ($bundle.Count -gt 1) {
                for ($bi = 0; $bi -lt $bundle.Count - 1; ++$bi) { $depNames += [string]$bundle[$bi].Name }
            }
            [IO.File]::WriteAllText((Join-Path $PWD $cppRel), $cpp, (New-Object Text.UTF8Encoding $false))
            [IO.File]::WriteAllText((Join-Path $PWD $refRel), $c, (New-Object Text.UTF8Encoding $false))
            [void]$rows.Add([PSCustomObject]@{
                name = $name
                file = $src.SrcRel
                line = $src.Start
                endLine = $src.End
                status = 'generated'
                candidate_cpp = $cppRel
                reference_c = $refRel
                dependency_functions = @($depNames)
                error = ''
            })
            $okCount++
        } catch {
            [void]$rows.Add([PSCustomObject]@{
                name = $name
                file = $wantFile
                line = $wantLine
                endLine = 0
                status = 'GENERATE_FAILED'
                candidate_cpp = ''
                reference_c = ''
                dependency_functions = @()
                error = $_.Exception.Message
            })
            $failCount++
        }
    }
    $json = ($rows | ForEach-Object { $_ | ConvertTo-Json -Compress -Depth 5 }) -join "`n"
    [IO.File]::WriteAllText((Join-Path $PWD $Manifest), ($json + "`n"), (New-Object Text.UTF8Encoding $false))
    Write-Host ("batch: generated {0}; failed {1}; manifest {2}" -f $okCount, $failCount, $Manifest)
    if ($failCount -gt 0) { exit 1 }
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
        $srcForC = Resolve-FunctionSource -Name $Function
        $bundleForC = @($srcForC)
        if ($WithDependencies) { $bundleForC = @(Get-DependencyBundle -Target $srcForC -Depth $DependencyDepth) }
        $c = Generate-ReferenceC -Name $Function -Resolved $srcForC -Bundle $bundleForC
        $dir = Split-Path $ReferenceC -Parent
        if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
        [IO.File]::WriteAllText((Join-Path $PWD $ReferenceC), $c, (New-Object Text.UTF8Encoding $false))
        Write-Host "wrote reference C: $ReferenceC"
    }
    exit 0
}

Write-Host 'generate.ps1: CuPort M2 candidate generator. Use -SelfTest, or -Function <name> [-Output <path>] [-ReferenceC <path>].'
exit 1
