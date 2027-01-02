# P4-11: the conformance matrix generator.
#
# Runs the decode-verification evidence for the P4 surface and writes a
# markdown matrix (default docs/conformance_matrix_2026-12-18.md):
#   Section A - self-test on the 29 committed artifacts (9 keyframes + 12
#     inter + the P4-6 F0 4-frame all-intra stream + the P4-6 F1 4-frame
#     low-delay P stream + the P4-4 128x128 2-tile-column and 256x128 2x2
#     multi-tile keyframes + the P4-9 64x64, 128x128 and 2-frame all-intra
#     lossless keyframes + the P4-10a 128x128 10-bit keyframe):
#     libdav1d content-1:1 via
#     tools/verify_decode4.ps1 (exit 0 +
#     CONTENT 1:1 checks), libaom-av1 null-decode exit 0, aomdec optional
#     (SKIP when absent);
#   Section B - streams produced by the P4-8 CLI (64x64 q100 4:2:0 keyframe
#     .obu and .ivf; 64x64 q100 mono .obu; P4-2 1280x720 SPS level 4.0 with a
#     64x64 coded frame; the P4-12b --bitrate 320x240 one-pass CBR keyframe;
#     the P4-12c F0-1 --bitrate 4-frame all-intra; the P5 CDEF-1b --cdef 128x128) plus a synthetic IVF wrapper around the committed
#     color32 artifact and the committed multi-frame / P4-2 / P4-3 grid
#     artifacts (incl. the P4-4 multi-tile, P4-9 lossless and P4-10a 10-bit
#     CLI/artifact rows)
#     with committed
#     recon raws, verified with tools/verify_stream.ps1
#     (decoded == encoder recon per frame/plane, libdav1d + libaom-av1);
#   Section C - harness self-test (known-bad inputs must fail):
#     a truncated stream rejected by decode, and a wrong recon raw rejected
#     with a content mismatch.
#
# Usage: pwsh tools/conformance_matrix.ps1 [-OutFile path] [-NoWrite]
#        [-ScratchDir path]
# Exit: 0 = every row PASS and self-test PASS; 1 = at least one FAIL;
#       2 = ffmpeg missing (SKIP:); 3 = CLI executable missing (Section B
#       skipped as SKIP rows, Section A still runs).
param(
    [string]$OutFile = '',
    [string]$ScratchDir = '',
    [switch]$NoWrite
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$goldens = Join-Path $repo 'src\l8_bitstream\tests\goldens'
if ([string]::IsNullOrEmpty($OutFile)) { $OutFile = Join-Path $repo 'docs\conformance_matrix_2026-12-18.md' }
if ([string]::IsNullOrEmpty($ScratchDir)) { $ScratchDir = Join-Path $repo 'build\verify_tmp\matrix' }
New-Item -ItemType Directory -Force -Path $ScratchDir | Out-Null
$psExe = (Get-Command pwsh -ErrorAction SilentlyContinue).Source
if (-not $psExe) { $psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source }
$ffmpeg = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source
if (-not $ffmpeg) { Write-Output 'SKIP: ffmpeg not on PATH'; exit 2 }
$ffVersion = (& $ffmpeg -version 2>&1 | Select-Object -First 1)
$aomdec = (Get-Command aomdec -ErrorAction SilentlyContinue).Source
$verifyStream = Join-Path $repo 'tools\verify_stream.ps1'
$verifyDecode4 = Join-Path $repo 'tools\verify_decode4.ps1'
$cli = Join-Path $repo 'build\tools\cli\Release\av1_gpu_cli.exe'
$haveCli = Test-Path $cli

$script:pass = 0
$script:fail = 0
$script:skip = 0
$rows = New-Object System.Collections.ArrayList

function Add-Row([string]$id, [string]$cell, [string]$what, [string]$artifact, [string]$bytes,
                 [string]$frames, [string]$checks, [string]$verdict) {
    [void]$rows.Add(("| " + $id + " | " + $cell + " | " + $what + " | " + $artifact + " | " + $bytes + " | " + $frames + " | " + $checks + " | " + $verdict + " |"))
    if ($verdict -eq 'PASS') { $script:pass++ }
    elseif ($verdict -eq 'SKIP') { $script:skip++ }
    else { $script:fail++ }
}

function Cli-Check([string]$id, [string]$cell, [string]$what, [string]$streamPath, [int]$frames,
                   [string]$chroma, [string]$reconPath, [string]$extraCheck) {
    Cli-CheckWH $id $cell $what $streamPath 64 64 $frames $chroma $reconPath $extraCheck $true
}

function Cli-CheckWH([string]$id, [string]$cell, [string]$what, [string]$streamPath, [int]$width,
                     [int]$height, [int]$frames, [string]$chroma, [string]$reconPath,
                     [string]$extraCheck, [bool]$requireCli, [int]$bitDepth = 8) {
    if ($requireCli -and -not $haveCli) {
        Add-Row $id $cell $what ([IO.Path]::GetFileName($streamPath)) '-' $frames 'CLI missing (build av1_gpu_cli)' 'SKIP'
        return
    }
    if (-not (Test-Path $streamPath)) {
        Add-Row $id $cell $what ([IO.Path]::GetFileName($streamPath)) '-' $frames 'stream not produced' 'FAIL'
        return
    }
    $out = & $psExe -NoProfile -File $verifyStream -Stream $streamPath -Width $width -Height $height -Frames $frames -BitDepth $bitDepth -Chroma $chroma -ReconRaw $reconPath -Decoders libdav1d,libaom 2>&1 | Out-String
    $code = $LASTEXITCODE
    $lines = @(($out -split "`r?`n") | Where-Object { $_ -match '^PASS:|^FAIL:' })
    $checks = ($lines -join '; ')
    if (-not [string]::IsNullOrEmpty($extraCheck)) { $checks = $checks + '; ' + $extraCheck }
    $verdict = 'PASS'
    if ($code -ne 0) { $verdict = 'FAIL' }
    $size = (Get-Item $streamPath).Length
    Add-Row $id $cell $what ([IO.Path]::GetFileName($streamPath)) ([string]$size) ([string]$frames) $checks $verdict
}

# ===========================================================================
# Section A: the 29 committed artifacts (self-test).
# ===========================================================================
$artifacts = @(
    @{ Name = 'structural_keyframe.obu'; Args = @('-Geometry', '32'); Frames = 1 },
    @{ Name = 'structural_keyframe_d4.obu'; Args = @('-Geometry', '4'); Frames = 1 },
    @{ Name = 'structural_keyframe_d8.obu'; Args = @('-Geometry', '8'); Frames = 1 },
    @{ Name = 'structural_keyframe_d16.obu'; Args = @('-Geometry', '16'); Frames = 1 },
    @{ Name = 'structural_keyframe_d64.obu'; Args = @('-Geometry', '64'); Frames = 1 },
    @{ Name = 'structural_keyframe_color4.obu'; Args = @('-Color', '4'); Frames = 1 },
    @{ Name = 'structural_keyframe_color8.obu'; Args = @('-Color', '8'); Frames = 1 },
    @{ Name = 'structural_keyframe_color16.obu'; Args = @('-Color', '16'); Frames = 1 },
    @{ Name = 'structural_keyframe_color32.obu'; Args = @('-Color', '32'); Frames = 1 },
    @{ Name = 'structural_inter_64.obu'; Args = @('-Inter', '64'); Frames = 2 },
    @{ Name = 'structural_inter_64_g32.obu'; Args = @('-Inter2', '64'); Frames = 2 },
    @{ Name = 'structural_inter_search64.obu'; Args = @('-InterSearch', '64'); Frames = 2 },
    @{ Name = 'structural_inter_search64_g32.obu'; Args = @('-InterSearch2', '64'); Frames = 2 },
    @{ Name = 'structural_inter_search64_compound.obu'; Args = @('-InterSearchC', '64'); Frames = 3 },
    @{ Name = 'structural_inter_search64_masked.obu'; Args = @('-InterSearchM', '64'); Frames = 3 },
    @{ Name = 'structural_inter_search64_obmc.obu'; Args = @('-InterSearchO', '64'); Frames = 2 },
    @{ Name = 'structural_inter_search64_warped.obu'; Args = @('-InterSearchW', '64'); Frames = 2 },
    @{ Name = 'structural_inter_search64_gm.obu'; Args = @('-InterSearchG', '64'); Frames = 2 },
    @{ Name = 'structural_inter_search64_gm_rot.obu'; Args = @('-InterSearchG2', '64'); Frames = 2 },
    @{ Name = 'structural_inter_search64_ifs.obu'; Args = @('-InterSearchF', '64'); Frames = 2 },
    @{ Name = 'structural_inter_search64_interintra.obu'; Args = @('-InterSearchII', '64'); Frames = 2 },
    @{ Name = 'structural_f0_4frame.obu'; Args = @('-F0AllIntra', '64'); Frames = 4 },
    @{ Name = 'structural_f1_4frame.obu'; Args = @('-F1LowDelay', '64'); Frames = 4 },
    @{ Name = 'structural_keyframe_128x128_tiles2.obu'; Args = @('-Tiles2', '64'); Frames = 1 },
    @{ Name = 'structural_keyframe_256x128_tiles4.obu'; Args = @('-Tiles4', '64'); Frames = 1 },
    @{ Name = 'structural_keyframe_lossless_64.obu'; Args = @('-Lossless64', '64'); Frames = 1 },
    @{ Name = 'structural_keyframe_lossless_128.obu'; Args = @('-Lossless128', '128'); Frames = 1 },
    @{ Name = 'structural_f0_lossless_2frame.obu'; Args = @('-LosslessF0', '64'); Frames = 2 },
    @{ Name = 'structural_keyframe_10bit_128.obu'; Args = @('-TenBit128', '128'); Frames = 1 }
)
$a = 0
foreach ($art in $artifacts) {
    $a++
    $id = ('A-{0:d2}' -f $a)
    $path = Join-Path $goldens $art.Name
    $size = (Get-Item $path).Length
    $modeStr = ($art.Args -join ' ')
    $modeArgs = $art.Args
    $d4out = & $psExe -NoProfile -File $verifyDecode4 @modeArgs 2>&1 | Out-String
    $d4exit = $LASTEXITCODE
    $contentCount = ([regex]::Matches($d4out, 'CONTENT 1:1')).Count
    $dav = 'verify_decode4 ' + $modeStr + ' exit ' + $d4exit + ' (' + $contentCount + ' CONTENT 1:1 checks)'
    & $ffmpeg -hide_banner -loglevel error -y -c:v libaom-av1 -i $path -f null - 2>$null
    $aomExit = $LASTEXITCODE
    $aomTxt = 'libaom-av1 null decode exit ' + $aomExit
    $aomOk = ($aomExit -eq 0)
    $aomdecTxt = 'aomdec: SKIP (absent)'
    $aomdecOk = $true
    if ($aomdec) {
        $outY4m = Join-Path $ScratchDir ($art.Name + '.y4m')
        if (Test-Path $outY4m) { Remove-Item -Force $outY4m }
        & $aomdec --summary -o $outY4m $path 2>$null | Out-Null
        $adExit = $LASTEXITCODE
        $aomdecTxt = 'aomdec --summary exit ' + $adExit
        $aomdecOk = ($adExit -eq 0)
    }
    $verdict = 'PASS'
    if ($d4exit -ne 0 -or -not $aomOk -or -not $aomdecOk) { $verdict = 'FAIL' }
    $checks = $dav + '; ' + $aomTxt + '; ' + $aomdecTxt
    Add-Row $id $art.Name ('committed artifact (' + $modeStr + ')') $art.Name ([string]$size) ([string]$art.Frames) $checks $verdict
}

# ===========================================================================
# Section B: CLI streams + synthetic IVF + committed multi-frame self-tests.
# ===========================================================================
# Fixtures: the CS4 64x64 4:2:0 fixture (the color keyframe artifacts' source)
# and the FS5b 64x64 mono fixture (the d64 artifact's source).
$cs4Y = New-Object byte[] 4096
$cs4U = New-Object byte[] 1024
$cs4V = New-Object byte[] 1024
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        if ($r -lt 32) { $cs4Y[$r * 64 + $c] = [byte](($c + $r + 1) -band 0xff) } else { $cs4Y[$r * 64 + $c] = 0 }
    }
}
for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        if ($r -lt 16) { $cs4U[$r * 32 + $c] = [byte]((2 * ($c + $r + 2)) -band 0xff) } else { $cs4U[$r * 32 + $c] = 0 }
        $cs4V[$r * 32 + $c] = [byte](255 - $cs4U[$r * 32 + $c])
    }
}
$d64Y = New-Object byte[] 4096
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        if ($r -lt 32) { $d64Y[$r * 64 + $c] = [byte]((4 * ($c + $r + 1)) -band 0xff) } else { $d64Y[$r * 64 + $c] = 0 }
    }
}
$hdr420 = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420`nFRAME`n")
$cs4y4m = Join-Path $ScratchDir 'cs4_420.y4m'
$tmp = New-Object byte[] ($hdr420.Length + $cs4Y.Length + $cs4U.Length + $cs4V.Length)
[Array]::Copy($hdr420, 0, $tmp, 0, $hdr420.Length)
[Array]::Copy($cs4Y, 0, $tmp, $hdr420.Length, $cs4Y.Length)
[Array]::Copy($cs4U, 0, $tmp, $hdr420.Length + $cs4Y.Length, $cs4U.Length)
[Array]::Copy($cs4V, 0, $tmp, $hdr420.Length + $cs4Y.Length + $cs4U.Length, $cs4V.Length)
[IO.File]::WriteAllBytes($cs4y4m, $tmp)
$hdrMono = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 Cmono`nFRAME`n")
$d64y4m = Join-Path $ScratchDir 'd64_mono.y4m'
$tmp = New-Object byte[] ($hdrMono.Length + $d64Y.Length)
[Array]::Copy($hdrMono, 0, $tmp, 0, $hdrMono.Length)
[Array]::Copy($d64Y, 0, $tmp, $hdrMono.Length, $d64Y.Length)
[IO.File]::WriteAllBytes($d64y4m, $tmp)

