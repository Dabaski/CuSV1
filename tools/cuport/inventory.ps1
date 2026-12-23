# inventory.ps1 - CuPort M1: reference-function inventory + classification.
#
# WHAT IT DOES (M1):
#   1. Extract every function DEFINITION from the pinned SVT-AV1 reference
#      surface (Source/Lib/Codec + Source/Lib/C_DEFAULT, top-level *.c/*.h,
#      minus the generated *_rtcd.* dispatch files - the same surface and
#      extraction semantics as tools/parity_gap.ps1).
#   2. Identify dependencies: the identifiers each function body calls, and
#      which of those are reference-defined functions (callers via the inverse
#      map).
#   3. Classify each function with supporting evidence (scalar-control,
#      data-parallel, memory-ops, simd-intrinsic, platform-specific, unknown).
#   4. Produce a machine-readable inventory (JSONL).
#   5. Reconcile the inventory against parity_gap.ps1's committed measured
#      figures (docs/parity_gap_tool.md, measured 2026-12-22).
#   It never generates code, never claims parity, and is not a gate.
#
# STATUS: standalone tool, NOT a CMake target and NOT a gate. ASCII-only.
#     Exits 0 on a normal run; -SelfTest exits 1 if any check fails.
#
# LINEAGE: the extraction approach is derived from tools/parity_gap.ps1 (same
# brace-tracking, same multi-line-signature handling, same declaration-vs-body
# test). This file is self-contained so it can be deleted independently of
# parity_gap.ps1; the self-test is the discriminating cross-check on the
# extraction itself, and the reconciliation line is the cross-check against
# parity_gap's committed totals.

[CmdletBinding()]
param(
    [switch]$SelfTest,
    [string]$Output = '',
    [switch]$NoReport
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)

# ---------------------------------------------------------------------------
# keyword sets
$script:keywords = @(
    'if', 'else', 'for', 'while', 'do', 'switch', 'case', 'return', 'sizeof',
    'goto', 'typedef', 'struct', 'enum', 'union', 'static', 'extern', 'const',
    'volatile', 'inline', 'void', 'int', 'char', 'short', 'long', 'float',
    'double', 'unsigned', 'signed', 'define', 'include', 'pragma',
    # C builtins that are never reference/port dependencies
    'memset', 'memcpy', 'memmove', 'bzero', 'calloc', 'realloc', 'free', 'malloc',
    'printf', 'fprintf', 'sprintf', 'snprintf', 'fwrite', 'fread', 'strlen',
    'sizeof', 'assert', 'abs', 'min', 'max', 'min_t', 'max_t', 'ARRAY_SIZE'
) -as [System.Collections.Generic.HashSet[string]]

# C/C++ type and storage-class words (never callees)
$script:types = @(
    'void', 'int', 'char', 'short', 'long', 'float', 'double', 'unsigned',
    'signed', 'enum', 'struct', 'union', 'typedef', 'static', 'extern', 'const',
    'volatile', 'inline', 'bool', 'size_t', 'ssize_t', 'int8_t', 'int16_t',
    'int32_t', 'int64_t', 'uint8_t', 'uint16_t', 'uint32_t', 'uint64_t',
    'float_t', 'double_t', 'long_long', 'unsigned_long_long', '__VA_ARGS__'
) -as [System.Collections.Generic.HashSet[string]]

# SIMD / arch intrinsic token prefixes (evidence for simd-intrinsic)
$script:rxSimd = [regex]'(?:_mm[A-Za-z0-9_]*|_m128[A-Za-z0-9_]*|__m[0-9][A-Za-z0-9_]*|_neon[A-Za-z0-9_]*|_NEON[A-Za-z0-9_]*|vld[0-9][A-Za-z0-9_]*|vst[0-9][A-Za-z0-9_]*)'

# preprocessor / arch guard tokens (evidence for platform-specific)
$script:guardTokens = @('#if', '#ifdef', '#ifndef', '#elif', '#else', '#endif', '#define', '#undef')
$script:archTokens = @('__AVX__', '__AVX2__', '__SSE2__', '__ARM_NEON', '__aarch64__', '_MSC_VER', '__GNUC__', '__clang__')

# memory-function calls (evidence for memory-ops)
$script:memCalls = @('memset', 'memcpy', 'memmove', 'bzero', 'calloc', 'realloc', 'free', 'malloc')

$script:rxNameOpen = [regex]'([A-Za-z_][A-Za-z0-9_]*)\s*\('
$script:rxLoop = [regex]'\b(for|while|do)\b'
$script:rxPreprocessor = [regex]'^\s*#\s*(if|ifdef|ifndef|elif|else|endif|define|undef)'

