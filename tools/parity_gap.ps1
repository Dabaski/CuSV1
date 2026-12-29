# parity_gap.ps1 - the function-level parity-gap locator (pinned SVT-AV1 vs src/).
#
# WHAT IT MEASURES: which reference FUNCTIONS have no name-matchable counterpart
# in src/. Where tools/coverage.ps1 reports the line-share judgement (and
# tools/coverage_areas.txt is the auditable area classification), this tool
# answers the code-wise question "what is missing / unfinished, function by
# function": it extracts every function definition from the pinned reference
# surface (Source/Lib/Codec + Source/Lib/C_DEFAULT, minus the *_rtcd.* dispatch
# files, same surface as coverage.ps1) and looks for a counterpart identifier
# in src/.
#
# METHOD (and its limits, stated plainly):
# - Reference side: a brace-tracking extractor. A definition is an identifier
#   followed by '(' at brace depth 0 whose statement is opened by '{' (a ';'
#   first means a forward declaration - skipped). Multi-line signatures are
#   handled. Comments are stripped first. Array initializers and struct
#   initializers never produce a definition because no identifier is directly
#   followed by '('.
# - Port side: every identifier followed by '(' anywhere in src/ (*.h/*.cpp/*.c,
#   recursive) is "function-like" in the port. Declarations count (a header
#   declaration means the port surface exists), so do definitions and call
#   sites.
# - Matching is NAME-BASED and is a LOWER BOUND on "ported": a reference
#   function matched by name is ported under that name (or a mechanical
#   variant of it). A port that RENAMED, SHORTENED, or composed an equivalent
#   (the repo's "composed equivalent" pattern) does NOT name-match and shows
#   as UNMATCHED. Unmatched is therefore "no name match - verify by hand",
#   never "proven missing". Candidates tried per reference name: verbatim;
#   minus a trailing '_c'; each with the leading 'svt_aom_' / 'svt_av1_' /
#   'svt_' / 'aom_' / 'av1_' prefix stripped; and the camelCase of each
#   (e.g. svt_aom_highbd_blend_a64_hmask_16bit_c ->
#   highbdBlendA64Hmask16bit, the documented rename).
# - The judgement layer stays separate: the covered_fraction in
#   coverage_areas.txt credits parks and composed equivalents that this tool
#   cannot see. Report both; this tool does not gate anything.
#
# USAGE (from the repo root):
#   powershell -File tools\parity_gap.ps1                 # per-area summary + worst files
#   powershell -File tools\parity_gap.ps1 -Missing        # every unmatched function (ref file:line name)
#   powershell -File tools\parity_gap.ps1 -Missing -FileFilter motion   # one area of the list
#   powershell -File tools\parity_gap.ps1 -Docs           # + classify unmatched vs docs/*.md park/wall lines
#   powershell -File tools\parity_gap.ps1 -Top 30         # widen the worst-files list
#   powershell -File tools\parity_gap.ps1 -SelfTest       # the built-in discriminating checks
#
# STATUS: standalone script, not a CMake target and NOT a GATE input (same
# class as coverage.ps1). ASCII-only. Exits 0 on a normal run; -SelfTest
# exits 1 if any check fails.

