# tools/cuport/difftest.ps1 - CuPort M3: differential checker.
#
# Compiles a reference C function and a candidate C++ function as TWO SEPARATE
# executables, feeds both identical reproducible inputs, and compares the
# outputs byte-for-byte. A candidate is VERIFIED only on a full byte-exact
# match across the whole corpus (deterministic edge cases + seeded random).
# Compiling, or matching on a few inputs, is never enough.
#
# Independence: this tool takes ready reference/candidate source files and does
# not call the generator. It cannot resolve both sides to one implementation
# because each side is compiled from its own source into its own executable.
#
# ASCII-only. Standalone instrument; not a gate; never touches src/.
param(
    [switch]$SelfTest,
    [string]$FunctionName,
    [string]$ReferenceC,
    [string]$CandidateCpp,
    [int]$Seed = 20261222,
    [int]$RandomCount = 500,
    [string]$EvidenceDir,
    [string]$DomainSpecs,
    [switch]$Quiet
)

$ErrorActionPreference = 'Stop'
$script:Utf8 = New-Object Text.UTF8Encoding $false

function Find-VcVars {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw "vswhere not found at $vswhere" }
    $ip = & $vswhere -latest -property installationPath
    $v = Join-Path $ip 'VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path $v)) { throw "vcvars64.bat not found at $v" }
    return $v
}

