# tools/fuzz_configs.ps1 - P6 checkpoint 5 robustness: a random-config stress
# sweep over the accepted encode surface.
#
# Each iteration picks a geometry from the valid 4:2.0 set (64x64, 128x128,
# 176x144) and a random qindex 0..255 (0 = lossless), writes a deterministic
# gradient y4m, encodes a plain keyframe with av1_gpu_cli and decode-gates the
# output with verify_stream (libdav1d: decoded == encoder recon, content 1:1).
# A CLI crash, a non-zero exit, or a content mismatch is a FAIL. This is the
# named checkpoint-5 fuzz deliverable; it stresses the qindex range (incl.
# lossless) across geometries for self-consistency.
#
# DEBLOCK is re-enabled (P5-3f closed 2026-12-23): the 64x64 / 128x128 /
# 176x144 geometries all support --deblock as long as the iteration is
# single-tile and not lossless (the CLI refuses multi-tile and qindex 0).
# Tiled / lossless iterations keep the plain path. The 1-byte chroma
# junction-corner divergence that was the P5-3f blocker (128x128 qp91,
# plane U row 32 col 32) is decode-clean now. The 128x128 geometry also
# exercises the tiles dimension (none / 2x1 / 2x2, all decode-gated).
# mono / gop / 10-bit fuzz dimensions are further follow-ups.
#
# Usage: powershell -ExecutionPolicy Bypass -File tools\fuzz_configs.ps1
#        [-Iterations N] [-Seed S] [-CliPath CLI] [-ScratchDir DIR]
# Default Seed is fixed so a run is reproducible; the commit records the
# measured result. -CliPath overrides the av1_gpu_cli executable (default
# is the shared default build: build\tools\cli\Release\av1_gpu_cli.exe);
# -ScratchDir overrides the working scratch dir (default build\fuzz_tmp).
param(
    [int]$Iterations = 12,
    [int]$Seed = 12345,
    [string]$CliPath = '',
    [string]$ScratchDir = ''
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrEmpty($CliPath)) {
    $cli = Join-Path $repo 'build\tools\cli\Release\av1_gpu_cli.exe'
} else {
    $cli = $CliPath
}
$verifyStream = Join-Path $PSScriptRoot 'verify_stream.ps1'
if ([string]::IsNullOrEmpty($ScratchDir)) {
    $scratch = Join-Path $repo 'build\fuzz_tmp'
} else {
    $scratch = $ScratchDir
}
if (-not (Test-Path $scratch)) { New-Item -ItemType Directory -Force -Path $scratch | Out-Null }
if (-not (Test-Path $cli)) { Write-Host 'FAIL: av1_gpu_cli not built'; exit 1 }
if (-not (Test-Path $verifyStream)) { Write-Host 'FAIL: verify_stream.ps1 missing'; exit 1 }

# Deterministic gradient y4m (4:2.0) writer - no content-quality claim, the
# gate is decoded == recon self-consistency.
function Write-Y4m([string]$path, [int]$w, [int]$h) {
    $hdrStr = "YUV4MPEG2 W$w H$h F30:1 Ip A1:1 C420`nFRAME`n"
    $hdr = [Text.Encoding]::ASCII.GetBytes($hdrStr)
    $cw = [int]($w / 2)
    $ch = [int]($h / 2)
    $tmp = New-Object byte[] ($hdr.Length + $w * $h + 2 * $cw * $ch)
    [Array]::Copy($hdr, 0, $tmp, 0, $hdr.Length)
    $off = $hdr.Length
    for ($r = 0; $r -lt $h; $r++) {
        for ($c = 0; $c -lt $w; $c++) { $tmp[$off + $r * $w + $c] = [byte](($c + $r) % 256) }
    }
    $off += $w * $h
    for ($r = 0; $r -lt $ch; $r++) {
        for ($c = 0; $c -lt $cw; $c++) { $tmp[$off + $r * $cw + $c] = [byte](($c * 2 + $r) % 256) }
    }
    $off += $cw * $ch
    for ($r = 0; $r -lt $ch; $r++) {
        for ($c = 0; $c -lt $cw; $c++) { $tmp[$off + $r * $cw + $c] = [byte](($c + $r * 2) % 256) }
    }
    [IO.File]::WriteAllBytes($path, $tmp)
}

$rng = New-Object System.Random $Seed
$geoms = @( @(64, 64), @(128, 128), @(176, 144) )
$pass = 0
$fail = 0
for ($i = 0; $i -lt $Iterations; $i++) {
    $g = $geoms[$rng.Next($geoms.Count)]
    $w = $g[0]
    $h = $g[1]
    $qp = $rng.Next(0, 256)

    $y4m = Join-Path $scratch ("fuzz_{0}.y4m" -f $i)
    Write-Y4m $y4m $w $h
    $obu = Join-Path $scratch ("fuzz_{0}.obu" -f $i)
    $recon = Join-Path $scratch ("fuzz_{0}_recon.raw" -f $i)
    $cliArgs = @('-i', $y4m, '-o', $obu, '--qp', [string]$qp, '--recon', $recon)
    # tiles dimension: 128x128 randomly exercises no-tile / 2x1 / 2x2 (all
    # three decode-gated clean; 2x1 also matches the matrix B-row
    # structural_keyframe_128x128_tiles2). Other geometries keep one tile.
    $tilesStr = ''
    if ($w -eq 128 -and $h -eq 128) {
        $tilesStr = @('', '2x1', '2x2')[$rng.Next(0, 3)]
        if ($tilesStr -ne '') { $cliArgs += @('--tiles', $tilesStr) }
    }
    # Re-enable deblock for the single-tile, non-lossless iterations (the
    # CLI refuses multi-tile and qindex 0); keep the plain path for those.
    $deblock = $false
    if ($tilesStr -eq '' -and $qp -gt 0) {
        $cliArgs += @('--deblock')
        $deblock = $true
    }
    & $cli @cliArgs 2>&1 | Out-Null
    $encExit = $LASTEXITCODE

    $vsExit = 0
    if ($encExit -eq 0) {
        & $verifyStream -Stream $obu -Width $w -Height $h -Frames 1 -BitDepth 8 -Chroma '420' -ReconRaw $recon -Decoders libdav1d 2>&1 | Out-Null
        $vsExit = $LASTEXITCODE
    }
    if ($encExit -eq 0 -and $vsExit -eq 0) {
        $pass++
        Write-Host ("iter {0,2}: {1}x{2} qp {3,3} tiles {4} deblock {5} -> PASS" -f $i, $w, $h, $qp, $tilesStr, $deblock)
    } else {
        $fail++
        Write-Host ("iter {0,2}: {1}x{2} qp {3,3} tiles {4} deblock {5} -> FAIL (enc={6} vs={7})" -f $i, $w, $h, $qp, $tilesStr, $deblock, $encExit, $vsExit)
    }
}
Write-Host ("fuzz_configs: PASS {0} FAIL {1} of {2} (seed {3})" -f $pass, $fail, $Iterations, $Seed)
if ($fail -gt 0) { exit 1 } else { exit 0 }