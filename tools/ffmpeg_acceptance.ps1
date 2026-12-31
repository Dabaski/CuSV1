# FFmpeg integration Phase 0.5 acceptance line:
#   y4m -> av1_gpu_cli -> .obu / .ivf -> ffmpeg decode -> exit 0
#
# This is the in-repo (pre-FFmpeg) proof of the C ABI contract, following the
# tools/verify_decode4.ps1 / verify_stream.ps1 pattern: a small CLI invocation
# whose output is decoded with ffmpeg from PATH (libdav1d via the default av1
# decoder) and whose exit code is asserted.
#
# Usage:
#   pwsh tools/ffmpeg_acceptance.ps1 -CliPath <av1_gpu_cli.exe> -OutDir <scratch> [-SelfTest]
#
# Exit codes:
#   0 pass (or SKIP when ffmpeg is not on PATH - also reported as "SKIP:")
#   1 usage / harness / CLI-encode failure
#   3 ffmpeg decode failure
#
# Self-test mode (-SelfTest): proves the harness itself - fixture generation,
# CLI encode, output sanity - without requiring ffmpeg. Safe to run anywhere.
param(
    [Parameter(Mandatory = $true)][string]$CliPath,
    [Parameter(Mandatory = $true)][string]$OutDir,
    [switch]$SelfTest
)
$ErrorActionPreference = 'Stop'

function Write-Fail([string]$msg) { Write-Output ("FAIL: " + $msg); exit 1 }

function Write-TenBitY4m([string]$path, [int]$w, [int]$h, [int]$frames) {
    $list = New-Object System.Collections.Generic.List[byte]
    $list.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W" + $w + " H" + $h + " F30:1 Ip A1:1 C420p10`n"))
    for ($f = 0; $f -lt $frames; $f++) {
        $list.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
        for ($r = 0; $r -lt $h; $r++) {
            for ($c = 0; $c -lt $w; $c++) {
                $v = ($c * 5 + $r * 3 + $f * 11) -band 1023
                $list.Add([byte]($v -band 255))
                $list.Add([byte](($v -shr 8) -band 3))
            }
        }
        for ($r = 0; $r -lt $h / 2; $r++) {
            for ($c = 0; $c -lt $w / 2; $c++) {
                $v = ($c * 7 + $r * 5 + $f * 13) -band 1023
                $list.Add([byte]($v -band 255))
                $list.Add([byte](($v -shr 8) -band 3))
            }
        }
        for ($r = 0; $r -lt $h / 2; $r++) {
            for ($c = 0; $c -lt $w / 2; $c++) {
                $v = ($c * 11 + $r * 7 + $f * 17) -band 1023
                $list.Add([byte]($v -band 255))
                $list.Add([byte](($v -shr 8) -band 3))
            }
        }
    }
    [IO.File]::WriteAllBytes($path, $list.ToArray())
}

# ---- usage ----------------------------------------------------------------
if (-not (Test-Path $CliPath)) { Write-Fail ("CLI not found: " + $CliPath) }

# ---- scratch --------------------------------------------------------------
if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Force -Path $OutDir | Out-Null }
$scratch = Join-Path $OutDir ('ffmpeg050_' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $scratch | Out-Null

# ---- fixture: 64x64 4:2:0 CS4 (Y[y<32]=c+r+1, U[r<16]=2*(c+r+2) 255-clip, V=255-U)
$w = 64; $h = 64
$y = New-Object byte[] ($w * $h); $u = New-Object byte[] (32 * 32); $v = New-Object byte[] (32 * 32)
for ($r = 0; $r -lt $h; $r++) { for ($c = 0; $c -lt $w; $c++) { if ($r -lt 32) { $y[$r * $w + $c] = ($c + $r + 1) % 256 } else { $y[$r * $w + $c] = 0 } } }
for ($r = 0; $r -lt 32; $r++) { for ($c = 0; $c -lt 32; $c++) { if ($r -lt 16) { $u[$r * 32 + $c] = (2 * ($c + $r + 2)) % 256 } else { $u[$r * 32 + $c] = 0 } } }
for ($i = 0; $i -lt $u.Length; $i++) { $v[$i] = 255 - $u[$i] }

$y4mPath = Join-Path $scratch 'fixture.y4m'
$header = 'YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420'
$bytes = New-Object System.Collections.Generic.List[byte]
foreach ($ch in $header.ToCharArray()) { $bytes.Add([byte][char]$ch) }
$bytes.Add([byte]10)
foreach ($ch in 'FRAME'.ToCharArray()) { $bytes.Add([byte][char]$ch) }
$bytes.Add([byte]10)
foreach ($b in $y) { $bytes.Add($b) }
foreach ($b in $u) { $bytes.Add($b) }
foreach ($b in $v) { $bytes.Add($b) }
[IO.File]::WriteAllBytes($y4mPath, $bytes.ToArray())
$fixtureSize = (Get-Item $y4mPath).Length
$fixtureHash = (Get-FileHash $y4mPath -Algorithm SHA256).Hash
Write-Output ("fixture: 64x64 4:2:0, " + $fixtureSize + " bytes, sha256=" + $fixtureHash)

# ---- encode (.obu + .ivf) -------------------------------------------------
$obuPath = Join-Path $scratch 'accept.obu'
$ivfPath = Join-Path $scratch 'accept.ivf'
$cliOut = & $CliPath -i $y4mPath -o $obuPath 2>&1
if ($LASTEXITCODE -ne 0) { Write-Fail ("av1_gpu_cli encode exit " + $LASTEXITCODE + " (.obu): " + ($cliOut -join " ")) }
$cliOut = & $CliPath -i $y4mPath -o $ivfPath 2>&1
if ($LASTEXITCODE -ne 0) { Write-Fail ("av1_gpu_cli encode exit " + $LASTEXITCODE + " (.ivf): " + ($cliOut -join " ")) }
if (-not (Test-Path $obuPath) -or (Get-Item $obuPath).Length -eq 0) { Write-Fail '.obu output missing or empty' }
if (-not (Test-Path $ivfPath) -or (Get-Item $ivfPath).Length -eq 0) { Write-Fail '.ivf output missing or empty' }
$obuSize = (Get-Item $obuPath).Length
$ivfSize = (Get-Item $ivfPath).Length
Write-Output ("enc: .obu " + $obuSize + " bytes, .ivf " + $ivfSize + " bytes")

# Extra 8-bit low-delay P proof: 4 frames, 25 fps, qp50, explicit level40 and
# SPS max 128x64.
$ldpY4m = Join-Path $scratch 'ldp25_qp50.y4m'
$ldpBytes = New-Object System.Collections.Generic.List[byte]
$ldpBytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F25:1 Ip A1:1 C420`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldpBytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ldpBytes.Add([byte](($c * 3 + $r * 5 + $f * 7) -band 255)) }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $uv = ($c * 7 + $r * 3 + $f * 5) -band 255
            $ldpBytes.Add([byte]$uv)
        }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $uv = ($c * 7 + $r * 3 + $f * 5) -band 255
            $ldpBytes.Add([byte](255 - $uv))
        }
    }
}
[IO.File]::WriteAllBytes($ldpY4m, $ldpBytes.ToArray())
$ldpObu = Join-Path $scratch 'ldp25_qp50.obu'
$ldpOut = & $CliPath -i $ldpY4m -o $ldpObu --gop 4 --qp 50 --level 40 --sps-max 128x64 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpOut -join " "))
}
if (-not (Test-Path $ldpObu) -or (Get-Item $ldpObu).Length -eq 0) {
    Write-Fail 'low-delay P .obu output missing or empty'
}
$ldp0Obu = Join-Path $scratch 'ldp25_lossless.obu'
$ldp0Out = & $CliPath -i $ldpY4m -o $ldp0Obu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldp0Out -join " "))
}
if (-not (Test-Path $ldp0Obu) -or (Get-Item $ldp0Obu).Length -eq 0) {
    Write-Fail 'lossless low-delay P .obu output missing or empty'
}

# Multi-tile low-delay P: 128x128 (2x2 grid of 64x64 tiles), 4 frames.
$ldpBigY4m = Join-Path $scratch 'ldp128_4f.y4m'
$ldpBig = New-Object System.Collections.Generic.List[byte]
$ldpBig.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldpBig.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) { $ldpBig.Add([byte](($c * 3 + $r * 5 + $f * 7 + 11) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ldpBig.Add([byte](($c * 7 + $r * 3 + $f * 5 + 29) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ldpBig.Add([byte](255 - (($c * 7 + $r * 3 + $f * 5 + 29) -band 255))) }
    }
}
[IO.File]::WriteAllBytes($ldpBigY4m, $ldpBig.ToArray())
$ldpBigObu = Join-Path $scratch 'ldp128_4f.obu'
$ldpBigOut = & $CliPath -i $ldpBigY4m -o $ldpBigObu --gop 4 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("multi-tile low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpBigOut -join " "))
}
if (-not (Test-Path $ldpBigObu) -or (Get-Item $ldpBigObu).Length -eq 0) {
    Write-Fail 'multi-tile low-delay P .obu output missing or empty'
}
$ldpBig0Obu = Join-Path $scratch 'ldp128_lossless.obu'
$ldpBig0Out = & $CliPath -i $ldpBigY4m -o $ldpBig0Obu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless multi-tile low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpBig0Out -join " "))
}
$ldpBig0FullObu = Join-Path $scratch 'ldp128_lossless_filters.obu'
$ldpBig0FullOut = & $CliPath -i $ldpBigY4m -o $ldpBig0FullObu --gop 4 --tiles 2x2 --lossless --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless multi-tile low-delay P filter-flag encode exit " + $LASTEXITCODE + ": " + ($ldpBig0FullOut -join " "))
}
$ldpBigRestObu = Join-Path $scratch 'ldp128_restoration.obu'
$ldpBigRestOut = & $CliPath -i $ldpBigY4m -o $ldpBigRestObu --gop 4 --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("multi-tile restoration low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpBigRestOut -join " "))
}
$ldpBigFullObu = Join-Path $scratch 'ldp128_full.obu'
$ldpBigFullOut = & $CliPath -i $ldpBigY4m -o $ldpBigFullObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("multi-tile full-chain low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpBigFullOut -join " "))
}

