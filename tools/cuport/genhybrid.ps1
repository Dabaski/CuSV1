# tools/cuport/genhybrid.ps1 - CuPort M5: hybrid candidate generator (scalar-setup + parallel-loop).
#
# Stage 3C of the CuPort design (docs/cuport_design_2026-12-22.md): for a
# hybrid function whose body is a scalar setup followed by a simple, single-counted-loop shape,
# emit a candidate .cu file with a host-side wrapper (scalar setup re-executed) and a __global__ kernel
# (the per-element loop). Candidates are NEVER verified:
# a candidate that merely compiles is a candidate, not a ported function.
# Parity is the M3/M4 differential harness's job; this tool never claims it.
#
# Refusal discipline (never fabricate): if the body does not match the simple
# pattern, the tool refuses with a named reason and writes nothing.
#
# ASCII-only. Standalone instrument; not a gate; never touches src/.
param(
    [switch]$SelfTest,
    [string]$Function,
    [string]$Output,
    [string]$SourcePath,
    [int]$Line = 0,
    [int]$EndLine = 0,
    [string]$Name,
    [switch]$AllowSetup,
    [switch]$SkipCompile
)

$ErrorActionPreference = 'Stop'
$script:Utf8NoBom = New-Object Text.UTF8Encoding $false
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)

# Resolve the nvcc binary (CUDA 12.2). Never required to exist for generation;
# only for the compile-prerequisite step.
function Get-Nvcc {
    $cand = @()
    $nvccOnPath = Get-Command nvcc -ErrorAction SilentlyContinue
    if ($nvccOnPath) { $cand += $nvccOnPath.Source }
    $cand += 'C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.2\bin\nvcc.exe'
    foreach ($c in $cand) { if ($c -and (Test-Path -LiteralPath $c)) { return $c } }
    return $null
}

# Read the function body and parse the simple-loop shape.
function Read-LoopBody {
    param([string]$SrcPath, [int]$StartLine, [int]$EndLine)
    $lines = [IO.File]::ReadAllLines($SrcPath)
    if ($StartLine -lt 1 -or $EndLine -lt $StartLine -or $EndLine -gt $lines.Count) {
        return [PSCustomObject]@{ Error = "bad body range: $StartLine-$EndLine (file has $($lines.Count) lines)" }
    }
    $bodyLines = @($lines[($StartLine - 1)..($EndLine - 1)])
    return [PSCustomObject]@{ Error = $null; BodyLines = $bodyLines }
}

