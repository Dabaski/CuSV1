# P4-11: generic stream decode + content verification (a generalization of
# tools/verify_decode4.ps1, which hardcodes the 21 committed artifact paths and
# modes). Decodes one .obu/.ivf stream with each requested ffmpeg AV1 decoder,
# checks the decoded raw byte count, and compares every frame/plane byte
# against the encoder's reconstructed raw (--recon) or a lossless y4m source.
#
# Usage:
#   pwsh tools/verify_stream.ps1 -Stream out.ivf -Width 64 -Height 64 -Frames 1 `
#        -BitDepth 8 -Chroma 420 -ReconRaw out_recon.raw [-Decoders libdav1d,libaom]
#        [-ExpectLosslessSource in.y4m] [-Grain 0|1] [-Cell name] [-RowOut rows.md]
#
# Raw layout: frames x planes, each plane row-major; 4:2:0 = Y(W*H) U((W/2)*(H/2))
# V((W/2)*(H/2)); mono = Y only; 10/12-bit samples are 2 bytes little-endian
# (pix_fmt yuv420p10le / yuv420p12le / gray10le / gray12le).
#
# Exit codes: 0 PASS; 1 usage; 2 ffmpeg missing (SKIP); 3 ffmpeg decode failed;
# 5 byte count / recon length mismatch; 6 content mismatch.
param(
    [Parameter(Mandatory = $true)][string]$Stream,
    [int]$Width = 64,
    [int]$Height = 64,
    [int]$Frames = 1,
    [int]$BitDepth = 8,
    [ValidateSet('420', 'mono')][string]$Chroma = '420',
    [string]$ReconRaw = '',
    [string]$ExpectLosslessSource = '',
    [int]$Grain = 0,
    [string[]]$Decoders = @('libdav1d', 'libaom'),
    [string]$Cell = '',
    [string]$RowOut = '',
    [string]$ScratchDir = ''
)

$ErrorActionPreference = 'Stop'
# -File invocations pass "libdav1d,libaom" as one literal argument: accept
# both a comma-joined list and separate array elements.
$Decoders = @($Decoders | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -gt 0 })
$repo = Split-Path $PSScriptRoot -Parent
if ([string]::IsNullOrEmpty($Cell)) { $Cell = [IO.Path]::GetFileName($Stream) }
if ([string]::IsNullOrEmpty($ScratchDir)) { $ScratchDir = Join-Path $repo 'build\verify_tmp' }
if (-not (Test-Path $ScratchDir)) { New-Item -ItemType Directory -Force -Path $ScratchDir | Out-Null }
if (-not (Test-Path $Stream)) { Write-Output ("FAIL: stream not found: " + $Stream); exit 1 }

$ffmpeg = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source
if (-not $ffmpeg) { Write-Output 'SKIP: ffmpeg not on PATH'; exit 2 }

# ---- geometry --------------------------------------------------------------
$bps = 1
if ($BitDepth -ge 10) { $bps = 2 }
$pix = 'yuv420p'
if ($BitDepth -eq 8) {
    if ($Chroma -eq '420') { $pix = 'yuv420p' } else { $pix = 'gray' }
} elseif ($BitDepth -eq 10) {
    if ($Chroma -eq '420') { $pix = 'yuv420p10le' } else { $pix = 'gray10le' }
} elseif ($BitDepth -eq 12) {
    if ($Chroma -eq '420') { $pix = 'yuv420p12le' } else { $pix = 'gray12le' }
} else {
    Write-Output ("FAIL: unsupported bit depth " + $BitDepth); exit 1
}

$yPlane = $Width * $Height * $bps
$cPlane = 0
if ($Chroma -eq '420') { $cPlane = ($Width / 2) * ($Height / 2) * $bps }
$frameBytes = $yPlane + 2 * $cPlane
$expected = $Frames * $frameBytes

# ---- content reference ------------------------------------------------------
$ref = $null
$refLabel = 'decode-only'
if (-not [string]::IsNullOrEmpty($ReconRaw)) {
    if (-not (Test-Path $ReconRaw)) { Write-Output ("FAIL: recon raw not found: " + $ReconRaw); exit 5 }
    $ref = [IO.File]::ReadAllBytes($ReconRaw)
    if ($ref.Length -ne $expected) {
        Write-Output ("FAIL: recon raw has " + $ref.Length + " bytes (want " + $expected + ")")
        exit 5
    }
    $refLabel = 'recon-raw'
}
$srcFrames = $null
if (-not [string]::IsNullOrEmpty($ExpectLosslessSource)) {
    if (-not (Test-Path $ExpectLosslessSource)) {
        Write-Output ("FAIL: lossless source not found: " + $ExpectLosslessSource)
        exit 5
    }
    $bytes = [IO.File]::ReadAllBytes($ExpectLosslessSource)
    $nl = [Array]::IndexOf($bytes, [byte]10)
    if ($nl -lt 0) { Write-Output 'FAIL: lossless source has no header newline'; exit 5 }
    $hdr = [Text.Encoding]::ASCII.GetString($bytes, 0, $nl)
    if ($hdr -notmatch 'YUV4MPEG2') {
        Write-Output 'FAIL: lossless source is not a parseable y4m'; exit 5
    }
    if ($hdr -notmatch 'W(\d+)') { Write-Output 'FAIL: lossless source has no W'; exit 5 }
    $sw = [int]$Matches[1]
    if ($hdr -notmatch 'H(\d+)') { Write-Output 'FAIL: lossless source has no H'; exit 5 }
    $sh = [int]$Matches[1]
    if ($sw -ne $Width -or $sh -ne $Height) {
        Write-Output ("FAIL: lossless source is " + $sw + "x" + $sh + " (want " + $Width + "x" + $Height + ")")
        exit 5
    }
    $srcFrames = New-Object System.Collections.ArrayList
    $pos = $nl + 1
    while ($pos -lt $bytes.Length) {
        $nl2 = [Array]::IndexOf($bytes, [byte]10, $pos)
        if ($nl2 -lt 0) { Write-Output 'FAIL: truncated FRAME marker in lossless source'; exit 5 }
        $pos = $nl2 + 1
        if ($pos + $frameBytes -gt $bytes.Length) { Write-Output 'FAIL: truncated frame in lossless source'; exit 5 }
        $copy = New-Object byte[] $frameBytes
        [Array]::Copy($bytes, $pos, $copy, 0, $frameBytes)
        [void]$srcFrames.Add($copy)
        $pos += $frameBytes
    }
    if ($srcFrames.Count -ne $Frames) {
        Write-Output ("FAIL: lossless source has " + $srcFrames.Count + " frames (want " + $Frames + ")")
        exit 5
    }
    $refLabel = 'lossless-source'
}