# Mono low-delay P: 64x64 gray, 4 frames.
$ldpMonoY4m = Join-Path $scratch 'ldp_mono_4f.y4m'
$ldpMono = New-Object System.Collections.Generic.List[byte]
$ldpMono.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 Cmono`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldpMono.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ldpMono.Add([byte](($c * 3 + $r * 5 + $f * 7 + 11) -band 255)) }
    }
}
[IO.File]::WriteAllBytes($ldpMonoY4m, $ldpMono.ToArray())
$ldpMonoObu = Join-Path $scratch 'ldp_mono_4f.obu'
$ldpMonoOut = & $CliPath -i $ldpMonoY4m -o $ldpMonoObu --gop 4 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("mono low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpMonoOut -join " "))
}
$ldpMonoFullObu = Join-Path $scratch 'ldp_mono_full_4f.obu'
$ldpMonoFullOut = & $CliPath -i $ldpMonoY4m -o $ldpMonoFullObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("mono full-chain low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpMonoFullOut -join " "))
}
if (-not (Test-Path $ldpMonoObu) -or (Get-Item $ldpMonoObu).Length -eq 0) {
    Write-Fail 'mono low-delay P .obu output missing or empty'
}

# Non-power-of-two tile-grid low-delay P: 192x128 (3x2 tiles of 64x64).
$ldpNpY4m = Join-Path $scratch 'ldp192x128_4f.y4m'
$ldpNp = New-Object System.Collections.Generic.List[byte]
$ldpNp.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W192 H128 F30:1 Ip A1:1 C420`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldpNp.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 192; $c++) { $ldpNp.Add([byte](($c * 3 + $r * 5 + $f * 7 + 11) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 96; $c++) { $ldpNp.Add([byte](($c * 7 + $r * 3 + $f * 5 + 29) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 96; $c++) { $ldpNp.Add([byte](255 - (($c * 7 + $r * 3 + $f * 5 + 29) -band 255))) }
    }
}
[IO.File]::WriteAllBytes($ldpNpY4m, $ldpNp.ToArray())
$ldpNpObu = Join-Path $scratch 'ldp192x128_4f.obu'
$ldpNpOut = & $CliPath -i $ldpNpY4m -o $ldpNpObu --gop 4 --qp 100 --tiles 3x2 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("non-power-of-two low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpNpOut -join " "))
}
$ldpMono0Obu = Join-Path $scratch 'ldp_mono_lossless.obu'
$ldpMono0Out = & $CliPath -i $ldpMonoY4m -o $ldpMono0Obu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless mono low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpMono0Out -join " "))
}

# Lossless 4:4:4 and 4:2:2 low-delay P: 64x64 4 frames, zero-MV P frames.
$ldp444Y4m = Join-Path $scratch 'ldp_444_ll_4f.y4m'
$ldp444 = New-Object System.Collections.Generic.List[byte]
$ldp444.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C444`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldp444.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ldp444.Add([byte](($c * 5 + $r * 3 + $f * 11 + 7) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ldp444.Add([byte](($c * 3 + $r * 7 + $f * 13 + 29) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ldp444.Add([byte](255 - (($c * 3 + $r * 7 + $f * 13 + 29) -band 255))) }
    }
}
[IO.File]::WriteAllBytes($ldp444Y4m, $ldp444.ToArray())
$ldp444Obu = Join-Path $scratch 'ldp444_lossless_4f.obu'
$ldp444Out = & $CliPath -i $ldp444Y4m -o $ldp444Obu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless 4:4:4 low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldp444Out -join " "))
}
$ldp422Y4m = Join-Path $scratch 'ldp_422_ll_4f.y4m'
$ldp422 = New-Object System.Collections.Generic.List[byte]
$ldp422.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C422`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldp422.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ldp422.Add([byte](($c * 5 + $r * 3 + $f * 11 + 7) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 32; $c++) { $ldp422.Add([byte](($c * 3 + $r * 7 + $f * 13 + 29) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 32; $c++) { $ldp422.Add([byte](255 - (($c * 3 + $r * 7 + $f * 13 + 29) -band 255))) }
    }
}
[IO.File]::WriteAllBytes($ldp422Y4m, $ldp422.ToArray())
$ldp422Obu = Join-Path $scratch 'ldp422_lossless_4f.obu'
$ldp422Out = & $CliPath -i $ldp422Y4m -o $ldp422Obu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless 4:2:2 low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldp422Out -join " "))
}
$ldp444LossyObu = Join-Path $scratch 'ldp444_lossy_full_4f.obu'
$ldp444LossyOut = & $CliPath -i $ldp444Y4m -o $ldp444LossyObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossy 4:4:4 low-delay P full-chain encode exit " + $LASTEXITCODE + ": " + ($ldp444LossyOut -join " "))
}
$ldp422LossyObu = Join-Path $scratch 'ldp422_lossy_full_4f.obu'
$ldp422LossyOut = & $CliPath -i $ldp422Y4m -o $ldp422LossyObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossy 4:2:2 low-delay P full-chain encode exit " + $LASTEXITCODE + ": " + ($ldp422LossyOut -join " "))
}

# 10-bit lossless and lossy 4:4:4 / 4:2:2 low-delay P: 64x64 4 frames.
$ldp444p10Y4m = Join-Path $scratch 'ldp_444p10_ll_4f.y4m'
$ldp444p10 = New-Object System.Collections.Generic.List[byte]
$ldp444p10.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C444p10`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldp444p10.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 1023
            $ldp444p10.Add([byte]($v -band 255)); $ldp444p10.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 13 + $r * 5 + $f * 7 + 200) -band 1023
            $ldp444p10.Add([byte]($v -band 255)); $ldp444p10.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = 1023 - (($c * 13 + $r * 5 + $f * 7 + 200) -band 1023)
            $ldp444p10.Add([byte]($v -band 255)); $ldp444p10.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($ldp444p10Y4m, $ldp444p10.ToArray())
$ldp444p10LlObu = Join-Path $scratch 'ldp444p10_lossless_4f.obu'
$ldp444p10LlOut = & $CliPath -i $ldp444p10Y4m -o $ldp444p10LlObu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit lossless 4:4:4 low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldp444p10LlOut -join " "))
}
$ldp444p10LossyObu = Join-Path $scratch 'ldp444p10_lossy_full_4f.obu'
$ldp444p10LossyOut = & $CliPath -i $ldp444p10Y4m -o $ldp444p10LossyObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit lossy 4:4:4 low-delay P full-chain encode exit " + $LASTEXITCODE + ": " + ($ldp444p10LossyOut -join " "))
}
$ldp422p10Y4m = Join-Path $scratch 'ldp_422p10_ll_4f.y4m'
$ldp422p10 = New-Object System.Collections.Generic.List[byte]
$ldp422p10.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C422p10`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldp422p10.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 1023
            $ldp422p10.Add([byte]($v -band 255)); $ldp422p10.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $v = ($c * 13 + $r * 5 + $f * 7 + 200) -band 1023
            $ldp422p10.Add([byte]($v -band 255)); $ldp422p10.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $v = 1023 - (($c * 13 + $r * 5 + $f * 7 + 200) -band 1023)
            $ldp422p10.Add([byte]($v -band 255)); $ldp422p10.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($ldp422p10Y4m, $ldp422p10.ToArray())
$ldp422p10LlObu = Join-Path $scratch 'ldp422p10_lossless_4f.obu'
$ldp422p10LlOut = & $CliPath -i $ldp422p10Y4m -o $ldp422p10LlObu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit lossless 4:2:2 low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldp422p10LlOut -join " "))
}
$ldp422p10LossyObu = Join-Path $scratch 'ldp422p10_lossy_full_4f.obu'
$ldp422p10LossyOut = & $CliPath -i $ldp422p10Y4m -o $ldp422p10LossyObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit lossy 4:2:2 low-delay P full-chain encode exit " + $LASTEXITCODE + ": " + ($ldp422p10LossyOut -join " "))
}

# 12-bit monochrome: 64x64 4 frames (all-intra and low-delay P).
$mono12Y4m = Join-Path $scratch 'mono12_64x64_4f.y4m'
$mono12 = New-Object System.Collections.Generic.List[byte]
$mono12.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 Cmono12`n"))
for ($f = 0; $f -lt 4; $f++) {
    $mono12.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 4095
            $mono12.Add([byte]($v -band 255)); $mono12.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($mono12Y4m, $mono12.ToArray())
$mono12LlObu = Join-Path $scratch 'ymono12_64x64_lossless.obu'
$mono12LlOut = & $CliPath -i $mono12Y4m -o $mono12LlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit mono lossless all-intra encode exit " + $LASTEXITCODE + ": " + ($mono12LlOut -join " "))
}
$mono12FullObu = Join-Path $scratch 'ymono12_full_64x64_q100.obu'
$mono12FullOut = & $CliPath -i $mono12Y4m -o $mono12FullObu --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit mono full-chain all-intra encode exit " + $LASTEXITCODE + ": " + ($mono12FullOut -join " "))
}
$ldpMono12LlObu = Join-Path $scratch 'ldpmono12_lossless_4f.obu'
$ldpMono12LlOut = & $CliPath -i $mono12Y4m -o $ldpMono12LlObu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit mono lossless low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldpMono12LlOut -join " "))
}
$ldpMono12LossyObu = Join-Path $scratch 'ldpmono12_lossy_full_4f.obu'
$ldpMono12LossyOut = & $CliPath -i $mono12Y4m -o $ldpMono12LossyObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit mono lossy low-delay P full-chain encode exit " + $LASTEXITCODE + ": " + ($ldpMono12LossyOut -join " "))
}

# 12-bit 4:2:0 keyframes (PROFESSIONAL profile): 64x64 1 frame.
$k420Y4m = Join-Path $scratch 'key12_420_64x64.y4m'
$k420 = New-Object System.Collections.Generic.List[byte]
$k420.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420p12`nFRAME`n"))
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $v = ($c * 7 + $r * 11 + 64) -band 4095
        $k420.Add([byte]($v -band 255)); $k420.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $v = ($c * 13 + $r * 5 + 200) -band 4095
        $k420.Add([byte]($v -band 255)); $k420.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $v = 4095 - (($c * 13 + $r * 5 + 200) -band 4095)
        $k420.Add([byte]($v -band 255)); $k420.Add([byte](($v -shr 8) -band 255))
    }
}
[IO.File]::WriteAllBytes($k420Y4m, $k420.ToArray())
$k420LlObu = Join-Path $scratch 'y420p12_64x64_lossless.obu'
$k420LlOut = & $CliPath -i $k420Y4m -o $k420LlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:0 lossless keyframe encode exit " + $LASTEXITCODE + ": " + ($k420LlOut -join " "))
}
$k420LossyObu = Join-Path $scratch 'y420p12_64x64_q100.obu'
$k420LossyOut = & $CliPath -i $k420Y4m -o $k420LossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:0 lossy keyframe encode exit " + $LASTEXITCODE + ": " + ($k420LossyOut -join " "))
}
$k420FullObu = Join-Path $scratch 'y420p12_full_64x64_q100.obu'
$k420FullOut = & $CliPath -i $k420Y4m -o $k420FullObu --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:0 full-chain keyframe encode exit " + $LASTEXITCODE + ": " + ($k420FullOut -join " "))
}

# 12-bit 4:4:4 and 4:2:2 low-delay P: 64x64 4 frames (zero-MV HBD leaf).
$ldp444p12Y4m = Join-Path $scratch 'ldp_444p12_ll_4f.y4m'
$ldp444p12 = New-Object System.Collections.Generic.List[byte]
$ldp444p12.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C444p12`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldp444p12.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 4095
            $ldp444p12.Add([byte]($v -band 255)); $ldp444p12.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 13 + $r * 5 + $f * 7 + 200) -band 4095
            $ldp444p12.Add([byte]($v -band 255)); $ldp444p12.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = 4095 - (($c * 13 + $r * 5 + $f * 7 + 200) -band 4095)
            $ldp444p12.Add([byte]($v -band 255)); $ldp444p12.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($ldp444p12Y4m, $ldp444p12.ToArray())