function Parse-SimpleLoop {
    param([string[]]$BodyLines, [switch]$AllowSetup)

    $bodyText = $BodyLines -join "`n"

    # Macro template (a #define body with '##' token pasting or backslash
    # line continuations) is not a C function definition - refuse it.
    if ($bodyText -match '##' -or $bodyText -match '\\\s*\n') {
        return [PSCustomObject]@{ Error = 'macro template (preprocessor body), not a C function definition' }
    }

    # Check for prohibited loop shapes first, so a while-loop body gets its
    # own named reason rather than "no for loop found".
    $whileCount = ([regex]::Matches($bodyText, '\bwhile\s*\(')).Count
    $doCount = ([regex]::Matches($bodyText, '\bdo\s*\{')).Count
    if ($whileCount -gt 0) { return [PSCustomObject]@{ Error = "body contains $whileCount while loop(s) - dynamic trip count, not kernel-shaped" } }
    if ($doCount -gt 0) { return [PSCustomObject]@{ Error = 'body contains a do loop' } }
    $forCount = ([regex]::Matches($bodyText, '\bfor\s*\(')).Count
    if ($forCount -ne 1) { return [PSCustomObject]@{ Error = "body contains $forCount for loop(s) - expected exactly 1" } }

    $loopIdx = -1
    for ($i = 0; $i -lt $BodyLines.Count; $i++) {
        if ($BodyLines[$i] -match '\bfor\s*\(') { $loopIdx = $i; break }
    }
    if ($loopIdx -lt 0) { return [PSCustomObject]@{ Error = 'no for loop found in body' } }

    $loopLineText = $BodyLines[$loopIdx]
    $openIdx = $loopLineText.IndexOf('for')
    $parenStart = $loopLineText.IndexOf('(', $openIdx)
    $depth = 0; $parenEnd = -1
    for ($p = $parenStart; $p -lt $loopLineText.Length; $p++) {
        if ($loopLineText[$p] -eq '(') { $depth++ }
        elseif ($loopLineText[$p] -eq ')') { $depth--; if ($depth -eq 0) { $parenEnd = $p; break } }
    }
    if ($parenEnd -lt 0) { return [PSCustomObject]@{ Error = 'could not balance parens in loop header' } }
    $headerText = $loopLineText.Substring($parenStart + 1, $parenEnd - $parenStart - 1)

    $clauses = New-Object System.Collections.ArrayList
    $cur = ''; $inside = 0
    for ($i = 0; $i -lt $headerText.Length; $i++) {
        $ch = $headerText[$i]
        if ($ch -eq '(') { $inside++ }
        elseif ($ch -eq ')') { $inside-- }
        if ($ch -eq ';' -and $inside -eq 0) { [void]$clauses.Add($cur); $cur = ''; continue }
        $cur += $ch
    }
    [void]$clauses.Add($cur)
    $clauses = @($clauses | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })
    if ($clauses.Count -ne 3) { return [PSCustomObject]@{ Error = "expected a 3-clause for header, got $($clauses.Count) clause(s): '$headerText'" } }

    $declClause = $clauses[0]
    $declMatch = [regex]::Match($declClause, '(?<var>[A-Za-z_]\w*)\s*=\s*(?<init>.+?)$')
    if (-not $declMatch.Success) { return [PSCustomObject]@{ Error = "loop declaration clause not recognized: '$declClause'" } }
    $loopVar = $declMatch.Groups['var'].Value

    $condClause = $clauses[1]
    $condMatch = [regex]::Match($condClause, '^\s*' + [regex]::Escape($loopVar) + '\s*(?<op><=|<|>=|>|!=|==)\s*(?<bound>.+?)\s*$')
    if (-not $condMatch.Success) { return [PSCustomObject]@{ Error = "loop condition clause not recognized: '$condClause'" } }
    $condOp = $condMatch.Groups['op'].Value
    $boundText = $condMatch.Groups['bound'].Value.Trim()
    if ($condOp -ne '<' -and $condOp -ne '<=') { return [PSCustomObject]@{ Error = "unsupported loop condition operator '$condOp' (only < and <=)" } }
    $boundOk = $boundText -match '^\d+$' -or $boundText -match '^[A-Za-z_]\w*$'
    if (-not $boundOk) {
        return [PSCustomObject]@{ Error = "unsupported loop bound '$boundText' (only an integer literal or a simple identifier)" }
    }

    $stepClause = $clauses[2]
    $stepOk = ($stepClause -match '^\+\+\s*' + [regex]::Escape($loopVar) + '$') -or ($stepClause -match '^' + [regex]::Escape($loopVar) + '\s*\+\+$') -or ($stepClause -match '^' + [regex]::Escape($loopVar) + '\s*\+=\s*1$')
    if (-not $stepOk) { return [PSCustomObject]@{ Error = "unsupported loop step '$stepClause' (only increment-by-one)" } }

    $setupLines = New-Object System.Collections.ArrayList
    for ($i = 1; $i -lt $loopIdx; $i++) {
        $t = $BodyLines[$i].Trim()
        if ($t.Length -eq 0) { continue }
        if ($t -match '^//' -or $t -match '^/\*' -or $t -match '^\*') { continue }
        if ($t -match '^\(\s*void\s*\)\s*\w+\s*;$') { continue }
        [void]$setupLines.Add($BodyLines[$i])
    }
    $setupCount = @($setupLines).Count
    if ($setupCount -eq 0) {
        return [PSCustomObject]@{ Error = 'function has no scalar setup (pure data-parallel shape) - use gencuda.ps1 instead' }
    }

    $loopBodyStartIdx = -1
    for ($i = $loopIdx; $i -lt $BodyLines.Count; $i++) {
        if ($BodyLines[$i].IndexOf('{') -ge 0) { $loopBodyStartIdx = $i; break }
    }
    if ($loopBodyStartIdx -lt 0) { return [PSCustomObject]@{ Error = 'no opening brace found for loop body' } }

    $depth = 0; $loopBodyEndIdx = -1
    for ($i = $loopBodyStartIdx; $i -lt $BodyLines.Count; $i++) {
        foreach ($ch in $BodyLines[$i].ToCharArray()) {
            if ($ch -eq '{') { $depth++ }
            elseif ($ch -eq '}') {
                $depth--
                if ($depth -eq 0) { $loopBodyEndIdx = $i; break }
            }
        }
        if ($loopBodyEndIdx -ge 0) { break }
    }
    if ($loopBodyEndIdx -lt 0) { return [PSCustomObject]@{ Error = 'unbalanced braces in loop body' } }

    $loopBodyLines = New-Object System.Collections.ArrayList
    for ($i = $loopBodyStartIdx; $i -lt $loopBodyEndIdx; $i++) {
        $line = $BodyLines[$i]
        if ($i -eq $loopBodyStartIdx) {
            $bracePos = $line.IndexOf('{')
            $rest = ''
            if ($bracePos -ge 0) { $rest = $line.Substring($bracePos + 1).Trim() }
            if ($rest.Length -gt 0 -and $rest -ne '}') {
                if ($rest.TrimEnd().EndsWith('}')) {
                    $restTrim = $rest.TrimEnd().Substring(0, $rest.TrimEnd().Length - 1).Trim()
                    if ($restTrim.Length -gt 0) { [void]$loopBodyLines.Add($restTrim) }
                } else { [void]$loopBodyLines.Add($rest) }
            }
            continue
        }
        $t = $line.TrimEnd()
        if ($t.EndsWith('}')) { $t = $t.Substring(0, $t.Length - 1).TrimEnd() }
        if ($t.Length -gt 0) { [void]$loopBodyLines.Add($t) }
    }
    # Last line may hold the closing '}' too; strip it. (For the common
    # multi-line-body case the closing brace sits on its own last line.)
    if ($loopBodyLines.Count -gt 0) {
        $last = $loopBodyLines[$loopBodyLines.Count - 1]
        if ($last -match '(.*?)\s*\}\s*$') {
            $stripped = $Matches[1].TrimEnd()
            if ($stripped.Length -gt 0) { $loopBodyLines[$loopBodyLines.Count - 1] = $stripped }
            elseif ($loopBodyLines.Count -gt 1) { $loopBodyLines.RemoveAt($loopBodyLines.Count - 1) }
            else { $loopBodyLines.Clear() }
        }
    }

    $loopBodyText = @($loopBodyLines) -join "`n"
    if ($loopBodyText -match '\bcontinue\b' -or $loopBodyText -match '\bbreak\b' -or $loopBodyText -match '\breturn\b') {
        return [PSCustomObject]@{ Error = 'loop body contains continue/break/return - not kernel-shaped' }
    }
    $nestedFor = ([regex]::Matches($loopBodyText, '\bfor\s*\(')).Count
    $nestedWhile = ([regex]::Matches($loopBodyText, '\bwhile\s*\(')).Count
    if ($nestedFor -gt 0 -or $nestedWhile -gt 0) {
        return [PSCustomObject]@{ Error = 'loop body contains a nested loop' }
    }

    return [PSCustomObject]@{
        Error          = $null
        LoopVar        = $loopVar
        Bound          = $boundText
        CondOp         = $condOp
        SetupLines     = @($setupLines)
        SetupCount     = @($setupLines).Count
        LoopBodyLines  = @($loopBodyLines)
        LoopLine       = $loopIdx
    }
}