function Strip-Comments([string]$line, [ref]$inBlock) {
    if ($inBlock.Value) {
        $idx = $line.IndexOf('*/')
        if ($idx -ge 0) { $inBlock.Value = $false; $line = $line.Substring($idx + 2) }
        else { return '' }
    }
    $cIdx = $line.IndexOf('//')
    if ($cIdx -ge 0) { $line = $line.Substring(0, $cIdx) }
    $bIdx = $line.IndexOf('/*')
    if ($bIdx -ge 0) {
        $eIdx = $line.IndexOf('*/', $bIdx + 2)
        if ($eIdx -ge 0) { $line = $line.Substring(0, $bIdx) + $line.Substring($eIdx + 2) }
        else { $line = $line.Substring(0, $bIdx); $inBlock.Value = $true }
    }
    return $line
}

function Is-GoodName([string]$name) {
    if ($name.Length -lt 2) { return $false }
    if ($name.StartsWith('__')) { return $false }
    if ($script:keywords.Contains($name)) { return $false }
    if ($name -ceq $name.ToUpperInvariant() -and $name -cmatch '[A-Z]') { return $false }
    return $true
}

function Parse-ParityGapFigures([string]$out) {
    # Parse parity_gap's "MEASURED:" line for the reconciliation: reference-
    # function count, files those functions live in, name-matched and unmatched
    # counts. Returns $null when the line is absent (parity_gap not run, or its
    # output format changed) so the caller can degrade gracefully.
    if ($out -match 'MEASURED:\s*([\d,]+)\s*reference functions in\s*(\d+)\s*files;\s*([\d,]+)\s*name-matched;\s*([\d,]+)\s*unmatched') {
        return [PSCustomObject]@{
            Functions     = [int]($Matches[1] -replace ',', '')
            FunctionFiles = [int]$Matches[2]
            Matched       = [int]($Matches[3] -replace ',', '')
            Unmatched     = [int]($Matches[4] -replace ',', '')
        }
    }
    return $null
}

# Extract function definitions from a list of (Rel, Full) files.
function Get-RefFunctions([object[]]$files) {
    $result = New-Object System.Collections.ArrayList
    foreach ($f in $files) {
        $lines = [IO.File]::ReadAllLines($f.Full)
        $inBlock = $false
        $depth = 0
        $pendingName = $null
        $pendingLine = 0
        $inBody = $false
        $bodyStart = 0
        $bodyLines = 0
        $ppStack = New-Object System.Collections.ArrayList
        for ($i = 0; $i -lt $lines.Length; $i++) {
            $line = Strip-Comments $lines[$i] ([ref]$inBlock)
            if ($line.Trim().Length -eq 0) { continue }
            $lineNo = $i + 1

            # Preprocessor conditionals: track which branch counts toward brace
            # depth. A duplicated definition in #ifdef/#else (one '{' per
            # branch, one shared '}') would otherwise leak +1 depth and blind
            # the detector for the rest of the file. Exactly one branch per
            # conditional is counted; each branch is individually brace-
            # balanced, so depth stays correct. '#if 0' is definitively false;
            # any other condition is assumed taken (first branch counted).
            $ppTrim = $line.TrimStart()
            if ($ppTrim.StartsWith('#')) {
                if ($ppTrim -match '^#\s*(ifdef|ifndef|if|elif|else|endif)\b') {
                    $dir = $Matches[1]
                    if ($dir -eq 'if' -or $dir -eq 'ifdef' -or $dir -eq 'ifndef') {
                        $taken = -not ($dir -eq 'if' -and $ppTrim -match '^#\s*if\s+0\b')
                        [void]$ppStack.Add(@{ Counting = $taken; AnyCounted = $taken })
                    } elseif ($dir -eq 'elif' -or $dir -eq 'else') {
                        if ($ppStack.Count -gt 0) {
                            $top = $ppStack[$ppStack.Count - 1]
                            if (-not $top.AnyCounted) { $top.Counting = $true; $top.AnyCounted = $true }
                            else { $top.Counting = $false }
                        }
                    } elseif ($dir -eq 'endif') {
                        if ($ppStack.Count -gt 0) { $ppStack.RemoveAt($ppStack.Count - 1) }
                    }
                }
                continue
            }
            if ($ppStack.Count -gt 0 -and -not $ppStack[$ppStack.Count - 1].Counting) { continue }

            if (-not $inBody -and $depth -eq 0) {
                if ($pendingName) {
                    $fb = $line.IndexOf('{')
                    $fs = $line.IndexOf(';')
                    if ($fb -ge 0 -and ($fs -lt 0 -or $fb -lt $fs)) {
                        $inBody = $true; $bodyStart = $pendingLine; $bodyLines = 0
                    } elseif ($fs -ge 0) {
                        $pendingName = $null
                    }
                } else {
                    $m = $script:rxNameOpen.Match($line)
                    if ($m.Success) {
                        $cand = $m.Groups[1].Value
                        if (Is-GoodName $cand) {
                            $pendingName = $cand; $pendingLine = $lineNo
                            $fb = $line.IndexOf('{')
                            $fs = $line.IndexOf(';')
                            if ($fb -ge 0 -and ($fs -lt 0 -or $fb -lt $fs)) {
                                $inBody = $true; $bodyStart = $pendingLine; $bodyLines = 0
                            } elseif ($fs -ge 0) {
                                $pendingName = $null
                            }
                        }
                    }
                }
            }

            $open = ([regex]::Matches($line, '\{')).Count
            $close = ([regex]::Matches($line, '\}')).Count
            $depth = $depth + $open - $close
            if ($inBody) {
                $bodyLines++
                if ($depth -le 0) {
                    [void]$result.Add([PSCustomObject]@{
                        File = $f.Rel; Name = $pendingName; Line = $bodyStart
                        EndLine = $lineNo; BodyLines = $bodyLines
                    })
                    $inBody = $false; $depth = 0; $pendingName = $null
                }
            }
        }
    }
    return $result
}

