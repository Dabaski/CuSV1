# Explicit native FFmpeg av1_gpu adapter verification.
# Requires the rebuilt sibling FFmpeg with av1_gpu and the premade static
# FFmpeg 7.1 decoder. Writes only under -OutDir (default build\ffmpeg_adapter_verify).
# ASCII-only. Not part of the default CTest suite.
param(
    [string]$FfmpegEncode = '',
    [string]$FfmpegDecode = '',
    [string]$CliPath = '',
    [string]$OutDir = 'build\ffmpeg_adapter_verify'
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $repo
if (-not $FfmpegEncode) { $FfmpegEncode = Join-Path (Split-Path -Parent $repo) 'ffmpeg-cusv1\ffmpeg.exe' }
if (-not $FfmpegDecode) { $FfmpegDecode = Join-Path $repo 'ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1\bin\ffmpeg.exe' }
if (-not $CliPath) { $CliPath = Join-Path $repo 'build\tools\cli\Release\av1_gpu_cli.exe' }
foreach ($p in @($FfmpegEncode, $FfmpegDecode, $CliPath)) {
    if (-not (Test-Path -LiteralPath $p)) { throw "missing executable: $p" }
}
$outAbs = if ([IO.Path]::IsPathRooted($OutDir)) { $OutDir } else { Join-Path $repo $OutDir }
if (-not (Test-Path -LiteralPath $outAbs)) { New-Item -ItemType Directory -Force -Path $outAbs | Out-Null }

function Invoke-Native {
    param([string]$Exe, [string[]]$Arguments)
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $out = & $Exe @Arguments 2>&1 | Out-String
    $code = $LASTEXITCODE
    $ErrorActionPreference = $previous
    return [PSCustomObject]@{ ExitCode = [int]$code; Output = $out }
}

$checks = New-Object System.Collections.ArrayList
function Check {
    param([string]$Name, [bool]$Ok, [string]$Detail = '')
    [void]$checks.Add([PSCustomObject]@{ Name = $Name; Ok = $Ok; Detail = $Detail })
    Write-Host ("[{0}] {1}{2}" -f $(if ($Ok) { 'PASS' } else { 'FAIL' }), $Name, $(if ($Detail) { ': ' + $Detail } else { '' }))
}

function Write-Y4m {
    param([string]$Path, [int]$W, [int]$H, [string]$Tag, [int]$BitDepth, [int]$Frames)
    $hdr = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W$W H$H F30:1 Ip A1:1 $Tag`n")
    $framePrefix = [Text.Encoding]::ASCII.GetBytes("FRAME`n")
    $bps = if ($BitDepth -eq 10) { 2 } else { 1 }
    $cw = $W / 2; $ch = $H / 2
    $yBytes = $W * $H * $bps
    $cBytes = if ($Tag -eq 'Cmono') { 0 } else { $cw * $ch * $bps }
    $frame = New-Object byte[] ($yBytes + 2 * $cBytes)
    $off = 0
    for ($r = 0; $r -lt $H; $r++) {
        for ($c = 0; $c -lt $W; $c++) {
            $v = (($c * 3 + $r * 5) % $(if ($BitDepth -eq 10) { 1024 } else { 256 }))
            $frame[$off] = [byte]($v -band 255)
            if ($bps -eq 2) { $frame[$off + 1] = [byte](($v -shr 8) -band 255) }
            $off += $bps
        }
    }
    if ($Tag -ne 'Cmono') {
        for ($plane = 0; $plane -lt 2; $plane++) {
            for ($r = 0; $r -lt $ch; $r++) {
                for ($c = 0; $c -lt $cw; $c++) {
                    $v = ((($c * 2 + $r + $plane * 3) % $(if ($BitDepth -eq 10) { 1024 } else { 256 })))
                    $frame[$off] = [byte]($v -band 255)
                    if ($bps -eq 2) { $frame[$off + 1] = [byte](($v -shr 8) -band 255) }
                    $off += $bps
                }
            }
        }
    }
    $all = New-Object System.Collections.Generic.List[byte]
    foreach ($b in $hdr) { $all.Add($b) }
    for ($f = 0; $f -lt $Frames; $f++) {
        foreach ($b in $framePrefix) { $all.Add($b) }
        foreach ($b in $frame) { $all.Add($b) }
    }
    [IO.File]::WriteAllBytes($Path, $all.ToArray())
}

function Read-IvfPayload {
    param([string]$Path)
    $b = [IO.File]::ReadAllBytes($Path)
    if ($b.Length -lt 44 -or [Text.Encoding]::ASCII.GetString($b, 0, 4) -ne 'DKIF') { throw "bad IVF: $Path" }
    $size = [BitConverter]::ToUInt32($b, 32)
    $payload = New-Object byte[] $size
    [Array]::Copy($b, 44, $payload, 0, [int]$size)
    return ,$payload
}

function Read-IvfFrameCount {
    param([string]$Path)
    $b = [IO.File]::ReadAllBytes($Path)
    return [BitConverter]::ToUInt32($b, 24)
}

function Read-IvfPts {
    param([string]$Path)
    $b = [IO.File]::ReadAllBytes($Path)
    $pos = 32
    $pts = New-Object System.Collections.ArrayList
    while ($pos -lt $b.Length) {
        $sz = [BitConverter]::ToUInt32($b, $pos)
        $t = [BitConverter]::ToInt64($b, $pos + 4)
        [void]$pts.Add($t)
        $pos += 12 + [int]$sz
    }
    return $pts.ToArray()
}

$color8 = Join-Path $outAbs 'color64.y4m'
$mono8 = Join-Path $outAbs 'mono64.y4m'
$ten128 = Join-Path $outAbs 'ten128.y4m'
$color2 = Join-Path $outAbs 'color64_2frame.y4m'
Write-Y4m $color8 64 64 'C420' 8 1
Write-Y4m $mono8 64 64 'Cmono' 8 1
Write-Y4m $ten128 128 128 'C420p10' 10 1
Write-Y4m $color2 64 64 'C420' 8 2

# 1. Encoder listing and option surface.
$list = Invoke-Native $FfmpegEncode @('-hide_banner', '-encoders')
Check 'ffmpeg lists av1_gpu' ($list.ExitCode -eq 0 -and $list.Output -match 'av1_gpu') ''
$help = Invoke-Native $FfmpegEncode @('-hide_banner', '-h', 'encoder=av1_gpu')
$optNames = @('-qp', '-crf', '-preset', '-deblock', '-cdef', '-restoration', '-gpu')
$missingOpts = @($optNames | Where-Object { $help.Output -notmatch [regex]::Escape($_) })
Check 'encoder help exposes documented options' ($help.ExitCode -eq 0 -and $missingOpts.Count -eq 0) ("missing=" + ($missingOpts -join ','))
Check 'encoder help exposes supported pixel formats' ($help.Output -match 'yuv420p yuv420p10le gray cuda') ''

# 2. Reserved options refused; bitrate path accepted.
$crf = Invoke-Native $FfmpegEncode @('-hide_banner', '-loglevel', 'error', '-y', '-f', 'yuv4mpegpipe', '-i', $color8, '-c:v', 'av1_gpu', '-crf', '30', '-f', 'null', '-')
Check 'crf option refused with documented message' ($crf.ExitCode -ne 0 -and $crf.Output -match 'crf is not supported by this C ABI') ("exit=$($crf.ExitCode)")
$preset = Invoke-Native $FfmpegEncode @('-hide_banner', '-loglevel', 'error', '-y', '-f', 'yuv4mpegpipe', '-i', $color8, '-c:v', 'av1_gpu', '-preset', '5', '-f', 'null', '-')
Check 'preset option refused with documented message' ($preset.ExitCode -ne 0 -and $preset.Output -match 'preset is reserved and not supported by this C ABI') ("exit=$($preset.ExitCode)")
$bitrate = Invoke-Native $FfmpegEncode @('-hide_banner', '-loglevel', 'error', '-y', '-f', 'yuv4mpegpipe', '-i', $color8, '-c:v', 'av1_gpu', '-b:v', '1000000', '-f', 'ivf', (Join-Path $outAbs 'bitrate.ivf'))
Check 'bitrate option accepted' ($bitrate.ExitCode -eq 0 -and (Test-Path (Join-Path $outAbs 'bitrate.ivf'))) ("exit=$($bitrate.ExitCode)")

# 3. Software encode/decode and C ABI reference equality for 8-bit color, mono and 10-bit.
$formats = @(
    @{ id = 'color8'; y4m = $color8; pix = 'yuv420p'; fsize = 6144 },
    @{ id = 'mono8'; y4m = $mono8; pix = 'gray'; fsize = 4096 },
    @{ id = 'ten128'; y4m = $ten128; pix = 'yuv420p10le'; fsize = 49152 }
)
foreach ($fmt in $formats) {
    $ivf = Join-Path $outAbs ($fmt.id + '.ivf')
    $refObu = Join-Path $outAbs ($fmt.id + '.ref.obu')
    $refRaw = Join-Path $outAbs ($fmt.id + '.ref.raw')
    $decRaw = Join-Path $outAbs ($fmt.id + '.dec.raw')
    $enc = Invoke-Native $FfmpegEncode @('-hide_banner', '-loglevel', 'error', '-y', '-f', 'yuv4mpegpipe', '-i', $fmt.y4m, '-c:v', 'av1_gpu', '-gpu', '0', '-g', '1', '-f', 'ivf', $ivf)
    $cliRun = Invoke-Native $CliPath @('-i', $fmt.y4m, '-o', $refObu, '--qp', '100', '--recon', $refRaw)
    $dec = Invoke-Native $FfmpegDecode @('-hide_banner', '-loglevel', 'error', '-y', '-i', $ivf, '-f', 'rawvideo', '-pix_fmt', $fmt.pix, $decRaw)
    $pkt = if ($enc.ExitCode -eq 0 -and (Test-Path $ivf)) { Read-IvfPayload $ivf } else { [byte[]]@() }
    $refBytes = if (Test-Path $refObu) { [IO.File]::ReadAllBytes($refObu) } else { [byte[]]@() }
    $samePacket = ($pkt.Length -eq $refBytes.Length -and $pkt.Length -gt 0)
    if ($samePacket) { for ($i = 0; $i -lt $pkt.Length; $i++) { if ($pkt[$i] -ne $refBytes[$i]) { $samePacket = $false; break } } }
    $rawOk = $false
    if ($dec.ExitCode -eq 0 -and (Test-Path $decRaw) -and (Test-Path $refRaw)) {
        $a = [IO.File]::ReadAllBytes($decRaw)
        $b = [IO.File]::ReadAllBytes($refRaw)
        $rawOk = ($a.Length -eq $fmt.fsize -and $b.Length -eq $fmt.fsize)
        if ($rawOk) { for ($i = 0; $i -lt $a.Length; $i++) { if ($a[$i] -ne $b[$i]) { $rawOk = $false; break } } }
    }
    Check ("$($fmt.id) software encode/decode equals C ABI packet") ($enc.ExitCode -eq 0 -and $cliRun.ExitCode -eq 0 -and $dec.ExitCode -eq 0 -and $samePacket) ("enc=$($enc.ExitCode) cli=$($cliRun.ExitCode) dec=$($dec.ExitCode) packet_equal=$samePacket")
    Check ("$($fmt.id) decoded raw equals C ABI recon") $rawOk ''
}

# 4. CUDA hardware-frame input equals software output.
$cudaIvf = Join-Path $outAbs 'color8_cuda.ivf'
$cudaEnc = Invoke-Native $FfmpegEncode @('-hide_banner', '-loglevel', 'error', '-y', '-init_hw_device', 'cuda=cu:0', '-f', 'yuv4mpegpipe', '-i', $color8, '-vf', 'format=yuv420p,hwupload_cuda', '-c:v', 'av1_gpu', '-g', '1', '-f', 'ivf', $cudaIvf)
$softHash = (Get-FileHash (Join-Path $outAbs 'color8.ivf') -Algorithm SHA256).Hash
$cudaHash = if (Test-Path $cudaIvf) { (Get-FileHash $cudaIvf -Algorithm SHA256).Hash } else { '' }
Check 'CUDA-frame encode equals software-frame IVF' ($cudaEnc.ExitCode -eq 0 -and $softHash -eq $cudaHash) ("exit=$($cudaEnc.ExitCode)")

# 5. All-intra multi-frame (-g 0) count, PTS, flush and independent decoders.
$multiIvf = Join-Path $outAbs 'color8_2frame.ivf'
$multiEnc = Invoke-Native $FfmpegEncode @('-hide_banner', '-loglevel', 'debug', '-y', '-f', 'yuv4mpegpipe', '-i', $color2, '-c:v', 'av1_gpu', '-g', '0', '-f', 'ivf', $multiIvf)
$mCount = if (Test-Path $multiIvf) { Read-IvfFrameCount $multiIvf } else { -1 }
$mPts = if (Test-Path $multiIvf) { Read-IvfPts $multiIvf } else { @() }
$flushOk = $multiEnc.Output -match 'av1_gpu: flushing multi-frame session \(2 packets so far\)'
Check 'all-intra multi-frame count/PTS/flush' ($multiEnc.ExitCode -eq 0 -and $mCount -eq 2 -and ($mPts -join ',') -eq '0,1' -and $flushOk) ("enc=$($multiEnc.ExitCode) frames=$mCount pts=$($mPts -join ',') flush=$flushOk")
$mDec1 = Join-Path $outAbs 'multi_default.raw'
$mDec2 = Join-Path $outAbs 'multi_libaom.raw'
$md1 = Invoke-Native $FfmpegDecode @('-hide_banner', '-loglevel', 'error', '-y', '-i', $multiIvf, '-f', 'rawvideo', '-pix_fmt', 'yuv420p', $mDec1)
$md2 = Invoke-Native $FfmpegDecode @('-hide_banner', '-loglevel', 'error', '-y', '-c:v', 'libaom-av1', '-i', $multiIvf, '-f', 'rawvideo', '-pix_fmt', 'yuv420p', $mDec2)
$sameDec = $false
if ($md1.ExitCode -eq 0 -and $md2.ExitCode -eq 0 -and (Test-Path $mDec1) -and (Test-Path $mDec2)) {
    $h1 = (Get-FileHash $mDec1 -Algorithm SHA256).Hash; $h2 = (Get-FileHash $mDec2 -Algorithm SHA256).Hash
    $sameDec = ($h1 -eq $h2 -and (Get-Item $mDec1).Length -eq 12288)
}
Check 'multi-frame independent decoders agree' ($md1.ExitCode -eq 0 -and $md2.ExitCode -eq 0 -and $sameDec) ("d1=$($md1.ExitCode) d2=$($md2.ExitCode) same=$sameDec")

$fail = @($checks | Where-Object { -not $_.Ok }).Count
Write-Host ("adapter_verify: PASS {0} FAIL {1}" -f ($checks.Count - $fail), $fail)
if ($fail -gt 0) { exit 1 }
exit 0
