# tools/fuzz_configs.ps1 - P6 checkpoint 5 robustness: a random-config stress
# sweep over the accepted encode surface.
#
# Each iteration picks a geometry and qindex, writes a deterministic gradient
# y4m, encodes with av1_gpu_cli and decode-gates the output with verify_stream
# (libdav1d: decoded == encoder recon, content 1:1). A CLI crash, a non-zero
# exit, or a content mismatch is a FAIL. This is the named checkpoint-5 fuzz
# deliverable; it stresses the qindex range (incl. lossless) across geometries
# for self-consistency.
#
# DEBLOCK is re-enabled (P5-3f closed 2026-12-23): the 64x64 / 128x128 /
# 176x144 geometries all support --deblock as long as the iteration is
# single-tile and not lossless (the CLI refuses multi-tile and qindex 0).
# Tiled / lossless iterations keep the plain path. The 1-byte chroma
# junction-corner divergence that was the P5-3f blocker (128x128 qp91,
# plane U row 32 col 32) is decode-clean now. The 128x128 geometry also
# exercises the tiles dimension (none / 2x1 / 2x2, all decode-gated).
# The default dimension is an 8-bit 4:2:0 single-frame stream over the
# 64x64/128x128/176x144 set. The deferred dimensions are available through
# -IncludeMono (8-bit mono keyframes), -IncludeGop (low-delay P, 64x64,
# qp 100, gop 2..4) and -IncludeTenBit (10-bit 4:2:0 keyframes); when enabled they are cycled
# deterministically across iterations.
#
# Usage: powershell -ExecutionPolicy Bypass -File tools\fuzz_configs.ps1
#        [-Iterations N] [-Seed S] [-CliPath CLI] [-ScratchDir DIR]
#        [-IncludeMono] [-IncludeGop] [-IncludeTenBit]
# Default Seed is fixed so a run is reproducible; the commit records the
# measured result. -CliPath overrides the av1_gpu_cli executable (default
# is the shared default build: build\tools\cli\Release\av1_gpu_cli.exe);
# -ScratchDir overrides the working scratch dir (default build\fuzz_tmp).
param(
    [int]$Iterations = 12,
    [int]$Seed = 12345,
    [string]$CliPath = '',
    [string]$ScratchDir = '',
    [switch]$IncludeMono,
    [switch]$IncludeGop,
    [switch]$IncludeTenBit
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
function Write-Y4m([string]$path, [int]$w, [int]$h, [int]$bitDepth = 8, [bool]$mono = $false, [int]$frames = 1) {
    $tag = 'C420'
    if ($mono) { $tag = 'Cmono' } elseif ($bitDepth -eq 10) { $tag = 'C420p10' }
    $hdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W$w H$h F30:1 Ip A1:1 $tag`n")
    $framePrefix = [Text.Encoding]::ASCII.GetBytes("FRAME`n")
    $cw = [int]($w / 2)
    $ch = [int]($h / 2)
    $bps = 1
    if ($bitDepth -gt 8) { $bps = 2 }
    $maxv = (1 -shl $bitDepth) - 1
    $yBytes = $w * $h * $bps
    $cBytes = 0
    if (-not $mono) { $cBytes = $cw * $ch * $bps }
    $frameBytes = New-Object byte[] ($yBytes + 2 * $cBytes)
    $off = 0
    for ($r = 0; $r -lt $h; $r++) {
        for ($c = 0; $c -lt $w; $c++) {
            $v = ($c + $r) % ($maxv + 1)
            $frameBytes[$off] = [byte]($v -band 255)
            if ($bps -eq 2) { $frameBytes[$off + 1] = [byte](($v -shr 8) -band 255) }
            $off += $bps
        }
    }
    if (-not $mono) {
        for ($r = 0; $r -lt $ch; $r++) {
            for ($c = 0; $c -lt $cw; $c++) {
                $v = ($c * 2 + $r) % ($maxv + 1)
                $frameBytes[$off] = [byte]($v -band 255)
                if ($bps -eq 2) { $frameBytes[$off + 1] = [byte](($v -shr 8) -band 255) }
                $off += $bps
            }
        }
        for ($r = 0; $r -lt $ch; $r++) {
            for ($c = 0; $c -lt $cw; $c++) {
                $v = ($c + $r * 2) % ($maxv + 1)
                $frameBytes[$off] = [byte]($v -band 255)
                if ($bps -eq 2) { $frameBytes[$off + 1] = [byte](($v -shr 8) -band 255) }
                $off += $bps
            }
        }
    }
    $tmp = New-Object byte[] ($hdr.Length + ($framePrefix.Length + $frameBytes.Length) * $frames)
    [Array]::Copy($hdr, 0, $tmp, 0, $hdr.Length)
    $pos = $hdr.Length
    for ($f = 0; $f -lt $frames; $f++) {
        [Array]::Copy($framePrefix, 0, $tmp, $pos, $framePrefix.Length)
        $pos += $framePrefix.Length
        [Array]::Copy($frameBytes, 0, $tmp, $pos, $frameBytes.Length)
        $pos += $frameBytes.Length
    }
    [IO.File]::WriteAllBytes($path, $tmp)
}

$rng = New-Object System.Random $Seed
$geoms = @( @(64, 64), @(128, 128), @(176, 144) )
$kinds = @('420')
if ($IncludeMono) { $kinds += 'mono' }
if ($IncludeGop) { $kinds += 'gop' }
if ($IncludeTenBit) { $kinds += 'tenbit' }
$pass = 0
$fail = 0
for ($i = 0; $i -lt $Iterations; $i++) {
    $kind = $kinds[$i % $kinds.Count]
    $frames = 1
    $mono = $false
    $bitDepth = 8
    $gopSize = 0
    if ($kind -eq 'gop') {
        $w = 64
        $h = 64
        $gopSize = $rng.Next(2, 5)
        $frames = $gopSize
        $qp = 100
    } elseif ($kind -eq 'tenbit') {
        $tenGeoms = @( @(64, 64), @(128, 128) )
        $g = $tenGeoms[$rng.Next($tenGeoms.Count)]
        $w = $g[0]
        $h = $g[1]
        $bitDepth = 10
        $qp = $rng.Next(1, 256)
    } else {
        $g = $geoms[$rng.Next($geoms.Count)]
        $w = $g[0]
        $h = $g[1]
        $qp = $rng.Next(0, 256)
        if ($kind -eq 'mono') { $mono = $true }
    }

    $y4m = Join-Path $scratch ("fuzz_{0}.y4m" -f $i)
    Write-Y4m $y4m $w $h $bitDepth $mono $frames
    $obu = Join-Path $scratch ("fuzz_{0}.obu" -f $i)
    $recon = Join-Path $scratch ("fuzz_{0}_recon.raw" -f $i)
    $cliArgs = @('-i', $y4m, '-o', $obu, '--qp', [string]$qp, '--recon', $recon)
    # tiles dimension: 128x128 randomly exercises no-tile / 2x1 / 2x2 (all
    # three decode-gated clean; 2x1 also matches the matrix B-row
    # structural_keyframe_128x128_tiles2). Other geometries keep one tile.
    $tilesStr = ''
    if ($kind -eq '420' -and $w -eq 128 -and $h -eq 128) {
        $tilesStr = @('', '2x1', '2x2')[$rng.Next(0, 3)]
        if ($tilesStr -ne '') { $cliArgs += @('--tiles', $tilesStr) }
    }
    # Re-enable deblock for the single-tile, non-lossless iterations (the
    # CLI refuses multi-tile and qindex 0); keep the plain path for those.
    $deblock = $false
    if ($kind -eq '420' -and $tilesStr -eq '' -and $qp -gt 0) {
        $cliArgs += @('--deblock')
        $deblock = $true
    }
    if ($gopSize -gt 0) {
        $cliArgs += @('--gop', [string]$gopSize)
    }
    # Windows PowerShell 5.1 turns native stderr into an ErrorRecord under
    # ErrorActionPreference Stop; keep the sweep running so a CLI refusal is
    # reported as a FAIL row with its exit code instead of aborting the run.
    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    & $cli @cliArgs 2>&1 | Out-Null
    $encExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap

    $vsExit = 0
    if ($encExit -eq 0) {
        $chromaTag = '420'
        if ($mono) { $chromaTag = 'mono' }
        $previousEap = $ErrorActionPreference
        $ErrorActionPreference = 'Continue'
        & $verifyStream -Stream $obu -Width $w -Height $h -Frames $frames -BitDepth $bitDepth -Chroma $chromaTag -ReconRaw $recon -Decoders libdav1d 2>&1 | Out-Null
        $vsExit = $LASTEXITCODE
        $ErrorActionPreference = $previousEap
    }
    if ($encExit -eq 0 -and $vsExit -eq 0) {
        $pass++
        Write-Host ("iter {0,2}: {1}x{2} qp {3,3} tiles {4} deblock {5} kind {6} frames {7} bd {8} -> PASS" -f $i, $w, $h, $qp, $tilesStr, $deblock, $kind, $frames, $bitDepth)
    } else {
        $fail++
        Write-Host ("iter {0,2}: {1}x{2} qp {3,3} tiles {4} deblock {5} kind {6} frames {7} bd {8} -> FAIL (enc={9} vs={10})" -f $i, $w, $h, $qp, $tilesStr, $deblock, $kind, $frames, $bitDepth, $encExit, $vsExit)
    }
}
Write-Host ("fuzz_configs: PASS {0} FAIL {1} of {2} (seed {3})" -f $pass, $fail, $Iterations, $Seed)
if ($fail -gt 0) { exit 1 } else { exit 0 }