$ldp444p12LlObu = Join-Path $scratch 'ldp444p12_lossless_4f.obu'
$ldp444p12LlOut = & $CliPath -i $ldp444p12Y4m -o $ldp444p12LlObu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit lossless 4:4:4 low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldp444p12LlOut -join " "))
}
$ldp444p12LossyObu = Join-Path $scratch 'ldp444p12_lossy_full_4f.obu'
$ldp444p12LossyOut = & $CliPath -i $ldp444p12Y4m -o $ldp444p12LossyObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit lossy 4:4:4 low-delay P full-chain encode exit " + $LASTEXITCODE + ": " + ($ldp444p12LossyOut -join " "))
}
$ldp422p12Y4m = Join-Path $scratch 'ldp_422p12_ll_4f.y4m'
$ldp422p12 = New-Object System.Collections.Generic.List[byte]
$ldp422p12.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C422p12`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldp422p12.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 4095
            $ldp422p12.Add([byte]($v -band 255)); $ldp422p12.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $v = ($c * 13 + $r * 5 + $f * 7 + 200) -band 4095
            $ldp422p12.Add([byte]($v -band 255)); $ldp422p12.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $v = 4095 - (($c * 13 + $r * 5 + $f * 7 + 200) -band 4095)
            $ldp422p12.Add([byte]($v -band 255)); $ldp422p12.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($ldp422p12Y4m, $ldp422p12.ToArray())
$ldp422p12LlObu = Join-Path $scratch 'ldp422p12_lossless_4f.obu'
$ldp422p12LlOut = & $CliPath -i $ldp422p12Y4m -o $ldp422p12LlObu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit lossless 4:2:2 low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldp422p12LlOut -join " "))
}
$ldp422p12LossyObu = Join-Path $scratch 'ldp422p12_lossy_full_4f.obu'
$ldp422p12LossyOut = & $CliPath -i $ldp422p12Y4m -o $ldp422p12LossyObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit lossy 4:2:2 low-delay P full-chain encode exit " + $LASTEXITCODE + ": " + ($ldp422p12LossyOut -join " "))
}

# 12-bit 4:2:0 low-delay P: 64x64 4 frames (HBD 4:2:0 leaf).
$ldp420p12Y4m = Join-Path $scratch 'ldp_420p12_ll_4f.y4m'
$ldp420p12 = New-Object System.Collections.Generic.List[byte]
$ldp420p12.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420p12`n"))
for ($f = 0; $f -lt 4; $f++) {
    $ldp420p12.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 4095
            $ldp420p12.Add([byte]($v -band 255)); $ldp420p12.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $v = ($c * 13 + $r * 5 + $f * 7 + 200) -band 4095
            $ldp420p12.Add([byte]($v -band 255)); $ldp420p12.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $v = 4095 - (($c * 13 + $r * 5 + $f * 7 + 200) -band 4095)
            $ldp420p12.Add([byte]($v -band 255)); $ldp420p12.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($ldp420p12Y4m, $ldp420p12.ToArray())
$ldp420p12LlObu = Join-Path $scratch 'ldp420p12_lossless_4f.obu'
$ldp420p12LlOut = & $CliPath -i $ldp420p12Y4m -o $ldp420p12LlObu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit lossless 4:2:0 low-delay P encode exit " + $LASTEXITCODE + ": " + ($ldp420p12LlOut -join " "))
}
$ldp420p12LossyObu = Join-Path $scratch 'ldp420p12_lossy_full_4f.obu'
$ldp420p12LossyOut = & $CliPath -i $ldp420p12Y4m -o $ldp420p12LossyObu --gop 4 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit lossy 4:2:0 low-delay P full-chain encode exit " + $LASTEXITCODE + ": " + ($ldp420p12LossyOut -join " "))
}

# 12-bit 4:4:4 and 4:2:2 keyframes (PROFESSIONAL profile): 64x64 1 frame.
$k12Y4m = Join-Path $scratch 'key12_64x64.y4m'
$k12 = New-Object System.Collections.Generic.List[byte]
$k12.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C444p12`nFRAME`n"))
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $v = ($c * 7 + $r * 11 + 64) -band 4095
        $k12.Add([byte]($v -band 255)); $k12.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $v = ($c * 13 + $r * 5 + 200) -band 4095
        $k12.Add([byte]($v -band 255)); $k12.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $v = 4095 - (($c * 13 + $r * 5 + 200) -band 4095)
        $k12.Add([byte]($v -band 255)); $k12.Add([byte](($v -shr 8) -band 255))
    }
}
[IO.File]::WriteAllBytes($k12Y4m, $k12.ToArray())
$k12LlObu = Join-Path $scratch 'y444p12_64x64_lossless.obu'
$k12LlOut = & $CliPath -i $k12Y4m -o $k12LlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:4:4 lossless keyframe encode exit " + $LASTEXITCODE + ": " + ($k12LlOut -join " "))
}
$k12LossyObu = Join-Path $scratch 'y444p12_64x64_q100.obu'
$k12LossyOut = & $CliPath -i $k12Y4m -o $k12LossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:4:4 lossy keyframe encode exit " + $LASTEXITCODE + ": " + ($k12LossyOut -join " "))
}
$k12DbObu = Join-Path $scratch 'y444p12_deblock_64x64_q100.obu'
$k12DbOut = & $CliPath -i $k12Y4m -o $k12DbObu --qp 100 --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:4:4 deblock keyframe encode exit " + $LASTEXITCODE + ": " + ($k12DbOut -join " "))
}
$k12CdefObu = Join-Path $scratch 'y444p12_cdef_64x64_q100.obu'
$k12CdefOut = & $CliPath -i $k12Y4m -o $k12CdefObu --qp 100 --cdef --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:4:4 CDEF keyframe encode exit " + $LASTEXITCODE + ": " + ($k12CdefOut -join " "))
}
$k12RstObu = Join-Path $scratch 'y444p12_restoration_64x64_q100.obu'
$k12RstOut = & $CliPath -i $k12Y4m -o $k12RstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:4:4 restoration keyframe encode exit " + $LASTEXITCODE + ": " + ($k12RstOut -join " "))
}
$k12FullObu = Join-Path $scratch 'y444p12_full_64x64_q100.obu'
$k12FullOut = & $CliPath -i $k12Y4m -o $k12FullObu --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:4:4 full-chain keyframe encode exit " + $LASTEXITCODE + ": " + ($k12FullOut -join " "))
}
$k12bY4m = Join-Path $scratch 'key12_422_64x64.y4m'
$k12b = New-Object System.Collections.Generic.List[byte]
$k12b.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C422p12`nFRAME`n"))
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $v = ($c * 7 + $r * 11 + 64) -band 4095
        $k12b.Add([byte]($v -band 255)); $k12b.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $v = ($c * 13 + $r * 5 + 200) -band 4095
        $k12b.Add([byte]($v -band 255)); $k12b.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $v = 4095 - (($c * 13 + $r * 5 + 200) -band 4095)
        $k12b.Add([byte]($v -band 255)); $k12b.Add([byte](($v -shr 8) -band 255))
    }
}
[IO.File]::WriteAllBytes($k12bY4m, $k12b.ToArray())
$k12bLlObu = Join-Path $scratch 'y422p12_64x64_lossless.obu'
$k12bLlOut = & $CliPath -i $k12bY4m -o $k12bLlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:2 lossless keyframe encode exit " + $LASTEXITCODE + ": " + ($k12bLlOut -join " "))
}
$k12bLossyObu = Join-Path $scratch 'y422p12_64x64_q100.obu'
$k12bLossyOut = & $CliPath -i $k12bY4m -o $k12bLossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:2 lossy keyframe encode exit " + $LASTEXITCODE + ": " + ($k12bLossyOut -join " "))
}
$k12bDbObu = Join-Path $scratch 'y422p12_deblock_64x64_q100.obu'
$k12bDbOut = & $CliPath -i $k12bY4m -o $k12bDbObu --qp 100 --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:2 deblock keyframe encode exit " + $LASTEXITCODE + ": " + ($k12bDbOut -join " "))
}
$k12bCdefObu = Join-Path $scratch 'y422p12_cdef_64x64_q100.obu'
$k12bCdefOut = & $CliPath -i $k12bY4m -o $k12bCdefObu --qp 100 --cdef --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:2 CDEF keyframe encode exit " + $LASTEXITCODE + ": " + ($k12bCdefOut -join " "))
}
$k12bRstObu = Join-Path $scratch 'y422p12_restoration_64x64_q100.obu'
$k12bRstOut = & $CliPath -i $k12bY4m -o $k12bRstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:2 restoration keyframe encode exit " + $LASTEXITCODE + ": " + ($k12bRstOut -join " "))
}
$k12bFullObu = Join-Path $scratch 'y422p12_full_64x64_q100.obu'
$k12bFullOut = & $CliPath -i $k12bY4m -o $k12bFullObu --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("12-bit 4:2:2 full-chain keyframe encode exit " + $LASTEXITCODE + ": " + ($k12bFullOut -join " "))
}