[CmdletBinding()]
param(
    [switch]$SelfTest,
    [switch]$Missing,
    [string]$FileFilter = '',
    [switch]$Docs,
    [int]$Top = 15
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

# Keywords that are never a ported function name (guard against call-site and
# control-flow noise on both sides).
$script:keywords = @(
    'if', 'else', 'for', 'while', 'do', 'switch', 'case', 'return', 'sizeof',
    'goto', 'typedef', 'struct', 'enum', 'union', 'static', 'extern', 'const',
    'volatile', 'inline', 'void', 'int', 'char', 'short', 'long', 'float',
    'double', 'unsigned', 'signed', 'define', 'include', 'pragma'
) -as [System.Collections.Generic.HashSet[string]]

# --------------------------------------------------------------------------
# comment stripper: returns the line with // and /* */ comments removed, and
# reports whether a block comment is still open after it.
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

$script:rxNameOpen = [regex]'([A-Za-z_][A-Za-z0-9_]*)\s*\('

function Is-GoodName([string]$name) {
    if ($name.Length -lt 2) { return $false }
    if ($name.StartsWith('__')) { return $false }
    if ($script:keywords.Contains($name)) { return $false }
    # all-caps names are macros/tables, not functions (write_modes_b style is
    # the real thing; FOO_BAR is not).
    if ($name -ceq $name.ToUpperInvariant() -and $name -cmatch '[A-Z]') { return $false }
    return $true
}

# --------------------------------------------------------------------------
# reference side: extract function definitions from a list of (Rel, Full)
# files. Returns @{ File; Name; Line; EndLine; BodyLines }.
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
                    # inside a candidate statement: the first '{' opens the
                    # body; a ';' first means this was a declaration.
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
                # record when the body closes. $depth -le 0 alone covers the
                # one-line case (void f() {} opens and closes on one line, so
                # depth goes 0 -> 0 and prevDepth would wrongly be 0).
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

# --------------------------------------------------------------------------
# strip comments, string literals from C/C++ text so identifiers/constants
# inside them are not mistaken for code. Whole text, newlines preserved.
# Raw strings R"(...)" are handled by the same quote scan (their content holds
# no unescaped quote in this tree). Char literals are left alone (a bare ' is
# vanishingly rare here, and treating it as a literal would corrupt C++ digit
# separators). Uses code points to avoid PowerShell char-vs-string -eq quirks.
function Strip-CCodeLiterals([string]$text) {
    $sb = New-Object System.Text.StringBuilder
    $i = 0; $n = $text.Length
    while ($i -lt $n) {
        $code = [int]$text[$i]
        if ($code -eq 47 -and ($i + 1) -lt $n -and [int]$text[$i+1] -eq 47) {
            while ($i -lt $n -and [int]$text[$i] -ne 10) { $i++ }       # // to EOL
        } elseif ($code -eq 47 -and ($i + 1) -lt $n -and [int]$text[$i+1] -eq 42) {
            $i += 2
            while (($i + 1) -lt $n -and -not ([int]$text[$i] -eq 42 -and [int]$text[$i+1] -eq 47)) { $i++ }
            $i = [Math]::Min($i + 2, $n)
            [void]$sb.Append(' ')                                         # /* */ -> space
        } elseif ($code -eq 34) {
            $i++
            while ($i -lt $n -and [int]$text[$i] -ne 34) { if ([int]$text[$i] -eq 92) { $i++ }; $i++ }  # "..."
            $i++
        } else {
            [void]$sb.Append($text[$i]); $i++
        }
    }
    return $sb.ToString()
}

# does the '(' at $openIdx open a function body? True iff the matching ')' is
# followed (after whitespace) by '{'. Handles multi-line signatures. Returns
# $false on unbalanced parens. This is the definition-vs-call/declaration test:
# a call 'foo(x);' and a declaration 'void foo(x);' are followed by ';', not
# '{', so they are excluded; only definitions count.
function ParenOpensBody([string]$text, [int]$openIdx) {
    $depth = 0; $i = $openIdx; $n = $text.Length
    while ($i -lt $n) {
        $code = [int]$text[$i]
        if ($code -eq 40) { $depth++ }                                    # (
        elseif ($code -eq 41) { $depth--; if ($depth -eq 0) { break } }   # )
        $i++
    }
    if ($depth -ne 0) { return $false }
    # After the matching ')', the first '{' or ';' decides. '{' = a body
    # follows (definition), possibly after qualifiers (const, override,
    # noexcept, trailing return type '-> T'); ';' = declaration or call
    # statement (no body). Qualifiers contain no '{' or ';', so scanning for
    # the first of the two is robust where "skip whitespace, peek one char"
    # would wrongly miss 'foo() const {' / 'auto f() -> int {'.
    $j = $i + 1
    while ($j -lt $n) {
        $code = [int]$text[$j]
        if ($code -eq 123) { return $true }    # {
        if ($code -eq 59)  { return $false }   # ;
        $j++
    }
    return $false
}

# --------------------------------------------------------------------------
# port side: name -> first src file that DEFINES it. Only definitions count (a
# '{' follows the matching ')'): a bare declaration or a call site does not
# prove the port implements the function. Comments and string literals are
# stripped first, so the rampant "// port of svt_aom_foo" comment style is not
# mistaken for an implementation. The src-side false positives this strips are
# comment mentions, call sites and bare declarations (self-tests T9-T11).
function Get-SrcFunctionNames([string]$srcRoot) {
    $map = New-Object 'System.Collections.Generic.Dictionary[string,string]'
    $files = Get-ChildItem -LiteralPath $srcRoot -Recurse -File |
        Where-Object { $_.Extension -in '.h', '.cpp', '.c' }
    foreach ($f in $files) {
        $rel = $f.FullName.Substring($srcRoot.Length + 1)
        $text = Strip-CCodeLiterals ([IO.File]::ReadAllText($f.FullName))
        foreach ($m in $script:rxNameOpen.Matches($text)) {
            $name = $m.Groups[1].Value
            if (-not (Is-GoodName $name)) { continue }
            $parenIdx = $m.Index + $m.Length - 1
            if (ParenOpensBody $text $parenIdx) {
                if (-not $map.ContainsKey($name)) { $map[$name] = $rel }
            }
        }
    }
    return $map
}

# --------------------------------------------------------------------------
# mechanical candidate generator for one reference name.
function Get-Candidates([string]$name) {
    $set = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    $bases = New-Object System.Collections.ArrayList
    [void]$bases.Add($name)
    if ($name.EndsWith('_c')) { [void]$bases.Add($name.Substring(0, $name.Length - 2)) }
    $variants = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    [void]$variants.Add($name)
    foreach ($b in $bases) { [void]$variants.Add($b) }
    foreach ($b in @($bases)) {
        foreach ($p in @('svt_aom_', 'svt_av1_', 'svt_', 'aom_', 'av1_')) {
            if ($b.StartsWith($p) -and $b.Length -gt $p.Length) { [void]$variants.Add($b.Substring($p.Length)) }
        }
    }
    foreach ($v in @($variants)) {
        [void]$set.Add($v)
        $parts = $v -split '_'
        $camel = $parts[0]
        for ($k = 1; $k -lt $parts.Count; $k++) {
            if ($parts[$k].Length -eq 0) { continue }
            $camel += $parts[$k].Substring(0, 1).ToUpperInvariant() + $parts[$k].Substring(1)
        }
        [void]$set.Add($camel)
    }
    return $set
}

# match one reference function against the src map; returns the matched src
# name + file, or $null.
function Find-PortMatch([string]$name, $srcMap) {
    foreach ($cand in (Get-Candidates $name)) {
        if ($srcMap.ContainsKey($cand)) {
            return [PSCustomObject]@{ Name = $cand; File = $srcMap[$cand] }
        }
    }
    return $null
}

# --------------------------------------------------------------------------
# CONTENT-EVIDENCE TIER. A function that does not name-match may still be
# ported under a different name; its SIGNATURE CONSTANTS are the fingerprint.
# This tier answers "is there positive evidence the port exists?" - it can NOT
# prove a function absent (a port may inline or restructure it with no shared
# constants at all), so it only ever upgrades UNMATCHED -> CONTENT-EVIDENCED,
# never the reverse. See the doc's evidence-tiers section.
#
# src constant index: literal -> first src file, for hex literals and integer
# literals >= 256. Built once per run.
function Get-SrcConstIndex([string]$srcRoot) {
    $idx = New-Object 'System.Collections.Generic.Dictionary[string,string]'
    $rxHex = [regex]'0[xX][0-9A-Fa-f]+'
    $rxInt = [regex]'\b\d{3,}\b'
    $files = Get-ChildItem -LiteralPath $srcRoot -Recurse -File |
        Where-Object { $_.Extension -in '.h', '.cpp', '.c' }
    foreach ($f in $files) {
        $rel = $f.FullName.Substring($srcRoot.Length + 1)
        $text = Strip-CCodeLiterals ([IO.File]::ReadAllText($f.FullName))
        foreach ($m in $rxHex.Matches($text)) {
            $lit = $m.Value.ToLowerInvariant()
            if (-not $idx.ContainsKey($lit)) { $idx[$lit] = $rel }
        }
        foreach ($m in $rxInt.Matches($text)) {
            $val = 0
            if ([int]::TryParse($m.Value, [ref]$val) -and $val -ge 256) {
                if (-not $idx.ContainsKey($m.Value)) { $idx[$m.Value] = $rel }
            }
        }
    }
    return $idx
}

# distinctive literals of one function body: hex literals and integer literals
# >= 1000 (both rare enough to be evidence, not noise). Normalized: hex
# lowercased, integers as written.
function Get-DistinctiveLiterals([string]$bodyText) {
    $set = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    $rxHex = [regex]'0[xX][0-9A-Fa-f]+'
    foreach ($m in $rxHex.Matches($bodyText)) { [void]$set.Add($m.Value.ToLowerInvariant()) }
    $rxBig = [regex]'\b\d{4,}\b'
    foreach ($m in $rxBig.Matches($bodyText)) { [void]$set.Add($m.Value) }
    return $set
}

# content evidence for one unmatched function body: if at least 2 distinctive
# literals appear in the src constant index, return the evidence (the matched
# literals + a src file); else $null. Threshold 2: a single shared constant is
# too weak to claim, two rare ones (hex or >= 1000) is moderate evidence.
function Find-ContentEvidence([string]$bodyText, $srcConst) {
    $dist = Get-DistinctiveLiterals $bodyText
    if ($dist.Count -eq 0) { return $null }
    $matched = New-Object System.Collections.ArrayList
    $firstFile = $null
    foreach ($lit in $dist) {
        if ($srcConst.ContainsKey($lit)) {
            [void]$matched.Add($lit)
            if ($null -eq $firstFile) { $firstFile = $srcConst[$lit] }
        }
    }
    if ($matched.Count -ge 2) {
        return [PSCustomObject]@{ Constants = @($matched); File = $firstFile; Total = $dist.Count }
    }
    return $null
}

# --------------------------------------------------------------------------
# SELF-TEST: constructed cases on a mini tree. The matcher must say "ported"
# for the two present forms, "unmatched" for the absent one, skip the
# declaration-only and initializer lines, read the multi-line signature, and
# - under mutation (the verbatim counterpart deleted) - flip to unmatched.
# A matcher that could not fail would be indistinguishable from a dead one.
function Invoke-SelfTest {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ('parity_gap_selftest_' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
    $refDir = Join-Path $tmp 'ref'
    $srcDir = Join-Path $tmp 'src'
    New-Item -ItemType Directory -Path $refDir, $srcDir | Out-Null
    try {
        $refC = @'
// mini reference for the self-test
static EbErrorType write_modes_b(PictureControlSet* pcs,
                                 EcBlkStruct* blk_ptr) {
    EbErrorType return_error = EB_ErrorNone;
    return return_error;
}

int svt_aom_present_verbatim_c(int x) {
    return x + 1;
}

void svt_aom_highbd_blend_a64_hmask_16bit_c(int x) {
}

void svt_aom_missing_fn(int x) {
    int y = x;
}

void svt_aom_const_table_fn(int x) {
    static const int t[] = { 0x1f5, 4096, 8192, 0x2a };
    (void)t; (void)x;
}

void svt_aom_no_evidence_fn(int x) {
    static const int u[] = { 999999, 888888, 777777, 666666 };
    (void)u; (void)x;
}

void svt_aom_oneliner(int x) { }

void svt_aom_ghost_fn(int x) {
    int y = x;
}

void svt_aom_calltarget_fn(int x) {
    int y = x;
}

void svt_aom_hdrdecl_fn(int x) {
    int y = x;
}

void svt_aom_qualified_fn(int x) {
    int y = x;
}

int svt_aom_decl_only_c(int x);

static const int kTable[] = { 1, 2, 3 };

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
        $refH = @'
void svt_aom_inline_helper(int x);
'@
        $srcCpp = @'
void svt_aom_present_verbatim_c(int x) { (void)x; }
void highbdBlendA64Hmask16bit(int x) { (void)x; }
void warpAffineStyle(int x) { (void)x; }
void kMeansStyle(int x) { (void)x; }
void someRenamedKernel(int x) { const int t[4] = { 0x1f5, 4096, 8192, 0x2a }; (void)t; (void)x; }
int missing_fn = 5;
// void svt_aom_ghost_fn(int x) { int y = x; }   <- commented-out definition
void someCaller() { svt_aom_calltarget_fn(); }
void svt_aom_hdrdecl_fn(int x);
struct QWidget { void svt_aom_qualified_fn() const { } };
'@
        [IO.File]::WriteAllText((Join-Path $refDir 'entropy_mini.c'), $refC)
        [IO.File]::WriteAllText((Join-Path $refDir 'mini.h'), $refH)
        [IO.File]::WriteAllText((Join-Path $srcDir 'port.cpp'), $srcCpp)

        $script:selftestPass = 0; $script:selftestFail = 0
        $check = {
            param($id, $desc, $ok)
            if ($ok) { $script:selftestPass++; $tag = 'PASS' } else { $script:selftestFail++; $tag = 'FAIL' }
            Write-Host ('{0}  {1}: {2}' -f $tag, $id, $desc)
        }

        $files = @(
            [PSCustomObject]@{ Rel = 'entropy_mini.c'; Full = (Join-Path $refDir 'entropy_mini.c') },
            [PSCustomObject]@{ Rel = 'mini.h';         Full = (Join-Path $refDir 'mini.h') }
        )
        $fns = Get-RefFunctions $files
        $names = @($fns | ForEach-Object { $_.Name })

        # T1: verbatim name kept in src -> matched.
        $m = Find-PortMatch 'svt_aom_present_verbatim_c' (Get-SrcFunctionNames $srcDir)
        & $check 'T1' 'verbatim reference name matched in src' ($null -ne $m -and $m.Name -eq 'svt_aom_present_verbatim_c')

        # T2: mechanical camelCase rename -> matched.
        $m = Find-PortMatch 'svt_aom_highbd_blend_a64_hmask_16bit_c' (Get-SrcFunctionNames $srcDir)
        & $check 'T2' 'camelCase rename candidate matched' ($null -ne $m -and $m.Name -eq 'highbdBlendA64Hmask16bit')

        # T2b/T2c: the av1_ prefix is dropped by many ports as well.
        $m = Find-PortMatch 'svt_av1_warp_affine_style_c' (Get-SrcFunctionNames $srcDir)
        & $check 'T2b' 'svt_av1_ prefix dropped -> camelCase matched' ($null -ne $m -and $m.Name -eq 'warpAffineStyle')
        $m = Find-PortMatch 'av1_k_means_style' (Get-SrcFunctionNames $srcDir)
        & $check 'T2c' 'av1_ prefix dropped -> camelCase matched' ($null -ne $m -and $m.Name -eq 'kMeansStyle')

        # T3: absent function (src holds a bare variable, not function-like)
        # -> unmatched. Also proves a non-function identifier never matches.
        $m = Find-PortMatch 'svt_aom_missing_fn' (Get-SrcFunctionNames $srcDir)
        & $check 'T3' 'absent function unmatched; bare identifier not counted' ($null -eq $m)

        # T4: declaration-only lines are not functions; the multi-line
        # signature and the initializer line behave.
        & $check 'T4a' 'declaration-only reference fn not counted' (-not ($names -contains 'svt_aom_decl_only_c'))
        & $check 'T4b' 'header declaration-only fn not counted' (@($fns | Where-Object { $_.File -eq 'mini.h' }).Count -eq 0)
        & $check 'T4c' 'array initializer not counted as a function' (-not ($names -contains 'kTable'))

        # T5: multi-line signature extracted with the right name and span.
        $wmb = @($fns | Where-Object { $_.Name -eq 'write_modes_b' })
        & $check 'T5' 'multi-line signature extracted (name + body span)' ($wmb.Count -eq 1 -and $wmb[0].BodyLines -ge 3)

        # T7/T8: the content-evidence tier. A function that does not name-match
        # but whose distinctive constants appear in src is upgraded to
        # CONTENT-EVIDENCED; one whose constants are absent stays unevidenced.
        $miniLines = [IO.File]::ReadAllLines((Join-Path $refDir 'entropy_mini.c'))
        $srcConst = Get-SrcConstIndex $srcDir
        $constFn = @($fns | Where-Object { $_.Name -eq 'svt_aom_const_table_fn' })
        $noEvFn  = @($fns | Where-Object { $_.Name -eq 'svt_aom_no_evidence_fn' })
        $ev1 = $null; $ev2 = $null
        if ($constFn.Count -eq 1) {
            $body = $miniLines[($constFn[0].Line - 1)..($constFn[0].EndLine - 1)] -join "`n"
            $ev1 = Find-ContentEvidence $body $srcConst
        }
        if ($noEvFn.Count -eq 1) {
            $body = $miniLines[($noEvFn[0].Line - 1)..($noEvFn[0].EndLine - 1)] -join "`n"
            $ev2 = Find-ContentEvidence $body $srcConst
        }
        & $check 'T7' 'content evidence upgrades a non-name-matched fn (shared constants)' ($null -ne $ev1 -and $ev1.Constants.Count -ge 2)
        & $check 'T8' 'distinctive constants absent from src -> no content evidence' ($null -eq $ev2)

        # T9/T10/T11: comments, call sites and declarations do NOT count as
        # implementations. Each reference name appears in src only as a comment
        # mention, a call, or a declaration - all must be unmatched.
        $srcMapFull = Get-SrcFunctionNames $srcDir
        & $check 'T9'  'src comment mention not counted as implementation' ($null -eq (Find-PortMatch 'svt_aom_ghost_fn' $srcMapFull))
        & $check 'T10' 'src call site not counted as implementation'       ($null -eq (Find-PortMatch 'svt_aom_calltarget_fn' $srcMapFull))
        & $check 'T11' 'src declaration not counted as implementation'     ($null -eq (Find-PortMatch 'svt_aom_hdrdecl_fn' $srcMapFull))

        # T12: a one-line definition in the reference IS extracted (the brace
        # tracker must close a body that opens and closes on one line).
        & $check 'T12' 'one-line reference definition extracted' ($names -contains 'svt_aom_oneliner')

        # T13: a C++ method with a qualifier (const) between ')' and '{' is a
        # definition and must match. A one-char peek after ')' would see 'c'
        # (const) and wrongly reject it; the first-{'/';' scan accepts it.
        & $check 'T13' 'const-qualified method definition matched' ($null -ne (Find-PortMatch 'svt_aom_qualified_fn' $srcMapFull))

        # T16: an #ifdef/#else duplicated definition (one '{' per branch, one
        # shared '}') must not leak brace depth. The definition is extracted
        # once, and the function AFTER the pattern is still extracted. Pre-fix
        # the tracker leaks +1 depth here and goes blind for the rest of the
        # file (the entropy_coding.c:1485 av1_get_mv_joint_diff bug).
        & $check 'T16a' 'ifdef/else duplicate definition extracted once' (@($fns | Where-Object { $_.Name -eq 'svt_aom_dual_def_fn' }).Count -eq 1)
        & $check 'T16b' 'function after ifdef/else pattern extracted' ($names -contains 'svt_aom_after_dual_def_fn')

        # T6 (mutation / discrimination): delete the verbatim counterpart and
        # the matcher must flip T1 to unmatched.
        $srcCppMut = @'
void highbdBlendA64Hmask16bit(int x) { (void)x; }
int missing_fn = 5;
'@
        [IO.File]::WriteAllText((Join-Path $srcDir 'port.cpp'), $srcCppMut)
        $m = Find-PortMatch 'svt_aom_present_verbatim_c' (Get-SrcFunctionNames $srcDir)
        & $check 'T6' 'MUTATION: deleted counterpart flips to unmatched' ($null -eq $m)

        Write-Host ''
        Write-Host ('SELFTEST: {0}/{1} PASS, {2} FAIL' -f $script:selftestPass, ($script:selftestPass + $script:selftestFail), $script:selftestFail)
        if ($script:selftestFail -gt 0) { exit 1 }
        exit 0
    } finally {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ($SelfTest) { Invoke-SelfTest }

# --------------------------------------------------------------------------
# MAIN RUN
$sw = [System.Diagnostics.Stopwatch]::StartNew()

$lib = Join-Path $root 'third_party\SVT-AV1\Source\Lib'
$srcRoot = Join-Path $root 'src'
$areasFile = Join-Path $PSScriptRoot 'coverage_areas.txt'
foreach ($p in @($lib, $srcRoot, $areasFile)) {
    if (-not (Test-Path -LiteralPath $p)) { throw "required input not found: $p" }
}

# inputs, quoted from the tree (a gap number is meaningless without them)
$pin = '(unreadable)'
$chg = Join-Path $root 'third_party\SVT-AV1\CHANGELOG.md'
if (Test-Path -LiteralPath $chg) {
    $m = Select-String -LiteralPath $chg -Pattern '^##\s*\[?([0-9]+\.[0-9]+\.[0-9]+)' | Select-Object -First 1
    if ($m) { $pin = $m.Matches[0].Groups[1].Value }
}
$sha = [Security.Cryptography.SHA256]::Create()
$areasHash = ([BitConverter]::ToString(
    $sha.ComputeHash([IO.File]::ReadAllBytes($areasFile)))).Replace('-', '').Substring(0, 16)

# areas: Rel -> area id + wired flag (same glob convention as coverage.ps1:
# globs are exact 'Codec/x.c' style relative paths, ';' separated).
$areaOf = @{}
$wiredOf = @{}
$areaNames = @{}
foreach ($raw in [IO.File]::ReadAllLines($areasFile)) {
    $line = $raw.Trim()
    if ($line.Length -eq 0 -or $line.StartsWith('#')) { continue }
    $p = $line.Split('|')
    if ($p.Count -lt 5) { throw "malformed area line: $raw" }
    $id = $p[0].Trim()
    $areaNames[$id] = $p[1].Trim()
    $wiredOf[$id] = if ($p.Count -ge 6) { [int]$p[5].Trim() } else { 0 }
    foreach ($g in $p[4].Split(';')) {
        $g = $g.Trim()
        if ($g.Length -gt 0) { $areaOf[$g] = $id }
    }
}

# reference surface: top-level *.c/*.h under Codec + C_DEFAULT, minus rtcd.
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

Write-Host '=============================================================================='
'PARITY GAP - pinned SVT-AV1 reference functions vs src/ (function-level locator)'
'=============================================================================='
'--- INPUTS (a gap number is meaningless without these) ---'
'reference    : third_party/SVT-AV1 (pinned snapshot, CHANGELOG {0})' -f $pin
'areas file   : coverage_areas.txt ({0} B, sha256:{1}) - area attribution only' -f (Get-Item -LiteralPath $areasFile).Length, $areasHash
'src root     : src/ (recursive *.h/*.cpp/*.c)'
''

# port side index
$srcMap = Get-SrcFunctionNames $srcRoot
$srcConst = Get-SrcConstIndex $srcRoot
$srcFileCount = (Get-ChildItem -LiteralPath $srcRoot -Recurse -File |
    Where-Object { $_.Extension -in '.h', '.cpp', '.c' }).Count
'src index    : {0} files, {1:N0} function-like identifiers, {2:N0} constant literals' -f $srcFileCount, $srcMap.Count, $srcConst.Count
''

# reference side + matching
$refFns = Get-RefFunctions $refFiles
$fullOf = @{}
$refLinesCache = @{}
foreach ($f in $refFiles) { $fullOf[$f.Rel] = $f.Full; $refLinesCache[$f.Full] = [IO.File]::ReadAllLines($f.Full) }
$perFile = @{}
$perArea = @{}
$unmatchedAll = New-Object System.Collections.ArrayList
$contentMatched = 0
foreach ($fn in $refFns) {
    $rel = $fn.File
    if (-not $perFile.ContainsKey($rel)) {
        $perFile[$rel] = @{ Total = 0; Matched = 0 }
    }
    $perFile[$rel].Total++
    $aid = if ($areaOf.ContainsKey($rel)) { $areaOf[$rel] } else { 'UNASSIGNED' }
    if (-not $perArea.ContainsKey($aid)) {
        $perArea[$aid] = @{ Files = New-Object System.Collections.ArrayList; Total = 0; Matched = 0 }
    }
    $perArea[$aid].Total++
    $hit = Find-PortMatch $fn.Name $srcMap
    if ($null -ne $hit) {
        $perFile[$rel].Matched++
        $perArea[$aid].Matched++
    } else {
        # content-evidence tier: no name match, but do the function's signature
        # constants appear in src/? (positive evidence of a differently-named
        # port; never proof of absence either way)
        $lines = $refLinesCache[$fullOf[$rel]]
        $bodyText = $lines[($fn.Line - 1)..($fn.EndLine - 1)] -join "`n"
        $ev = Find-ContentEvidence $bodyText $srcConst
        if ($null -ne $ev) { $contentMatched++ }
        [void]$unmatchedAll.Add([PSCustomObject]@{
            Area = $aid; File = $rel; Name = $fn.Name; Line = $fn.Line
            BodyLines = $fn.BodyLines; ContentEvidence = $ev; Tier = ''
        })
    }
}

# per-area surface file counts (all *.c/*.h in the area, function-less
# included, so the column is comparable with coverage.ps1's file counts)
$areaFiles = @{}
foreach ($f in $refFiles) {
    $aid = if ($areaOf.ContainsKey($f.Rel)) { $areaOf[$f.Rel] } else { 'UNASSIGNED' }
    if (-not $areaFiles.ContainsKey($aid)) { $areaFiles[$aid] = 0 }
    $areaFiles[$aid]++
}

# ------------------------------------------------------------------- report
$bar = '=============================================================================='
$totFns = $refFns.Count
$totMatched = $totFns - $unmatchedAll.Count
'{0,-6} {1,-42} {2,6} {3,9} {4,8} {5,8} {6,7} {7,5}' -f 'area', 'name', 'files', 'ref fns', 'matched', 'unmatched', 'match%', 'wired'
$bar.Substring(0, 78)
$areaOrder = @($perArea.Keys | Sort-Object)
foreach ($aid in $areaOrder) {
    $a = $perArea[$aid]
    $pct = if ($a.Total -gt 0) { 100.0 * $a.Matched / $a.Total } else { 0 }
    $label = if ($aid -eq 'UNASSIGNED') { '(unassigned)' } elseif ($areaNames.ContainsKey($aid)) { $areaNames[$aid] } else { $aid }
    '{0,-6} {1,-42} {2,6} {3,9} {4,8} {5,8} {6,6:N1}% {7,5}' -f $aid, $label, $(if ($areaFiles.ContainsKey($aid)) { $areaFiles[$aid] } else { 0 }), $a.Total, $a.Matched, ($a.Total - $a.Matched), $pct, $(if ($wiredOf[$aid] -eq 1) { 'yes' } else { '' })
}
$bar.Substring(0, 78)
'{0,-6} {1,-42} {2,6} {3,9} {4,8} {5,8} {6,6:N1}%' -f '', 'TOTAL', $refFiles.Count, $totFns, $totMatched, $unmatchedAll.Count, $(if ($totFns -gt 0) { 100.0 * $totMatched / $totFns } else { 0 })
''

# evidence-tier classification of the unmatched set. The content-evidence tier
# was computed in the match loop; the documented-parked ledger is scanned only
# with -Docs. Tiers are mutually exclusive, priority: content > parked > unclassified.
$ledgerFiles = New-Object System.Collections.ArrayList
foreach ($df in (Get-ChildItem -LiteralPath (Join-Path $root 'docs') -File -Filter '*.md')) { [void]$ledgerFiles.Add($df.FullName) }
# the structured park ledger lives in the areas-file rationales and the gap
# itemizations too, not only in docs/*.md prose
[void]$ledgerFiles.Add($areasFile)
foreach ($df in (Get-ChildItem -LiteralPath (Join-Path $root 'docs') -File -Filter 'gap_itemization*.md')) { [void]$ledgerFiles.Add($df.FullName) }

$parked = $null
if ($Docs) {
    $parked = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    $rxIdent = [regex]'[A-Za-z_][A-Za-z0-9_]{3,}'
    $tokens = @('park', 'wall', 'not landed', 'unported', 'absent')
    foreach ($lf in $ledgerFiles) {
        foreach ($line in [IO.File]::ReadAllLines($lf)) {
            $low = $line.ToLowerInvariant()
            $hit = $false
            foreach ($t in $tokens) { if ($low.IndexOf($t) -ge 0) { $hit = $true; break } }
            if (-not $hit) { continue }
            foreach ($m in $rxIdent.Matches($line)) { [void]$parked.Add($m.Value) }
        }
    }
}

$contentEv = 0
$parkedCount = 0
$unclassified = 0
foreach ($u in $unmatchedAll) {
    if ($null -ne $u.ContentEvidence) {
        $contentEv++; $u.Tier = 'content'
    } elseif ($null -ne $parked) {
        $isParked = $false
        foreach ($cand in (Get-Candidates $u.Name)) { if ($parked.Contains($cand)) { $isParked = $true; break } }
        if ($isParked) { $parkedCount++; $u.Tier = 'parked' } else { $unclassified++; $u.Tier = 'unclassified' }
    } else {
        $unclassified++; $u.Tier = 'unclassified'
    }
}

'EVIDENCE TIERS for the {0:N0} unmatched (name-match found nothing):' -f $unmatchedAll.Count
'  content-evidenced  : {0,5}   signature constants found in src/ - likely' -f $contentEv
'                        ported under a different name (evidence, not proof)'
if ($Docs) {
    '  documented-parked : {0,5}   named in coverage_areas.txt / docs park-wall-' -f $parkedCount
    '                        "not landed" / "unported" / "absent" lines'
} else {
    '  documented-parked :   (run with -Docs to classify against the ledger)'
}
'  unclassified       : {0,5}   no name AND no content evidence - the strongest' -f $unclassified
'                        static claim short of proof, NOT "proven missing"'
''

# worst files by unmatched count
$worst = @($perFile.Keys | ForEach-Object {
    [PSCustomObject]@{ File = $_; Total = $perFile[$_].Total; Matched = $perFile[$_].Matched;
        Unmatched = $perFile[$_].Total - $perFile[$_].Matched }
} | Where-Object { $_.Unmatched -gt 0 } | Sort-Object -Property Unmatched -Descending | Select-Object -First $Top)
'WORST FILES BY UNMATCHED COUNT (top {0}; -Missing for the full list):' -f $worst.Count
'{0,-52} {1,7} {2,8} {3,10}' -f 'reference file', 'fns', 'matched', 'unmatched'
foreach ($w in $worst) {
    '{0,-52} {1,7} {2,8} {3,10}' -f $w.File, $w.Total, $w.Matched, $w.Unmatched
}
''

if ($Missing) {
    $list = $unmatchedAll
    if ($FileFilter.Length -gt 0) { $list = @($list | Where-Object { $_.File -like "*$FileFilter*" }) }
    'UNMATCHED FUNCTIONS ({0}); tier in brackets: [content] = signature constants' -f $list.Count
    'found in src/ (likely ported elsewhere), [parked] = named in the ledger,'
    '[unclassified] = no evidence found (NOT proven missing - a renamed /'
    'shortened / composed-equivalent port can land here too):'
    foreach ($u in ($list | Sort-Object File, Line)) {
        '{0,-44} {1,6}:  {2}  ({3} nb body)  [{4}]' -f $u.File, $u.Line, $u.Name, $u.BodyLines, $u.Tier
    }
    ''
}

'LIMITS (read before quoting any number):'
'- name-match counts a DEFINITION in src/ (a body follows the name): comments,'
'  declarations and call sites are stripped/excluded, because none of them'
'  prove the port implements the function. It is still a LOWER BOUND on'
'  ported: renamed, shortened and composed equivalent ports do not name-match'
'  and land in the unmatched set.'
'- the content-evidence tier upgrades some of those to "likely ported under a'
'  different name" (signature constants - hex literals or integers >= 1000 -'
'  found in src/). It is positive evidence of presence, never proof of absence.'
'- NOTHING here proves a function missing. Absence is undecidable by source'
'  search: a port may inline, rename or restructure it with no shared name or'
'  constant. The "unclassified" tier means "no evidence found", not "absent".'
'- the reference extractor is brace-tracking, not a full C parser. Fixed'
'  2026-12-22: #ifdef/#else duplicate definitions (one brace per branch,'
'  one shared close) leaked +1 depth and blinded the detector for the rest'
'  of the file - write_modes_b (entropy_coding.c:4932) was invisible; +146'
'  functions recovered, baseline 2,496 -> 2,642. Residual: conditions other'
'  than "#if 0" are assumed taken, and braces inside string/char literals'
'  are not modeled, so the baseline is still a lower bound, not complete.'
'- the covered_fraction judgement in coverage_areas.txt is the credit layer;'
'  this tool is the locator layer. They answer different questions.'
'- reference surface = Source/Lib/{Codec,C_DEFAULT} top-level *.c/*.h minus'
'  *_rtcd.*; extractor is brace-tracking, declaration lines excluded.'
'- standalone instrument; not a GATE input; never gates a commit.'
''
'MEASURED: {0:N0} reference functions in {1} files; {2:N0} name-matched; {3:N0} unmatched' -f $totFns, $perFile.Count, $totMatched, $unmatchedAll.Count
'({0:N0} content-evidenced, {1:N0} unclassified; run -Docs for the parked split); elapsed {2:N1} s' -f $contentEv, $unclassified, $sw.Elapsed.TotalSeconds
exit 0