# P4-6 F0 fixture: 4 deterministic CS4-derived 64x64 4:2:0 frames (the same
# formula as l19_encoder::f0FourFrameSources / tools/cli/tests/test_cli.cpp):
# frame 0 = CS4 base; frame 1 = down 4 luma rows / 2 chroma rows; frame 2 =
# right 4 luma cols / 2 chroma cols; frame 3 = down+right.
$f0Hdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420`n")
$f0ShiftX = @(0, 0, 4, 4)
$f0ShiftY = @(0, 4, 0, 4)
$f0y4m = Join-Path $ScratchDir 'f0_4.y4m'
$f0Bytes = New-Object System.Collections.Generic.List[byte]
$f0Bytes.AddRange($f0Hdr)
$f0FrameMarker = [Text.Encoding]::ASCII.GetBytes("FRAME`n")
for ($f = 0; $f -lt 4; $f++) {
    $f0Bytes.AddRange($f0FrameMarker)
    $sx = [int]($f0ShiftX[$f] / 2)
    $sy = [int]($f0ShiftY[$f] / 2)
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            if ($r -ge $f0ShiftY[$f]) { $sr = $r - $f0ShiftY[$f] } else { $sr = 0 }
            if ($c -ge $f0ShiftX[$f]) { $sc = $c - $f0ShiftX[$f] } else { $sc = 0 }
            if ($sr -lt 32) { $v = ($sc + $sr + 1) -band 0xff } else { $v = 0 }
            $f0Bytes.Add([byte]$v)
        }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            if ($r -ge $sy) { $sr = $r - $sy } else { $sr = 0 }
            if ($c -ge $sx) { $sc = $c - $sx } else { $sc = 0 }
            if ($sr -lt 16) { $u = (2 * ($sc + $sr + 2)) -band 0xff } else { $u = 0 }
            $f0Bytes.Add([byte]$u)
        }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            if ($r -ge $sy) { $sr = $r - $sy } else { $sr = 0 }
            if ($c -ge $sx) { $sc = $c - $sx } else { $sc = 0 }
            if ($sr -lt 16) { $u = (2 * ($sc + $sr + 2)) -band 0xff } else { $u = 0 }
            $f0Bytes.Add([byte](255 - $u))
        }
    }
}
[IO.File]::WriteAllBytes($f0y4m, $f0Bytes.ToArray())

