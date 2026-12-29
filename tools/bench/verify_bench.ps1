# Minimal GPU benchmark verification test for av1_bench.
# Passes when: bench exits 0, no VERIFY FAILED line exists, and either the
# no-CUDA-device skip is printed or all 10 GPU composite cases produced timing
# lines. ASCII-only.
param(
    [Parameter(Mandatory = $true)][string]$BenchExe,
    [string]$LogPath = ''
)

$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $BenchExe)) { throw "bench executable missing: $BenchExe" }
$previous = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$sw = [Diagnostics.Stopwatch]::StartNew()
$out = & $BenchExe 2>&1 | Out-String
$code = $LASTEXITCODE
$sw.Stop()
$ErrorActionPreference = $previous
if ($LogPath) {
    $dir = Split-Path -Parent $LogPath
    if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    [IO.File]::WriteAllText($LogPath, $out, (New-Object Text.UTF8Encoding $false))
}
if ($code -ne 0) {
    Write-Host ("FAIL: av1_bench exit {0}" -f $code)
    Write-Host $out
    exit 1
}
if ($out -match 'VERIFY FAILED') {
    Write-Host 'FAIL: av1_bench reported VERIFY FAILED'
    Write-Host $out
    exit 1
}
if ($out -match 'SKIP: no CUDA device') {
    Write-Host 'SKIP: no CUDA device'
    exit 0
}
$matches = [regex]::Matches($out, '(?m)^  gpu \d+x\d+ (?:lossless|q100)\s+median\s+')
if ($matches.Count -ne 10) {
    Write-Host ("FAIL: expected 10 verified GPU composite timing lines, got {0}" -f $matches.Count)
    Write-Host $out
    exit 1
}
Write-Host ("PASS: av1_bench exit 0, 10/10 GPU composite cases verified, elapsed {0:N2} s" -f $sw.Elapsed.TotalSeconds)
exit 0