# Extra 10-bit all-intra multi-frame proof: 2 frames of 128x128.
$tenY4m = Join-Path $scratch 'ten10_2f.y4m'
$tenBytes = New-Object System.Collections.Generic.List[byte]
$tenBytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420p10`n"))
for ($f = 0; $f -lt 2; $f++) {
    $tenBytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $v = ($c * 5 + $r * 3 + $f * 11) -band 1023
            $tenBytes.Add([byte]($v -band 255))
            $tenBytes.Add([byte](($v -shr 8) -band 3))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 7 + $r * 5 + $f * 13) -band 1023
            $tenBytes.Add([byte]($v -band 255))
            $tenBytes.Add([byte](($v -shr 8) -band 3))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 11 + $r * 7 + $f * 17) -band 1023
            $tenBytes.Add([byte]($v -band 255))
            $tenBytes.Add([byte](($v -shr 8) -band 3))
        }
    }
}
[IO.File]::WriteAllBytes($tenY4m, $tenBytes.ToArray())
$tenObu = Join-Path $scratch 'ten10_2f.obu'
$tenOut = & $CliPath -i $tenY4m -o $tenObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit multi-frame encode exit " + $LASTEXITCODE + ": " + ($tenOut -join " "))
}
if (-not (Test-Path $tenObu) -or (Get-Item $tenObu).Length -eq 0) {
    Write-Fail '10-bit multi-frame .obu output missing or empty'
}
$tenTilesObu = Join-Path $scratch 'ten10_2f_tiles.obu'
$tenTilesOut = & $CliPath -i $tenY4m -o $tenTilesObu --tiles 2x1 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit multi-tile encode exit " + $LASTEXITCODE + ": " + ($tenTilesOut -join " "))
}
$tenTilesRestObu = Join-Path $scratch 'ten10_2f_tiles_rest.obu'
$tenTilesRestOut = & $CliPath -i $tenY4m -o $tenTilesRestObu --tiles 2x1 --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit multi-tile restoration encode exit " + $LASTEXITCODE + ": " + ($tenTilesRestOut -join " "))
}
$tenTilesFullObu = Join-Path $scratch 'ten10_2f_tiles_full.obu'
$tenTilesFullOut = & $CliPath -i $tenY4m -o $tenTilesFullObu --tiles 2x1 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit multi-tile full filter chain encode exit " + $LASTEXITCODE + ": " + ($tenTilesFullOut -join " "))
}
$tenTilesLosslessObu = Join-Path $scratch 'ten10_lossless_tiles.obu'
$tenTilesLosslessOut = & $CliPath -i $tenY4m -o $tenTilesLosslessObu --tiles 2x1 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit lossless multi-tile encode exit " + $LASTEXITCODE + ": " + ($tenTilesLosslessOut -join " "))
}
$tenLdpY4m = Join-Path $scratch 'ten10_ldp64_4f.y4m'
Write-TenBitY4m $tenLdpY4m 64 64 4
$tenLdpObu = Join-Path $scratch 'ten10_ldp64_4f.obu'
$tenLdpOut = & $CliPath -i $tenLdpY4m -o $tenLdpObu --gop 4 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit low-delay P encode exit " + $LASTEXITCODE + ": " + ($tenLdpOut -join " "))
}
$tenLdpLlObu = Join-Path $scratch 'ten10_ldp64_4f_lossless.obu'
$tenLdpLlOut = & $CliPath -i $tenLdpY4m -o $tenLdpLlObu --gop 4 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit lossless low-delay P encode exit " + $LASTEXITCODE + ": " + ($tenLdpLlOut -join " "))
}
$tenLdp128Obu = Join-Path $scratch 'ten10_ldp128_2f.obu'
$tenLdp128Out = & $CliPath -i $tenY4m -o $tenLdp128Obu --gop 4 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit multi-tile low-delay P encode exit " + $LASTEXITCODE + ": " + ($tenLdp128Out -join " "))
}
$tenLdp128RestObu = Join-Path $scratch 'ten10_ldp128_2f_rest.obu'
$tenLdp128RestOut = & $CliPath -i $tenY4m -o $tenLdp128RestObu --gop 4 --tiles 2x2 --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit multi-tile low-delay P restoration encode exit " + $LASTEXITCODE + ": " + ($tenLdp128RestOut -join " "))
}
$tenLdp128LlFullObu = Join-Path $scratch 'ten10_ldp128_2f_lossless_filters.obu'
$tenLdp128LlFullOut = & $CliPath -i $tenY4m -o $tenLdp128LlFullObu --gop 4 --tiles 2x2 --lossless --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit lossless multi-tile low-delay P filter-flag encode exit " + $LASTEXITCODE + ": " + ($tenLdp128LlFullOut -join " "))
}
$y444Y4m = Join-Path $scratch 'y444_128_2f.y4m'
$y444Bytes = New-Object System.Collections.Generic.List[byte]
$y444Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C444`n"))
for ($f = 0; $f -lt 2; $f++) {
    $y444Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $y444Bytes.Add([byte](($c * 5 + $r * 3 + $f * 11 + 7) -band 255))
        }
    }
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $y444Bytes.Add([byte](($c * 3 + $r * 7 + $f * 13 + 29) -band 255))
        }
    }
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $uv = ($c * 3 + $r * 7 + $f * 13 + 29) -band 255
            $y444Bytes.Add([byte](255 - $uv))
        }
    }
}
[IO.File]::WriteAllBytes($y444Y4m, $y444Bytes.ToArray())
$y444Obu = Join-Path $scratch 'y444_lossless_128_2f.obu'
$y444Out = & $CliPath -i $y444Y4m -o $y444Obu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 lossless keyframe encode exit " + $LASTEXITCODE + ": " + ($y444Out -join " "))
}
$y444LossyObu = Join-Path $scratch 'y444_lossy_128_2f.obu'
$y444LossyOut = & $CliPath -i $y444Y4m -o $y444LossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 lossy keyframe encode exit " + $LASTEXITCODE + ": " + ($y444LossyOut -join " "))
}
$y444MtLlObu = Join-Path $scratch 'y444_mt_lossless_128_2f.obu'
$y444MtLlOut = & $CliPath -i $y444Y4m -o $y444MtLlObu --tiles 2x1 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 multi-tile lossless encode exit " + $LASTEXITCODE + ": " + ($y444MtLlOut -join " "))
}
$y444MtLossyObu = Join-Path $scratch 'y444_mt_lossy_128_2f.obu'
$y444MtLossyOut = & $CliPath -i $y444Y4m -o $y444MtLossyObu --tiles 2x1 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 multi-tile lossy encode exit " + $LASTEXITCODE + ": " + ($y444MtLossyOut -join " "))
}
$y444DbObu = Join-Path $scratch 'y444_deblock_128_2f.obu'
$y444DbOut = & $CliPath -i $y444Y4m -o $y444DbObu --qp 100 --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 deblock encode exit " + $LASTEXITCODE + ": " + ($y444DbOut -join " "))
}
$y444CdefObu = Join-Path $scratch 'y444_cdef_128_2f.obu'
$y444CdefOut = & $CliPath -i $y444Y4m -o $y444CdefObu --qp 100 --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 CDEF encode exit " + $LASTEXITCODE + ": " + ($y444CdefOut -join " "))
}
$y444FullObu = Join-Path $scratch 'y444_full_128_2f.obu'
$y444FullOut = & $CliPath -i $y444Y4m -o $y444FullObu --qp 100 --deblock --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 deblock+CDEF encode exit " + $LASTEXITCODE + ": " + ($y444FullOut -join " "))
}
$y444RstObu = Join-Path $scratch 'y444_restoration_128_2f.obu'
$y444RstOut = & $CliPath -i $y444Y4m -o $y444RstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 restoration encode exit " + $LASTEXITCODE + ": " + ($y444RstOut -join " "))
}
$y444RstFullObu = Join-Path $scratch 'y444_restoration_full_128_2f.obu'
$y444RstFullOut = & $CliPath -i $y444Y4m -o $y444RstFullObu --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 deblock+CDEF+restoration encode exit " + $LASTEXITCODE + ": " + ($y444RstFullOut -join " "))
}
$y444PeY4m = Join-Path $scratch 'y444_pe_176x144.y4m'
$y444PeBytes = New-Object System.Collections.Generic.List[byte]
$y444PeBytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W176 H144 F30:1 Ip A1:1 C444`nFRAME`n"))
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) {
        $y444PeBytes.Add([byte](($c * 5 + $r * 3 + 7) -band 255))
    }
}
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) {
        $y444PeBytes.Add([byte](($c * 3 + $r * 7 + 29) -band 255))
    }
}
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) {
        $uv = ($c * 3 + $r * 7 + 29) -band 255
        $y444PeBytes.Add([byte](255 - $uv))
    }
}
[IO.File]::WriteAllBytes($y444PeY4m, $y444PeBytes.ToArray())
$y444PeLlObu = Join-Path $scratch 'y444_pe_lossless_176x144.obu'
$y444PeLlOut = & $CliPath -i $y444PeY4m -o $y444PeLlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 partial-edge lossless encode exit " + $LASTEXITCODE + ": " + ($y444PeLlOut -join " "))
}
$y444PeLossyObu = Join-Path $scratch 'y444_pe_lossy_176x144.obu'
$y444PeLossyOut = & $CliPath -i $y444PeY4m -o $y444PeLossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 partial-edge lossy encode exit " + $LASTEXITCODE + ": " + ($y444PeLossyOut -join " "))
}
$y444PeDbObu = Join-Path $scratch 'y444_pe_deblock_176x144.obu'
$y444PeDbOut = & $CliPath -i $y444PeY4m -o $y444PeDbObu --qp 100 --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 partial-edge deblock encode exit " + $LASTEXITCODE + ": " + ($y444PeDbOut -join " "))
}
$y444PeCdefObu = Join-Path $scratch 'y444_pe_cdef_176x144.obu'
$y444PeCdefOut = & $CliPath -i $y444PeY4m -o $y444PeCdefObu --qp 100 --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 partial-edge CDEF encode exit " + $LASTEXITCODE + ": " + ($y444PeCdefOut -join " "))
}
$y444PeRstObu = Join-Path $scratch 'y444_pe_restoration_176x144.obu'
$y444PeRstOut = & $CliPath -i $y444PeY4m -o $y444PeRstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 partial-edge restoration encode exit " + $LASTEXITCODE + ": " + ($y444PeRstOut -join " "))
}
$y444PeMtObu = Join-Path $scratch 'y444_pe_tiles_176x144.obu'
$y444PeMtOut = & $CliPath -i $y444PeY4m -o $y444PeMtObu --qp 100 --deblock --cdef --restoration --tiles 2x2 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 partial-edge multi-tile encode exit " + $LASTEXITCODE + ": " + ($y444PeMtOut -join " "))
}
$y444p10PeY4m = Join-Path $scratch 'y444p10_pe_176x144.y4m'
$y444p10PeBytes = New-Object System.Collections.Generic.List[byte]
$y444p10PeBytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W176 H144 F30:1 Ip A1:1 C444p10`nFRAME`n"))
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) {
        $v = ($c * 7 + $r * 11 + 64) -band 1023
        $y444p10PeBytes.Add([byte]($v -band 255))
        $y444p10PeBytes.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) {
        $v = ($c * 13 + $r * 5 + 200) -band 1023
        $y444p10PeBytes.Add([byte]($v -band 255))
        $y444p10PeBytes.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) {
        $v = 1023 - (($c * 13 + $r * 5 + 200) -band 1023)
        $y444p10PeBytes.Add([byte]($v -band 255))
        $y444p10PeBytes.Add([byte](($v -shr 8) -band 255))
    }
}
[IO.File]::WriteAllBytes($y444p10PeY4m, $y444p10PeBytes.ToArray())
$y444p10PeLlObu = Join-Path $scratch 'y444p10_pe_lossless_176x144.obu'
$y444p10PeLlOut = & $CliPath -i $y444p10PeY4m -o $y444p10PeLlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 partial-edge lossless encode exit " + $LASTEXITCODE + ": " + ($y444p10PeLlOut -join " "))
}
$y444p10PeLossyObu = Join-Path $scratch 'y444p10_pe_lossy_176x144.obu'
$y444p10PeLossyOut = & $CliPath -i $y444p10PeY4m -o $y444p10PeLossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 partial-edge lossy encode exit " + $LASTEXITCODE + ": " + ($y444p10PeLossyOut -join " "))
}
$y444p10PeDbObu = Join-Path $scratch 'y444p10_pe_deblock_176x144.obu'
$y444p10PeDbOut = & $CliPath -i $y444p10PeY4m -o $y444p10PeDbObu --qp 100 --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 partial-edge deblock encode exit " + $LASTEXITCODE + ": " + ($y444p10PeDbOut -join " "))
}
$y444p10PeCdefObu = Join-Path $scratch 'y444p10_pe_cdef_176x144.obu'
$y444p10PeCdefOut = & $CliPath -i $y444p10PeY4m -o $y444p10PeCdefObu --qp 100 --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 partial-edge CDEF encode exit " + $LASTEXITCODE + ": " + ($y444p10PeCdefOut -join " "))
}
$y444p10PeRstObu = Join-Path $scratch 'y444p10_pe_restoration_176x144.obu'
$y444p10PeRstOut = & $CliPath -i $y444p10PeY4m -o $y444p10PeRstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 partial-edge restoration encode exit " + $LASTEXITCODE + ": " + ($y444p10PeRstOut -join " "))
}
$y444p10PeMtObu = Join-Path $scratch 'y444p10_pe_tiles_176x144.obu'
$y444p10PeMtOut = & $CliPath -i $y444p10PeY4m -o $y444p10PeMtObu --qp 100 --deblock --cdef --restoration --tiles 2x2 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 partial-edge multi-tile encode exit " + $LASTEXITCODE + ": " + ($y444p10PeMtOut -join " "))
}
$y422Y4m = Join-Path $scratch 'y422_128_2f.y4m'
$y422Bytes = New-Object System.Collections.Generic.List[byte]
$y422Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C422`n"))
for ($f = 0; $f -lt 2; $f++) {
    $y422Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $y422Bytes.Add([byte](($c * 5 + $r * 3 + $f * 11 + 7) -band 255))
        }
    }
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $y422Bytes.Add([byte](($c * 3 + $r * 7 + $f * 13 + 29) -band 255))
        }
    }
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $uv = ($c * 3 + $r * 7 + $f * 13 + 29) -band 255
            $y422Bytes.Add([byte](255 - $uv))
        }
    }
}
[IO.File]::WriteAllBytes($y422Y4m, $y422Bytes.ToArray())
$y422LlObu = Join-Path $scratch 'y422_lossless_128_2f.obu'
$y422LlOut = & $CliPath -i $y422Y4m -o $y422LlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 lossless encode exit " + $LASTEXITCODE + ": " + ($y422LlOut -join " "))
}
$y422MtLlObu = Join-Path $scratch 'y422_mt_lossless_128_2f.obu'
$y422MtLlOut = & $CliPath -i $y422Y4m -o $y422MtLlObu --tiles 2x1 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 multi-tile lossless encode exit " + $LASTEXITCODE + ": " + ($y422MtLlOut -join " "))
}
$y422LossyObu = Join-Path $scratch 'y422_lossy_128_2f.obu'
$y422LossyOut = & $CliPath -i $y422Y4m -o $y422LossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 lossy encode exit " + $LASTEXITCODE + ": " + ($y422LossyOut -join " "))
}
$y422MtLossyObu = Join-Path $scratch 'y422_mt_lossy_128_2f.obu'
$y422MtLossyOut = & $CliPath -i $y422Y4m -o $y422MtLossyObu --tiles 2x1 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 multi-tile lossy encode exit " + $LASTEXITCODE + ": " + ($y422MtLossyOut -join " "))
}
$y422DbObu = Join-Path $scratch 'y422_deblock_128_2f.obu'
$y422DbOut = & $CliPath -i $y422Y4m -o $y422DbObu --qp 200 --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 deblock encode exit " + $LASTEXITCODE + ": " + ($y422DbOut -join " "))
}
$y422CdefObu = Join-Path $scratch 'y422_cdef_128_2f.obu'
$y422CdefOut = & $CliPath -i $y422Y4m -o $y422CdefObu --qp 100 --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 CDEF encode exit " + $LASTEXITCODE + ": " + ($y422CdefOut -join " "))
}
$y422RstObu = Join-Path $scratch 'y422_restoration_128_2f.obu'
$y422RstOut = & $CliPath -i $y422Y4m -o $y422RstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 restoration encode exit " + $LASTEXITCODE + ": " + ($y422RstOut -join " "))
}
$y422FiltObu = Join-Path $scratch 'y422_filters_128_2f.obu'
$y422FiltOut = & $CliPath -i $y422Y4m -o $y422FiltObu --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 combined filters encode exit " + $LASTEXITCODE + ": " + ($y422FiltOut -join " "))
}
$y422PeY4m = Join-Path $scratch 'y422_176x144.y4m'
$y422PeBytes = New-Object System.Collections.Generic.List[byte]
$y422PeBytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W176 H144 F30:1 Ip A1:1 C422`n"))
$y422PeBytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) {
        $y422PeBytes.Add([byte](($c * 5 + $r * 3 + 7) -band 255))
    }
}
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 88; $c++) {
        $y422PeBytes.Add([byte](($c * 3 + $r * 7 + 29) -band 255))
    }
}
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 88; $c++) {
        $uv = ($c * 3 + $r * 7 + 29) -band 255
        $y422PeBytes.Add([byte](255 - $uv))
    }
}
[IO.File]::WriteAllBytes($y422PeY4m, $y422PeBytes.ToArray())
$y422PeLlObu = Join-Path $scratch 'y422_pe_lossless_176x144.obu'
$y422PeLlOut = & $CliPath -i $y422PeY4m -o $y422PeLlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 partial-edge lossless encode exit " + $LASTEXITCODE + ": " + ($y422PeLlOut -join " "))
}
$y422PeLossyObu = Join-Path $scratch 'y422_pe_lossy_176x144.obu'
$y422PeLossyOut = & $CliPath -i $y422PeY4m -o $y422PeLossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 partial-edge lossy encode exit " + $LASTEXITCODE + ": " + ($y422PeLossyOut -join " "))
}
$y422PeFiltObu = Join-Path $scratch 'y422_pe_filters_176x144.obu'
$y422PeFiltOut = & $CliPath -i $y422PeY4m -o $y422PeFiltObu --qp 100 --deblock --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 partial-edge deblock+CDEF encode exit " + $LASTEXITCODE + ": " + ($y422PeFiltOut -join " "))
}
$y422PeRstObu = Join-Path $scratch 'y422_pe_restoration_176x144.obu'
$y422PeRstOut = & $CliPath -i $y422PeY4m -o $y422PeRstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 partial-edge restoration encode exit " + $LASTEXITCODE + ": " + ($y422PeRstOut -join " "))
}
$y422PeMtObu = Join-Path $scratch 'y422_pe_tiles_176x144.obu'
$y422PeMtOut = & $CliPath -i $y422PeY4m -o $y422PeMtObu --qp 100 --deblock --cdef --restoration --tiles 2x2 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 partial-edge multi-tile encode exit " + $LASTEXITCODE + ": " + ($y422PeMtOut -join " "))
}
$y422p10Y4m = Join-Path $scratch 'y422p10_128_2f.y4m'
$y422p10Bytes = New-Object System.Collections.Generic.List[byte]
$y422p10Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C422p10`n"))
for ($f = 0; $f -lt 2; $f++) {
    $y422p10Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 1023
            $y422p10Bytes.Add([byte]($v -band 255))
            $y422p10Bytes.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 13 + $r * 5 + $f * 7 + 200) -band 1023
            $y422p10Bytes.Add([byte]($v -band 255))
            $y422p10Bytes.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = 1023 - (($c * 13 + $r * 5 + $f * 7 + 200) -band 1023)
            $y422p10Bytes.Add([byte]($v -band 255))
            $y422p10Bytes.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($y422p10Y4m, $y422p10Bytes.ToArray())
$y422p10LlObu = Join-Path $scratch 'y422p10_lossless_128_2f.obu'
$y422p10LlOut = & $CliPath -i $y422p10Y4m -o $y422p10LlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 lossless encode exit " + $LASTEXITCODE + ": " + ($y422p10LlOut -join " "))
}
$y422p10MtLlObu = Join-Path $scratch 'y422p10_mt_lossless_128_2f.obu'
$y422p10MtLlOut = & $CliPath -i $y422p10Y4m -o $y422p10MtLlObu --tiles 2x1 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 multi-tile lossless encode exit " + $LASTEXITCODE + ": " + ($y422p10MtLlOut -join " "))
}
$y422p10LossyObu = Join-Path $scratch 'y422p10_lossy_128_2f.obu'
$y422p10LossyOut = & $CliPath -i $y422p10Y4m -o $y422p10LossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 lossy encode exit " + $LASTEXITCODE + ": " + ($y422p10LossyOut -join " "))
}
$y422p10MtLossyObu = Join-Path $scratch 'y422p10_mt_lossy_128_2f.obu'
$y422p10MtLossyOut = & $CliPath -i $y422p10Y4m -o $y422p10MtLossyObu --tiles 2x1 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 multi-tile lossy encode exit " + $LASTEXITCODE + ": " + ($y422p10MtLossyOut -join " "))
}
$y422p10DbObu = Join-Path $scratch 'y422p10_deblock_128_2f.obu'
$y422p10DbOut = & $CliPath -i $y422p10Y4m -o $y422p10DbObu --qp 200 --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 deblock encode exit " + $LASTEXITCODE + ": " + ($y422p10DbOut -join " "))
}
$y422p10CdefObu = Join-Path $scratch 'y422p10_cdef_128_2f.obu'
$y422p10CdefOut = & $CliPath -i $y422p10Y4m -o $y422p10CdefObu --qp 100 --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 CDEF encode exit " + $LASTEXITCODE + ": " + ($y422p10CdefOut -join " "))
}
$y422p10RstObu = Join-Path $scratch 'y422p10_restoration_128_2f.obu'
$y422p10RstOut = & $CliPath -i $y422p10Y4m -o $y422p10RstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 restoration encode exit " + $LASTEXITCODE + ": " + ($y422p10RstOut -join " "))
}
$y422p10FiltObu = Join-Path $scratch 'y422p10_filters_128_2f.obu'
$y422p10FiltOut = & $CliPath -i $y422p10Y4m -o $y422p10FiltObu --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 combined filters encode exit " + $LASTEXITCODE + ": " + ($y422p10FiltOut -join " "))
}
$y422p10PeY4m = Join-Path $scratch 'y422p10_176x144.y4m'
$y422p10PeBytes = New-Object System.Collections.Generic.List[byte]
$y422p10PeBytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W176 H144 F30:1 Ip A1:1 C422p10`n"))
$y422p10PeBytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) {
        $v = ($c * 7 + $r * 11 + 64) -band 1023
        $y422p10PeBytes.Add([byte]($v -band 255))
        $y422p10PeBytes.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 88; $c++) {
        $v = ($c * 13 + $r * 5 + 200) -band 1023
        $y422p10PeBytes.Add([byte]($v -band 255))
        $y422p10PeBytes.Add([byte](($v -shr 8) -band 255))
    }
}
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 88; $c++) {
        $v = 1023 - (($c * 13 + $r * 5 + 200) -band 1023)
        $y422p10PeBytes.Add([byte]($v -band 255))
        $y422p10PeBytes.Add([byte](($v -shr 8) -band 255))
    }
}
[IO.File]::WriteAllBytes($y422p10PeY4m, $y422p10PeBytes.ToArray())
$y422p10PeLlObu = Join-Path $scratch 'y422p10_pe_lossless_176x144.obu'
$y422p10PeLlOut = & $CliPath -i $y422p10PeY4m -o $y422p10PeLlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 partial-edge lossless encode exit " + $LASTEXITCODE + ": " + ($y422p10PeLlOut -join " "))
}
$y422p10PeLossyObu = Join-Path $scratch 'y422p10_pe_lossy_176x144.obu'
$y422p10PeLossyOut = & $CliPath -i $y422p10PeY4m -o $y422p10PeLossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 partial-edge lossy encode exit " + $LASTEXITCODE + ": " + ($y422p10PeLossyOut -join " "))
}
$y422p10PeFiltObu = Join-Path $scratch 'y422p10_pe_filters_176x144.obu'
$y422p10PeFiltOut = & $CliPath -i $y422p10PeY4m -o $y422p10PeFiltObu --qp 100 --deblock --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 partial-edge deblock+CDEF encode exit " + $LASTEXITCODE + ": " + ($y422p10PeFiltOut -join " "))
}
$y422p10PeRstObu = Join-Path $scratch 'y422p10_pe_restoration_176x144.obu'
$y422p10PeRstOut = & $CliPath -i $y422p10PeY4m -o $y422p10PeRstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 partial-edge restoration encode exit " + $LASTEXITCODE + ": " + ($y422p10PeRstOut -join " "))
}
$y422p10PeMtObu = Join-Path $scratch 'y422p10_pe_tiles_176x144.obu'
$y422p10PeMtOut = & $CliPath -i $y422p10PeY4m -o $y422p10PeMtObu --qp 100 --deblock --cdef --restoration --tiles 2x2 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:2:2 partial-edge multi-tile encode exit " + $LASTEXITCODE + ": " + ($y422p10PeMtOut -join " "))
}
$y444p10Y4m = Join-Path $scratch 'y444p10_64_2f.y4m'
$y444p10Bytes = New-Object System.Collections.Generic.List[byte]
$y444p10Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C444p10`n"))
for ($f = 0; $f -lt 2; $f++) {
    $y444p10Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 1023
            $y444p10Bytes.Add([byte]($v -band 255))
            $y444p10Bytes.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = ($c * 13 + $r * 5 + $f * 7 + 200) -band 1023
            $y444p10Bytes.Add([byte]($v -band 255))
            $y444p10Bytes.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $v = 1023 - (($c * 13 + $r * 5 + $f * 7 + 200) -band 1023)
            $y444p10Bytes.Add([byte]($v -band 255))
            $y444p10Bytes.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($y444p10Y4m, $y444p10Bytes.ToArray())
$y444p10LlObu = Join-Path $scratch 'y444p10_lossless_64_2f.obu'
$y444p10LlOut = & $CliPath -i $y444p10Y4m -o $y444p10LlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 lossless keyframe encode exit " + $LASTEXITCODE + ": " + ($y444p10LlOut -join " "))
}
$y444p10LossyObu = Join-Path $scratch 'y444p10_lossy_64_2f.obu'
$y444p10LossyOut = & $CliPath -i $y444p10Y4m -o $y444p10LossyObu --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 lossy keyframe encode exit " + $LASTEXITCODE + ": " + ($y444p10LossyOut -join " "))
}
$y444p10MtY4m = Join-Path $scratch 'y444p10_128_2f.y4m'
$y444p10MtBytes = New-Object System.Collections.Generic.List[byte]
$y444p10MtBytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C444p10`n"))
for ($f = 0; $f -lt 2; $f++) {
    $y444p10MtBytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $v = ($c * 7 + $r * 11 + $f * 13 + 64) -band 1023
            $y444p10MtBytes.Add([byte]($v -band 255))
            $y444p10MtBytes.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $v = ($c * 13 + $r * 5 + $f * 7 + 200) -band 1023
            $y444p10MtBytes.Add([byte]($v -band 255))
            $y444p10MtBytes.Add([byte](($v -shr 8) -band 255))
        }
    }
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) {
            $v = 1023 - (($c * 13 + $r * 5 + $f * 7 + 200) -band 1023)
            $y444p10MtBytes.Add([byte]($v -band 255))
            $y444p10MtBytes.Add([byte](($v -shr 8) -band 255))
        }
    }
}
[IO.File]::WriteAllBytes($y444p10MtY4m, $y444p10MtBytes.ToArray())
$y444p10MtLlObu = Join-Path $scratch 'y444p10_mt_lossless_128_2f.obu'
$y444p10MtLlOut = & $CliPath -i $y444p10MtY4m -o $y444p10MtLlObu --tiles 2x1 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 multi-tile lossless encode exit " + $LASTEXITCODE + ": " + ($y444p10MtLlOut -join " "))
}
$y444p10MtLossyObu = Join-Path $scratch 'y444p10_mt_lossy_128_2f.obu'
$y444p10MtLossyOut = & $CliPath -i $y444p10MtY4m -o $y444p10MtLossyObu --tiles 2x1 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 multi-tile lossy encode exit " + $LASTEXITCODE + ": " + ($y444p10MtLossyOut -join " "))
}
$y444p10DbObu = Join-Path $scratch 'y444p10_deblock_128_2f.obu'
$y444p10DbOut = & $CliPath -i $y444p10MtY4m -o $y444p10DbObu --qp 100 --deblock 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 deblock encode exit " + $LASTEXITCODE + ": " + ($y444p10DbOut -join " "))
}
$y444p10CdefObu = Join-Path $scratch 'y444p10_cdef_128_2f.obu'
$y444p10CdefOut = & $CliPath -i $y444p10MtY4m -o $y444p10CdefObu --qp 100 --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 CDEF encode exit " + $LASTEXITCODE + ": " + ($y444p10CdefOut -join " "))
}
$y444p10FullObu = Join-Path $scratch 'y444p10_full_128_2f.obu'
$y444p10FullOut = & $CliPath -i $y444p10MtY4m -o $y444p10FullObu --qp 100 --deblock --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 deblock+CDEF encode exit " + $LASTEXITCODE + ": " + ($y444p10FullOut -join " "))
}
$y444p10RstObu = Join-Path $scratch 'y444p10_restoration_128_2f.obu'
$y444p10RstOut = & $CliPath -i $y444p10MtY4m -o $y444p10RstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 restoration encode exit " + $LASTEXITCODE + ": " + ($y444p10RstOut -join " "))
}
$y444p10RstFullObu = Join-Path $scratch 'y444p10_restoration_full_128_2f.obu'
$y444p10RstFullOut = & $CliPath -i $y444p10MtY4m -o $y444p10RstFullObu --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit 4:4:4 deblock+CDEF+restoration encode exit " + $LASTEXITCODE + ": " + ($y444p10RstFullOut -join " "))
}
$tenLdp128FullObu = Join-Path $scratch 'ten10_ldp128_2f_full.obu'
$tenLdp128FullOut = & $CliPath -i $tenY4m -o $tenLdp128FullObu --gop 4 --tiles 2x2 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit multi-tile low-delay P full filter chain encode exit " + $LASTEXITCODE + ": " + ($tenLdp128FullOut -join " "))
}
$tenExtraObus = New-Object System.Collections.Generic.List[string]
$tenCases = @(
    @(64, 64, 1), @(64, 64, 2), @(128, 64, 1), @(256, 128, 1), @(256, 128, 2),
    @(128, 96, 1), @(176, 144, 1)
)
foreach ($tc in $tenCases) {
    $tw = $tc[0]; $th = $tc[1]; $tf = $tc[2]
    $ty4m = Join-Path $scratch ("ten_" + $tw + "x" + $th + "_" + $tf + "f.y4m")
    Write-TenBitY4m $ty4m $tw $th $tf
    $tobu = Join-Path $scratch ("ten_" + $tw + "x" + $th + "_" + $tf + "f.obu")
    $tout = & $CliPath -i $ty4m -o $tobu --qp 100 2>&1
    if ($LASTEXITCODE -ne 0) {
        Write-Fail ("10-bit extra " + $tw + "x" + $th + " exit " + $LASTEXITCODE + ": " + ($tout -join " "))
    }
    if (-not (Test-Path $tobu) -or (Get-Item $tobu).Length -eq 0) {
        Write-Fail ("10-bit extra " + $tw + "x" + $th + " output missing or empty")
    }
    $tenExtraObus.Add($tobu)
}
$tenLlY4m = Join-Path $scratch 'ten10_lossless64.y4m'
Write-TenBitY4m $tenLlY4m 64 64 1
$tenLlObu = Join-Path $scratch 'ten10_lossless64.obu'
$tenLlOut = & $CliPath -i $tenLlY4m -o $tenLlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit lossless encode exit " + $LASTEXITCODE + ": " + ($tenLlOut -join " "))
}
$tenMonoLlY4m = Join-Path $scratch 'ten10_mono_lossless64.y4m'
$tenMonoLl = New-Object System.Collections.Generic.List[byte]
$tenMonoLl.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 Cmono10`nFRAME`n"))
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $v = ($c * 7 + $r * 11 + 64) -band 1023
        $tenMonoLl.Add([byte]($v -band 255))
        $tenMonoLl.Add([byte](($v -shr 8) -band 3))
    }
}
[IO.File]::WriteAllBytes($tenMonoLlY4m, $tenMonoLl.ToArray())
$tenMonoLlObu = Join-Path $scratch 'ten10_mono_lossless64.obu'
$tenMonoLlOut = & $CliPath -i $tenMonoLlY4m -o $tenMonoLlObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("10-bit mono lossless encode exit " + $LASTEXITCODE + ": " + ($tenMonoLlOut -join " "))
}
Write-Output ("enc extras: low-delay-P " + (Get-Item $ldpObu).Length + " bytes, 10-bit 2-frame " + (Get-Item $tenObu).Length + " bytes, 10-bit size/multi extras " + $tenExtraObus.Count + " files, 10-bit lossless " + (Get-Item $tenLlObu).Length + " bytes")