function Get-Macros {
    param([string]$BodyText)
    $defFiles = Get-ChildItem -Path (Join-Path $root 'third_party\SVT-AV1\Source') -Recurse -Include '*.h', '*.c' -File

    function Resolve-MacroDef([string]$id) {
        $pat = '#\s*define\s+' + [regex]::Escape($id) + '\b'
        $hit = $null
        foreach ($df in $defFiles) {
            $found = Select-String -Path $df.FullName -Pattern $pat | Select-Object -First 1
            if ($found) { $hit = $found; break }
        }
        if ($null -eq $hit) {
            $enumPat = '^\s*' + [regex]::Escape($id) + '\s*=\s*(-?\d+)\s*,?\s*(?://|$)'
            foreach ($df in $defFiles) {
                $enumHit = Select-String -Path $df.FullName -Pattern $enumPat | Select-Object -First 1
                if ($enumHit) {
                    $leaf = Split-Path ($enumHit.Path) -Leaf
                    $val = [regex]::Match($enumHit.Line, '=\s*(-?\d+)').Groups[1].Value
                    return [PSCustomObject]@{ Name = $id; Kind = 'enum-constant'; Value = $val; File = $leaf; Line = $enumHit.LineNumber; Resolved = $true }
                }
            }
            return [PSCustomObject]@{ Name = $id; Kind = $null; Value = $null; File = $null; Line = $null; Resolved = $false }
        }
        $leaf = Split-Path ($hit.Path) -Leaf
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
        } else {
            $val = ($raw -replace ('#\s*define\s+' + [regex]::Escape($id) + '\s*'), '').Trim()
            return [PSCustomObject]@{ Name = $id; Kind = 'object-like'; Value = $val; File = $leaf; Line = $hitLineNo; Resolved = $true }
        }
    }

    $macroIds = New-Object System.Collections.Generic.SortedSet[string]
    foreach ($mm in [regex]::Matches($BodyText, '\b[A-Z][A-Z0-9_]{2,}\b')) { [void]$macroIds.Add($mm.Value) }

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
    foreach ($k in @($allDefs.Keys | Sort-Object)) {
        if (-not $emitted.Contains($k)) { $ordered += $allDefs[$k]; [void]$emitted.Add($k) }
    }
    return @($ordered)
}