$b = 0
# B: CLI 64x64 4:2:0 q100 .obu
$b++
$obu420 = Join-Path $ScratchDir 'cs4_420.obu'
$recon420 = Join-Path $ScratchDir 'cs4_420_recon.raw'
if ($haveCli) { & $cli -i $cs4y4m -o $obu420 --qp 100 --recon $recon420 2>&1 | Out-Null }
$same420 = 'artifact-identical: no'
if ($haveCli -and (Test-Path $obu420)) {
    $ga = [IO.File]::ReadAllBytes($obu420)
    $gb = [IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_color32.obu'))
    if ($ga.Length -eq $gb.Length) {
        $eq = $true
        for ($i = 0; $i -lt $ga.Length; $i++) { if ($ga[$i] -ne $gb[$i]) { $eq = $false; break } }
        if ($eq) { $same420 = 'artifact-identical: structural_keyframe_color32.obu' }
    }
}
Cli-Check ('B-{0:d2}' -f $b) 'cli_64x64_420_q100_obu' 'av1_gpu_cli -i cs4_420.y4m -o cs4_420.obu --qp 100 --recon cs4_420_recon.raw' $obu420 1 '420' $recon420 $same420

# B: CLI 64x64 4:2:0 q100 .ivf
$b++
$ivf420 = Join-Path $ScratchDir 'cs4_420.ivf'
$recon420i = Join-Path $ScratchDir 'cs4_420_ivf_recon.raw'
if ($haveCli) { & $cli -i $cs4y4m -o $ivf420 --qp 100 --recon $recon420i 2>&1 | Out-Null }
$ivfNote = 'container: no'
if ($haveCli -and (Test-Path $ivf420) -and (Test-Path $obu420)) {
    $ivfb = [IO.File]::ReadAllBytes($ivf420)
    $ob = [IO.File]::ReadAllBytes($obu420)
    if ($ivfb.Length -eq (32 + 12 + $ob.Length)) { $ivfNote = 'container: 32+12+TU bytes' }
}
Cli-Check ('B-{0:d2}' -f $b) 'cli_64x64_420_q100_ivf' 'av1_gpu_cli -i cs4_420.y4m -o cs4_420.ivf --qp 100 --recon cs4_420_ivf_recon.raw' $ivf420 1 '420' $recon420i $ivfNote

# B: CLI 64x64 mono q100 .obu
$b++
$obuMono = Join-Path $ScratchDir 'd64_mono.obu'
$reconMono = Join-Path $ScratchDir 'd64_mono_recon.raw'
if ($haveCli) { & $cli -i $d64y4m -o $obuMono --qp 100 --recon $reconMono 2>&1 | Out-Null }
$sameMono = 'artifact-identical: no'
if ($haveCli -and (Test-Path $obuMono)) {
    $ga = [IO.File]::ReadAllBytes($obuMono)
    $gb = [IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_d64.obu'))
    if ($ga.Length -eq $gb.Length) {
        $eq = $true
        for ($i = 0; $i -lt $ga.Length; $i++) { if ($ga[$i] -ne $gb[$i]) { $eq = $false; break } }
        if ($eq) { $sameMono = 'artifact-identical: structural_keyframe_d64.obu' }
    }
}
Cli-Check ('B-{0:d2}' -f $b) 'cli_64x64_mono_q100_obu' 'av1_gpu_cli -i d64_mono.y4m -o d64_mono.obu --qp 100 --recon d64_mono_recon.raw' $obuMono 1 'mono' $reconMono $sameMono

# B: P4-6 F0 multi-frame all-intra CLI (4-frame y4m -> gop_size=0 stream):
# .obu == committed structural_f0_4frame.obu, 4 TUs (TD + SPS + OBU_FRAME per
# KEY_FRAME), --recon == committed f0_4frame_recon.raw (4 x 6,144 B).
$b++
$f0obu = Join-Path $ScratchDir 'f0_4.obu'
$f0recon = Join-Path $ScratchDir 'f0_4_recon.raw'
if ($haveCli) { & $cli -i $f0y4m -o $f0obu --qp 100 --recon $f0recon 2>&1 | Out-Null }
$sameF0 = 'artifact-identical: no'
if ($haveCli -and (Test-Path $f0obu)) {
    $ga = [IO.File]::ReadAllBytes($f0obu)
    $gb = [IO.File]::ReadAllBytes((Join-Path $goldens 'structural_f0_4frame.obu'))
    if ($ga.Length -eq $gb.Length) {
        $eq = $true
        for ($i = 0; $i -lt $ga.Length; $i++) { if ($ga[$i] -ne $gb[$i]) { $eq = $false; break } }
        if ($eq) { $sameF0 = 'artifact-identical: structural_f0_4frame.obu' }
    }
}
Cli-Check ('B-{0:d2}' -f $b) 'cli_f0_4frame_obu' 'av1_gpu_cli -i f0_4.y4m -o f0_4.obu --qp 100 --recon f0_4_recon.raw (4-frame all-intra, gop_size=0)' $f0obu 4 '420' $f0recon ($sameF0 + '; 4 TUs TD+SPS+OBU_FRAME per KEY_FRAME; RPS refresh_frame_mask 0xFF, primary_ref NONE, fresh default CDFs per frame; still_picture=0')

# B: the same multi-frame CLI stream in IVF: 32-byte stream header with
# frameCount 4 + 4 x (12-byte frame header + TU) = 32 + 48 + 658 B.
$b++
$f0ivf = Join-Path $ScratchDir 'f0_4.ivf'
$f0ivfRecon = Join-Path $ScratchDir 'f0_4_ivf_recon.raw'
if ($haveCli) { & $cli -i $f0y4m -o $f0ivf --qp 100 --recon $f0ivfRecon 2>&1 | Out-Null }
$f0ivfNote = 'container: no'
if ($haveCli -and (Test-Path $f0ivf) -and (Test-Path $f0obu)) {
    $ivfb = [IO.File]::ReadAllBytes($f0ivf)
    $ob = [IO.File]::ReadAllBytes($f0obu)
    if ($ivfb.Length -eq (32 + 4 * 12 + $ob.Length)) { $f0ivfNote = 'container: 32 + 4x12 + 4 TUs; frameCount 4' }
}
Cli-Check ('B-{0:d2}' -f $b) 'cli_f0_4frame_ivf' 'av1_gpu_cli -i f0_4.y4m -o f0_4.ivf --qp 100 --recon f0_4_ivf_recon.raw (4-frame all-intra, gop_size=0)' $f0ivf 4 '420' $f0ivfRecon $f0ivfNote

# B: P4-6 F1 multi-frame low-delay P CLI (4-frame y4m + --gop 4 -> gop_size=4
# stream): .obu == committed structural_f1_4frame.obu (TU 0 keyframe TD + SPS +
# OBU_FRAME; TUs 1..3 inter TD + OBU_FRAME, primary_ref 0 +
# refresh_frame_context BACKWARD + carried CDFs; LD-CQP refresh masks
# 0x02/0x04/0x01), --recon == committed f1_4frame_recon.raw (4 x 6,144 B).
$b++
$f1obu = Join-Path $ScratchDir 'f1_4.obu'
$f1recon = Join-Path $ScratchDir 'f1_4_recon.raw'
if ($haveCli) { & $cli -i $f0y4m -o $f1obu --qp 100 --gop 4 --recon $f1recon 2>&1 | Out-Null }
$sameF1 = 'artifact-identical: no'
if ($haveCli -and (Test-Path $f1obu)) {
    $ga = [IO.File]::ReadAllBytes($f1obu)
    $gb = [IO.File]::ReadAllBytes((Join-Path $goldens 'structural_f1_4frame.obu'))
    if ($ga.Length -eq $gb.Length) {
        $eq = $true
        for ($i = 0; $i -lt $ga.Length; $i++) { if ($ga[$i] -ne $gb[$i]) { $eq = $false; break } }
        if ($eq) { $sameF1 = 'artifact-identical: structural_f1_4frame.obu' }
    }
}
Cli-Check ('B-{0:d2}' -f $b) 'cli_f1_4frame_obu' 'av1_gpu_cli -i f0_4.y4m -o f1_4.obu --qp 100 --gop 4 --recon f1_4_recon.raw (4-frame low-delay P, gop_size=4)' $f1obu 4 '420' $f1recon ($sameF1 + '; TU0 TD+SPS+OBU_FRAME keyframe refresh 0xFF primary_ref NONE; TU1..3 TD+OBU_FRAME inter single-ref LAST primary_ref 0 refresh_frame_context BACKWARD carried CDFs; RPS refresh 0x02/0x04/0x01; still_picture=0')

# B: the same F1 low-delay P stream in IVF: 32 + 4x12 + 268 = 348 B.
$b++
$f1ivf = Join-Path $ScratchDir 'f1_4.ivf'
$f1ivfRecon = Join-Path $ScratchDir 'f1_4_ivf_recon.raw'
if ($haveCli) { & $cli -i $f0y4m -o $f1ivf --qp 100 --gop 4 --recon $f1ivfRecon 2>&1 | Out-Null }
$f1ivfNote = 'container: no'
if ($haveCli -and (Test-Path $f1ivf) -and (Test-Path $f1obu)) {
    $ivfb = [IO.File]::ReadAllBytes($f1ivf)
    $ob = [IO.File]::ReadAllBytes($f1obu)
    if ($ivfb.Length -eq (32 + 4 * 12 + $ob.Length)) { $f1ivfNote = 'container: 32 + 4x12 + 4 TUs; frameCount 4' }
}
Cli-Check ('B-{0:d2}' -f $b) 'cli_f1_4frame_ivf' 'av1_gpu_cli -i f0_4.y4m -o f1_4.ivf --qp 100 --gop 4 --recon f1_4_ivf_recon.raw (4-frame low-delay P, gop_size=4)' $f1ivf 4 '420' $f1ivfRecon $f1ivfNote

# B: synthetic IVF around the committed color32 artifact (independent of the CLI)
$b++
$ifsRaw = [IO.File]::ReadAllBytes((Join-Path $goldens 'inter_search64_ifs_recon.raw'))
$synthRecon = Join-Path $ScratchDir 'synth_color32_recon.raw'
$sr = New-Object byte[] 6144
[Array]::Copy($ifsRaw, 0, $sr, 0, 6144)
[IO.File]::WriteAllBytes($synthRecon, $sr)
$color32 = [IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_color32.obu'))
$synthIvf = Join-Path $ScratchDir 'synth_color32.ivf'
$ivfAll = New-Object byte[] (32 + 12 + $color32.Length)
$magic = [Text.Encoding]::ASCII.GetBytes('DKIF')
[Array]::Copy($magic, 0, $ivfAll, 0, 4)
$ivfAll[6] = 32; $ivfAll[8] = 0x41; $ivfAll[9] = 0x56; $ivfAll[10] = 0x30; $ivfAll[11] = 0x31
$ivfAll[12] = 64; $ivfAll[14] = 64; $ivfAll[16] = 30; $ivfAll[20] = 1; $ivfAll[24] = 1
$ivfAll[32] = [byte]($color32.Length -band 0xff); $ivfAll[33] = [byte](($color32.Length -shr 8) -band 0xff)
[Array]::Copy($color32, 0, $ivfAll, 44, $color32.Length)
[IO.File]::WriteAllBytes($synthIvf, $ivfAll)
Cli-Check ('B-{0:d2}' -f $b) 'synth_ivf_color32' 'synthetic IVF: DKIF/AV01 header + 12-byte frame header + structural_keyframe_color32.obu' $synthIvf 1 '420' $synthRecon 'recon: first 6144 B of inter_search64_ifs_recon.raw'

# B: committed multi-frame artifacts against their committed full recon raws
$b++
Cli-Check ('B-{0:d2}' -f $b) 'artifact_F1_ifs' 'committed artifact F1 (2-frame 4:2:0) vs committed IFS recon raw' (Join-Path $goldens 'structural_inter_search64_ifs.obu') 2 '420' (Join-Path $goldens 'inter_search64_ifs_recon.raw') 'recon: committed inter_search64_ifs_recon.raw'
$b++
Cli-Check ('B-{0:d2}' -f $b) 'artifact_F2_interintra' 'committed artifact F2 (2-frame 4:2:0) vs committed inter-intra recon raw' (Join-Path $goldens 'structural_inter_search64_interintra.obu') 2 '420' (Join-Path $goldens 'inter_search64_interintra_recon.raw') 'recon: committed inter_search64_interintra_recon.raw'

# B: P4-2 1280x720 SPS with level 4.0 (explicit --level 40; the coded frame
# stays the 64x64 y4m frame via frame_size_override_flag = 1).
$b++
$sps720 = Join-Path $ScratchDir 'sps720p.obu'
$sps720Recon = Join-Path $ScratchDir 'sps720p_recon.raw'
if ($haveCli) { & $cli -i $cs4y4m -o $sps720 --qp 100 --sps-max 1280x720 --level 40 --recon $sps720Recon 2>&1 | Out-Null }
$sameSps720 = 'artifact-identical: no'
if ($haveCli -and (Test-Path $sps720)) {
    $ga = [IO.File]::ReadAllBytes($sps720)
    $gb = [IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_sps720p.obu'))
    if ($ga.Length -eq $gb.Length) {
        $eq = $true
        for ($i = 0; $i -lt $ga.Length; $i++) { if ($ga[$i] -ne $gb[$i]) { $eq = $false; break } }
        if ($eq) { $sameSps720 = 'artifact-identical: structural_keyframe_sps720p.obu' }
    }
}
$spsLevel = '?'
if ($haveCli -and (Test-Path $sps720)) {
    $spsLevel = (& ffprobe -v error -select_streams v:0 -show_entries stream=level -of default=noprint_wrappers=1:nokey=1 $sps720 2>$null | Out-String).Trim()
}
Cli-Check ('B-{0:d2}' -f $b) 'cli_kf_sps720p_level40' 'av1_gpu_cli -i cs4_420.y4m -o sps720p.obu --qp 100 --sps-max 1280x720 --level 40 --recon sps720p_recon.raw' $sps720 1 '420' $sps720Recon ($sameSps720 + '; SPS max 1280x720; ffprobe level=' + $spsLevel + ' (8 = AV1 level 4.0); coded frame 64x64')

# B: the committed 1280x720-SPS artifact against the committed CS4 F0 recon.
$b++
Cli-Check ('B-{0:d2}' -f $b) 'artifact_sps720p_level40' 'committed artifact structural_keyframe_sps720p.obu (1280x720 SPS, level 4.0, 64x64 frame) vs committed CS4 F0 recon' (Join-Path $goldens 'structural_keyframe_sps720p.obu') 1 '420' $synthRecon 'recon: first 6144 B of inter_search64_ifs_recon.raw; SPS max 1280x720'

# B: P4-3 generic all-NONE keyframe grid artifacts (multi-SB; 176x168 has
# partial right/bottom edge SBs with >= 32 px remaining) + the P4-3 tail
# recursive-tree artifacts (176x144 bottom 16-px SB row; 1280x720 240 SBs).
$gridArtifacts = @(
    @{ Tag = '128x64'; W = 128; H = 64; Chroma = '420'; Note = '2 SBs'; Obu = 'structural_keyframe_grid_128x64.obu'; Raw = 'keyframe_grid_128x64_recon.raw'; Kind = 'all-NONE 64x64 leaves' },
    @{ Tag = '128x128'; W = 128; H = 128; Chroma = '420'; Note = '2x2 = 4 SBs'; Obu = 'structural_keyframe_grid_128x128.obu'; Raw = 'keyframe_grid_128x128_recon.raw'; Kind = 'all-NONE 64x64 leaves' },
    @{ Tag = '192x128'; W = 192; H = 128; Chroma = '420'; Note = '3x2 = 6 SBs'; Obu = 'structural_keyframe_grid_192x128.obu'; Raw = 'keyframe_grid_192x128_recon.raw'; Kind = 'all-NONE 64x64 leaves' },
    @{ Tag = '176x168'; W = 176; H = 168; Chroma = '420'; Note = '3x3 = 9 SBs, partial right/bottom edge SBs'; Obu = 'structural_keyframe_grid_176x168.obu'; Raw = 'keyframe_grid_176x168_recon.raw'; Kind = 'all-NONE 64x64 leaves' },
    @{ Tag = '128x64_mono'; W = 128; H = 64; Chroma = 'mono'; Note = '2 SBs, mono'; Obu = 'structural_keyframe_grid_128x64_mono.obu'; Raw = 'keyframe_grid_128x64_mono_recon.raw'; Kind = 'all-NONE 64x64 leaves' },
    @{ Tag = '176x144'; W = 176; H = 144; Chroma = '420'; Note = '3x3 SBs, bottom 16-px row split 64 -> 32 -> 16x16 leaves (17 leaves)'; Obu = 'structural_keyframe_176x144.obu'; Raw = 'keyframe_176x144_recon.raw'; Kind = 'recursive partition tree' },
    @{ Tag = '1280x720'; W = 1280; H = 720; Chroma = '420'; Note = '20x12 SBs = 220 64x64 + 80 16x16 edge leaves (300 leaves)'; Obu = 'structural_keyframe_1280x720.obu'; Raw = 'keyframe_1280x720_recon.raw'; Kind = 'recursive partition tree' }
)
foreach ($ga in $gridArtifacts) {
    $b++
    Cli-CheckWH ('B-{0:d2}' -f $b) ('artifact_grid_' + $ga.Tag) ('committed P4-3 keyframe ' + $ga.Tag + ' (' + $ga.Note + '; ' + $ga.Kind + ', luma mode search on 64x64 leaves (P3-8f) and 16x16 edge leaves (P3-8b), q100) vs committed recon raw') (Join-Path $goldens $ga.Obu) $ga.W $ga.H 1 $ga.Chroma (Join-Path $goldens $ga.Raw) ('recon: committed ' + $ga.Raw) $false
}

# B: P4-4 multi-tile keyframes. Fixtures use the grid formula of
# tools/cli/tests/test_cli.cpp (gridY = c*3 + r*5 + 11, gridU = c*7 + r*3 + 29,
# gridV = 255 - gridU): 128x128 with --tiles 2x1 (two 64x128 tiles) and
# 256x128 with --tiles 2x2 (four 128x64 tiles).
function New-GridY4m([int]$w, [int]$h, [string]$path) {
    $hdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W$w H$h F30:1 Ip A1:1 C420`nFRAME`n")
    $y = New-Object byte[] ($w * $h)
    $cw = $w / 2; $ch = $h / 2
    $u = New-Object byte[] ($cw * $ch)
    $v = New-Object byte[] ($cw * $ch)
    for ($r = 0; $r -lt $h; $r++) {
        for ($c = 0; $c -lt $w; $c++) { $y[$r * $w + $c] = [byte]((($c * 3 + $r * 5 + 11) -band 0xff)) }
    }
    for ($r = 0; $r -lt $ch; $r++) {
        for ($c = 0; $c -lt $cw; $c++) {
            $uv = [byte]((($c * 7 + $r * 3 + 29) -band 0xff))
            $u[$r * $cw + $c] = $uv
            $v[$r * $cw + $c] = [byte](255 - $uv)
        }
    }
    $tmp = New-Object byte[] ($hdr.Length + $y.Length + $u.Length + $v.Length)
    [Array]::Copy($hdr, 0, $tmp, 0, $hdr.Length)
    [Array]::Copy($y, 0, $tmp, $hdr.Length, $y.Length)
    [Array]::Copy($u, 0, $tmp, $hdr.Length + $y.Length, $u.Length)
    [Array]::Copy($v, 0, $tmp, $hdr.Length + $y.Length + $u.Length, $v.Length)
    [IO.File]::WriteAllBytes($path, $tmp)
}
$tiles2Y4m = Join-Path $ScratchDir 'tiles2_128x128.y4m'
$tiles4Y4m = Join-Path $ScratchDir 'tiles4_256x128.y4m'
New-GridY4m 128 128 $tiles2Y4m
New-GridY4m 256 128 $tiles4Y4m

function Test-BytesEqual([byte[]]$a, [byte[]]$b) {
    if ($a.Length -ne $b.Length) { return $false }
    for ($i = 0; $i -lt $a.Length; $i++) { if ($a[$i] -ne $b[$i]) { return $false } }
    return $true
}

# B: CLI 128x128 --tiles 2x1 .obu == structural_keyframe_128x128_tiles2.obu
# (two 64x128 tiles; tile_info cols_log2=1/rows_log2=0; tile id + 2-byte
# tile_size_bytes_minus_1; 1-byte tile group header; 2-byte LE prefix).
$b++
$t2obu = Join-Path $ScratchDir 'tiles2_128x128.obu'
$t2recon = Join-Path $ScratchDir 'tiles2_128x128_recon.raw'
if ($haveCli) { & $cli -i $tiles2Y4m -o $t2obu --qp 100 --tiles 2x1 --recon $t2recon 2>&1 | Out-Null }
$sameT2 = 'artifact-identical: no'
if ($haveCli -and (Test-Path $t2obu)) {
    $ga = [IO.File]::ReadAllBytes($t2obu)
    $gb = [IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_128x128_tiles2.obu'))
    if (Test-BytesEqual $ga $gb) { $sameT2 = 'artifact-identical: structural_keyframe_128x128_tiles2.obu' }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_tiles2_128x128_obu' 'av1_gpu_cli -i tiles2_128x128.y4m -o tiles2_128x128.obu --qp 100 --tiles 2x1 --recon tiles2_128x128_recon.raw' $t2obu 128 128 1 '420' $t2recon ($sameT2 + '; 2 tile columns = two 64x128 tiles; uniform tile spacing; per-tile CDFs/contexts; OBU_FRAME tile group header + 2-byte LE size-1 prefixes') $true

# B: CLI 256x128 --tiles 2x2 .obu == structural_keyframe_256x128_tiles4.obu
# (four 128x64 tiles; cols_log2=1/rows_log2=1; tile id 3 over 2 bits; 3 of 4
# tiles carry the 2-byte LE prefix, the last tile is raw).
$b++
$t4obu = Join-Path $ScratchDir 'tiles4_256x128.obu'
$t4recon = Join-Path $ScratchDir 'tiles4_256x128_recon.raw'
if ($haveCli) { & $cli -i $tiles4Y4m -o $t4obu --qp 100 --tiles 2x2 --recon $t4recon 2>&1 | Out-Null }
$sameT4 = 'artifact-identical: no'
if ($haveCli -and (Test-Path $t4obu)) {
    $ga = [IO.File]::ReadAllBytes($t4obu)
    $gb = [IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_256x128_tiles4.obu'))
    if (Test-BytesEqual $ga $gb) { $sameT4 = 'artifact-identical: structural_keyframe_256x128_tiles4.obu' }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_tiles4_256x128_obu' 'av1_gpu_cli -i tiles4_256x128.y4m -o tiles4_256x128.obu --qp 100 --tiles 2x2 --recon tiles4_256x128_recon.raw' $t4obu 256 128 1 '420' $t4recon ($sameT4 + '; 2x2 tiles = four 128x64 tiles; uniform tile spacing; per-tile CDFs/contexts; OBU_FRAME tile group header + 2-byte LE prefixes on 3 tiles') $true

# B: the same 128x128 multi-tile stream in IVF: 32 + 12 + 4289 = 4333 B.
$b++
$t2ivf = Join-Path $ScratchDir 'tiles2_128x128.ivf'
$t2ivfRecon = Join-Path $ScratchDir 'tiles2_128x128_ivf_recon.raw'
if ($haveCli) { & $cli -i $tiles2Y4m -o $t2ivf --qp 100 --tiles 2x1 --recon $t2ivfRecon 2>&1 | Out-Null }
$t2ivfNote = 'container: no'
if ($haveCli -and (Test-Path $t2ivf) -and (Test-Path $t2obu)) {
    $ivfb = [IO.File]::ReadAllBytes($t2ivf)
    $ob = [IO.File]::ReadAllBytes($t2obu)
    if ($ivfb.Length -eq (32 + 12 + $ob.Length)) { $t2ivfNote = 'container: 32+12+TU bytes; frameCount 1' }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_tiles2_128x128_ivf' 'av1_gpu_cli -i tiles2_128x128.y4m -o tiles2_128x128.ivf --qp 100 --tiles 2x1 --recon tiles2_128x128_ivf_recon.raw' $t2ivf 128 128 1 '420' $t2ivfRecon $t2ivfNote $true

# B: committed P4-4 multi-tile artifacts against their committed recon raws
# (verify_stream checks libdav1d AND libaom-av1 decoded == recon 1:1).
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'artifact_tiles2_128x128' 'committed P4-4 128x128 2-tile-column keyframe (2x1 uniform tiles) vs committed recon raw' (Join-Path $goldens 'structural_keyframe_128x128_tiles2.obu') 128 128 1 '420' (Join-Path $goldens 'keyframe_128x128_tiles2_recon.raw') 'recon: committed keyframe_128x128_tiles2_recon.raw' $false
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'artifact_tiles4_256x128' 'committed P4-4 256x128 2x2-tile keyframe (4 uniform tiles) vs committed recon raw' (Join-Path $goldens 'structural_keyframe_256x128_tiles4.obu') 256 128 1 '420' (Join-Path $goldens 'keyframe_256x128_tiles4_recon.raw') 'recon: committed keyframe_256x128_tiles4_recon.raw' $false

# B: P4-9 lossless keyframes (coded_lossless q0, ONLY_4X4 4x4 WHT walk).
# CLIs --lossless / --qp 0 reproduce the committed lossless artifacts; the
# committed recon raw is the source frame, so decoded == source on every
# plane/frame (verify_stream compares decoded against the recon raw).
$ll64Y4m = $cs4y4m
$ll128Y4m = Join-Path $ScratchDir 'lossless_128x128.y4m'
New-GridY4m 128 128 $ll128Y4m
$ll64Obu = Join-Path $ScratchDir 'lossless_64.obu'
$ll64Recon = Join-Path $ScratchDir 'lossless_64_recon.raw'
$ll128Obu = Join-Path $ScratchDir 'lossless_128.obu'
$ll128Recon = Join-Path $ScratchDir 'lossless_128_recon.raw'
if ($haveCli) {
    & $cli -i $ll64Y4m -o $ll64Obu --lossless --recon $ll64Recon 2>&1 | Out-Null
    & $cli -i $ll128Y4m -o $ll128Obu --qp 0 --recon $ll128Recon 2>&1 | Out-Null
}
$ll64Note = 'recon: committed keyframe_lossless_64_recon.raw == source; --lossless'
if ((Test-Path $ll64Obu) -and (Test-Path $ll64Recon)) {
    $sameL64 = Test-BytesEqual ([IO.File]::ReadAllBytes($ll64Obu)) ([IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_lossless_64.obu')))
    $sameR64 = Test-BytesEqual ([IO.File]::ReadAllBytes($ll64Recon)) ([IO.File]::ReadAllBytes((Join-Path $goldens 'keyframe_lossless_64_recon.raw')))
    if ($sameL64) { $ll64Note += '; artifact-identical: structural_keyframe_lossless_64.obu' } else { $ll64Note += '; .obu differs from artifact' }
    if ($sameR64) { $ll64Note += '; --recon == committed recon raw (source)' } else { $ll64Note += '; --recon differs from committed raw' }
}
$ll128Note = 'recon: committed keyframe_lossless_128_recon.raw == source; --qp 0'
if ((Test-Path $ll128Obu) -and (Test-Path $ll128Recon)) {
    $sameL128 = Test-BytesEqual ([IO.File]::ReadAllBytes($ll128Obu)) ([IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_lossless_128.obu')))
    $sameR128 = Test-BytesEqual ([IO.File]::ReadAllBytes($ll128Recon)) ([IO.File]::ReadAllBytes((Join-Path $goldens 'keyframe_lossless_128_recon.raw')))
    if ($sameL128) { $ll128Note += '; artifact-identical: structural_keyframe_lossless_128.obu' } else { $ll128Note += '; .obu differs from artifact' }
    if ($sameR128) { $ll128Note += '; --recon == committed recon raw (source)' } else { $ll128Note += '; --recon differs from committed raw' }
}
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_lossless_64_obu' 'av1_gpu_cli -i cs4_420.y4m -o lossless_64.obu --lossless --recon lossless_64_recon.raw' $ll64Obu 64 64 1 '420' $ll64Recon $ll64Note $true
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_lossless_128_obu' 'av1_gpu_cli -i lossless_128x128.y4m -o lossless_128.obu --qp 0 --recon lossless_128_recon.raw' $ll128Obu 128 128 1 '420' $ll128Recon $ll128Note $true
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'artifact_lossless_64' 'committed P4-9 64x64 lossless keyframe (q0, ONLY_4X4 WHT) vs committed recon raw (== source)' (Join-Path $goldens 'structural_keyframe_lossless_64.obu') 64 64 1 '420' (Join-Path $goldens 'keyframe_lossless_64_recon.raw') 'recon: committed keyframe_lossless_64_recon.raw == source' $false
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'artifact_lossless_128' 'committed P4-9 128x128 lossless keyframe (q0, ONLY_4X4 WHT) vs committed recon raw (== source)' (Join-Path $goldens 'structural_keyframe_lossless_128.obu') 128 128 1 '420' (Join-Path $goldens 'keyframe_lossless_128_recon.raw') 'recon: committed keyframe_lossless_128_recon.raw == source' $false

# B: P4-9 2-frame all-intra lossless F0 cell (frame 0 = CS4 64x64, frame 1 =
# grid 64x64; both q0 lossless keyframes, still_picture=0). The CLI
# --lossless .obu == structural_f0_lossless_2frame.obu; recon == the 2-frame
# source raw (committed f0_lossless_2frame_recon.raw).
$f0llY4m = Join-Path $ScratchDir 'lossless_f0_2frame.y4m'
$gy = New-Object byte[] 4096
$gu = New-Object byte[] 1024
$gv = New-Object byte[] 1024
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) { $gy[$r * 64 + $c] = [byte]((($c * 3 + $r * 5 + 11) -band 0xff)) }
}
for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $uv = [byte]((($c * 7 + $r * 3 + 29) -band 0xff))
        $gu[$r * 32 + $c] = $uv
        $gv[$r * 32 + $c] = [byte](255 - $uv)
    }
}
$f0llHdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420`n")
$f0llMarker = [Text.Encoding]::ASCII.GetBytes("FRAME`n")
$f0ll = New-Object System.Collections.Generic.List[byte]
$f0ll.AddRange([byte[]]$f0llHdr)
$f0ll.AddRange([byte[]]$f0llMarker); $f0ll.AddRange([byte[]]$cs4Y); $f0ll.AddRange([byte[]]$cs4U); $f0ll.AddRange([byte[]]$cs4V)
$f0ll.AddRange([byte[]]$f0llMarker); $f0ll.AddRange([byte[]]$gy); $f0ll.AddRange([byte[]]$gu); $f0ll.AddRange([byte[]]$gv)
[IO.File]::WriteAllBytes($f0llY4m, $f0ll.ToArray())
$f0llObu = Join-Path $ScratchDir 'lossless_f0_2frame.obu'
$f0llRecon = Join-Path $ScratchDir 'lossless_f0_2frame_recon.raw'
if ($haveCli) { & $cli -i $f0llY4m -o $f0llObu --lossless --recon $f0llRecon 2>&1 | Out-Null }
$f0llNote = 'recon: committed f0_lossless_2frame_recon.raw == 2 source frames; --lossless F0'
if ((Test-Path $f0llObu) -and (Test-Path $f0llRecon)) {
    $sameF0L = Test-BytesEqual ([IO.File]::ReadAllBytes($f0llObu)) ([IO.File]::ReadAllBytes((Join-Path $goldens 'structural_f0_lossless_2frame.obu')))
    $sameF0R = Test-BytesEqual ([IO.File]::ReadAllBytes($f0llRecon)) ([IO.File]::ReadAllBytes((Join-Path $goldens 'f0_lossless_2frame_recon.raw')))
    if ($sameF0L) { $f0llNote += '; artifact-identical: structural_f0_lossless_2frame.obu' } else { $f0llNote += '; .obu differs from artifact' }
    if ($sameF0R) { $f0llNote += '; --recon == committed recon raw (source)' } else { $f0llNote += '; --recon differs from committed raw' }
}
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_f0_lossless_2frame_obu' 'av1_gpu_cli -i lossless_f0_2frame.y4m -o lossless_f0_2frame.obu --lossless --recon lossless_f0_2frame_recon.raw' $f0llObu 64 64 2 '420' $f0llRecon $f0llNote $true
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'artifact_f0_lossless_2frame' 'committed P4-9 2-frame all-intra lossless F0 cell vs committed 2-frame recon raw (== source)' (Join-Path $goldens 'structural_f0_lossless_2frame.obu') 64 64 2 '420' (Join-Path $goldens 'f0_lossless_2frame_recon.raw') 'recon: committed f0_lossless_2frame_recon.raw == 2 source frames' $false

# B: P4-10a 10-bit keyframe (128x128 4:2:0 10-bit q100, 64x64-leaf intra mode
# search walk, 2 bytes/sample LE). The CLI --qp 100 .obu == committed
# structural_keyframe_10bit_128.obu; --recon == committed 10-bit recon raw.
# y4m source: Y = (c*7 + r*11 + 64) & 1023, U = (c*13 + r*5 + 200) & 1023,
# V = 1023 - U.
$hbdY4m = Join-Path $ScratchDir 'hbd_128x128_10bit.y4m'
$hb = New-Object System.Collections.Generic.List[byte]
$hb.AddRange([byte[]]([Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420p10`n")))
$hb.AddRange([byte[]]([Text.Encoding]::ASCII.GetBytes("FRAME`n")))
for ($r = 0; $r -lt 128; $r++) {
    for ($c = 0; $c -lt 128; $c++) {
        $v = (($c * 7 + $r * 11 + 64) -band 1023)
        $hb.Add([byte]($v -band 0xff)); $hb.Add([byte](($v -shr 8) -band 0xff))
    }
}
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $v = (($c * 13 + $r * 5 + 200) -band 1023)
        $hb.Add([byte]($v -band 0xff)); $hb.Add([byte](($v -shr 8) -band 0xff))
    }
}
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $v = (1023 - (($c * 13 + $r * 5 + 200) -band 1023))
        $hb.Add([byte]($v -band 0xff)); $hb.Add([byte](($v -shr 8) -band 0xff))
    }
}
[IO.File]::WriteAllBytes($hbdY4m, $hb.ToArray())
$hbdObu = Join-Path $ScratchDir 'keyframe_10bit_128.obu'
$hbdRecon = Join-Path $ScratchDir 'keyframe_10bit_128_recon.raw'
if ($haveCli) { & $cli -i $hbdY4m -o $hbdObu --qp 100 --recon $hbdRecon 2>&1 | Out-Null }
$hbdNote = 'recon: committed keyframe_10bit_128_recon.raw; 10-bit 128x128 4:2:0 q100 --qp 100'
if ((Test-Path $hbdObu) -and (Test-Path $hbdRecon)) {
    $sameH10L = Test-BytesEqual ([IO.File]::ReadAllBytes($hbdObu)) ([IO.File]::ReadAllBytes((Join-Path $goldens 'structural_keyframe_10bit_128.obu')))
    $sameH10R = Test-BytesEqual ([IO.File]::ReadAllBytes($hbdRecon)) ([IO.File]::ReadAllBytes((Join-Path $goldens 'keyframe_10bit_128_recon.raw')))
    if ($sameH10L) { $hbdNote += '; artifact-identical: structural_keyframe_10bit_128.obu' } else { $hbdNote += '; .obu differs from artifact' }
    if ($sameH10R) { $hbdNote += '; --recon == committed recon raw' } else { $hbdNote += '; --recon differs from committed raw' }
}
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_10bit_128_obu' 'av1_gpu_cli -i hbd_128x128_10bit.y4m -o keyframe_10bit_128.obu --qp 100 --recon keyframe_10bit_128_recon.raw' $hbdObu 128 128 1 '420' $hbdRecon $hbdNote $true -bitDepth 10
$b++
Cli-CheckWH ('B-{0:d2}' -f $b) 'artifact_10bit_128' 'committed P4-10a 128x128 10-bit 4:2:0 q100 keyframe vs committed 10-bit recon raw' (Join-Path $goldens 'structural_keyframe_10bit_128.obu') 128 128 1 '420' (Join-Path $goldens 'keyframe_10bit_128_recon.raw') 'recon: committed keyframe_10bit_128_recon.raw; 10-bit 128x128 4:2:0 q100' $false -bitDepth 10

# B: P5-3d deblock - 176x144 partial-edge geometry. The forced keyframe tree
# gives 64x64 NONE leaves on the full SBs and 16x16 leaves at the partial
# right/bottom edges; the deblock walk filters those coding-block boundaries
# (the uniform-64x64 64x64 geometry is a no-op - P5-3c). Encode plain and
# with --deblock: the deblock recon must DIFFER from the plain recon (the
# filter effect) AND decode (libdav1d + libaom) to == the deblock recon
# (bit-exact, the P5-3d decode gate).
$b++
$dbY4m = Join-Path $ScratchDir 'deblock_176x144.y4m'
$dbW = 176; $dbH = 144; $dbCw = 88; $dbCh = 72
$dbY = New-Object byte[] ($dbW * $dbH)
$dbU = New-Object byte[] ($dbCw * $dbCh)
$dbV = New-Object byte[] ($dbCw * $dbCh)
for ($r = 0; $r -lt $dbH; $r++) {
    for ($c = 0; $c -lt $dbW; $c++) {
        $chk = [int](($c / 16 + $r / 16) % 2)
        if ($chk -eq 0) { $dbY[$r * $dbW + $c] = 250 } else { $dbY[$r * $dbW + $c] = 5 }
    }
}
for ($r = 0; $r -lt $dbCh; $r++) {
    for ($c = 0; $c -lt $dbCw; $c++) {
        $chk = [int](($c / 8 + $r / 8) % 2)
        if ($chk -eq 0) { $dbU[$r * $dbCw + $c] = 240; $dbV[$r * $dbCw + $c] = 15 }
        else { $dbU[$r * $dbCw + $c] = 10; $dbV[$r * $dbCw + $c] = 245 }
    }
}
$dbHdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W176 H144 F30:1 Ip A1:1 C420`nFRAME`n")
$dbTmp = New-Object byte[] ($dbHdr.Length + $dbW * $dbH + 2 * $dbCw * $dbCh)
[Array]::Copy($dbHdr, 0, $dbTmp, 0, $dbHdr.Length)
[Array]::Copy($dbY, 0, $dbTmp, $dbHdr.Length, $dbW * $dbH)
[Array]::Copy($dbU, 0, $dbTmp, $dbHdr.Length + $dbW * $dbH, $dbCw * $dbCh)
[Array]::Copy($dbV, 0, $dbTmp, $dbHdr.Length + $dbW * $dbH + $dbCw * $dbCh, $dbCw * $dbCh)
[IO.File]::WriteAllBytes($dbY4m, $dbTmp)
$dbPlainRecon = Join-Path $ScratchDir 'deblock_176x144_plain_recon.raw'
$dbObu = Join-Path $ScratchDir 'deblock_176x144.obu'
$dbRecon = Join-Path $ScratchDir 'deblock_176x144_recon.raw'
if ($haveCli) {
    & $cli -i $dbY4m -o (Join-Path $ScratchDir 'deblock_176x144_plain.obu') --qp 100 --recon $dbPlainRecon 2>&1 | Out-Null
    & $cli -i $dbY4m -o $dbObu --qp 100 --deblock --recon $dbRecon 2>&1 | Out-Null
}
$dbEffect = 'deblock effect: not checked (CLI missing)'
if ($haveCli -and (Test-Path $dbPlainRecon) -and (Test-Path $dbRecon)) {
    $pr = [IO.File]::ReadAllBytes($dbPlainRecon)
    $dr = [IO.File]::ReadAllBytes($dbRecon)
    if ($pr.Length -eq $dr.Length) {
        $nd = 0
        for ($i = 0; $i -lt $pr.Length; $i++) { if ($pr[$i] -ne $dr[$i]) { $nd++ } }
        if ($nd -gt 0) { $dbEffect = "deblock effect: $nd/$($pr.Length) recon bytes differ from plain (filter active)" }
        else { $dbEffect = 'deblock effect: NONE - filter inactive (regression)' }
    }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_deblock_176x144_obu' 'av1_gpu_cli -i deblock_176x144.y4m -o deblock_176x144.obu --qp 100 --deblock --recon deblock_176x144_recon.raw (P5-3d: decoded == deblock recon; effect vs plain encode)' $dbObu 176 144 1 '420' $dbRecon $dbEffect $true

# B: P4-12b --bitrate one-pass CBR keyframe. 320x240 @ 1 Mbps: the l15 pick
# sets qindex 16 (measured with the pick probe); the stream must decode
# content 1:1 vs the encoder recon. The equivalence to the --qp 16 encode
# (the pick is the only difference) is pinned hard in the cli test; the note
# here records it informationally.
$b++
$rcY4m = Join-Path $ScratchDir 'rc_320x240.y4m'
$rcObu = Join-Path $ScratchDir 'rc_320x240.obu'
$rcRecon = Join-Path $ScratchDir 'rc_320x240_recon.raw'
$rcHdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W320 H240 F30:1 Ip A1:1 C420`nFRAME`n")
$rcBytes = New-Object System.Collections.Generic.List[byte]
$rcBytes.AddRange($rcHdr)
for ($r = 0; $r -lt 240; $r++) {
    for ($c = 0; $c -lt 320; $c++) {
        $rcBytes.Add([byte](($c * 3 + $r * 5 + 11) -band 0xff))
    }
}
for ($r = 0; $r -lt 120; $r++) {
    for ($c = 0; $c -lt 160; $c++) {
        $rcBytes.Add([byte](($c * 7 + $r * 3 + 29) -band 0xff))
    }
}
for ($r = 0; $r -lt 120; $r++) {
    for ($c = 0; $c -lt 160; $c++) {
        $rcBytes.Add([byte](255 - ((($c * 7 + $r * 3 + 29) -band 0xff))))
    }
}
[IO.File]::WriteAllBytes($rcY4m, $rcBytes.ToArray())
$rcEq = 'equivalence to --qp 16: not checked (CLI missing)'
if ($haveCli) {
    & $cli -i $rcY4m -o $rcObu --bitrate 1000000 --recon $rcRecon 2>&1 | Out-Null
    $rcQ16 = Join-Path $ScratchDir 'rc_320x240_q16.obu'
    & $cli -i $rcY4m -o $rcQ16 --qp 16 2>&1 | Out-Null
    if ((Test-Path $rcObu) -and (Test-Path $rcQ16)) {
        $ga = [IO.File]::ReadAllBytes($rcObu)
        $gb = [IO.File]::ReadAllBytes($rcQ16)
        if ($ga.Length -eq $gb.Length) {
            $eq = $true
            for ($i = 0; $i -lt $ga.Length; $i++) { if ($ga[$i] -ne $gb[$i]) { $eq = $false; break } }
            if ($eq) { $rcEq = 'equivalence to --qp 16: byte-identical (the pick set qindex 16)' }
            else { $rcEq = 'equivalence to --qp 16: BYTES DIFFER (regression - see the cli test)' }
        } else { $rcEq = 'equivalence to --qp 16: SIZE DIFFERS (regression - see the cli test)' }
    }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_bitrate_320x240_obu' 'av1_gpu_cli -i rc_320x240.y4m -o rc_320x240.obu --bitrate 1000000 --recon rc_320x240_recon.raw (P4-12b: one-pass CBR keyframe; decoded == recon)' $rcObu 320 240 1 '420' $rcRecon $rcEq $true

# B: P4-12c F0-1 --bitrate multi-frame all-intra. 4-frame 320x240 @ 1 Mbps:
# the reference's all-intra CBR forces frame 0's qindex for every frame
# (grounding 23355fc), so the stream is the frame-0 pick (qindex 16, measured)
# repeated. Decode gate: content 1:1 vs the encoder recon on libdav1d + libaom.
# Tolerance note (informational, NOT a gate): single-pass RC on the
# keyframe-only surface has no buffer-feedback convergence - the 4-frame total
# overshoots the 133,333-bit target ~10x on this synthetic fixture (measured
# 165,837 B); the bitrate-within-tolerance property belongs to F1 (P-frame
# re-regulation + buffer feedback), deferred.
$b++
$rcF0Y4m = Join-Path $ScratchDir 'rc_f0_4.y4m'
$rcF0Obu = Join-Path $ScratchDir 'rc_f0_4.obu'
$rcF0Recon = Join-Path $ScratchDir 'rc_f0_4_recon.raw'
$rcF0Hdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W320 H240 F30:1 Ip A1:1 C420`n")
$rcF0Bytes = New-Object System.Collections.Generic.List[byte]
$rcF0Bytes.AddRange($rcF0Hdr)
$rcF0Marker = [Text.Encoding]::ASCII.GetBytes("FRAME`n")
for ($f = 0; $f -lt 4; $f++) {
    $rcF0Bytes.AddRange($rcF0Marker)
    for ($r = 0; $r -lt 240; $r++) {
        for ($c = 0; $c -lt 320; $c++) {
            $rcF0Bytes.Add([byte](($c * 3 + $r * 5 + 11 + $f * 40) -band 0xff))
        }
    }
    for ($r = 0; $r -lt 120; $r++) {
        for ($c = 0; $c -lt 160; $c++) {
            $rcF0Bytes.Add([byte](($c * 7 + $r * 3 + 29 + $f * 20) -band 0xff))
        }
    }
    for ($r = 0; $r -lt 120; $r++) {
        for ($c = 0; $c -lt 160; $c++) {
            $rcF0Bytes.Add([byte](255 - ((($c * 7 + $r * 3 + 29 + $f * 20) -band 0xff))))
        }
    }
}
[IO.File]::WriteAllBytes($rcF0Y4m, $rcF0Bytes.ToArray())
$rcF0Note = 'tolerance: not gated (keyframe-only surface has no buffer-feedback convergence - see the F0-1 record; the tolerance property is F1, deferred)'
if ($haveCli) {
    & $cli -i $rcF0Y4m -o $rcF0Obu --bitrate 1000000 --recon $rcF0Recon 2>&1 | Out-Null
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_bitrate_f0_4frame_obu' 'av1_gpu_cli -i rc_f0_4.y4m -o rc_f0_4.obu --bitrate 1000000 --recon rc_f0_4_recon.raw (P4-12c F0-1: all-intra multi-frame CBR, frame-0 qindex forced; decoded == recon)' $rcF0Obu 320 240 4 '420' $rcF0Recon $rcF0Note $true

# B: P5 CDEF-1b --cdef. Noisy 128x128 4:2:0 8-bit single frame: CDEF applies
# the QP-derived strength (measured 2,274/24,576 recon bytes differ vs no-cdef)
# and the stream must decode content 1:1 vs the CDEF-filtered encoder recon on
# libdav1d + libaom. The first decode-verified CDEF-on stream (SPS
# enable_cdef=1 + the frame cdef params; cdef_bits=0 single strength).
$b++
$cdefY4m = Join-Path $ScratchDir 'cdef_128.y4m'
$cdefObu = Join-Path $ScratchDir 'cdef_128.obu'
$cdefRecon = Join-Path $ScratchDir 'cdef_128_recon.raw'
$cdefHdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420`nFRAME`n")
$cdefBytes = New-Object System.Collections.Generic.List[byte]
$cdefBytes.AddRange($cdefHdr)
$sCdef = [uint64]987654321
for ($r = 0; $r -lt 128; $r++) {
    for ($c = 0; $c -lt 128; $c++) {
        $sCdef = ($sCdef * [uint64]1664525 + [uint64]1013904223) % [uint64]4294967296
        $cdefBytes.Add([byte]((($sCdef -shr 16) -band 0x7) + ($c * 3 + $r * 5 + 11) -band 0xff))
    }
}
$cdefU = New-Object System.Collections.Generic.List[byte]
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $sCdef = ($sCdef * [uint64]1664525 + [uint64]1013904223) % [uint64]4294967296
        $cdefU.Add([byte]((($sCdef -shr 16) -band 0x7) + ($c * 7 + $r * 3 + 29) -band 0xff))
    }
}
foreach ($u in $cdefU) { $cdefBytes.Add($u) }
foreach ($u in $cdefU) { $cdefBytes.Add([byte](255 - $u)) }
[IO.File]::WriteAllBytes($cdefY4m, $cdefBytes.ToArray())
if ($haveCli) {
    & $cli -i $cdefY4m -o $cdefObu --cdef --recon $cdefRecon 2>&1 | Out-Null
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_cdef_128_obu' 'av1_gpu_cli -i cdef_128.y4m -o cdef_128.obu --cdef --recon cdef_128_recon.raw (P5 CDEF-1b: CDEF applied + signalled; decoded == CDEF-filtered recon)' $cdefObu 128 128 1 '420' $cdefRecon 'first decode-verified CDEF-on stream (SPS enable_cdef=1)' $true

# B: P4-12c F1-3 --bitrate low-delay P 4-frame. 64x64 4:2:0 4 frames @ 1 Mbps
# (--gop 4): the F1-3 decode gate. Pre-fix the CBR pick could floor at lossy
# q0 (minQpAllowed = 0) and the stream was rejected: libaom 'Corrupt frame
# detected', libdav1d content mismatch 24,445/24,576 vs the encoder recon
# (measured this slice). The reference's CBR floors at min QP 4 -> qindex 16
# (enc_handle.c:4532-4534 + pass2_strategy.c:929 + md_process.c:20-23), landed
# as cfg.minQpAllowed = 4 in both RC carrier builders (8e5b5b4); the stream
# now decodes content 1:1 vs the recon on libdav1d + libaom. Tolerance note
# (informational, NOT a gate): the 64x64 pick sits at the q16 CBR floor (the
# rate never binds at this size), so the stream is the floor-q encode of a
# tiny synthetic fixture - the achieved bitrate is recorded, not gated.
$b++
$rcF1Y4m = Join-Path $ScratchDir 'rc_f1_4.y4m'
$rcF1Obu = Join-Path $ScratchDir 'rc_f1_4.obu'
$rcF1Recon = Join-Path $ScratchDir 'rc_f1_4_recon.raw'
$rcF1Hdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420`n")
$rcF1Bytes = New-Object System.Collections.Generic.List[byte]
$rcF1Bytes.AddRange($rcF1Hdr)
$rcF1Marker = [Text.Encoding]::ASCII.GetBytes("FRAME`n")
for ($f = 0; $f -lt 4; $f++) {
    $rcF1Bytes.AddRange($rcF1Marker)
    for ($r = 0; $r -lt 64; $r++) {
        for ($c = 0; $c -lt 64; $c++) {
            $rcF1Bytes.Add([byte](($c * 3 + $r * 5 + 11 + $f * 40) -band 0xff))
        }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $rcF1Bytes.Add([byte](($c * 7 + $r * 3 + 29 + $f * 20) -band 0xff))
        }
    }
    for ($r = 0; $r -lt 32; $r++) {
        for ($c = 0; $c -lt 32; $c++) {
            $rcF1Bytes.Add([byte](255 - ((($c * 7 + $r * 3 + 29 + $f * 20) -band 0xff))))
        }
    }
}
[IO.File]::WriteAllBytes($rcF1Y4m, $rcF1Bytes.ToArray())
$rcF1Note = 'tolerance: not gated (stream not produced)'
if ($haveCli) {
    & $cli -i $rcF1Y4m -o $rcF1Obu --gop 4 --bitrate 1000000 --recon $rcF1Recon 2>&1 | Out-Null
    if (Test-Path $rcF1Obu) {
        $rcF1Size = (Get-Item $rcF1Obu).Length
        $rcF1Bps = [int](([double]$rcF1Size * 8.0) * 30.0 / 4.0)
        $rcF1Note = 'tolerance: not gated - measured ' + $rcF1Size + ' B = ' + $rcF1Bps + ' bps vs 1,000,000 target; the 64x64 pick is the q16 CBR floor (the rate never binds at this size), so the stream is the floor-q encode of a tiny synthetic fixture'
    }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_bitrate_f1_4frame_obu' 'av1_gpu_cli -i rc_f1_4.y4m -o rc_f1_4.obu --gop 4 --bitrate 1000000 --recon rc_f1_4_recon.raw (P4-12c F1-3: low-delay P one-pass CBR, q16 floor; decoded == recon)' $rcF1Obu 64 64 4 '420' $rcF1Recon $rcF1Note $true

# B: P4-12d-3 --min-qp user QP floor. 64x64 4:2:0 single frame @ 1 Mbps
# (--bitrate --min-qp 20): the CBR pick floors at quantizer_to_qindex[20] = 80
# (the user bound; the reference maps best_allowed_q = quantizer_to_qindex[
# min_qp_allowed], pass2_strategy.c:929). Decode gate: content 1:1 vs the
# encoder recon, libdav1d + libaom. The note records the measured floor
# effect: the default bounds (unset -> 4) floor at q16 (the larger stream);
# --min-qp 20 floors at q80 (smaller, coarser). Both decode.
$b++
$d38Y4m = Join-Path $ScratchDir 'd38_bounds.y4m'
$d38Obu = Join-Path $ScratchDir 'd38_min20.obu'
$d38Recon = Join-Path $ScratchDir 'd38_min20_recon.raw'
$d38Default = Join-Path $ScratchDir 'd38_default.obu'
$d38Hdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420`n")
$d38Bytes = New-Object System.Collections.Generic.List[byte]
$d38Bytes.AddRange($d38Hdr)
$d38Bytes.AddRange([Text.Encoding]::ASCII.GetBytes("FRAME`n"))
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $d38Bytes.Add([byte](($c * 3 + $r * 5 + 11) -band 0xff))
    }
}
for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $d38Bytes.Add([byte](($c * 7 + $r * 3 + 29) -band 0xff))
    }
}
for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $d38Bytes.Add([byte](255 - ((($c * 7 + $r * 3 + 29) -band 0xff))))
    }
}
[IO.File]::WriteAllBytes($d38Y4m, $d38Bytes.ToArray())
$d38Note = 'floor: not gated (stream not produced)'
if ($haveCli) {
    & $cli -i $d38Y4m -o $d38Obu --bitrate 1000000 --min-qp 20 --recon $d38Recon 2>&1 | Out-Null
    & $cli -i $d38Y4m -o $d38Default --bitrate 1000000 2>&1 | Out-Null
    if ((Test-Path $d38Obu) -and (Test-Path $d38Default)) {
        $d38Min20 = (Get-Item $d38Obu).Length
        $d38Def = (Get-Item $d38Default).Length
        $d38Note = 'floor: measured ' + $d38Min20 + ' B at the --min-qp 20 q80 floor vs ' + $d38Def + ' B at the default q16 floor (the rate never binds at 64x64, so the pick is the floor); both decode content 1:1'
    }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_bitrate_min_qp_64x64_obu' 'av1_gpu_cli -i d38_bounds.y4m -o d38_min20.obu --bitrate 1000000 --min-qp 20 --recon d38_min20_recon.raw (P4-12d-3: user QP floor quantizer_to_qindex[20] = 80; decoded == recon)' $d38Obu 64 64 1 '420' $d38Recon $d38Note $true

# B: CDEF-4d R6 --restoration. Noisy 64x64 4:2:0 single frame (LCG noise on a
# gradient, the same fixture family as the CLI --restoration test, so the luma
# Wiener search picks a filter). The stream is signalled with enable_restoration=1
# + the per-plane frame restoration type + unit size, and the recon is the
# restoration-filtered recon; decoded == recon on libdav1d + libaom (0 diffs).
$b++
$restY4m = Join-Path $ScratchDir 'rest_64.y4m'
$restObu = Join-Path $ScratchDir 'rest_64.obu'
$restRecon = Join-Path $ScratchDir 'rest_64_recon.raw'
$restHdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420`nFRAME`n")
$restBytes = New-Object System.Collections.Generic.List[byte]
$restBytes.AddRange($restHdr)
$restS = [uint64]123456789
for ($r = 0; $r -lt 64; $r++) {
    for ($c = 0; $c -lt 64; $c++) {
        $restS = ($restS * [uint64]1664525 + [uint64]1013904223) % [uint64]4294967296
        $restBytes.Add([byte](((($restS -shr 16) -band 0x7) + ($c * 3 + $r * 5 + 11)) -band 0xff))
    }
}
for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $restS = ($restS * [uint64]1664525 + [uint64]1013904223) % [uint64]4294967296
        $restBytes.Add([byte](((($restS -shr 16) -band 0x7) + ($c * 7 + $r * 3 + 29)) -band 0xff))
    }
}
for ($r = 0; $r -lt 32; $r++) {
    for ($c = 0; $c -lt 32; $c++) {
        $restS = ($restS * [uint64]1664525 + [uint64]1013904223) % [uint64]4294967296
        $restBytes.Add([byte](255 - (((($restS -shr 16) -band 0x7) + ($c * 7 + $r * 3 + 29)) -band 0xff)))
    }
}
[IO.File]::WriteAllBytes($restY4m, $restBytes.ToArray())
$restNote = 'restoration: not gated (stream not produced)'
if ($haveCli) {
    & $cli -i $restY4m -o $restObu --restoration --recon $restRecon 2>&1 | Out-Null
    if (Test-Path $restObu) {
        $restSize = (Get-Item $restObu).Length
        $restNote = 'restoration: measured ' + $restSize + ' B obu (SPS enable_restoration=1); decoded == restoration-filtered recon content 1:1'
    }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_restoration_64_obu' 'av1_gpu_cli -i rest_64.y4m -o rest_64.obu --restoration --recon rest_64_recon.raw (CDEF-4d R6: two-pass loop-restoration; decoded == filtered recon; first decode-verified restoration stream)' $restObu 64 64 1 '420' $restRecon $restNote $true

# B: CDEF-4d R6b --restoration --deblock --cdef (full in-loop filter chain).
# Same noisy 64x64 fixture, but with --deblock --cdef so deblock -> CDEF ->
# restoration run over the recon. The internal restoration boundaries are
# saved from the DEBLOCKED recon (before CDEF runs); the frame-edge save and
# the filter run on the CDEF'd recon. The stream decodes content 1:1.
$b++
$fullObu = Join-Path $ScratchDir 'rest_full.obu'
$fullRecon = Join-Path $ScratchDir 'rest_full_recon.raw'
$fullNote = 'full chain: not gated (stream not produced)'
if ($haveCli) {
    & $cli -i $restY4m -o $fullObu --restoration --deblock --cdef --recon $fullRecon 2>&1 | Out-Null
    if (Test-Path $fullObu) {
        $fullSize = (Get-Item $fullObu).Length
        $fullNote = 'full chain: measured ' + $fullSize + ' B obu (SPS enable_restoration=1 + enable_cdef=1); decoded == full-filter-chain recon content 1:1'
    }
}
Cli-CheckWH ('B-{0:d2}' -f $b) 'cli_restoration_fullchain_64_obu' 'av1_gpu_cli -i rest_64.y4m -o rest_full.obu --restoration --deblock --cdef --recon rest_full_recon.raw (CDEF-4d R6b: deblock -> CDEF -> restoration; decoded == chain-filtered recon; first decode-verified full filter chain)' $fullObu 64 64 1 '420' $fullRecon $fullNote $true

# ===========================================================================
# Section C: harness self-test - known-bad inputs must fail.
# ===========================================================================
$stRows = New-Object System.Collections.ArrayList
# C-01: truncated stream -> decode must fail (nonzero exit, not PASS)
$badTrunc = Join-Path $ScratchDir 'bad_trunc.obu'
$full420 = [IO.File]::ReadAllBytes($obu420)
$cut = New-Object byte[] 100
[Array]::Copy($full420, 0, $cut, 0, 100)
[IO.File]::WriteAllBytes($badTrunc, $cut)
$out = & $psExe -NoProfile -File $verifyStream -Stream $badTrunc -Width 64 -Height 64 -Frames 1 -Chroma 420 -ReconRaw $recon420 -Decoders libdav1d 2>&1 | Out-String
$code = $LASTEXITCODE
$st1 = 'PASS'
if ($code -eq 0) { $st1 = 'FAIL' }
$stRows += ("| ST-01 | truncated stream rejected | bad_trunc.obu (first 100 B of cs4_420.obu) | verify_stream exit " + $code + " (expected nonzero) | " + $st1 + " |")
if ($st1 -ne 'PASS') { $script:fail++ } else { $script:pass++ }
# C-02: wrong recon raw -> content mismatch (exit 6)
$badRecon = Join-Path $ScratchDir 'bad_recon.raw'
$rBytes = [IO.File]::ReadAllBytes($recon420)
$rBytes[0] = [byte]($rBytes[0] -bxor 0x01)
[IO.File]::WriteAllBytes($badRecon, $rBytes)
$out = & $psExe -NoProfile -File $verifyStream -Stream $obu420 -Width 64 -Height 64 -Frames 1 -Chroma 420 -ReconRaw $badRecon -Decoders libdav1d 2>&1 | Out-String
$code = $LASTEXITCODE
$st2 = 'PASS'
if ($code -ne 6) { $st2 = 'FAIL' }
$stRows += ("| ST-02 | wrong recon raw rejected | cs4_420.obu + bad_recon.raw (byte 0 flipped) | verify_stream exit " + $code + " (expected 6 = content mismatch) | " + $st2 + " |")
if ($st2 -ne 'PASS') { $script:fail++ } else { $script:pass++ }
# C-03: a non-AV1 payload (the y4m source) presented as -Stream -> must not PASS
# (ffmpeg decodes the y4m as rawvideo in this invocation, yielding a content
# mismatch; the point is that verify_stream refuses it).
$out = & $psExe -NoProfile -File $verifyStream -Stream $cs4y4m -Width 64 -Height 64 -Frames 1 -Chroma 420 -ReconRaw $recon420 -Decoders libdav1d 2>&1 | Out-String
$code = $LASTEXITCODE
$st3 = 'PASS'
if ($code -eq 0) { $st3 = 'FAIL' }
$stRows += ("| ST-03 | non-AV1 input rejected | cs4_420.y4m passed as -Stream | verify_stream exit " + $code + " (expected nonzero) | " + $st3 + " |")
if ($st3 -ne 'PASS') { $script:fail++ } else { $script:pass++ }

# ===========================================================================
# Write the matrix.
# ===========================================================================
$stamp = (Get-Date).ToString('yyyy-MM-dd')
$lines = New-Object System.Collections.ArrayList
[void]$lines.Add('# Conformance matrix - P4 (2026-12-18)')
[void]$lines.Add('')
[void]$lines.Add('Generated by `tools/conformance_matrix.ps1` (P4-11). Do not hand-edit: re-run the script.')
[void]$lines.Add('')
[void]$lines.Add('- ffmpeg: `' + $ffVersion + '` (libdav1d default; `-c:v libaom-av1` cross-decode)')
if ($aomdec) { [void]$lines.Add('- aomdec: present at `' + $aomdec + '`') } else { [void]$lines.Add('- aomdec: absent on PATH -> every aomdec check is SKIP (recorded, not silently skipped)') }
[void]$lines.Add('- CLI: `' + $cli + '`' + $(if ($haveCli) { ' (built)' } else { ' (NOT BUILT -> Section B SKIP)' }))
[void]$lines.Add('- targets: 29 committed artifacts (Section A; incl. the P4-6 F0 4-frame all-intra stream, the P4-6 F1 4-frame low-delay P stream, the P4-4 128x128 2-tile-column + 256x128 2x2 multi-tile keyframes, the P4-9 64x64 + 128x128 + 2-frame all-intra lossless keyframes and the P4-10a 128x128 10-bit keyframe) + CLI streams (incl. the P4-6 F0/F1 multi-frame CLI, the P4-4 --tiles 2x1/2x2 CLI, the P4-9 --lossless / --qp 0 CLI, the P4-10a 10-bit CLI and the P4-12b --bitrate 320x240 CBR keyframe + the P4-12c F0-1 --bitrate 4-frame all-intra + the P4-12c F1-3 --bitrate 4-frame low-delay P + the P4-12d-3 --bitrate --min-qp 64x64 keyframe + the P5 CDEF-1b --cdef 128x128 keyframe + the CDEF-4d R6 --restoration 64x64 keyframe) / synthetic IVF / committed multi-frame, P4-2/P4-3 keyframe grid-tree, P4-4 multi-tile, P4-9 lossless and P4-10a 10-bit recons (Section B) + known-bad self-tests (Section C)')
[void]$lines.Add('')
[void]$lines.Add('## Section A - committed artifacts (self-test; libdav1d content-1:1 via verify_decode4, libaom-av1 null decode)')
[void]$lines.Add('')
[void]$lines.Add('| # | artifact | what | stream | bytes | frames | checks | verdict |')
[void]$lines.Add('|---|---|---|---|---|---|---|---|')
foreach ($r in $rows) { if ($r -match '^\| A-') { [void]$lines.Add($r) } }
[void]$lines.Add('')
[void]$lines.Add('## Section B - P4-8 CLI streams + synthetic IVF + committed multi-frame self-tests (verify_stream: decoded == recon per frame/plane)')
[void]$lines.Add('')
[void]$lines.Add('| # | cell | stream / args | artifact | bytes | frames | checks | verdict |')
[void]$lines.Add('|---|---|---|---|---|---|---|---|')
foreach ($r in $rows) { if ($r -match '^\| B-') { [void]$lines.Add($r) } }
[void]$lines.Add('')
[void]$lines.Add('## Section C - harness self-test (known-bad inputs must be rejected)')
[void]$lines.Add('')
[void]$lines.Add('| # | check | input | observed | verdict |')
[void]$lines.Add('|---|---|---|---|---|')
foreach ($r in $stRows) { [void]$lines.Add($r) }
[void]$lines.Add('')
[void]$lines.Add('## Summary')
[void]$lines.Add('')
[void]$lines.Add('- rows: PASS ' + $script:pass + ', FAIL ' + $script:fail + ', SKIP ' + $script:skip)
[void]$lines.Add('- Section B notes: the CLI 64x64 4:2:0 q100 `.obu` is byte-identical to `structural_keyframe_color32.obu`; the mono `.obu` is byte-identical to `structural_keyframe_d64.obu`; `.ivf` = 32-byte DKIF/AV01 header + 12-byte frame header + the TU.')
[void]$lines.Add('- P4-6 F0: the 4-frame y4m CLI `.obu` is byte-identical to `structural_f0_4frame.obu` (658 B; 4 TUs, each TD + SPS + OBU_FRAME with the SPS repeated per KEY_FRAME, still_picture=0); `--recon` == `f0_4frame_recon.raw` (24,576 B = 4 x 6,144 B); the `.ivf` is 32 + 4x12 + 658 = 738 B with frameCount 4 and one IVF frame per TU. All-intra RPS: every frame KEY_FRAME, refresh_frame_mask 0xFF, primary_ref PRIMARY_REF_NONE, fresh default CDFs per frame.')
[void]$lines.Add('- P4-6 F1: the 4-frame y4m CLI `.obu` with `--gop 4` is byte-identical to `structural_f1_4frame.obu` (268 B; TU0 = TD + SPS + OBU_FRAME keyframe 165 B, TU1..3 = TD + OBU_FRAME inter 30/48/25 B); `--recon` == `f1_4frame_recon.raw` (24,576 B = 4 x 6,144 B); the `.ivf` is 32 + 4x12 + 268 = 348 B with frameCount 4. Low-delay P: frame 0 KEY_FRAME (refresh 0xFF, primary_ref NONE); frames 1..3 P_SLICE single ref LAST, primary_ref 0, refresh_frame_context BACKWARD, LD-CQP refresh masks 0x02/0x04/0x01, carried adapted CDFs with counters reset between frames; inter replay is the searched single 64x64 leaf (frame 1 NEWMV mv(4,-32) txDepth 0, frame 2 NEWMV mv(-30,32) txDepth 1, frame 3 NEWMV mv(2,-32) txDepth 0).')
[void]$lines.Add('- P4-4: the 128x128 y4m CLI `.obu` with `--tiles 2x1` is byte-identical to `structural_keyframe_128x128_tiles2.obu` (4,289 B; two 64x128 tiles; tile_info cols_log2=1/rows_log2=0; tile id 1 over 1 bit; 2-byte tile_size_bytes_minus_1; 1-byte tile group header 0x00; one 2-byte LE size-1 prefix + two tile payloads); `--recon` == `keyframe_128x128_tiles2_recon.raw` (24,576 B); the `.ivf` is 32 + 12 + 4289 = 4,333 B. The 256x128 y4m CLI `.obu` with `--tiles 2x2` is byte-identical to `structural_keyframe_256x128_tiles4.obu` (8,512 B; four 128x64 tiles; cols_log2=1/rows_log2=1; tile id 3 over 2 bits; 2-byte prefixes on 3 tiles, last tile raw); `--recon` == `keyframe_256x128_tiles4_recon.raw` (49,152 B). Every tile carries fresh default CDFs, tile-local partition/coefficient NA contexts and tile-relative prediction availability; frames in both artifacts are independent single-frame still pictures (still_picture=1).')
[void]$lines.Add('- P4-9: the 64x64 y4m CLI `.obu` with `--lossless` (== `--qp 0`) is byte-identical to `structural_keyframe_lossless_64.obu` (601 B; coded_lossless q0 header, ONLY_4X4 4x4 WHT walk, per-TU intra prediction, all U then all V chroma TUs); `--recon` == `keyframe_lossless_64_recon.raw` (6,144 B). The 128x128 grid y4m CLI `.obu` with `--qp 0` is byte-identical to `structural_keyframe_lossless_128.obu` (9,884 B); `--recon` == `keyframe_lossless_128_recon.raw` (24,576 B). Both committed recon raws are the SOURCE frames, so the content-1:1 checks are decoded == source on every Y/U/V plane (ffmpeg libdav1d and libaom-av1; verify_decode4 -Lossless64 64 / -Lossless128 128). The 2-frame all-intra F0 lossless y4m CLI `--lossless` `.obu` is byte-identical to `structural_f0_lossless_2frame.obu` (3,134 B; frame 0 = CS4 64x64, frame 1 = grid 64x64, still_picture=0, both q0 ONLY_4X4 WHT keyframes); `--recon` == `f0_lossless_2frame_recon.raw` (12,288 B == the 2 source frames; verify_decode4 -LosslessF0 64).')
[void]$lines.Add('- P4-10a: the 10-bit 128x128 4:2:0 y4m CLI `.obu` with `--qp 100` is byte-identical to `structural_keyframe_10bit_128.obu` (2,831 B; 64x64-leaf intra mode search walk plus the P3-8p independent 64x64-leaf chroma search, re-baselined from 2,898 B; `0a` = bitdepth_minus_8=2); `--recon` == `keyframe_10bit_128_recon.raw` (49,152 B = 2 bytes/sample Y/U/V); ffprobe `pix_fmt=yuv420p10le`; verify_decode4 -TenBit128 128 content-1:1 (Y/U/V). The non-square 64x128 accepted probe is pinned in tools/cli/tests/test_cli.cpp (no committed artifact).')
[void]$lines.Add('- P4-12c F1-3: the 64x64 4:2:0 4-frame y4m CLI `.obu` with `--gop 4 --bitrate 1000000` is the low-delay P one-pass CBR stream at the q16 CBR floor (the reference resolves the default MIN_QP_AUTO to min_qp_allowed = 4 in rate-control mode - enc_handle.c:4532-4534; CBR is SVT_AV1_RC_MODE_CBR = 2, EbSvtAv1Enc.h:178; pass2_strategy.c:929 maps best_allowed_q = quantizer_to_qindex[4] = 16, md_process.c:20-23; the port floor landed as cfg.minQpAllowed = 4 in both RC carrier builders, 8e5b5b4). Pre-fix (minQpAllowed = 0) the pick could floor at lossy q0 and the stream was rejected: libaom "Corrupt frame detected", libdav1d content mismatch 24,445/24,576 vs the encoder recon. Post-fix: decoded == recon content 1:1 on libdav1d AND libaom, all 4 frames x 3 planes 0 differing. The RC-off default path is untouched: structural_f1_4frame.obu (268 B sha 7a8c4612...e2019501) + f1_4frame_recon.raw stay byte-identical (the cli byte-identity test pins it). The tolerance property is recorded, not gated: the 64x64 pick is the q16 floor (the rate never binds at this size), so the stream is the floor-q encode of a tiny synthetic fixture - the achieved bitrate is in the B-37 row note.')
[void]$lines.Add('- P4-12d-3: the 64x64 4:2:0 single-frame y4m CLI `.obu` with `--bitrate 1000000 --min-qp 20` is the one-pass CBR stream at the USER QP floor quantizer_to_qindex[20] = 80 (the reference maps best_allowed_q = quantizer_to_qindex[min_qp_allowed], pass2_strategy.c:929; the port threads the create-resolved bounds through the picks, 19adf8d, and the CLI --min-qp/--max-qp flags feed them, bb111c5). Decoded == recon content 1:1 on libdav1d AND libaom, 0 differing (F0 x 3 planes). The floor effect is recorded, not gated: the default bounds (unset -> 4) floor at q16 (the larger stream, measured in the B-38 row note); --min-qp 20 floors at q80 (smaller, coarser). The rate never binds at 64x64, so the pick is the floor. The fixed --qp path is NOT clamped by the bounds (the reference fixed-qindex path does not consume them).')
[void]$lines.Add('- CDEF-4d R6: the 64x64 4:2:0 single-frame y4m CLI `.obu` with `--restoration` is the two-pass loop-restoration stream (pass 1 builds the recon with no emission; deblock + CDEF run on it; the restoration search + apply runs over the recon and source; pass 2 re-emits the walk with the KeyframeRestorationState threaded in so the restoration coefficients are emitted). Signalled with SPS enable_restoration=1 + the per-plane frame restoration type/unit size. The recon is the restoration-FILTERED recon (Wiener on luma, SGRPROJ on chroma); decoded == filtered recon content 1:1 on libdav1d AND libaom, 0 differing (F0 x 3 planes). Pre-R6 the stream carried fake 0xCD stripe-boundary buffers and a zero-initialized running-ref state (first unit re-centered against zero), leaving 350 diffs; post-R6 (resetLoopRestoration + real boundary saves) it is content 1:1. First decode-verified restoration stream; 1289 B (SPS enable_restoration=1).')
[void]$lines.Add('- CDEF-4d R6b: the 64x64 4:2:0 single-frame y4m CLI `.obu` with `--restoration --deblock --cdef` is the full in-loop filter chain (deblock -> CDEF -> restoration). The internal restoration boundaries are saved from the DEBLOCKED recon (before CDEF runs, dlf_process.c:134) and the frame-edge save + the filter run on the CDEF''d recon (cdef_process.c:734). Pre-R6b the internal boundaries were saved from the CDEF''d recon, leaving 5 +/-1 Y diffs at the stripe boundary (both decoders); post-R6b (snapshot the deblocked recon before cdefApplyEnc, pass it to the drive) it is content 1:1; 1291 B (SPS enable_restoration=1 + enable_cdef=1).')
[void]$lines.Add('- `--recon` raw for the 64x64 4:2:0 CS4 fixture equals the first 6,144 B of `inter_search64_ifs_recon.raw` (pinned by tools/cli/tests/test_cli.cpp).')
if (-not $NoWrite) {
    # LF endings + UTF-8 without BOM (the repo's text convention).
    [IO.File]::WriteAllText($OutFile, (($lines -join "`n") + "`n"), (New-Object Text.UTF8Encoding $false))
    Write-Output ('matrix written: ' + $OutFile)
}
Write-Output ('matrix: PASS ' + $script:pass + ' FAIL ' + $script:fail + ' SKIP ' + $script:skip)
if ($script:fail -gt 0 -or -not $haveCli) { exit 1 }
exit 0
