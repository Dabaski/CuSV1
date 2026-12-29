# tools/cuport/needed.ps1 - CuPort target selector + batch reference/candidate generator.
#
# Selects unmatched reference functions reported by tools/parity_gap.ps1 -Missing
# that have no exact textual mention in src/, then asks generate.ps1 to extract their
# reference C source (with direct reference callees bundled first when
# -DependencyDepth > 0) and emit C++ candidates. Output is staged under
# build/cuport/ and is NEVER a parity claim: generated candidates remain
# untested until M3 proves them.
#
# ASCII-only. Standalone instrument; not a gate; never writes to src/.
param(
    [switch]$SelfTest,
    [string]$MissingReport = 'build\cuport\missing_reference_functions.txt',
    [string]$Inventory = 'build\cuport\inventory.jsonl',
    [string]$OutputRoot = 'build\cuport\needed',
    [string]$Classifications = 'scalar-control,data-parallel,memory-ops,unknown',
    [int]$MaxFunctions = 0,
    [int]$DependencyDepth = 1,
    [switch]$NoGenerate
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)

function Parse-MissingReport {
    param([string[]]$Lines)
    $out = New-Object System.Collections.ArrayList
    $inList = $false
    foreach ($raw in $Lines) {
        if ($raw -like 'UNMATCHED FUNCTIONS*') { $inList = $true; continue }
        if (-not $inList) { continue }
        $m = [regex]::Match($raw, '^\s*(?<file>\S+)\s+(?<line>\d+):\s+(?<name>\S+)\s+\((?<nb>\d+) nb body\)\s+\[(?<tier>.+?)\]\s*$')
        if (-not $m.Success) { continue }
        [void]$out.Add([PSCustomObject]@{
            File = $m.Groups['file'].Value
            Line = [int]$m.Groups['line'].Value
            Name = $m.Groups['name'].Value
            BodyLines = [int]$m.Groups['nb'].Value
            Tier = $m.Groups['tier'].Value
        })
    }
    return $out.ToArray()
}

function Get-SourceCorpus {
    param([string]$SrcRoot)
    $parts = New-Object System.Collections.Generic.List[string]
    $files = Get-ChildItem -Path $SrcRoot -Recurse -File -Include '*.cpp', '*.h', '*.c', '*.cu'
    foreach ($f in $files) { $parts.Add([IO.File]::ReadAllText($f.FullName)) }
    return ($parts -join "`n")
}

function Get-SignatureText {
    param([string]$RefPath, [int]$StartLine, [int]$EndLine)
    $lines = [IO.File]::ReadAllLines($RefPath)
    $sig = ''
    for ($i = $StartLine - 1; $i -lt $EndLine -and $i -lt $lines.Count; $i++) {
        $t = $lines[$i].Trim()
        if ($sig.Length -eq 0) { $sig = $t } else { $sig = $sig + ' ' + $t }
        if ($sig -match '\{') { break }
    }
    return ($sig -replace '\s+', ' ').Trim()
}

function Test-Target {
    param(
        [object]$Missing,
        [object]$Record,
        [string]$Corpus,
        [string[]]$AllowedClasses,
        [int]$MinNameLength = 5
    )
    if ($null -eq $Missing -or $null -eq $Record) { return $false }
    if ($Missing.Name -ne $Record.name) { return $false }
    if ($Missing.Name.Length -lt $MinNameLength) { return $false }
    if ($Missing.Name.StartsWith('_')) { return $false }
    if (@('suffix', 'x4d_c') -contains $Missing.Name) { return $false }
    if ($AllowedClasses -notcontains [string]$Record.classification) { return $false }
    if ($Missing.BodyLines -lt 3) { return $false }
    # Exact case-sensitive mention anywhere in src (including comments/tests)
    # is evidence of an existing port or reference note; leave it for review.
    $namePattern = '(?<![A-Za-z0-9_])' + [regex]::Escape($Missing.Name) + '(?![A-Za-z0-9_])'
    if ([regex]::IsMatch($Corpus, $namePattern)) { return $false }
    return $true
}