# Every accepted 8-bit keyframe residue class (minimum geometry per class):
# split-safe {0,16,32,48} x same, or 64x64-leaf {0,40,48,56} x same.
$residues = @(0, 16, 32, 40, 48, 56)
$residueObus = New-Object System.Collections.Generic.List[string]
foreach ($rw in $residues) {
    foreach ($rh in $residues) {
        $splitOk = (($rw -eq 0) -or ($rw -eq 16) -or ($rw -eq 32) -or ($rw -eq 48)) -and
                    (($rh -eq 0) -or ($rh -eq 16) -or ($rh -eq 32) -or ($rh -eq 48))
        $leafOk  = (($rw -eq 0) -or ($rw -eq 40) -or ($rw -eq 48) -or ($rw -eq 56)) -and
                    (($rh -eq 0) -or ($rh -eq 40) -or ($rh -eq 48) -or ($rh -eq 56))
        if (-not ($splitOk -or $leafOk)) { continue }
        $W0 = if ($rw -eq 0) { 64 } else { $rw }
        $H0 = if ($rh -eq 0) { 64 } else { $rh }
        foreach ($step in @(0, 64)) {
            $W = $W0 + $step
            $H = $H0 + $step
            $resY4m = Join-Path $scratch ("res_" + $W + "x" + $H + ".y4m")
            $resBytes = New-Object System.Collections.Generic.List[byte]
            $resBytes.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W" + $W + " H" + $H + " F30:1 Ip A1:1 C420`nFRAME`n"))
            for ($r = 0; $r -lt $H; $r++) {
                for ($c = 0; $c -lt $W; $c++) { $resBytes.Add([byte](($c * 3 + $r * 5 + 11) -band 255)) }
            }
            for ($r = 0; $r -lt $H / 2; $r++) {
                for ($c = 0; $c -lt $W / 2; $c++) { $resBytes.Add([byte](($c * 7 + $r * 3 + 29) -band 255)) }
            }
            for ($r = 0; $r -lt $H / 2; $r++) {
                for ($c = 0; $c -lt $W / 2; $c++) { $resBytes.Add([byte](255 - (($c * 7 + $r * 3 + 29) -band 255))) }
            }
            [IO.File]::WriteAllBytes($resY4m, $resBytes.ToArray())
            $resObu = Join-Path $scratch ("res_" + $W + "x" + $H + ".obu")
            $resOut = & $CliPath -i $resY4m -o $resObu --qp 100 2>&1
            if ($LASTEXITCODE -ne 0) {
                Write-Fail ("residue-class " + $W + "x" + $H + " encode exit " + $LASTEXITCODE + ": " + ($resOut -join " "))
            }
            if (-not (Test-Path $resObu) -or (Get-Item $resObu).Length -eq 0) {
                Write-Fail ("residue-class " + $W + "x" + $H + " .obu output missing or empty")
            }
            $residueObus.Add($resObu)
        }
    }
}
Write-Output ("enc residue classes: " + $residueObus.Count + " files")