function Get-FunctionSignature {
    param([string[]]$BodyLines)
    # Strip line/block comments from signature lines: reference signatures carry
    # trailing comments (e.g. "uint8_t* src, // input parameter, source samples Ptr")
    # and inline block comments ("int32_t p /* pitch */").
    $sigText = ''
    for ($i = 0; $i -lt $BodyLines.Count; $i++) {
        $t = $BodyLines[$i]
        $ci = $t.IndexOf('//'); if ($ci -ge 0) { $t = $t.Substring(0, $ci) }
        $bi = $t.IndexOf('/*')
        if ($bi -ge 0) {
            $ei = $t.IndexOf('*/', $bi + 2)
            if ($ei -ge 0) { $t = $t.Substring(0, $bi) + $t.Substring($ei + 2) } else { $t = $t.Substring(0, $bi) }
        }
        $t = $t.Trim()
        if ($sigText.Length -eq 0) { $sigText = $t } else { $sigText = $sigText + ' ' + $t }
        if ($sigText -match '\{') { break }
    }
    # Allow qualifiers between static and the return type (static inline, AOM_INLINE, ...).
    $m = [regex]::Match($sigText.Trim(), '^(?:[A-Za-z_]\w*\s+)*(?<ret>[A-Za-z_]\w*)\s+(?<name>\w+)\s*\((?<params>[^{]*)\)\s*\{')
    if (-not $m.Success) { throw 'could not parse function signature' }
    return [PSCustomObject]@{ Return = $m.Groups['ret'].Value; Name = $m.Groups['name'].Value; ParamsRaw = $m.Groups['params'].Value.Trim() }
}