function Invoke-Needed {
    param(
        [string]$MissingReport,
        [string]$Inventory,
        [string]$OutputRoot,
        [string]$Classifications,
        [int]$MaxFunctions,
        [int]$DependencyDepth,
        [bool]$NoGenerate
    )
    $repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
    Set-Location $repoRoot
    if (-not (Test-Path -LiteralPath (Join-Path $repoRoot $MissingReport))) {
        throw "missing report not found: $MissingReport (run tools\parity_gap.ps1 -Missing -Docs)"
    }
    if (-not (Test-Path -LiteralPath (Join-Path $repoRoot $Inventory))) {
        throw "inventory not found: $Inventory (run tools\cuport\inventory.ps1)"
    }
    $missingLines = [IO.File]::ReadAllLines((Join-Path $repoRoot $MissingReport))
    $missing = @(Parse-MissingReport -Lines $missingLines)
    $missingByKey = @{}
    foreach ($m in $missing) { $missingByKey[($m.File + '|' + $m.Line)] = $m }
    $inv = @([IO.File]::ReadAllLines((Join-Path $repoRoot $Inventory)) | Where-Object { $_.Trim().Length -gt 0 } | ForEach-Object { $_ | ConvertFrom-Json })
    $corpus = Get-SourceCorpus -SrcRoot (Join-Path $repoRoot 'src')
    $allowed = @($Classifications -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })

    $targets = New-Object System.Collections.ArrayList
    foreach ($rec in $inv) {
        $key = ([string]$rec.file + '|' + [string]$rec.line)
        if (-not $missingByKey.ContainsKey($key)) { continue }
        $m = $missingByKey[$key]
        if (-not (Test-Target -Missing $m -Record $rec -Corpus $corpus -AllowedClasses $allowed)) { continue }
        $srcPath = Join-Path (Join-Path $repoRoot 'third_party\SVT-AV1\Source\Lib') ([string]$rec.file)
        $sig = ''
        if (Test-Path -LiteralPath $srcPath) {
            $sig = Get-SignatureText -RefPath $srcPath -StartLine ([int]$rec.line) -EndLine ([int]$rec.endLine)
        }
        [void]$targets.Add([PSCustomObject]@{
            name = [string]$rec.name
            file = [string]$rec.file
            line = [int]$rec.line
            endLine = [int]$rec.endLine
            area = [string]$rec.area
            classification = [string]$rec.classification
            bodyLines = [int]$rec.bodyLines
            tier = $m.Tier
            signature = $sig
        })
    }
    $allCount = $targets.Count
    if ($MaxFunctions -gt 0 -and $targets.Count -gt $MaxFunctions) {
        $targets = @($targets | Select-Object -First $MaxFunctions)
    }

    $outAbs = Join-Path $repoRoot $OutputRoot
    $targetDir = Join-Path $outAbs 'reference'
    $genDir = Join-Path $outAbs 'generated'
    New-Item -ItemType Directory -Force -Path $targetDir, $genDir | Out-Null
    $listPath = Join-Path $outAbs 'targets.txt'
    $manifestPath = Join-Path $outAbs 'manifest.jsonl'
    $listLines = @($targets | ForEach-Object { '{0}|{1}|{2}' -f $_.name, $_.file, $_.line })
    [IO.File]::WriteAllText($listPath, (($listLines -join "`n") + "`n"), (New-Object Text.UTF8Encoding $false))

    $genManifestRel = Join-Path $OutputRoot 'generation_manifest.jsonl'
    if ($NoGenerate) {
        $rows = @($targets | ForEach-Object {
            $_ | Add-Member -NotePropertyName status -NotePropertyValue 'selected' -PassThru |
                Add-Member -NotePropertyName dependency_functions -NotePropertyValue @() -PassThru |
                Add-Member -NotePropertyName reference_c -NotePropertyValue '' -PassThru |
                Add-Member -NotePropertyName candidate_cpp -NotePropertyValue '' -PassThru
        })
    } else {
        $genScript = Join-Path $repoRoot 'tools\cuport\generate.ps1'
        $outDirRel = Join-Path $OutputRoot 'generated'
        $refDirRel = Join-Path $OutputRoot 'reference'
        & powershell -NoProfile -ExecutionPolicy Bypass -File $genScript -ListFile $listPath -OutputDir $outDirRel -ReferenceDir $refDirRel -Manifest $genManifestRel -WithDependencies -DependencyDepth $DependencyDepth
        $genRows = @([IO.File]::ReadAllLines((Join-Path $repoRoot $genManifestRel)) | Where-Object { $_.Trim().Length -gt 0 } | ForEach-Object { $_ | ConvertFrom-Json })
        $genByKey = @{}
        foreach ($g in $genRows) { $genByKey[(([string]$g.name) + '|' + ([string]$g.file) + '|' + ([string]$g.line))] = $g }
        $rows = @($targets | ForEach-Object {
            $key = $_.name + '|' + $_.file + '|' + $_.line
            $g = $genByKey[$key]
            $status = 'GENERATE_FAILED'
            $ccpp = ''
            $cref = ''
            $cdeps = @()
            if ($null -ne $g) {
                $status = [string]$g.status
                $ccpp = [string]$g.candidate_cpp
                $cref = [string]$g.reference_c
                if ($null -ne $g.dependency_functions) { $cdeps = @($g.dependency_functions) }
            }
            $_ | Add-Member -NotePropertyName status -NotePropertyValue $status -PassThru |
                Add-Member -NotePropertyName dependency_functions -NotePropertyValue @($cdeps) -PassThru |
                Add-Member -NotePropertyName reference_c -NotePropertyValue $cref -PassThru |
                Add-Member -NotePropertyName candidate_cpp -NotePropertyValue $ccpp -PassThru
        })
    }
    $json = ($rows | ForEach-Object { $_ | ConvertTo-Json -Compress -Depth 6 }) -join "`n"
    [IO.File]::WriteAllText($manifestPath, ($json + "`n"), (New-Object Text.UTF8Encoding $false))
    Write-Host ("needed: selected {0} of {1}; generated {2}; manifest {3}" -f @($rows).Count, $allCount, @($rows | Where-Object { $_.status -eq 'generated' }).Count, ($OutputRoot + '\manifest.jsonl'))
    return [PSCustomObject]@{ Selected = $allCount; Generated = @($rows | Where-Object { $_.status -eq 'generated' }).Count }
}