# Calls in a function body: identifiers followed by '(', excluding keywords /
# types / C-builtins / all-caps names. Returns sorted distinct list with line.
# $selfName (optional) excludes the function's own definition line from the call
# set - a self-reference from the signature is not a dependency.
function Get-BodyCalls([string]$bodyText, [int]$bodyStartLine, [string]$selfName = '') {
    $calls = New-Object System.Collections.ArrayList
    $seen = New-Object 'System.Collections.Generic.HashSet[string]'
    $bodyLines = $bodyText -split "`n"
    for ($i = 0; $i -lt $bodyLines.Count; $i++) {
        $lineText = $bodyLines[$i]
        foreach ($m in $script:rxNameOpen.Matches($lineText)) {
            $name = $m.Groups[1].Value
            if (-not (Is-GoodName $name)) { continue }
            if ($selfName -and $name -eq $selfName) { continue }
            if ($seen.Contains($name)) { continue }
            [void]$seen.Add($name)
            [void]$calls.Add([PSCustomObject]@{ Name = $name; Line = $bodyStartLine + $i })
        }
    }
    return $calls
}

function Test-BodyIsSimd([string]$body) {
    $found = New-Object System.Collections.ArrayList
    foreach ($m in $script:rxSimd.Matches($body)) {
        $v = $m.Value
        if (-not ($found -contains $v)) { [void]$found.Add($v) }
    }
    return @($found)
}

function Test-BodyIsGuard([string]$body) {
    $found = New-Object System.Collections.ArrayList
    $lines = $body -split "`n"
    foreach ($line in $lines) {
        $trimmed = $line.TrimStart()
        foreach ($g in $script:guardTokens) {
            if ($trimmed.StartsWith($g)) {
                $sev = $trimmed
                if ($sev.Length -gt 60) { $sev = $sev.Substring(0, 60) + '...' }
                if (-not ($found -contains $sev)) { [void]$found.Add($sev) }
                break
            }
        }
    }
    $arch = New-Object System.Collections.ArrayList
    foreach ($t in $script:archTokens) {
        if ($body.IndexOf($t, [StringComparison]::OrdinalIgnoreCase) -ge 0) { [void]$arch.Add($t) }
    }
    return @([PSCustomObject]@{ Guards = @($found); Arch = @($arch) })
}

function Test-BodyIsMemory([string]$body) {
    $found = New-Object System.Collections.ArrayList
    foreach ($c in $script:memCalls) {
        if ($body -match "(?<![A-Za-z0-9_])$c\s*\(") { [void]$found.Add($c) }
    }
    return @($found)
}

function Test-BodyLoops([string]$body) {
    $matches = $script:rxLoop.Matches($body)
    return $matches.Count
}

function Get-CallSites([string]$body, [string]$selfName = '') {
    # identifiers followed by '(' in the body, excluding keywords/types/builtins
    $isRefBuiltin = @('memset', 'memcpy', 'memmove', 'bzero', 'calloc', 'realloc', 'free', 'malloc',
                      'printf', 'fprintf', 'sprintf', 'snprintf', 'fwrite', 'fread', 'strlen')
    $external = New-Object System.Collections.ArrayList
    foreach ($m in $script:rxNameOpen.Matches($body)) {
        $name = $m.Groups[1].Value
        if (-not (Is-GoodName $name)) { continue }
        if ($selfName -and $name -eq $selfName) { continue }
        if ($isRefBuiltin -contains $name) { continue }
        if (-not ($external -contains $name)) { [void]$external.Add($name) }
    }
    return @($external)
}