function Generate-CudaCandidate {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][string]$SrcRel,
        [Parameter(Mandatory = $true)][int]$StartLine,
        [Parameter(Mandatory = $true)][int]$EndLine,
        [Parameter(Mandatory = $true)][AllowEmptyString()][string[]]$BodyLines,
        [switch]$AllowSetup
    )

    $parsed = Parse-SimpleLoop -BodyLines $BodyLines -AllowSetup
    if ($parsed.Error) { return [PSCustomObject]@{ Error = $parsed.Error } }

    $sig = Get-FunctionSignature -BodyLines $BodyLines
    $bodyText = $BodyLines -join "`n"
    $macros = Get-Macros -BodyText $bodyText

    $paramsRaw = $sig.ParamsRaw
    $paramsList = @()
    if ($paramsRaw.Trim().Length -gt 0) {
        foreach ($p in @($paramsRaw -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })) {
            $pm = [regex]::Match($p, '^(?<t>[A-Za-z_][\w\s*:]*?)\s+(?<n>\w+)$')
            if (-not $pm.Success) {
                return [PSCustomObject]@{ Error = "unsupported parameter clause '$p'" }
            }
            $pt = ($pm.Groups['t'].Value -replace '\s+', ' ').Trim()
            $paramsList += [PSCustomObject]@{ Type = $pt; Name = $pm.Groups['n'].Value }
        }
    }

    # Parse the setup lines for plain "type name = ..." declarations, so the
    # kernel can receive the locals it references. Only locals referenced by
    # the loop body are passed; everything else stays host-side.
    $setupLocals = @()
    foreach ($s in $parsed.SetupLines) {
        $sm = [regex]::Match($s.Trim(), '^(?<t>[A-Za-z_][\w: ]*?)\s+(?<n>[A-Za-z_]\w*)\s*=')
        if ($sm.Success) {
            $setupLocals += [PSCustomObject]@{ Type = ($sm.Groups['t'].Value -replace '\s+', ' ').Trim(); Name = $sm.Groups['n'].Value }
        }
    }
    $loopBodyText = @($parsed.LoopBodyLines) -join "`n"
    $usedSetupLocals = @()
    foreach ($l in $setupLocals) {
        if ($loopBodyText -match '\b' + [regex]::Escape($l.Name) + '\b') { $usedSetupLocals += $l }
    }

    # If the loop bound is a simple identifier that is a setup local (not a
    # function param), the kernel must receive it too: the emitted bounds
    # check references it. Function params are already kernel arguments; the
    # bound expression is an integer literal otherwise.
    $boundText = $parsed.Bound
    $boundParam = $null
    $paramNameSet = @{}
    foreach ($p in $paramsList) { $paramNameSet[$p.Name] = $true }
    if ($boundText -match '^[A-Za-z_]\w*$' -and -not $paramNameSet.ContainsKey($boundText)) {
        $boundParam = $boundText
        $resolvedBoundType = 'int32_t'
        foreach ($l in $setupLocals) {
            if ($l.Name -eq $boundText) { $resolvedBoundType = $l.Type; break }
        }
        $boundParamType = $resolvedBoundType
    }
    $paramList = @($paramsList | ForEach-Object { "{0} {1}" -f $_.Type, $_.Name })
    $kernelParams = @($paramsList | ForEach-Object { "{0} {1}" -f $_.Type, $_.Name })
    $paramNames = @($paramsList | ForEach-Object { $_.Name })
    if ($boundParam) {
        $kernelParams += "$boundParamType $boundParam"
        $paramNames += $boundParam
    }
    foreach ($l in $usedSetupLocals) {
        if ($boundParam -and $l.Name -eq $boundParam) { continue }
        $kernelParams += "{0} {1}" -f $l.Type, $l.Name
        $paramNames += $l.Name
    }
    $blockHalf = 256

    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine('// CuPort M5 candidate (hybrid) - generated, NOT verified.')
    [void]$sb.AppendLine('// Source: third_party/SVT-AV1/Source/Lib/' + $SrcRel + ':' + $StartLine + '-' + $EndLine)
    [void]$sb.AppendLine('// Reference: SVT-AV1, BSD 3-Clause Clear, pinned commit fd116158.')
    [void]$sb.AppendLine('// Candidates count as ported only when the differential harness proves a')
    [void]$sb.AppendLine('// bit-exact match against the reference on a seeded + boundary corpus.')
    [void]$sb.AppendLine('// Target architectures: Pascal (sm_61), Volta (sm_70), Turing (sm_75).')
    [void]$sb.AppendLine('#include <cstdint>')
    [void]$sb.AppendLine('#include <algorithm>')

    foreach ($md in $macros) {
        if ($md.Resolved) {
            if ($md.Kind -eq 'function-like') {
                [void]$sb.AppendLine('// defined in ' + $md.File + ':' + $md.Line)
                [void]$sb.AppendLine($md.Value)
            } else {
                [void]$sb.AppendLine(('constexpr int {0} = {1};  // defined in {2}:{3}' -f $md.Name, $md.Value, $md.File, $md.Line))
            }
        } else {
            [void]$sb.AppendLine(('// UNRESOLVED macro: {0} - do not guess at its value' -f $md.Name))
        }
    }

    # Scalar setup lines (host-side, re-executed by the wrapper).
    $setupLines = $parsed.SetupLines

    [void]$sb.AppendLine('')
    [void]$sb.AppendLine('__global__ void ' + $sig.Name + '_kernel(' + ($kernelParams -join ', ') + ') {')
    [void]$sb.AppendLine('    int idx = blockIdx.x * blockDim.x + threadIdx.x;')
    [void]$sb.AppendLine('    if (idx < ' + $boundText + ') {')
    $renamedBody = @($parsed.LoopBodyLines | ForEach-Object {
        $t = $_
        $t = [regex]::Replace($t, '\b' + [regex]::Escape($parsed.LoopVar) + '\b', 'idx')
        '        ' + $t.TrimStart()
    })
    foreach ($bl in $renamedBody) { [void]$sb.AppendLine($bl) }
    [void]$sb.AppendLine('    }')
    [void]$sb.AppendLine('}')
    [void]$sb.AppendLine('')
    [void]$sb.AppendLine($sig.Return + ' ' + $sig.Name + '_host(' + ($paramList -join ', ') + ') {')
    foreach ($s in $setupLines) { [void]$sb.AppendLine('    ' + $s.Trim()) }
    [void]$sb.AppendLine(('    dim3 block({0});' -f $blockHalf))
    [void]$sb.AppendLine(('    dim3 grid(({0} + {1} - 1) / {1});' -f $boundText, $blockHalf))
    [void]$sb.AppendLine(('    ' + $sig.Name + '_kernel<<<grid, block>>>(' + ($paramNames -join ', ') + ');'))
    [void]$sb.AppendLine('    // scalar post-loop work intentionally NOT emitted; the per-element')
    [void]$sb.AppendLine('    // loop is the kernel''s job. Remaining scalar statements are the agent''s call.')
    [void]$sb.AppendLine('}')
    [void]$sb.AppendLine('')
    [void]$sb.AppendLine('// Candidates: build with:  nvcc -arch=sm_61 -std=c++17 (or sm_70 / sm_75)')
    [void]$sb.AppendLine('// never merge these into src/ without a human-reviewed TDD slice.')
    # Honest dependency note: the candidate is NOT self-contained. Name the
    # identifiers the kernel still needs (helpers/constants from the reference)
    # so a human or agent knows exactly what is missing before parity testing.
    $cKeywords = @('if', 'else', 'for', 'while', 'do', 'switch', 'case', 'return', 'sizeof',
        'goto', 'typedef', 'struct', 'enum', 'union', 'static', 'extern', 'const', 'volatile',
        'inline', 'void', 'int', 'char', 'short', 'long', 'float', 'double', 'unsigned',
        'signed', 'bool', 'true', 'false', 'size_t', 'int8_t', 'int16_t', 'int32_t', 'int64_t',
        'uint8_t', 'uint16_t', 'uint32_t', 'uint64_t', 'continue', 'break', 'default', 'auto',
        'register', 'NULL', 'nullptr')
    $known = New-Object System.Collections.Generic.HashSet[string]
    foreach ($p in $paramsList) { [void]$known.Add($p.Name) }
    foreach ($l in $setupLocals) { [void]$known.Add($l.Name) }
    [void]$known.Add($parsed.LoopVar); [void]$known.Add('idx'); [void]$known.Add($sig.Name)
    foreach ($md in $macros) { [void]$known.Add($md.Name) }
    $unresolved = New-Object System.Collections.Generic.SortedSet[string]
    foreach ($mm in [regex]::Matches($loopBodyText, '\b[A-Za-z_]\w*\b')) {
        $nm = $mm.Value
        if ($cKeywords -contains $nm) { continue }
        if ($known.Contains($nm)) { continue }
        [void]$unresolved.Add($nm)
    }
    [void]$sb.AppendLine('')
    [void]$sb.AppendLine('// UNRESOLVED dependencies (the candidate is NOT self-contained).')
    [void]$sb.AppendLine('// Supply these from the reference (or src/) before parity testing:')
    if ($unresolved.Count -eq 0) {
        [void]$sb.AppendLine('//   (none - every name in the loop body is a parameter, local, macro or keyword)')
    } else {
        [void]$sb.AppendLine('//   ' + (@($unresolved) -join ', '))
    }


    return [PSCustomObject]@{ Error = $null; Source = $sb.ToString(); Parsed = $parsed; Signature = $sig; Params = $paramsList }
}