# Lossless proofs: 64x64 mono one frame and 64x64 4:2:0 two-frame all-intra.
$llMonoY4m = Join-Path $scratch 'll_mono64.y4m'
$llMono = New-Object System.Collections.Generic.List[byte]
$llMono.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 Cmono`nFRAME`n"))
for ($i = 0; $i -lt 64 * 64; $i++) { $llMono.Add([byte](($i * 3 + 7) -band 255)) }
[IO.File]::WriteAllBytes($llMonoY4m, $llMono.ToArray())
$llMonoObu = Join-Path $scratch 'll_mono64.obu'
$llMonoOut = & $CliPath -i $llMonoY4m -o $llMonoObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless mono encode exit " + $LASTEXITCODE + ": " + ($llMonoOut -join " "))
}
$rstMonoY4m = Join-Path $scratch 'rest_mono128.y4m'
$rstMono = New-Object System.Collections.Generic.List[byte]
$rstMono.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 Cmono`nFRAME`n"))
for ($r = 0; $r -lt 128; $r++) {
    for ($c = 0; $c -lt 128; $c++) {
        $rstMono.Add([byte](((($c * 37 + $r * 73) -bxor ($c * $r * 3) + 11) -band 255)))
    }
}
[IO.File]::WriteAllBytes($rstMonoY4m, $rstMono.ToArray())
$rstMonoObu = Join-Path $scratch 'rst_mono_128.obu'
$rstMonoOut = & $CliPath -i $rstMonoY4m -o $rstMonoObu --qp 100 --restoration --tiles 2x1 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("mono multi-tile restoration encode exit " + $LASTEXITCODE + ": " + ($rstMonoOut -join " "))
}
$fullMonoObu = Join-Path $scratch 'full_mono_128.obu'
$fullMonoOut = & $CliPath -i $rstMonoY4m -o $fullMonoObu --qp 100 --deblock --cdef --restoration --tiles 2x1 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("mono multi-tile full filter chain encode exit " + $LASTEXITCODE + ": " + ($fullMonoOut -join " "))
}