if ($SelfTest) {
    $sample = @(
        'UNMATCHED FUNCTIONS (2):',
        'Codec/x.c                         10:  missing_helper  (4 nb body)  [unclassified]',
        'Codec/y.c                         20:  present_helper  (5 nb body)  [unclassified]'
    )
    $parsed = @(Parse-MissingReport -Lines $sample)
    $corpus = 'int present_helper(void) { return 0; } int missing_helper_extra(void) { return 0; }'
    $recMissing = [PSCustomObject]@{ name = 'missing_helper'; file = 'Codec/x.c'; line = 10; endLine = 14; classification = 'scalar-control'; bodyLines = 4; area = 'A1' }
    $recPresent = [PSCustomObject]@{ name = 'present_helper'; file = 'Codec/y.c'; line = 20; endLine = 25; classification = 'scalar-control'; bodyLines = 5; area = 'A1' }
    $t1 = ($parsed.Count -eq 2 -and $parsed[0].Name -eq 'missing_helper' -and $parsed[1].Line -eq 20)
    $t2 = (Test-Target -Missing $parsed[0] -Record $recMissing -Corpus $corpus -AllowedClasses @('scalar-control'))
    $t3 = -not (Test-Target -Missing $parsed[1] -Record $recPresent -Corpus $corpus -AllowedClasses @('scalar-control'))
    Write-Host ('{0}  T1: parses missing-function report rows' -f $(if ($t1) { 'PASS' } else { 'FAIL' }))
    Write-Host ('{0}  T2: accepts an absent scalar-control target' -f $(if ($t2) { 'PASS' } else { 'FAIL' }))
    Write-Host ('{0}  T3: rejects a name already mentioned in src' -f $(if ($t3) { 'PASS' } else { 'FAIL' }))
    if ($t1 -and $t2 -and $t3) { Write-Host 'SELFTEST: PASS'; exit 0 } else { Write-Host 'SELFTEST: FAIL'; exit 1 }
}

$result = Invoke-Needed -MissingReport $MissingReport -Inventory $Inventory -OutputRoot $OutputRoot -Classifications $Classifications -MaxFunctions $MaxFunctions -DependencyDepth $DependencyDepth -NoGenerate:$NoGenerate.IsPresent
exit 0