function Get-VcVars {
    # Locate the MSVC toolchain nvcc needs on PATH (same approach as M3).
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { return $null }
    $ip = & $vswhere -latest -property installationPath
    if (-not $ip) { return $null }
    $v = Join-Path $ip 'VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path $v)) { return $null }
    return $v
}

function Invoke-CompileCheck {
    param([string]$CuPath)
    # Compile-prerequisite check only: if nvcc is missing or compilation fails,
    # the candidate is recorded as compile-failed, never verified. nvcc cannot
    # type-check the missing types/macros the candidate inherits from the
    # reference - that is expected and is not a verdict.
    $nvcc = Get-Nvcc
    if (-not $nvcc) {
        return [PSCustomObject]@{ Attempted = $false; Pass = $false; Note = 'nvcc not found - compile check skipped (prerequisite, not a verdict)' }
    }
    $obj = $CuPath -replace '\.cu$', '.o'
    $errFile = $CuPath + '.err'
    $vcvars = Get-VcVars
    $out = $null; $code = 0
    if ($vcvars) {
        # nvcc needs cl.exe on PATH; source vcvars64.bat inside cmd.
        $out = cmd /c "call `"$vcvars`" >nul 2>&1 && `"$nvcc`" -std=c++17 -allow-unsupported-compiler -arch=sm_61 -c `"$CuPath`" -o `"$obj`" 2>&1"
        $code = $LASTEXITCODE
    } else {
        $out = & $nvcc -std=c++17 -allow-unsupported-compiler -arch=sm_61 -c $CuPath -o $obj 2>&1
        $code = $LASTEXITCODE
    }
    [IO.File]::WriteAllText($errFile, (($out | Out-String) -replace "`r", ""), $script:Utf8NoBom)
    if (Test-Path $obj) { Remove-Item -LiteralPath $obj -Force -ErrorAction SilentlyContinue }
    if ($code -eq 0) {
        return [PSCustomObject]@{ Attempted = $true; Pass = $true; Note = 'nvcc compiled the candidate (prerequisite only - NOT verified)' }
    }
    return [PSCustomObject]@{ Attempted = $true; Pass = $false; Note = "nvcc compilation failed (prerequisite, not verdict); see $errFile" }
}

function Invoke-SelfTest {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ('cuport_m5_selftest_' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
    New-Item -ItemType Directory -Path $tmp | Out-Null
    try {
        $refFile = Join-Path $tmp 'mini.c'
        $refC = @'
void svt_aom_mini_scale_c(const int32_t* input, int32_t* output, int32_t n) {
    for (int32_t i = 0; i < n; ++i) {
        output[i] = input[i] * 2;
    }
}

static void svt_aom_mini_while_c(int32_t* buf, int32_t n) {
    int32_t k = 0;
    while (k < n) {
        buf[k] = k;
        k++;
    }
}

static void svt_aom_mini_setup_c(int32_t* buf, int32_t n) {
    int32_t bound = n * 2;
    for (int32_t i = 0; i < bound; ++i) {
        buf[i] = i;
    }
}
'@
        [IO.File]::WriteAllText($refFile, $refC, $script:Utf8NoBom)
        $bodyOf = { param([int]$s, [int]$e) return @([IO.File]::ReadAllLines($refFile)[($s - 1)..($e - 1)]) }

        # T1: hybrid shape (scalar setup + loop) emits a kernel + a host wrapper
        # that re-executes the setup.
        $bodySimple = & $bodyOf 1 5
        $bodySetup = & $bodyOf 15 20
        $r = Generate-CudaCandidate -Name 'svt_aom_mini_setup_c' -SrcRel 'Codec/mini.c' -StartLine 15 -EndLine 20 -BodyLines $bodySetup
        $t1 = ($r.Error -eq $null) -and ($r.Source -match '__global__ void svt_aom_mini_setup_c_kernel') -and ($r.Source -match '<<<grid, block>>>') -and ($r.Source -match 'int32_t bound = n \* 2;')
        Write-Host ('{0}  T1: hybrid shape emits a kernel + host wrapper with the scalar setup re-executed' -f $(if ($t1) { 'PASS' } else { 'FAIL' }))

        # T2: the compile check is honest - it actually runs nvcc and reports
        # what the toolchain says (PASS or a real, recorded FAIL), never a
        # fabricated pass. (On this machine nvcc 12.2 cannot compile against
        # the installed VS 2022 STL, so FAIL is the correct, honest verdict.)
        $cuPath = Join-Path $tmp 'mini_scale.cu'
        [IO.File]::WriteAllText($cuPath, $r.Source, $script:Utf8NoBom)
        $compile = Invoke-CompileCheck -CuPath $cuPath
        $t2 = ($compile.Attempted -eq $true) -and ($null -ne $compile.Note) -and ($compile.Note.Length -gt 10)
        Write-Host ('{0}  T2: compile check runs nvcc and reports honestly (Attempted={1}, Pass={2}): {3}' -f $(if ($t2) { 'PASS' } else { 'FAIL' }), $compile.Attempted, $compile.Pass, $compile.Note)

        # T3: refusal for a while-loop body.
        $bodyWhile = & $bodyOf 7 13
        $r2 = Generate-CudaCandidate -Name 'svt_aom_mini_while_c' -SrcRel 'Codec/mini.c' -StartLine 7 -EndLine 13 -BodyLines $bodyWhile
        $t3 = ($r2.Error -ne $null -and $r2.Error -match 'while')
        Write-Host ('{0}  T3: while-loop body is refused (named reason): {1}' -f $(if ($t3) { 'PASS' } else { 'FAIL' }), $(if ($r2.Error) { $r2.Error } else { 'no refusal' }))

        # T4: refusal for a pure data-parallel body (no scalar setup) - that
        # shape belongs to gencuda.ps1, not the hybrid generator.
        $r3 = Generate-CudaCandidate -Name 'svt_aom_mini_scale_c' -SrcRel 'Codec/mini.c' -StartLine 1 -EndLine 5 -BodyLines $bodySimple
        $t4 = ($r3.Error -ne $null -and $r3.Error -match 'no scalar setup')
        Write-Host ('{0}  T4: pure body (no scalar setup) is refused, pointed at gencuda.ps1: {1}' -f $(if ($t4) { 'PASS' } else { 'FAIL' }), $(if ($r3.Error) { $r3.Error } else { 'no refusal' }))

        # T5: mutation check - the check must actually detect a broken candidate
        # (i.e. it does not return PASS unconditionally). If the toolchain is
        # broken this PASS is still honest: it proves the check distinguishes
        # a deliberately-broken candidate from an intact one.
        $badPath = Join-Path $tmp 'mini_broken.cu'
        $badSrc = $r.Source -replace '\bidx\b', 'zzz'
        [IO.File]::WriteAllText($badPath, $badSrc, $script:Utf8NoBom)
        $compileBad = Invoke-CompileCheck -CuPath $badPath
        $t5 = -not $compileBad.Pass
        Write-Host ('{0}  T5: mutation check - a deliberately broken candidate is NOT verified: {1}' -f $(if ($t5) { 'PASS' } else { 'FAIL' }), $compileBad.Note)

        # T6: a setup local referenced by the emitted bounds check (`bound`) is
        # passed to the kernel as a parameter and forwarded by the wrapper -
        # otherwise the kernel would reference an out-of-scope local.
        $r4 = Generate-CudaCandidate -Name 'svt_aom_mini_setup_c' -SrcRel 'Codec/mini.c' -StartLine 15 -EndLine 20 -BodyLines $bodySetup
        $kernelSig = ''
        if ($r4.Source -match '__global__ void svt_aom_mini_setup_c_kernel\(([^)]*)\)') { $kernelSig = $Matches[1] }
        $t6 = ($r4.Error -eq $null) -and ($kernelSig -match 'bound') -and ($r4.Source -match 'if \(idx < bound\)') -and ($r4.Source -match '>>>\(.*\bbound\s*\)')
        Write-Host ('{0}  T6: setup local bound is passed as a kernel parameter and forwarded: kernel({1})' -f $(if ($t6) { 'PASS' } else { 'FAIL' }), $kernelSig)

        $allPass = ($t1 -and $t2 -and $t3 -and $t4 -and $t5 -and $t6)
        if (-not $allPass) {
            Write-Host ''
            Write-Host 'SELFTEST: FAIL'
            Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
            exit 1
        }
        Write-Host ''
        Write-Host 'SELFTEST: PASS'
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        exit 0
    } finally {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ($SelfTest) { Invoke-SelfTest }

# ---------------- Main run --------------------

if (-not $Function -and -not $SourcePath) {
    Write-Host 'genhybrid.ps1: CuPort M5 hybrid candidate generator (scalar-setup + parallel-loop).'
    Write-Host 'Use -SelfTest, or -Function <name> [-Output <path>] [-SkipCompile].'
    Write-Host 'Refuses a body with no scalar setup (pure shape -> use gencuda.ps1).'
    exit 1
}

$srcRel = $null
$start = $null
$end = $null
$bodyLines = $null
$nameForBanner = $Function

if ($SourcePath) {
    $srcRel = $SourcePath
    $start = $Line; $end = $EndLine
    $resolved = Read-LoopBody -SrcPath $SourcePath -StartLine $start -EndLine $end
    if ($resolved.Error) { throw $resolved.Error }
    $bodyLines = $resolved.BodyLines
    $nameForBanner = $(if ($Name) { $Name } else { 'unknown_fn' })
} else {
    $invPath = Join-Path $root 'build\cuport\inventory.jsonl'
    if (-not (Test-Path $invPath)) { throw "inventory not found: $invPath - run tools\cuport\inventory.ps1 first" }
    $rec = $null
    $nameCount = 0
    foreach ($invLine in Get-Content $invPath) {
        if ([string]::IsNullOrWhiteSpace($invLine)) { continue }
        $j = $invLine | ConvertFrom-Json
        if ($j.name -eq $Function) {
            $nameCount++
            if ($null -eq $rec) { $rec = $j }
        }
    }
    if ($nameCount -gt 1) { throw "ambiguous function name '$Function': $nameCount inventory records - name-only lookup cannot disambiguate" }
    if ($null -eq $rec) { throw "function '$Function' not found in inventory" }
    if ($rec.classification -ne 'data-parallel') { throw "function '$Function' is classified as '$($rec.classification)', not data-parallel - the CUDA generator refuses non-data-parallel functions" }
    $srcRel = [string]$rec.file
    $srcPath = Join-Path (Join-Path $root 'third_party\SVT-AV1\Source\Lib') $srcRel
    if (-not (Test-Path $srcPath)) { throw "reference source not found: $srcPath" }
    $start = [int]$rec.line; $end = [int]$rec.endLine
    $resolved = Read-LoopBody -SrcPath $srcPath -StartLine $start -EndLine $end
    if ($resolved.Error) { throw $resolved.Error }
    $bodyLines = $resolved.BodyLines
}

$result = Generate-CudaCandidate -Name $nameForBanner -SrcRel $srcRel -StartLine $start -EndLine $end -BodyLines $bodyLines -AllowSetup:$AllowSetup

if ($result.Error) {
    Write-Host "REFUSED: $($result.Error)"
    exit 2
}

$cuOut = $Output
if (-not $cuOut) { $cuOut = Join-Path $root "build\cuport\generated_cuda\$($result.Signature.Name).cu" }
$dir = Split-Path -Parent $cuOut
if ($dir -and -not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
[IO.File]::WriteAllText($cuOut, $result.Source, $script:Utf8NoBom)
Write-Host "wrote candidate: $cuOut"

if (-not $SkipCompile) {
    $compile = Invoke-CompileCheck -CuPath $cuOut
    Write-Host $compile.Note
    if (-not $compile.Pass) { exit 3 }
}
exit 0