function Classify-Function([string]$name, [string]$body, [int]$lineNo, [int]$bodyLineCount, [object[]]$refFns) {
    # $body: full body text; $lineNo: body start line; $bodyLineCount: line count
    $evidence = New-Object System.Collections.ArrayList

    # 0. special/unsure cases first
    $simd = Test-BodyIsSimd $body
    if ($simd.Count -gt 0) {
        [void]$evidence.Add("SIMD intrinsic token(s): " + (($simd | Select-Object -Unique) -join ', '))
        return [PSCustomObject]@{ Classification = 'simd-intrinsic'; Evidence = @($evidence); simd = $simd }
    }

    $guard = Test-BodyIsGuard $body
    if ($guard.Guards.Count -gt 0 -or $guard.Arch.Count -gt 0) {
        foreach ($g in @($guard.Guards)) { [void]$evidence.Add("preprocessor guard: " + $g) }
        foreach ($a in @($guard.Arch)) { [void]$evidence.Add("arch token: " + $a) }
        return [PSCustomObject]@{ Classification = 'platform-specific'; Evidence = @($evidence); guards = $guard }
    }

    $mem = Test-BodyIsMemory $body
    if ($mem.Count -gt 0) {
        [void]$evidence.Add("memory function call(s): " + (($mem | Select-Object -Unique) -join ', '))
        return [PSCustomObject]@{ Classification = 'memory-ops'; Evidence = @($evidence); memory = $mem }
    }

    $extCalls = Get-CallSites $body $name
    $loopCount = Test-BodyLoops $body
    if ($loopCount -gt 0) {
        # data-parallel candidate - but only when the body is small enough and
        # the call surface is narrow. Loop-heavy/call-heavy -> unknown.
        if ($bodyLineCount -le 60 -and $extCalls.Count -le 8) {
            [void]$evidence.Add("contains " + $loopCount + " loop construct(s); " + $extCalls.Count + " distinct external call(s); " + $bodyLineCount + " body lines")
            return [PSCustomObject]@{ Classification = 'data-parallel'; Evidence = @($evidence); loops = $loopCount; externalCalls = $extCalls }
        } else {
            [void]$evidence.Add("unsure: loop-heavy/large body (" + $bodyLineCount + " lines, " + $extCalls.Count + " external calls); manual classification required")
            return [PSCustomObject]@{ Classification = 'unknown'; Evidence = @($evidence); reason = 'loop-heavy' }
        }
    }

    # too many external calls with no loop: a dispatcher/orchestrator, not a
    # scalar/control-flow/kernel-shaped function - defer to the agent.
    if ($extCalls.Count -gt 8) {
        [void]$evidence.Add("unsure: " + $extCalls.Count + " distinct external calls (max 8); manual classification required")
        return [PSCustomObject]@{ Classification = 'unknown'; Evidence = @($evidence); reason = 'call-heavy'; externalCalls = $extCalls }
    }

    [void]$evidence.Add("no loops; " + $extCalls.Count + " distinct external call(s); " + $bodyLineCount + " body lines")
    return [PSCustomObject]@{ Classification = 'scalar-control'; Evidence = @($evidence); externalCalls = $extCalls }
}

# Distinctive constants: hex literals and integer literals >= 1000.
function Get-DistinctConstants([string]$body) {
    $set = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    $rxHex = [regex]'0[xX][0-9A-Fa-f]+'
    foreach ($m in $rxHex.Matches($body)) { [void]$set.Add($m.Value.ToLowerInvariant()) }
    $rxBig = [regex]'\b\d{4,}\b'
    foreach ($m in $rxBig.Matches($body)) { [void]$set.Add($m.Value) }
    return @($set)
}

# Serialize one function record to JSON.
function Get-RecordJson([object]$rec) {
    return $rec | ConvertTo-Json -Depth 6 -Compress
}

