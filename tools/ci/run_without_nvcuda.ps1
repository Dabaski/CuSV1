# Launch a test executable in a private directory containing an invalid
# nvcuda.dll. LoadLibraryW(L"nvcuda.dll") finds the application-directory file
# first and fails, simulating a machine without the NVIDIA driver while keeping
# the real system untouched. ASCII-only.
param(
    [Parameter(Mandatory = $true)][string]$ExePath
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$abs = if ([IO.Path]::IsPathRooted($ExePath)) { $ExePath } else { Join-Path $repoRoot $ExePath }
if (-not (Test-Path -LiteralPath $abs)) { throw "missing executable: $abs" }
$work = Join-Path $repoRoot ("build\nodriver_shadow_" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $work | Out-Null
try {
    Copy-Item -LiteralPath $abs -Destination $work
    [IO.File]::WriteAllText((Join-Path $work 'nvcuda.dll'), 'invalid nvcuda.dll shadow for no-driver test')
    $local = Join-Path $work (Split-Path -Leaf $abs)
    & $local
    $code = $LASTEXITCODE
    exit $code
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