$ll2Y4m = Join-Path $scratch 'll_2f.y4m'
$ll2 = New-Object System.Collections.Generic.List[byte]
$ll2.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420`n"))
for ($f = 0; $f -lt 2; $f++) {
    $ll2.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $ll2.Add([byte](($c * 3 + $r * 5 + $f * 7) -band 255)) }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) { $ll2.Add([byte](($c * 7 + $r * 3 + $f * 5) -band 255)) }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) { $ll2.Add([byte](255 - (($c * 7 + $r * 3 + $f * 5) -band 255))) }
    }
}
[IO.File]::WriteAllBytes($ll2Y4m, $ll2.ToArray())
$ll2Obu = Join-Path $scratch 'll_2f.obu'
$ll2Out = & $CliPath -i $ll2Y4m -o $ll2Obu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless 2-frame encode exit " + $LASTEXITCODE + ": " + ($ll2Out -join " "))
}

$llPartY4m = Join-Path $scratch 'll_partial176x144.y4m'
$llPart = New-Object System.Collections.Generic.List[byte]
$llPart.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W176 H144 F30:1 Ip A1:1 C420`nFRAME`n"))
for ($r = 0; $r -lt 144; $r++) {
    for ($c = 0; $c -lt 176; $c++) { $llPart.Add([byte](($c * 3 + $r * 5 + 11) -band 255)) }
}
for ($r = 0; $r -lt 72; $r++) {
    for ($c = 0; $c -lt 88; $c++) { $llPart.Add([byte](($c * 7 + $r * 3 + 29) -band 255)) }
}
for ($r = 0; $r -lt 72; $r++) {
    for ($c = 0; $c -lt 88; $c++) { $llPart.Add([byte](255 - (($c * 7 + $r * 3 + 29) -band 255))) }
}
[IO.File]::WriteAllBytes($llPartY4m, $llPart.ToArray())
$llPartObu = Join-Path $scratch 'll_partial176x144.obu'
$llPartOut = & $CliPath -i $llPartY4m -o $llPartObu --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless partial-edge encode exit " + $LASTEXITCODE + ": " + ($llPartOut -join " "))
}
$y420PeCdefObu = Join-Path $scratch 'y420_pe_cdef_176x144.obu'
$y420PeCdefOut = & $CliPath -i $llPartY4m -o $y420PeCdefObu --qp 100 --cdef 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:0 partial-edge CDEF encode exit " + $LASTEXITCODE + ": " + ($y420PeCdefOut -join " "))
}
$y420PeRstObu = Join-Path $scratch 'y420_pe_restoration_176x144.obu'
$y420PeRstOut = & $CliPath -i $llPartY4m -o $y420PeRstObu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:0 partial-edge restoration encode exit " + $LASTEXITCODE + ": " + ($y420PeRstOut -join " "))
}
$y420PeMtObu = Join-Path $scratch 'y420_pe_tiles_176x144.obu'
  $y420PeMtOut = & $CliPath -i $llPartY4m -o $y420PeMtObu --qp 100 --deblock --cdef --restoration --tiles 2x2 2>&1
  if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:0 partial-edge multi-tile encode exit " + $LASTEXITCODE + ": " + ($y420PeMtOut -join " "))
  }

  # Lossless 8x8 partial-edge leaves: 72x64 4:2:0 (8 px right edge).
  $ll8Y4m = Join-Path $scratch 'll_8x8_72x64.y4m'
  $ll8 = New-Object System.Collections.Generic.List[byte]
  $ll8.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W72 H64 F30:1 Ip A1:1 C420`nFRAME`n"))
  for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 72; $c++) { $ll8.Add([byte](($c * 3 + $r * 5 + 11) -band 255)) }
  }
  for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 36; $c++) { $ll8.Add([byte](($c * 7 + $r * 3 + 29) -band 255)) }
  }
  for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 36; $c++) { $ll8.Add([byte](255 - (($c * 7 + $r * 3 + 29) -band 255))) }
  }
  [IO.File]::WriteAllBytes($ll8Y4m, $ll8.ToArray())
  $ll8Obu = Join-Path $scratch 'll_8x8_72x64.obu'
  $ll8Out = & $CliPath -i $ll8Y4m -o $ll8Obu --lossless 2>&1
  if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:0 lossless 8x8-leaf encode exit " + $LASTEXITCODE + ": " + ($ll8Out -join " "))
  }
  $y444Ll8Y4m = Join-Path $scratch 'y444_ll_8x8_72x64.y4m'
  $y444Ll8 = New-Object System.Collections.Generic.List[byte]
  $y444Ll8.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W72 H64 F30:1 Ip A1:1 C444`nFRAME`n"))
  for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 72; $c++) { $y444Ll8.Add([byte](($c * 5 + $r * 3 + 7) -band 255)) }
  }
  for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 72; $c++) { $y444Ll8.Add([byte](($c * 3 + $r * 7 + 29) -band 255)) }
  }
  for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 72; $c++) { $y444Ll8.Add([byte](255 - (($c * 3 + $r * 7 + 29) -band 255))) }
  }
  [IO.File]::WriteAllBytes($y444Ll8Y4m, $y444Ll8.ToArray())
  $y444Ll8Obu = Join-Path $scratch 'y444_ll_8x8_72x64.obu'
  $y444Ll8Out = & $CliPath -i $y444Ll8Y4m -o $y444Ll8Obu --lossless 2>&1
  if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 lossless 8x8-leaf encode exit " + $LASTEXITCODE + ": " + ($y444Ll8Out -join " "))
  }
  $y422Ll8Y4m = Join-Path $scratch 'y422_ll_8x8_72x64.y4m'
  $y422Ll8 = New-Object System.Collections.Generic.List[byte]
  $y422Ll8.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W72 H64 F30:1 Ip A1:1 C422`nFRAME`n"))
  for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 72; $c++) { $y422Ll8.Add([byte](($c * 5 + $r * 3 + 7) -band 255)) }
  }
  for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 36; $c++) { $y422Ll8.Add([byte](($c * 3 + $r * 7 + 29) -band 255)) }
  }
  for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 36; $c++) { $y422Ll8.Add([byte](255 - (($c * 3 + $r * 7 + 29) -band 255))) }
  }
  [IO.File]::WriteAllBytes($y422Ll8Y4m, $y422Ll8.ToArray())
  $y422Ll8Obu = Join-Path $scratch 'y422_ll_8x8_72x64.obu'
  $y422Ll8Out = & $CliPath -i $y422Ll8Y4m -o $y422Ll8Obu --lossless 2>&1
  if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 lossless 8x8-leaf encode exit " + $LASTEXITCODE + ": " + ($y422Ll8Out -join " "))
  }
  $l8Obu = Join-Path $scratch 'l8_8x8_72x64_full.obu'
  $l8Out = & $CliPath -i $ll8Y4m -o $l8Obu --qp 100 --deblock --cdef --restoration 2>&1
  if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:0 lossy 8x8-leaf full-chain encode exit " + $LASTEXITCODE + ": " + ($l8Out -join " "))
  }
  $y444L8Obu = Join-Path $scratch 'y444_l8_8x8_72x64_full.obu'
  $y444L8Out = & $CliPath -i $y444Ll8Y4m -o $y444L8Obu --qp 100 --deblock --cdef --restoration 2>&1
  if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:4:4 lossy 8x8-leaf full-chain encode exit " + $LASTEXITCODE + ": " + ($y444L8Out -join " "))
  }
  $y422L8Obu = Join-Path $scratch 'y422_l8_8x8_72x64_full.obu'
  $y422L8Out = & $CliPath -i $y422Ll8Y4m -o $y422L8Obu --qp 100 --deblock --cdef --restoration 2>&1
  if ($LASTEXITCODE -ne 0) {
    Write-Fail ("8-bit 4:2:2 lossy 8x8-leaf full-chain encode exit " + $LASTEXITCODE + ": " + ($y422L8Out -join " "))
  }
  Write-Output ("enc lossless: mono " + (Get-Item $llMonoObu).Length + " bytes, 2-frame " + (Get-Item $ll2Obu).Length + " bytes, partial 176x144 " + (Get-Item $llPartObu).Length + " bytes")

# Multi-tile all-intra multi-frame: 128x128 2 frames with 2x1 tiles.
$mtF0Y4m = Join-Path $scratch 'mt_f0_2f.y4m'
$mtF0 = New-Object System.Collections.Generic.List[byte]
$mtF0.AddRange([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420`n"))
for ($f = 0; $f -lt 2; $f++) {
    $mtF0.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
    for ($r = 0; $r -lt 128; $r++) {
        for ($c = 0; $c -lt 128; $c++) { $mtF0.Add([byte](($c * 3 + $r * 5 + $f * 7 + 11) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $mtF0.Add([byte](($c * 7 + $r * 3 + $f * 5 + 29) -band 255)) }
    }
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) { $mtF0.Add([byte](255 - (($c * 7 + $r * 3 + $f * 5 + 29) -band 255))) }
    }
}
[IO.File]::WriteAllBytes($mtF0Y4m, $mtF0.ToArray())
$mtF0Obu = Join-Path $scratch 'mt_f0_2f.obu'
$mtF0Out = & $CliPath -i $mtF0Y4m -o $mtF0Obu --tiles 2x1 --qp 100 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("multi-tile all-intra multi-frame encode exit " + $LASTEXITCODE + ": " + ($mtF0Out -join " "))
}
$rstF0Obu = Join-Path $scratch 'rst_f0_2f.obu'
$rstF0Out = & $CliPath -i $mtF0Y4m -o $rstF0Obu --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("restoration all-intra multi-frame encode exit " + $LASTEXITCODE + ": " + ($rstF0Out -join " "))
}
$rstMtF0Obu = Join-Path $scratch 'rst_mt_f0_2f.obu'
$rstMtF0Out = & $CliPath -i $mtF0Y4m -o $rstMtF0Obu --tiles 2x1 --qp 100 --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("multi-tile restoration all-intra multi-frame encode exit " + $LASTEXITCODE + ": " + ($rstMtF0Out -join " "))
}
$fullMtF0Obu = Join-Path $scratch 'full_mt_f0_2f.obu'
$fullMtF0Out = & $CliPath -i $mtF0Y4m -o $fullMtF0Obu --tiles 2x1 --qp 100 --deblock --cdef --restoration 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("multi-tile full filter chain all-intra multi-frame encode exit " + $LASTEXITCODE + ": " + ($fullMtF0Out -join " "))
}
$llMtF0Obu = Join-Path $scratch 'll_mt_f0_2f.obu'
$llMtF0Out = & $CliPath -i $mtF0Y4m -o $llMtF0Obu --tiles 2x1 --lossless 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Fail ("lossless multi-tile all-intra encode exit " + $LASTEXITCODE + ": " + ($llMtF0Out -join " "))
}
Write-Output ("enc multi-tile all-intra: " + (Get-Item $mtF0Obu).Length + " bytes")