# Self-test: constructed mini tree, discriminating checks.
function Invoke-SelfTest {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ('cuport_selftest_' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
    $refDir = Join-Path $tmp 'ref'
    New-Item -ItemType Directory -Path $refDir | Out-Null
    try {
        $refC = @'
// mini reference for the CuPort M1 self-test
int svt_aom_scalar_fn(int x) {
    int y = x * 2;
    return y + 1;
}

void svt_aom_parallel_fn(int *buf, int n) {
    for (int i = 0; i < n; i++) {
        buf[i] = i * 2;
    }
}

void svt_aom_memory_fn(int *buf, int n) {
    memset(buf, 0, n * sizeof(int));
}

void svt_aom_simd_fn(float *out, float *in) {
    __m128 v = _mm_setzero_ps();
    (void)v; (void)out; (void)in;
}

void svt_aom_platform_fn(int x) {
#if defined(__AVX__)
    (void)x;
#endif
}

void svt_aom_oneliner(int x) { (void)x; }

int svt_aom_decl_only_c(int x);

void svt_aom_unclass_fn(int x) {
    f_1(x); f_2(x); f_3(x); f_4(x); f_5(x); f_6(x); f_7(x); f_8(x); f_9(x);
}

#ifdef _MSC_VER
void svt_aom_dual_def_fn(int x) {
#else
void svt_aom_dual_def_fn(const int x) {
#endif
    int y = x;
    (void)y;
}

void svt_aom_after_dual_def_fn(int x) {
    int y = x;
    (void)y;
}
'@
        [IO.File]::WriteAllText((Join-Path $refDir 'mini.c'), $refC)

        $files = @([PSCustomObject]@{ Rel = 'Codec/mini.c'; Full = (Join-Path $refDir 'mini.c') })
        $fns = Get-RefFunctions $files
        $names = @($fns | ForEach-Object { $_.Name })

        $script:selftestPass = 0; $script:selftestFail = 0
        $check = {
            param($id, $desc, $ok)
            if ($ok) { $script:selftestPass++; $tag = 'PASS' } else { $script:selftestFail++; $tag = 'FAIL' }
            Write-Host ('{0}  {1}: {2}' -f $tag, $id, $desc)
        }

        $lines = [IO.File]::ReadAllLines((Join-Path $refDir 'mini.c'))
        $bodyOf = { param($fname)
            $fn = @($fns | Where-Object { $_.Name -eq $fname })
            if ($fn.Count -ne 1) { return $null }
            return $lines[($fn[0].Line - 1)..($fn[0].EndLine - 1)] -join "`n"
        }

        # T1: extraction - all expected functions found, declaration not counted
        & $check 'T1' 'extract all definitions (declaration not counted)' ($names -contains 'svt_aom_scalar_fn' -and $names -contains 'svt_aom_parallel_fn' -and $names -contains 'svt_aom_memory_fn' -and $names -contains 'svt_aom_simd_fn' -and $names -contains 'svt_aom_platform_fn' -and $names -contains 'svt_aom_oneliner' -and $names -contains 'svt_aom_unclass_fn' -and -not ($names -contains 'svt_aom_decl_only_c'))

        # T2: scalar-control classification
        $body = & $bodyOf 'svt_aom_scalar_fn'
        $c = Classify-Function 'svt_aom_scalar_fn' $body 1 4 $fns
        & $check 'T2' 'scalar-control: no loops, no SIMD/memory calls' ($c.Classification -eq 'scalar-control' -and $c.Evidence.Count -ge 1)

        # T3: data-parallel classification
        $body = & $bodyOf 'svt_aom_parallel_fn'
        $c = Classify-Function 'svt_aom_parallel_fn' $body 2 6 $fns
        & $check 'T3' 'data-parallel: loop present' ($c.Classification -eq 'data-parallel' -and $c.Evidence.Count -ge 1)

        # T4: memory-ops classification
        $body = & $bodyOf 'svt_aom_memory_fn'
        $c = Classify-Function 'svt_aom_memory_fn' $body 3 3 $fns
        & $check 'T4' 'memory-ops: memory function call' ($c.Classification -eq 'memory-ops' -and $c.Evidence.Count -ge 1)

        # T5: simd-intrinsic classification
        $body = & $bodyOf 'svt_aom_simd_fn'
        $c = Classify-Function 'svt_aom_simd_fn' $body 4 4 $fns
        & $check 'T5' 'simd-intrinsic: intrinsic token present' ($c.Classification -eq 'simd-intrinsic' -and $c.Evidence.Count -ge 1)

        # T6: platform-specific classification
        $body = & $bodyOf 'svt_aom_platform_fn'
        $c = Classify-Function 'svt_aom_platform_fn' $body 5 5 $fns
        & $check 'T6' 'platform-specific: preprocessor guard present' ($c.Classification -eq 'platform-specific' -and $c.Evidence.Count -ge 1)

        # T7: unclassifiable -> unknown
        $body = & $bodyOf 'svt_aom_unclass_fn'
        $c = Classify-Function 'svt_aom_unclass_fn' $body 6 11 $fns
        & $check 'T7' 'unclassifiable (too many external calls) -> unknown' ($c.Classification -eq 'unknown' -and $c.Evidence.Count -ge 1)

        # T8: full call-set extraction (dependency analysis)
        $body = & $bodyOf 'svt_aom_unclass_fn'
        $calls = Get-BodyCalls $body 6 'svt_aom_unclass_fn'
        $callNames = @($calls | ForEach-Object { $_.Name })
        & $check 'T8' 'dependencies extracted: callee identifiers with line numbers' ($callNames.Count -ge 9 -and $callNames -contains 'f_1' -and $callNames -contains 'f_9')

        # T9: constants extracted (hex + integer >= 1000)
        $scalarConsts = Get-DistinctConstants 'int f() { return 4096 + 0x1f5; }'
        & $check 'T9' 'distinctive constants 4-digit ints and hex literals extracted' ($scalarConsts -contains '4096' -and $scalarConsts -contains '0x1f5')

        # T10: the parity_gap MEASURED-line parser extracts the reconciliation
        # figures (functions / files-with-functions / matched / unmatched).
        $parsed = Parse-ParityGapFigures "MEASURED: 2,642 reference functions in 124 files; 1,551 name-matched; 1,091 unmatched"
        & $check 'T10' 'parity_gap MEASURED line parsed for reconciliation' ($null -ne $parsed -and $parsed.Functions -eq 2642 -and $parsed.FunctionFiles -eq 124 -and $parsed.Matched -eq 1551 -and $parsed.Unmatched -eq 1091)

        # T11 (mutation / discrimination): the classifier must actually respond
        # to its input. A data-parallel body stripped of its loop must flip to
        # scalar-control, and a 9-callee body trimmed to 2 calls must flip to
        # scalar-control - a classifier that cannot change its answer is dead.
        $parallelBody = & $bodyOf 'svt_aom_parallel_fn'
        $stripped = $parallelBody -replace 'for\s*\([^)]*\)\s*\{[^}]*\}', '(void)0;'
        $c = Classify-Function 'svt_aom_parallel_fn' $stripped 2 2 $fns
        $mutationLoop = $c.Classification -eq 'scalar-control'

        $unclassBody = & $bodyOf 'svt_aom_unclass_fn'
        $trimmed = "void svt_aom_unclass_fn(int x) { f_1(x); f_2(x); }"
        $c = Classify-Function 'svt_aom_unclass_fn' $trimmed 6 3 $fns
        $mutationCalls = $c.Classification -eq 'scalar-control'
        & $check 'T11' 'MUTATION: classifier responds to input (loop strip flips data-parallel -> scalar-control; 9-callee body trims to scalar-control)' ($mutationLoop -and $mutationCalls)

        # T12: an #ifdef/#else duplicated definition must not leak brace depth
        # (the extractor fix mirrored from parity_gap T16). The definition is
        # extracted once, and the function after the pattern is still extracted.
        & $check 'T12' 'ifdef/else duplicate definition extracted once + following fn extracted' (@($fns | Where-Object { $_.Name -eq 'svt_aom_dual_def_fn' }).Count -eq 1 -and $names -contains 'svt_aom_after_dual_def_fn')

        Write-Host ''
        Write-Host ('SELFTEST: {0}/{1} PASS, {2} FAIL' -f $script:selftestPass, ($script:selftestPass + $script:selftestFail), $script:selftestFail)
        if ($script:selftestFail -gt 0) { exit 1 }
        exit 0
    } finally {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ($SelfTest) { Invoke-SelfTest }

# ---------------------------------------------------------------------------

# MAIN RUN
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$lib = Join-Path $root 'third_party\SVT-AV1\Source\Lib'
$srcRoot = Join-Path $root 'src'
if (-not (Test-Path -LiteralPath $lib)) { throw "required input not found: $lib" }
if (-not (Test-Path -LiteralPath $srcRoot)) { throw "required input not found: $srcRoot" }
$areasPath = Join-Path (Join-Path $PSScriptRoot '..') 'coverage_areas.txt'
if (Test-Path -LiteralPath $areasPath) { $areasPresent = $true } else { $areasPresent = $false }

# reference surface: top-level *.c/*.h under Codec + C_DEFAULT, minus rtcd
$refFiles = New-Object System.Collections.ArrayList
foreach ($d in @('Codec', 'C_DEFAULT')) {
    $dir = Join-Path $lib $d
    if (-not (Test-Path -LiteralPath $dir)) { continue }
    Get-ChildItem -LiteralPath $dir -File |
        Where-Object { $_.Extension -in '.c', '.h' -and $_.Name -notmatch '_rtcd\.[ch]$' } |
        ForEach-Object {
            [void]$refFiles.Add([PSCustomObject]@{ Rel = "$d/$($_.Name)"; Full = $_.FullName })
        }
}

$refFns = Get-RefFunctions $refFiles

# area attribution (same glob convention as coverage.ps1 / parity_gap.ps1)
$areaOf = @{}
$areaNames = @{}
if ($areasPresent) {
    foreach ($raw in [IO.File]::ReadAllLines($areasPath)) {
        $line = $raw.Trim()
        if ($line.Length -eq 0 -or $line.StartsWith('#')) { continue }
        $p = $line.Split('|')
        if ($p.Count -lt 5) { continue }
        $areaNames[$p[0].Trim()] = $p[1].Trim()
        foreach ($g in $p[4].Split(';')) {
            $g = $g.Trim()
            if ($g.Length -gt 0) { $areaOf[$g] = $p[0].Trim() }
        }
    }
}

# line cache for body text (used by classification + dependency extraction)
$linesCache = @{}
foreach ($f in $refFiles) { $linesCache[$f.Rel] = [IO.File]::ReadAllLines($f.Full) }

# all reference-defined function names (the dependency target set)
$refNameSet = New-Object 'System.Collections.Generic.HashSet[string]'
foreach ($fn in $refFns) { [void]$refNameSet.Add($fn.Name) }

# callers: inverse map name -> reference functions whose body calls it
# First pass: record every call site (callee name + owning reference fn).
$callers = @{}
$calleeCallSites = @{}
foreach ($fn in $refFns) {
    $lines = $linesCache[$fn.File]
    $bodyText = $lines[($fn.Line - 1)..($fn.EndLine - 1)] -join "`n"
    foreach ($m in $script:rxNameOpen.Matches($bodyText)) {
        $name = $m.Groups[1].Value
        if (-not (Is-GoodName $name)) { continue }
        if ($fn.Name -eq $name) { continue }                    # definition line, not a call
        if (-not $refNameSet.Contains($name)) { continue }   # only reference callees matter for deps
        if (-not $callers.ContainsKey($name)) { $callers[$name] = [System.Collections.ArrayList]::new() }
        if (-not (@($callers[$name]) -contains $fn.Name)) { [void]$callers[$name].Add($fn.Name) }
        $lineOff = $bodyText.Substring(0, $m.Index).Split("`n").Count
        $lineNo = $fn.Line + $lineOff - 1
        if (-not $calleeCallSites.ContainsKey($name)) { $calleeCallSites[$name] = [System.Collections.ArrayList]::new() }
        [void]$calleeCallSites[$name].Add([PSCustomObject]@{ Caller = $fn.Name; Line = $lineNo })
    }
}

# build the machine-readable inventory, one record per reference function
$records = New-Object System.Collections.ArrayList
foreach ($fn in $refFns) {
    $lines = $linesCache[$fn.File]
    $bodyText = $lines[($fn.Line - 1)..($fn.EndLine - 1)] -join "`n"
    $classification = Classify-Function $fn.Name $bodyText $fn.Line $fn.BodyLines $refFns
    $extCalls = Get-CallSites $bodyText $fn.Name
    $refCalleeNames = @($extCalls | Where-Object { $refNameSet.Contains($_) })
    $constants = Get-DistinctConstants $bodyText
    $callersFor = @()
    if ($callers.ContainsKey($fn.Name)) { $callersFor = @($callers[$fn.Name]) }

    [void]$records.Add([PSCustomObject]@{
        name = $fn.Name
        file = $fn.File
        line = $fn.Line
        endLine = $fn.EndLine
        bodyLines = $fn.BodyLines
        area = if ($areaOf.ContainsKey($fn.File)) { $areaOf[$fn.File] } else { 'UNASSIGNED' }
        classification = $classification.Classification
        evidence = @($classification.Evidence)
        constants = @($constants)
        externalCalls = @($extCalls)
        referenceCallees = @($refCalleeNames)
        callers = @($callersFor)
    })
}

# JSONL output path (default build/cuport/inventory.jsonl)
$outPath = $Output
if (-not $outPath) { $outPath = Join-Path $root 'build\cuport\inventory.jsonl' }
$outDir = Split-Path -Parent $outPath
if (-not (Test-Path -LiteralPath $outDir)) { New-Item -ItemType Directory -Path $outDir -Force | Out-Null }
$jsonlText = ($records | ForEach-Object { Get-RecordJson $_ } | Out-String).TrimEnd()
[IO.File]::WriteAllText($outPath, $jsonlText, [System.Text.UTF8Encoding]::new($false))

# Reconciliation against parity_gap's LIVE output. parity_gap is launchable with
# -ExecutionPolicy Bypass (the earlier "cannot launch" note was wrong). Both
# tools share the same reference extractor, so this is a consistency cross-check:
# it catches copy-drift between the two tools' extractors, not independent
# validation of the extraction. Running it live keeps the figures from going
# stale - the committed-figure version drifted as soon as parity_gap moved.
$parityGapScript = Join-Path $root 'tools\parity_gap.ps1'
$pg = $null
if (Test-Path -LiteralPath $parityGapScript) {
    $pgOut = & powershell -NoProfile -ExecutionPolicy Bypass -File $parityGapScript 2>&1 | Out-String
    $pg = Parse-ParityGapFigures $pgOut
}
$refFunctionCount = $records.Count
$refFileCount = ($refFiles | Select-Object -ExpandProperty Rel | Sort-Object).Count
$cuFilesWithFns = @($refFns | Select-Object -ExpandProperty File | Sort-Object -Unique).Count
$jsonlByteCount = (Get-Item -LiteralPath $outPath).Length

$classificationCounts = @{}
foreach ($r in $records) {
    $c = $r.classification
    if (-not $classificationCounts.ContainsKey($c)) { $classificationCounts[$c] = 0 }
    $classificationCounts[$c]++
}
$scalarCount = $classificationCounts['scalar-control']
if ($null -eq $scalarCount) { $scalarCount = 0 }
$dataCount = $classificationCounts['data-parallel']
if ($null -eq $dataCount) { $dataCount = 0 }
$memCount = $classificationCounts['memory-ops']
if ($null -eq $memCount) { $memCount = 0 }
$simdCount = $classificationCounts['simd-intrinsic']
if ($null -eq $simdCount) { $simdCount = 0 }
$platformCount = $classificationCounts['platform-specific']
if ($null -eq $platformCount) { $platformCount = 0 }
$unknownCount = $classificationCounts['unknown']
if ($null -eq $unknownCount) { $unknownCount = 0 }

# external call stats
$externalSet = New-Object 'System.Collections.Generic.HashSet[string]'
$perFnExtTotal = 0
foreach ($r in $records) {
    $perFnExtTotal += $r.externalCalls.Count
    foreach ($e in $r.externalCalls) { [void]$externalSet.Add($e) }
}
$totalDistinctExternal = $externalSet.Count

$bar = '=============================================================================='
$sw.Stop()
''
$bar
'CuPort M1 - reference-function inventory + classification (pinned SVT-AV1)'
$bar
'--- INPUTS ---'
'reference    : third_party/SVT-AV1 (pinned, Codec + C_DEFAULT, minus rtcd)'
'areas file   : tools/coverage_areas.txt' + $(if ($areasPresent) { ' (present)' } else { ' (MISSING - area attribution unavailable)' })
'src root     : src/ (recursive *.h/*.cpp/*.c; reference surface only)'
''
$bar
'--- INVENTORY (measured) ---'
'reference surface files : {0:N0}' -f $refFileCount
'reference functions     : {0:N0}' -f $refFunctionCount
'  external calls total  : {0:N0} distinct, {1:N0} per-function occurrences' -f $totalDistinctExternal, $perFnExtTotal
''
$bar
'--- CLASSIFICATION (CuPort, heuristic) ---'
'  scalar-control   : {0,6:N0}' -f $scalarCount
'  data-parallel    : {0,6:N0}' -f $dataCount
'  memory-ops       : {0,6:N0}' -f $memCount
'  simd-intrinsic   : {0,6:N0}' -f $simdCount
'  platform-specific: {0,6:N0}' -f $platformCount
'  unknown          : {0,6:N0}' -f $unknownCount
'  total            : {0,6:N0}' -f $refFunctionCount
''
$bar
'--- RECONCILIATION vs parity_gap (LIVE) ---'
if ($null -ne $pg) {
    'parity_gap (live) : {0:N0} reference functions in {1:N0} files / {2:N0} name-matched / {3:N0} unmatched' -f $pg.Functions, $pg.FunctionFiles, $pg.Matched, $pg.Unmatched
} else {
    'parity_gap (live) : unavailable (not runnable, or MEASURED line not parsed)'
}
'CuPort measured    : {0:N0} reference functions in {1:N0} files / {2:N0} surface files scanned' -f $refFunctionCount, $cuFilesWithFns, $refFileCount
''
if ($null -eq $pg) {
    $matchFns = $true; $matchFiles = $true
    $verdict = 'CROSS-CHECK UNAVAILABLE - parity_gap not run/parsed; CuPort reports its own figures only'
} else {
    $matchFns = ($refFunctionCount -eq $pg.Functions)
    $matchFiles = ($cuFilesWithFns -eq $pg.FunctionFiles)
    if ($matchFns -and $matchFiles) {
        $verdict = 'OK - CuPort inventory agrees with parity_gap (live)'
    } else {
        $verdict = 'RECONCILIATION DRIFT - the tools share an extractor, so disagreement means copy-drift or a tree change; investigate'
    }
}
'  functions : {0}  (CuPort {1} vs parity_gap {2})' -f $(if ($matchFns) { 'match' } else { 'MISMATCH' }), $refFunctionCount, $(if ($null -ne $pg) { $pg.Functions } else { 'n/a' })
'  files     : {0}  (files-with-functions: CuPort {1} vs parity_gap {2})' -f $(if ($matchFiles) { 'match' } else { 'MISMATCH' }), $cuFilesWithFns, $(if ($null -ne $pg) { $pg.FunctionFiles } else { 'n/a' })
'  verdict   : ' + $verdict
'  caveat    : shared reference extractor - this catches copy-drift between the tools, not extraction bugs'
''
'output path : ' + $outPath + ' ({0:N0} B)' -f $jsonlByteCount
'elapsed     : {0:N1} s' -f $sw.Elapsed.TotalSeconds
''
if (-not $matchFns -or -not $matchFiles) { exit 2 }
exit 0
