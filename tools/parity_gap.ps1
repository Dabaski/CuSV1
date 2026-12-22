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
#   minus a trailing '_c'; each with the leading 'svt_aom_' / 'svt_' / 'aom_'
#   prefix stripped; and the camelCase of each (e.g. svt_aom_highbd_blend_
#   a64_hmask_16bit_c -> highbdBlendA64Hmask16bit, the documented rename).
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
        for ($i = 0; $i -lt $lines.Length; $i++) {
            $line = Strip-Comments $lines[$i] ([ref]$inBlock)
            if ($line.Trim().Length -eq 0) { continue }
            $lineNo = $i + 1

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
            $prevDepth = $depth
            $depth = $depth + $open - $close
            if ($inBody) {
                $bodyLines++
                if ($depth -le 0 -and $prevDepth -gt 0) {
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
# port side: every function-like identifier in src/ (name -> first file).
function Get-SrcFunctionNames([string]$srcRoot) {
    $map = New-Object 'System.Collections.Generic.Dictionary[string,string]'
    $files = Get-ChildItem -LiteralPath $srcRoot -Recurse -File |
        Where-Object { $_.Extension -in '.h', '.cpp', '.c' }
    foreach ($f in $files) {
        $rel = $f.FullName.Substring($srcRoot.Length + 1)
        foreach ($line in [IO.File]::ReadAllLines($f.FullName)) {
            if ($line.IndexOf('(') -lt 0) { continue }
            foreach ($m in $script:rxNameOpen.Matches($line)) {
                $name = $m.Groups[1].Value
                if (-not (Is-GoodName $name)) { continue }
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
        foreach ($p in @('svt_aom_', 'svt_', 'aom_')) {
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

int svt_aom_decl_only_c(int x);

static const int kTable[] = { 1, 2, 3 };
'@
        $refH = @'
void svt_aom_inline_helper(int x);
'@
        $srcCpp = @'
void svt_aom_present_verbatim_c(int x) { (void)x; }
void highbdBlendA64Hmask16bit(int x) { (void)x; }
int missing_fn = 5;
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
$srcFileCount = (Get-ChildItem -LiteralPath $srcRoot -Recurse -File |
    Where-Object { $_.Extension -in '.h', '.cpp', '.c' }).Count
'src index    : {0} files, {1:N0} function-like identifiers' -f $srcFileCount, $srcMap.Count
''

# reference side + matching
$refFns = Get-RefFunctions $refFiles
$perFile = @{}
$perArea = @{}
$unmatchedAll = New-Object System.Collections.ArrayList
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
        [void]$unmatchedAll.Add([PSCustomObject]@{
            Area = $aid; File = $rel; Name = $fn.Name; Line = $fn.Line
            BodyLines = $fn.BodyLines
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

# documented-parked cross-check (optional)
if ($Docs) {
    $docsDir = Join-Path $root 'docs'
    $parked = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    $rxIdent = [regex]'[A-Za-z_][A-Za-z0-9_]{3,}'
    foreach ($df in (Get-ChildItem -LiteralPath $docsDir -File -Filter '*.md')) {
        foreach ($line in [IO.File]::ReadAllLines($df.FullName)) {
            $low = $line.ToLowerInvariant()
            if ($low.IndexOf('park') -lt 0 -and $low.IndexOf('wall') -lt 0) { continue }
            foreach ($m in $rxIdent.Matches($line)) { [void]$parked.Add($m.Value) }
        }
    }
    $docParked = 0
    foreach ($u in $unmatchedAll) {
        foreach ($cand in (Get-Candidates $u.Name)) {
            if ($parked.Contains($cand)) { $docParked++; break }
        }
    }
    'DOCS CROSS-CHECK: {0} of {1:N0} unmatched names appear on a docs/*.md' -f $docParked, $unmatchedAll.Count
    'line containing a park/wall token (documented-parked; the rest are'
    'UNCLASSIFIED - verify by hand, they are not proven missing).'
    ''
}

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
    'UNMATCHED FUNCTIONS ({0}; name match found nothing - verify by hand,' -f $list.Count
    'a renamed / shortened / composed-equivalent port also lands here):'
    foreach ($u in ($list | Sort-Object File, Line)) {
        '{0,-44} {1,6}:  {2}  ({3} nb body)' -f $u.File, $u.Line, $u.Name, $u.BodyLines
    }
    ''
}

'LIMITS (read before quoting any number):'
'- name-match is a LOWER BOUND on ported: renamed, shortened and composed'
'  equivalent ports do not name-match and appear as UNMATCHED.'
'- the covered_fraction judgement in coverage_areas.txt is the credit layer;'
'  this tool is the locator layer. They answer different questions.'
'- reference surface = Source/Lib/{Codec,C_DEFAULT} top-level *.c/*.h minus'
'  *_rtcd.*; extractor is brace-tracking, declaration lines excluded.'
'- standalone instrument; not a GATE input; never gates a commit.'
''
'MEASURED: {0:N0} reference functions in {1} files; {2:N0} name-matched;' -f $totFns, $perFile.Count, $totMatched
'{0:N0} unmatched; elapsed {1:N1} s' -f $unmatchedAll.Count, $sw.Elapsed.TotalSeconds
exit 0