# ---- fixture identity (shared by both modes) -------------------------------
$magic = [IO.File]::ReadAllBytes($ivfPath)[0..3]
$magicText = [Text.Encoding]::ASCII.GetString($magic)
if ($magicText -ne 'DKIF') { Write-Fail (".ivf header magic is [" + $magicText + "], want DKIF") }
Write-Output ("ivf magic: DKIF (32-byte IVF stream header)")

# ---- self-test stop --------------------------------------------------------
if ($SelfTest) {
    Write-Output 'selftest: harness OK (fixture, encode, .obu/.ivf present, DKIF magic)'
    Remove-Item -Recurse -Force $scratch -ErrorAction SilentlyContinue
    exit 0
}

# ---- ffmpeg decode (acceptance) --------------------------------------------
$ffmpeg = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source
if (-not $ffmpeg) {
    Write-Output 'SKIP: ffmpeg not on PATH (acceptance line NOT executed)'
    Remove-Item -Recurse -Force $scratch -ErrorAction SilentlyContinue
    exit 0
}
Write-Output ("ffmpeg: " + $ffmpeg)
foreach ($f in @(@($obuPath, $ivfPath, $ldpObu, $ldp0Obu, $ldpBigObu, $ldpBig0Obu, $ldpBig0FullObu, $ldpBigRestObu, $ldpBigFullObu, $ldpMonoObu, $ldpMonoFullObu, $ldpMono0Obu, $ldpNpObu, $ldp444Obu, $ldp422Obu, $ldp444LossyObu, $ldp422LossyObu, $ldp444p10LlObu, $ldp444p10LossyObu, $ldp422p10LlObu, $ldp422p10LossyObu, $ldp444p12LlObu, $ldp444p12LossyObu, $ldp422p12LlObu, $ldp422p12LossyObu, $ldp420p12LlObu, $ldp420p12LossyObu, $mono12LlObu, $mono12FullObu, $ldpMono12LlObu, $ldpMono12LossyObu, $k420LlObu, $k420LossyObu, $k420FullObu, $k12LlObu, $k12LossyObu, $k12DbObu, $k12CdefObu, $k12RstObu, $k12FullObu, $k12bLlObu, $k12bLossyObu, $k12bDbObu, $k12bCdefObu, $k12bRstObu, $k12bFullObu, $mtF0Obu, $rstF0Obu, $rstMtF0Obu, $rstMonoObu, $fullMonoObu, $fullMtF0Obu, $llMtF0Obu, $y444Obu, $y444LossyObu, $y444MtLlObu, $y444MtLossyObu, $y444DbObu, $y444CdefObu, $y444FullObu, $y444RstObu, $y444RstFullObu, $y444PeLlObu, $y444PeLossyObu, $y444PeDbObu, $y444PeCdefObu, $y444PeRstObu, $y444PeMtObu, $y444p10PeLlObu, $y444p10PeLossyObu, $y444p10PeDbObu, $y444p10PeCdefObu, $y444p10PeRstObu, $y444p10PeMtObu, $y422LlObu, $y422MtLlObu, $y422LossyObu, $y422MtLossyObu, $y422DbObu, $y422CdefObu, $y422RstObu, $y422FiltObu, $y422PeLlObu, $y422PeLossyObu, $y422PeFiltObu, $y422PeRstObu, $y422PeMtObu, $y422p10LlObu, $y422p10MtLlObu, $y422p10LossyObu, $y422p10MtLossyObu, $y422p10DbObu, $y422p10CdefObu, $y422p10RstObu, $y422p10FiltObu, $y422p10PeLlObu, $y422p10PeLossyObu, $y422p10PeFiltObu, $y422p10PeRstObu, $y422p10PeMtObu, $y444p10LlObu, $y444p10LossyObu, $y444p10MtLlObu, $y444p10MtLossyObu, $y444p10DbObu, $y444p10CdefObu, $y444p10FullObu, $y444p10RstObu, $y444p10RstFullObu, $tenObu, $tenTilesObu, $tenTilesRestObu, $tenTilesFullObu, $tenTilesLosslessObu, $tenLdpObu, $tenLdpLlObu, $tenLdp128Obu, $tenLdp128RestObu, $tenLdp128FullObu, $tenLdp128LlFullObu, $tenLlObu, $tenMonoLlObu, $llMonoObu, $ll2Obu, $llPartObu, $ll8Obu, $y444Ll8Obu, $y422Ll8Obu, $l8Obu, $y444L8Obu, $y422L8Obu, $y420PeCdefObu, $y420PeRstObu, $y420PeMtObu) + $tenExtraObus.ToArray() + $residueObus.ToArray())) {
    $name = [IO.Path]::GetFileName($f)
    $ffOut = & $ffmpeg -hide_banner -loglevel error -y -i $f -f null - 2>&1
    if ($LASTEXITCODE -ne 0) {
        Write-Output ("FAIL: ffmpeg decode of " + $name + " exit " + $LASTEXITCODE)
        Write-Output ($ffOut | Out-String)
        exit 3
    }
    Write-Output ("PASS: ffmpeg decoded " + $name + " (exit 0)")
}
Remove-Item -Recurse -Force $scratch -ErrorAction SilentlyContinue
exit 0