# ---- per-decoder loop -------------------------------------------------------
$rows = New-Object System.Collections.ArrayList
$overall = 0
foreach ($dec in $Decoders) {
    $codecArgs = @()
    if ($dec -eq 'libaom' -or $dec -eq 'libaom-av1') { $codecArgs = @('-c:v', 'libaom-av1') }
    elseif ($dec -eq 'libdav1d') { $codecArgs = @() }
    elseif ($dec -eq 'av1') { $codecArgs = @('-c:v', 'av1') }
    else { Write-Output ("FAIL: unknown decoder " + $dec); exit 1 }
    $raw = Join-Path $ScratchDir ("vs_" + [guid]::NewGuid().ToString('N') + ".raw")
    if (Test-Path $raw) { Remove-Item -Force $raw }
    $ffArgs = @('-hide_banner', '-loglevel', 'error', '-y') + $codecArgs + @('-i', $Stream, '-f', 'rawvideo', '-pix_fmt', $pix, $raw)
    & $ffmpeg @ffArgs 2>$null
    $ffExit = $LASTEXITCODE
    if ($ffExit -ne 0) {
        Write-Output ("FAIL: " + $dec + " decode exit " + $ffExit + " (" + [IO.Path]::GetFileName($Stream) + ")")
        if (-not [string]::IsNullOrEmpty($RowOut)) {
            Add-Content -Path $RowOut -Value ("| " + $Cell + " | " + $dec + " | " + [IO.Path]::GetFileName($Stream) + " | - | " + $Frames + " | decode exit " + $ffExit + " | FAIL |")
        }
        $overall = 3
        continue
    }
    if (-not (Test-Path $raw)) { Write-Output ("FAIL: " + $dec + " produced no raw output"); $overall = 3; continue }
    $got = [IO.File]::ReadAllBytes($raw)
    Remove-Item -Force $raw
    if ($got.Length -ne $expected) {
        Write-Output ("FAIL: " + $dec + " decoded " + $got.Length + " bytes (want " + $expected + " = " + $Frames + " x " + $frameBytes + ")")
        if (-not [string]::IsNullOrEmpty($RowOut)) {
            Add-Content -Path $RowOut -Value ("| " + $Cell + " | " + $dec + " | " + [IO.Path]::GetFileName($Stream) + " | " + $got.Length + " | " + $Frames + " | wrong byte count | FAIL |")
        }
        $overall = 5
        continue
    }
    # per-frame/per-plane diff against the reference
    $diffText = ''
    $totalDiff = 0
    if ($ref -ne $null -or $srcFrames -ne $null) {
        $planes = @(@{ Name = 'Y'; Off = 0; Len = $yPlane })
        if ($Chroma -eq '420') {
            $planes += @{ Name = 'U'; Off = $yPlane; Len = $cPlane }
            $planes += @{ Name = 'V'; Off = $yPlane + $cPlane; Len = $cPlane }
        }
        $parts = New-Object System.Collections.ArrayList
        for ($f = 0; $f -lt $Frames; $f++) {
            foreach ($p in $planes) {
                $d = 0
                if ($srcFrames -ne $null) {
                    $srcBase = $p.Off
                    $refBase = $f * $frameBytes + $p.Off
                    $srcFrame = $srcFrames[$f]
                    for ($i = 0; $i -lt $p.Len; $i++) {
                        if ($got[$refBase + $i] -ne $srcFrame[$srcBase + $i]) { $d++ }
                    }
                } else {
                    $base = $f * $frameBytes + $p.Off
                    for ($i = 0; $i -lt $p.Len; $i++) {
                        if ($got[$base + $i] -ne $ref[$base + $i]) { $d++ }
                    }
                }
                $totalDiff += $d
                [void]$parts.Add(("F" + $f + "." + $p.Name + ":" + $d))
            }
        }
        $diffText = ($parts -join ' ')
    } else {
        $diffText = 'decode-only'
    }
    $verdict = 'PASS'
    if ($totalDiff -ne 0) { $verdict = 'FAIL'; $overall = 6 }
    Write-Output ("PASS: " + $Cell + " " + $dec + " decoded=" + $got.Length + " ref=" + $refLabel + " diffs=[" + $diffText + "]")
    if ($verdict -eq 'FAIL') {
        Write-Output ("FAIL: " + $Cell + " " + $dec + " content mismatch (" + $totalDiff + " differing bytes)")
    }
    if (-not [string]::IsNullOrEmpty($RowOut)) {
        Add-Content -Path $RowOut -Value ("| " + $Cell + " | " + $dec + " | " + [IO.Path]::GetFileName($Stream) + " | " + $got.Length + " | " + $Frames + " | " + $diffText + " | " + $verdict + " |")
    }
}
exit $overall