function Get-CompilerBanner {
    param([string]$VcVars)
    # cl with no args prints its version banner to stderr; capture the version line.
    $out = cmd /c "call `"$VcVars`" >nul 2>&1 && cl 2>&1"
    $line = $out | Select-String -Pattern 'Version' | Select-Object -First 1
    if ($line) { return $line.Line.Trim() }
    return 'unknown'
}

$script:AllowedParamTypes    = @('int','int8_t','int16_t','int32_t','int64_t',
                                 'uint8_t','uint16_t','uint32_t','uint64_t','size_t')
$script:AllowedReturnTypes   = @('int','int8_t','int16_t','int32_t','int64_t',
                                 'uint8_t','uint16_t','uint32_t','uint64_t','size_t')
$script:SignedReturnTypes    = @('int','int8_t','int16_t','int32_t','int64_t')
$script:UnsignedReturnTypes  = @('uint8_t','uint16_t','uint32_t','uint64_t','size_t')
$script:UnsignedParamTypes   = @('uint8_t','uint16_t','uint32_t','uint64_t','size_t')

function Get-FunctionSignature {
    param([string]$BodyText)

    # Skip everything until the line that begins the function signature,
    # then accumulate lines until the '{' that opens the function body.
    $lines = @($BodyText -split "`r?`n")
    $sigStart = -1
    for ($i = 0; $i -lt $lines.Count; $i++) {
        $t = $lines[$i].Trim()
        if ($t -match '^(static\s+)?[A-Za-z_]\w*\s+\w+\s*\(') { $sigStart = $i; break }
    }
    if ($sigStart -lt 0) { throw "no function signature found in candidate source" }
    $sigText = $null
    for ($j = $sigStart; $j -lt $lines.Count; $j++) {
        $line = $lines[$j].Trim()
        if ($null -eq $sigText) { $sigText = $line }
        else { $sigText = $sigText + ' ' + $line }
        if ($sigText -match '\{') { break }
    }
    $sigText = $sigText.Trim()
    $m = [regex]::Match($sigText, '^(?:static\s+)?(?<ret>[A-Za-z_]\w*)\s+(?<name>\w+)\s*\((?<params>[^{]*)\)\s*\{')
    if (-not $m.Success) { throw "could not parse function signature from candidate source" }
    $ret = $m.Groups['ret'].Value
    $name = $m.Groups['name'].Value
    $params = @()
    $paramsRaw = $m.Groups['params'].Value
    foreach ($p in @($paramsRaw -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })) {
        $pm = [regex]::Match($p, '^(?<t>[A-Za-z_]\w*)\s+(?<n>\w+)$')
        if (-not $pm.Success) { throw "could not parse parameter '$p'" }
        $pt = $pm.Groups['t'].Value
        $pn = $pm.Groups['n'].Value
        if ($pt -notin $script:AllowedParamTypes) {
            throw "unsupported parameter type '$pt' (allowed: $($script:AllowedParamTypes -join ', '))"
        }
        $params += [PSCustomObject]@{ Type = $pt; Name = $pn }
    }
    if (@($params).Count -lt 1) {
        throw "unsupported function shape (expected at least 1 parameter, got $(@($params).Count))"
    }
    if ($ret -notin $script:AllowedReturnTypes) {
        throw "unsupported return type '$ret' (allowed: $($script:AllowedReturnTypes -join ', '))"
    }
    return [PSCustomObject]@{ Return = $ret; Name = $name; Params = $params }
}

function New-DriverSource {
    param([string]$Language, [object]$Sig)
    # Reads "a b" pairs from stdin, calls Sig.Name(a, b), prints the result
    # with the signedness/width of the declared return type. Parameter names
    # are left anonymous in the declaration (only types must match).
    if ($Language -eq 'c') {
        $inc = "#include <stdio.h>`r`n#include <stdint.h>"
        $mainSig = 'int main(void) {'
    }
    else {
        $inc = "#include <cstdio>`r`n#include <cstdint>"
        $mainSig = 'int main() {'
    }

    $signed = $script:SignedReturnTypes -contains $Sig.Return
    $retWide = @('int64_t','uint64_t','size_t') -contains $Sig.Return
    if ($retWide) {
        $rvCast = if ($signed) { '(long long)rv' } else { '(unsigned long long)rv' }
        $rvFmt = if ($signed) { '%I64d' } else { '%I64u' }
    }
    else {
        $rvCast = if ($signed) { '(int)rv' } else { '(unsigned int)rv' }
        $rvFmt = if ($signed) { '%d' } else { '%u' }
    }

    $paramTypes = @($Sig.Params | ForEach-Object { $_.Type })
    $nParams = $paramTypes.Count
    $localNames = @('a','b','c','d','e')[0..($nParams - 1)]
    $decl = $paramTypes -join ', '
    $args = @()
    for ($i = 0; $i -lt $nParams; $i++) { $args += "($($paramTypes[$i]))$($localNames[$i])" }
    $args = $args -join ', '
    $scanFmt = (1..$nParams | ForEach-Object { '%d' }) -join ' '
    $scanArgs = ($localNames[0..($nParams - 1)] | ForEach-Object { "&$_" }) -join ', '
    $declLocals = $localNames[0..($nParams - 1)] -join ', '

    $driver = @"
$inc
$($Sig.Return) $($Sig.Name)($decl);
$mainSig
    int $declLocals;
    while (scanf("$scanFmt", $scanArgs) == $nParams) {
        $($Sig.Return) rv = $($Sig.Name)($args);
        printf("$rvFmt\n", $rvCast);
    }
    return 0;
}
"@
    return $driver
}

function New-DefaultCorpus {
    param([int]$Seed, [int]$RandomCount, [int]$Arity = 2, [string[]]$DomainSpecs = $null)
    # Bounds are intentionally small so that any integer function can be
    # exercised without signed-overflow or shift-overflow UB in either side.
    # A DomainSpecs entry 'min..max' narrows the range for that parameter
    # (param 0 first); an entry may also be a bare integer (fixed value).
    # Params without a spec use col-0: 0..4095, cols >= 1: 1..4096.
    $bounds = @()
    for ($j = 0; $j -lt $Arity; $j++) {
        $spec = if ($DomainSpecs -and $j -lt $DomainSpecs.Count) { $DomainSpecs[$j] } else { $null }
        if ($spec) {
            if ($spec -match '^(\d+)\.\.(\d+)$') {
                $bounds += @{ Min = [int]$Matches[1]; Max = [int]$Matches[2] }
            }
            elseif ($spec -match '^\d+$') {
                $bounds += @{ Min = [int]$spec; Max = [int]$spec }
            }
            else { throw "bad domain spec '$spec' (expected 'min..max' or a bare integer)" }
        }
        else {
            if ($j -eq 0) { $bounds += @{ Min = 0; Max = 4095 } }
            else { $bounds += @{ Min = 1; Max = 4096 } }
        }
    }

    $lines = New-Object System.Collections.ArrayList
    switch ($Arity) {
        1 {
            $edges = @(@(0),@(1),@(2),@(15),@(16),@(17),@(255),@(1024),@(4095))
        }
        2 {
            $edges = @(
                @(0, 1), @(1, 1), @(1, 2), @(2, 1), @(15, 16), @(16, 16), @(16, 1),
                @(1, 16), @(0, 4096), @(4096, 4096), @(4096, 1), @(4095, 4096),
                @(2048, 2048), @(4095, 1), @(1, 4095), @(1024, 2048)
            )
        }
        default {
            $edges = @(
                @(0, 1, 1), @(1, 1, 1), @(2, 1, 1), @(0, 4095, 1), @(4095, 1, 1),
                @(15, 16, 16), @(1, 4096, 4096), @(4095, 1, 4095)
            )
        }
    }
    foreach ($e in $edges) {
        $row = @()
        for ($j = 0; $j -lt $e.Count; $j++) {
            if ($e[$j] -ge $bounds[$j].Min -and $e[$j] -le $bounds[$j].Max) { $row += $e[$j] }
            else { $row += $bounds[$j].Min }   # clamp edge input into the domain
        }
        [void]$lines.Add(($row -join ' '))
    }
    # Randomized, reproducible via the seed.
    $rng = New-Object System.Random $Seed
    for ($i = 0; $i -lt $RandomCount; $i++) {
        $row = @()
        for ($j = 0; $j -lt $Arity; $j++) {
            $row += $rng.Next($bounds[$j].Min, $bounds[$j].Max + 1)
        }
        [void]$lines.Add(($row -join ' '))
    }
    return $lines
}

function Invoke-DifferentialTest {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][string]$RefCPath,
        [Parameter(Mandatory = $true)][string]$CandCppPath,
        [int]$Seed,
        [int]$RandomCount,
        [string]$Evidence,
        [string]$DomainSpecs,
        [switch]$Quiet
    )

    if (-not (Test-Path $RefCPath)) { throw "reference C not found: $RefCPath" }
    if (-not (Test-Path $CandCppPath)) { throw "candidate C++ not found: $CandCppPath" }

    # The reference and the generated candidate must not resolve to the same
    # implementation: the candidate must be a different file, and its #include
    # directives must not resolve to the reference source. (The bodies
    # legitimately share the same algorithm; independence comes from separate
    # compilation, not from differing text. Provenance comments citing the
    # reference path are required and are not includes.)
    $refFull = (Resolve-Path $RefCPath).Path
    $candFull = (Resolve-Path $CandCppPath).Path
    if ($refFull -ieq $candFull) {
        throw "reference and candidate are the same file: $refFull"
    }
    $refBase = Split-Path $refFull -Leaf
    $candText = Get-Content $CandCppPath -Raw
    foreach ($m in [regex]::Matches($candText, '(?m)^\s*#\s*include\s*(?:<([^>]+)>|"([^"]+)")')) {
        $inc = if ($m.Groups[1].Success) { $m.Groups[1].Value } else { $m.Groups[2].Value }
        $incNorm = $inc -replace '\\', '/'
        if ($incNorm -match [regex]::Escape($refBase)) {
            throw "candidate includes the reference source ($refBase); the generated candidate must not pull in the reference implementation"
        }
    }

    # Parse the candidate's signature; validate it matches the requested name,
    # then generate drivers that declare the function with the same types.
    $sig = Get-FunctionSignature $candText
    if ($sig.Name -ne $Name) {
        throw "candidate signature names '$($sig.Name)' but caller asked for '$Name'"
    }

    $work = Join-Path $PWD "build\cuport\difftest\$Name"
    if (Test-Path $work) { Remove-Item -Recurse -Force $work }
    New-Item -ItemType Directory -Path $work -Force | Out-Null
    if (-not $Evidence) { $Evidence = Join-Path $PWD "build\cuport\evidence\$Name" }
    if (Test-Path $Evidence) { Remove-Item -Recurse -Force $Evidence }
    New-Item -ItemType Directory -Path $Evidence -Force | Out-Null

    # Sources: reference C + candidate C++ copied verbatim; drivers generated.
    [IO.File]::WriteAllText("$work\ref.c", (Get-Content $RefCPath -Raw), $script:Utf8)
    [IO.File]::WriteAllText("$work\gen.cpp", (Get-Content $CandCppPath -Raw), $script:Utf8)
    [IO.File]::WriteAllText("$work\driver.c", (New-DriverSource 'c' $sig), $script:Utf8)
    [IO.File]::WriteAllText("$work\driver.cpp", (New-DriverSource 'cpp' $sig), $script:Utf8)

    # Corpus (identical inputs for both sides). DomainSpecs is a ';'-separated
    # list of per-parameter 'min..max' (or bare-integer) ranges; param 0 first.
    $domainArray = $null
    if ($DomainSpecs) { $domainArray = @($DomainSpecs -split ';' | ForEach-Object { $_.Trim() } | Where-Object { $_ }) }
    $corpus = New-DefaultCorpus $Seed $RandomCount $sig.Params.Count $domainArray
    $inputsPath = Join-Path $Evidence 'inputs.txt'
    [IO.File]::WriteAllText($inputsPath, (($corpus -join "`r`n") + "`r`n"), $script:Utf8)

    # Compile each side into its own executable.
    $vcvars = Find-VcVars
    $banner = Get-CompilerBanner $vcvars
    $bat = @"
@echo off
call "$vcvars" >nul 2>&1
cl /nologo /Fe:"$work\ref.exe" "$work\ref.c" "$work\driver.c"
if errorlevel 1 exit /b 10
cl /nologo /Fe:"$work\gen.exe" "$work\gen.cpp" "$work\driver.cpp"
if errorlevel 1 exit /b 11
"@
    [IO.File]::WriteAllText("$work\build.bat", $bat, $script:Utf8)
    cmd /c "$work\build.bat" | Out-Null
    $buildExit = $LASTEXITCODE
    $refExe = Test-Path "$work\ref.exe"
    $genExe = Test-Path "$work\gen.exe"

    $result = [PSCustomObject]@{
        Function      = $Name
        Verdict       = $null
        FirstMismatch = $null
        RefExit       = $null
        GenExit       = $null
        CorpusSize    = $corpus.Count
        Seed          = $Seed
        EvidenceDir   = $Evidence
        Compiler      = $banner
    }

    if ($buildExit -ne 0 -or -not $refExe -or -not $genExe) {
        $result.Verdict = 'COMPILE_FAILED'
        if (-not $Quiet) { Write-Host "[$Name] COMPILE_FAILED (build exit $buildExit)" }
        Write-Evidence $result $null $null
        return $result
    }

    # Run both on the identical corpus; capture exit codes (crash detection).
    cmd /c "`"$work\ref.exe`" < `"$inputsPath`" > `"$work\ref_out.txt`" 2>&1"
    $result.RefExit = $LASTEXITCODE
    cmd /c "`"$work\gen.exe`" < `"$inputsPath`" > `"$work\gen_out.txt`" 2>&1"
    $result.GenExit = $LASTEXITCODE

    $refBytes = [IO.File]::ReadAllBytes("$work\ref_out.txt")
    $genBytes = [IO.File]::ReadAllBytes("$work\gen_out.txt")
    $refLines = [IO.File]::ReadAllLines("$work\ref_out.txt")
    $genLines = [IO.File]::ReadAllLines("$work\gen_out.txt")

    $bytesIdentical = ($refBytes.Length -eq $genBytes.Length)
    if ($bytesIdentical) {
        for ($i = 0; $i -lt $refBytes.Length; $i++) {
            if ($refBytes[$i] -ne $genBytes[$i]) { $bytesIdentical = $false; break }
        }
    }

    if ($result.RefExit -ne 0) {
        $result.Verdict = 'REF_EXECUTION_FAILURE'
    }
    elseif ($result.GenExit -ne 0) {
        $result.Verdict = 'GEN_EXECUTION_FAILURE'
    }
    elseif ($refLines.Count -ne $genLines.Count) {
        $result.Verdict = 'OUTPUT_LENGTH_MISMATCH'
    }
    elseif ($bytesIdentical) {
        $result.Verdict = 'MATCH'
    }
    else {
        $result.Verdict = 'MISMATCH'
        $n = [Math]::Min($refLines.Count, $genLines.Count)
        for ($i = 0; $i -lt $n; $i++) {
            if ($refLines[$i] -cne $genLines[$i]) {
                $result.FirstMismatch = [PSCustomObject]@{
                    Line  = $i
                    Input = $corpus[$i]
                    Ref   = $refLines[$i]
                    Gen   = $genLines[$i]
                }
                break
            }
        }
    }

    Write-Evidence $result $refLines $genLines
    if (-not $Quiet) {
        if ($result.Verdict -eq 'MATCH') {
            Write-Host "[$Name] MATCH: byte-exact over $($corpus.Count) inputs (seed $Seed)"
        }
        else {
            Write-Host "[$Name] $($result.Verdict)"
            if ($result.FirstMismatch) {
                $m = $result.FirstMismatch
                Write-Host "  first mismatch at line $($m.Line): input '$($m.Input)' ref='$($m.Ref)' gen='$($m.Gen)'"
            }
        }
    }
    return $result
}

function Write-Evidence {
    param($Result, $RefLines, $GenLines)
    $ev = $Result.EvidenceDir
    # Copy outputs into the evidence dir for the record.
    $work = Join-Path $PWD "build\cuport\difftest\$($Result.Function)"
    if (Test-Path "$work\ref_out.txt") { Copy-Item "$work\ref_out.txt" "$ev\ref_out.txt" -Force }
    if (Test-Path "$work\gen_out.txt") { Copy-Item "$work\gen_out.txt" "$ev\gen_out.txt" -Force }
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine("function: $($Result.Function)")
    [void]$sb.AppendLine("verdict: $($Result.Verdict)")
    [void]$sb.AppendLine("seed: $($Result.Seed)")
    [void]$sb.AppendLine("corpus_size: $($Result.CorpusSize)")
    [void]$sb.AppendLine("ref_exit: $($Result.RefExit)")
    [void]$sb.AppendLine("gen_exit: $($Result.GenExit)")
    [void]$sb.AppendLine("compiler: $($Result.Compiler)")
    [void]$sb.AppendLine("compiler_flags: /nologo (ref.c+driver.c -> ref.exe; gen.cpp+driver.cpp -> gen.exe)")
    if ($Result.FirstMismatch) {
        $m = $Result.FirstMismatch
        [void]$sb.AppendLine("first_mismatch_line: $($m.Line)")
        [void]$sb.AppendLine("first_mismatch_input: $($m.Input)")
        [void]$sb.AppendLine("first_mismatch_ref: $($m.Ref)")
        [void]$sb.AppendLine("first_mismatch_gen: $($m.Gen)")
    }
    [IO.File]::WriteAllText("$ev\result.txt", $sb.ToString(), $script:Utf8)
}

# ---------------- modes ----------------

if ($SelfTest) {
    $tmp = Join-Path $PWD 'build\cuport\_selftest'
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    New-Item -ItemType Directory -Path $tmp -Force | Out-Null
    [IO.File]::WriteAllText("$tmp\ref.c", "#include <stdint.h>`r`nint32_t cuport_tf(int a, int b) { return a + b; }`r`n", $script:Utf8)
    [IO.File]::WriteAllText("$tmp\gen_ok.cpp", "#include <cstdint>`r`nint32_t cuport_tf(int a, int b) { return a + b; }`r`n", $script:Utf8)
    [IO.File]::WriteAllText("$tmp\gen_bad.cpp", "#include <cstdint>`r`nint32_t cuport_tf(int a, int b) { return a - b; }`r`n", $script:Utf8)

    $ok = Invoke-DifferentialTest -Name 'cuport_tf' -RefCPath "$tmp\ref.c" -CandCppPath "$tmp\gen_ok.cpp" -Seed 1 -RandomCount 50 -Evidence "$tmp\ev_ok" -Quiet
    $bad = Invoke-DifferentialTest -Name 'cuport_tf' -RefCPath "$tmp\ref.c" -CandCppPath "$tmp\gen_bad.cpp" -Seed 1 -RandomCount 50 -Evidence "$tmp\ev_bad" -Quiet

    [IO.File]::WriteAllText("$tmp\ref_u16.c", "#include <stdint.h>`r`nuint32_t cuport_tfu16(uint16_t x, uint16_t y) { return (uint32_t)x * 3 + (uint32_t)y; }`r`n", $script:Utf8)
    [IO.File]::WriteAllText("$tmp\gen_u16_ok.cpp", "#include <cstdint>`r`nuint32_t cuport_tfu16(uint16_t x, uint16_t y) { return (uint32_t)x * 3 + (uint32_t)y; }`r`n", $script:Utf8)
    [IO.File]::WriteAllText("$tmp\gen_u16_bad.cpp", "#include <cstdint>`r`nuint32_t cuport_tfu16(uint16_t x, uint16_t y) { return (uint32_t)x * 4 + (uint32_t)y; }`r`n", $script:Utf8)

    $ok2 = Invoke-DifferentialTest -Name 'cuport_tfu16' -RefCPath "$tmp\ref_u16.c" -CandCppPath "$tmp\gen_u16_ok.cpp" -Seed 1 -RandomCount 50 -Evidence "$tmp\ev_ok_u16" -Quiet
    $bad2 = Invoke-DifferentialTest -Name 'cuport_tfu16' -RefCPath "$tmp\ref_u16.c" -CandCppPath "$tmp\gen_u16_bad.cpp" -Seed 1 -RandomCount 50 -Evidence "$tmp\ev_bad_u16" -Quiet

    [IO.File]::WriteAllText("$tmp\ref_t3.c", "#include <stdint.h>`r`nint32_t cuport_tf3(int a, uint16_t b, uint16_t c) { return a + b + c; }`r`n", $script:Utf8)
    [IO.File]::WriteAllText("$tmp\gen_t3_ok.cpp", "#include <cstdint>`r`nint32_t cuport_tf3(int a, uint16_t b, uint16_t c) { return a + b + c; }`r`n", $script:Utf8)
    [IO.File]::WriteAllText("$tmp\gen_t3_bad.cpp", "#include <cstdint>`r`nint32_t cuport_tf3(int a, uint16_t b, uint16_t c) { return a + b + c + 1; }`r`n", $script:Utf8)

    $ok3 = Invoke-DifferentialTest -Name 'cuport_tf3' -RefCPath "$tmp\ref_t3.c" -CandCppPath "$tmp\gen_t3_ok.cpp" -Seed 1 -RandomCount 50 -Evidence "$tmp\ev_ok_t3" -Quiet
    $bad3 = Invoke-DifferentialTest -Name 'cuport_tf3' -RefCPath "$tmp\ref_t3.c" -CandCppPath "$tmp\gen_t3_bad.cpp" -Seed 1 -RandomCount 50 -Evidence "$tmp\ev_bad_t3" -Quiet

    [IO.File]::WriteAllText("$tmp\ref_dom.c", "#include <stdint.h>`r`nint32_t cuport_tfdom(int a, uint16_t b, uint16_t c) { return a * b + c; }`r`n", $script:Utf8)
    [IO.File]::WriteAllText("$tmp\gen_dom_ok.cpp", "#include <cstdint>`r`nint32_t cuport_tfdom(int a, uint16_t b, uint16_t c) { return a * b + c; }`r`n", $script:Utf8)

    $okD = Invoke-DifferentialTest -Name 'cuport_tfdom' -RefCPath "$tmp\ref_dom.c" -CandCppPath "$tmp\gen_dom_ok.cpp" -Seed 1 -RandomCount 50 -Evidence "$tmp\ev_ok_dom" -DomainSpecs '1..4095;1..4096;1..4096' -Quiet

    $pass = $true
    if ($ok.Verdict -ne 'MATCH') {
        Write-Host "SELFTEST FAIL: correct candidate verdict '$($ok.Verdict)', expected MATCH"
        $pass = $false
    }
    if ($bad.Verdict -ne 'MISMATCH') {
        Write-Host "SELFTEST FAIL: wrong candidate verdict '$($bad.Verdict)', expected MISMATCH"
        $pass = $false
    }
    if ($ok2.Verdict -ne 'MATCH') {
        Write-Host "SELFTEST FAIL: uint16-typed correct candidate verdict '$($ok2.Verdict)', expected MATCH"
        $pass = $false
    }
    if ($bad2.Verdict -ne 'MISMATCH') {
        Write-Host "SELFTEST FAIL: uint16-typed wrong candidate verdict '$($bad2.Verdict)', expected MISMATCH"
        $pass = $false
    }
    if ($ok3.Verdict -ne 'MATCH') {
        Write-Host "SELFTEST FAIL: 3-param correct candidate verdict '$($ok3.Verdict)', expected MATCH"
        $pass = $false
    }
    if ($bad3.Verdict -ne 'MISMATCH') {
        Write-Host "SELFTEST FAIL: 3-param wrong candidate verdict '$($bad3.Verdict)', expected MISMATCH"
        $pass = $false
    }
    if ($okD.Verdict -ne 'MATCH') {
        Write-Host "SELFTEST FAIL: domain-constrained correct candidate verdict '$($okD.Verdict)', expected MATCH"
        $pass = $false
    }
    $domainInputs = Get-Content "$tmp\ev_ok_dom\inputs.txt" -Raw
    $domainLines = @($domainInputs -split "`r?`n" | Where-Object { $_.Trim().Length -gt 0 })
    $domainZeroCol0 = @($domainLines | Where-Object { $_.Trim().Split(' ')[0] -eq '0' })
    if ($domainZeroCol0.Count -gt 0) {
        Write-Host "SELFTEST FAIL: domain-constrained corpus still contains a zero in param 0"
        $pass = $false
    }
    if (-not $pass) { exit 1 }
    Write-Host 'SELFTEST PASS: correct candidate -> MATCH, wrong candidate -> MISMATCH'
    exit 0
}

if ($FunctionName -and $ReferenceC -and $CandidateCpp) {
    $r = Invoke-DifferentialTest -Name $FunctionName -RefCPath $ReferenceC -CandCppPath $CandidateCpp -Seed $Seed -RandomCount $RandomCount -Evidence $EvidenceDir -DomainSpecs $DomainSpecs
    if ($r.Verdict -eq 'MATCH') { exit 0 } else { exit 1 }
}

Write-Host 'difftest.ps1: CuPort M3 differential checker.'
Write-Host 'Use -SelfTest, or -FunctionName <n> -ReferenceC <c file> -CandidateCpp <cpp file> [-Seed n] [-RandomCount n] [-EvidenceDir dir].'
exit 1