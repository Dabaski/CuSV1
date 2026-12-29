# tools/fate/run_fate_matrix.ps1 - CuSV1 FATE regression harness.
#
# Downloads selected official FATE samples only into a scratch cache, verifies
# their size and SHA-256, normalizes them with FFmpeg to CuSV1-supported raw
# software inputs, encodes with the native FFmpeg av1_gpu adapter, and
# independently decodes with FFmpeg's default AV1 decoder and libaom-av1.
#
# This is a FATE regression instrument, NOT AV1 specification conformance and
# NOT an SVT-AV1 bit-exact parity test. See docs/fate_validation_matrix_2026-12-27.md.
#
# ASCII-only. Does not modify src/ or the repository's default CTest suite.
param(
    [string]$CacheDir = 'build\fate_cache',
    [string]$OutDir = 'build\fate_results',
    [string]$Matrix = 'tools\fate\fate_matrix.json',
    [string]$FfmpegEncode = '',
    [string]$FfmpegDecode = '',
    [string]$Ffprobe = '',
    [switch]$SingleOnly,
    [switch]$MultiOnly,
    [switch]$CudaFrames,
    [switch]$ReferenceEncoders,
    [switch]$NoDownload
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $repoRoot

function Resolve-RootedPath {
    param([string]$Path)
    if ([IO.Path]::IsPathRooted($Path)) { return [IO.Path]::GetFullPath($Path) }
    return [IO.Path]::GetFullPath((Join-Path $repoRoot $Path))
}

if (-not $FfmpegEncode) {
    $FfmpegEncode = Join-Path (Split-Path -Parent $repoRoot) 'ffmpeg-cusv1\ffmpeg.exe'
}
if (-not $FfmpegDecode) {
    $FfmpegDecode = Join-Path $repoRoot 'ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1\bin\ffmpeg.exe'
}
if (-not $Ffprobe) {
    $Ffprobe = Join-Path (Split-Path -Parent $FfmpegDecode) 'ffprobe.exe'
}
foreach ($exe in @($FfmpegEncode, $FfmpegDecode, $Ffprobe)) {
    if (-not (Test-Path -LiteralPath $exe)) { throw "required executable not found: $exe" }
}

$cacheAbs = Resolve-RootedPath $CacheDir
$outAbs = Resolve-RootedPath $OutDir
$matrixAbs = Resolve-RootedPath $Matrix
if (-not (Test-Path -LiteralPath $matrixAbs)) { throw "matrix not found: $matrixAbs" }
New-Item -ItemType Directory -Force -Path $cacheAbs, $outAbs | Out-Null
$rawDir = Join-Path $outAbs 'raw'
$ivfDir = Join-Path $outAbs 'encoded'
$decDir = Join-Path $outAbs 'decoded'
$logDir = Join-Path $outAbs 'logs'
foreach ($d in @($rawDir, $ivfDir, $decDir, $logDir)) { New-Item -ItemType Directory -Force -Path $d | Out-Null }

$doc = Get-Content -LiteralPath $matrixAbs -Raw | ConvertFrom-Json
$sampleMap = @{}
foreach ($prop in $doc.samples.PSObject.Properties) { $sampleMap[$prop.Name] = $prop.Value }
$baseUrl = [string]$doc.source_base_url
$qp = [int]$doc.qp

function Invoke-Exe {
    param([string]$Exe, [string[]]$Arguments, [string]$LogPath = '')
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $out = & $Exe @Arguments 2>&1 | Out-String
    $code = $LASTEXITCODE
    $sw.Stop()
    $ErrorActionPreference = $previous
    if ($LogPath) {
        [IO.File]::WriteAllText($LogPath, $out, (New-Object Text.UTF8Encoding $false))
    }
    return [PSCustomObject]@{ ExitCode = [int]$code; Output = $out; Seconds = $sw.Elapsed.TotalSeconds }
}

function Get-SamplePath {
    param([string]$Rel, [object]$Meta)
    $path = Join-Path $cacheAbs (($Rel -split '/') -join '\')
    if (-not (Test-Path -LiteralPath $path)) {
        if ($NoDownload) { throw "sample missing and -NoDownload was given: $path" }
        $dir = Split-Path -Parent $path
        if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
        $uri = $baseUrl.TrimEnd('/') + '/' + $Rel
        Invoke-WebRequest -UseBasicParsing -Uri $uri -OutFile $path
    }
    $size = (Get-Item -LiteralPath $path).Length
    if ($size -ne [int64]$Meta.bytes) {
        throw "sample size mismatch for $Rel : got $size want $($Meta.bytes)"
    }
    $sha = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($sha -ne ([string]$Meta.sha256).ToLowerInvariant()) {
        throw "sample SHA-256 mismatch for $Rel : got $sha want $($Meta.sha256)"
    }
    return $path
}

function Read-Ivf {
    param([string]$Path)
    $b = [IO.File]::ReadAllBytes($Path)
    if ($b.Length -lt 32) { throw "IVF shorter than 32-byte header" }
    if ([Text.Encoding]::ASCII.GetString($b, 0, 4) -ne 'DKIF') { throw "IVF magic is not DKIF" }
    $w = [BitConverter]::ToUInt16($b, 12)
    $h = [BitConverter]::ToUInt16($b, 14)
    $hdrFrames = [BitConverter]::ToUInt32($b, 24)
    $sizes = New-Object System.Collections.ArrayList
    $pts = New-Object System.Collections.ArrayList
    $pos = 32
    while ($pos -lt $b.Length) {
        if ($pos + 12 -gt $b.Length) { throw "truncated IVF frame header" }
        $sz = [BitConverter]::ToUInt32($b, $pos)
        $t = [BitConverter]::ToInt64($b, $pos + 4)
        $pos += 12
        if ($pos + $sz -gt $b.Length) { throw "truncated IVF frame payload" }
        [void]$sizes.Add([int64]$sz)
        [void]$pts.Add([int64]$t)
        $pos += [int]$sz
    }
    return [PSCustomObject]@{
        Width = [int]$w; Height = [int]$h; HeaderFrames = [int64]$hdrFrames
        PacketSizes = $sizes.ToArray(); Pts = $pts.ToArray()
    }
}

function Invoke-Row {
    param([object]$Row, [string]$Kind, [bool]$Multi)
    $id = [string]$Row.id
    $base = $id + $(if ($Multi) { '.multi' } else { '.single' })
    $failures = New-Object System.Collections.ArrayList
    $rawPath = Join-Path $rawDir ($base + '.raw')
    $ivfPath = Join-Path $ivfDir ($base + '.ivf')
    $decRaw = Join-Path $decDir ($base + '.default.raw')
    $aomRaw = Join-Path $decDir ($base + '.libaom.raw')
    $encLog = Join-Path $logDir ($base + '.encode.log')
    $decLog = Join-Path $logDir ($base + '.decode.log')
    foreach ($p in @($rawPath, $ivfPath, $decRaw, $aomRaw)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }

    $result = [ordered]@{
        id = $id; kind = $Kind; fate = [string]$Row.fate
        encode_gop = [int]$Row.encode_gop
        source_codec = [string]$Row.source_codec; source_pix_fmt = [string]$Row.source_pix_fmt
        source_width = [int]$Row.source_width; source_height = [int]$Row.source_height
        source_frames = [string]$Row.source_frames
        normalized = [ordered]@{ width = [int]$Row.width; height = [int]$Row.height; pix_fmt = [string]$Row.pix_fmt; fps = [string]$Row.fps; frames = [int]$Row.frames; raw_bytes = [int64]$Row.raw_bytes; filter = [string]$Row.filter }
        status = 'FAIL'; failures = @()
    }

    $samplePath = Get-SamplePath -Rel ([string]$Row.fate) -Meta $sampleMap[[string]$Row.fate]
    $result['sample_bytes'] = (Get-Item -LiteralPath $samplePath).Length
    $result['sample_sha256'] = (Get-FileHash -LiteralPath $samplePath -Algorithm SHA256).Hash.ToLowerInvariant()

    $decArgs = @('-hide_banner','-v','error','-y','-i',$samplePath,'-map','0:v:0')
    if (-not $Multi) { $decArgs += @('-frames:v','1') }
    $decArgs += @('-vf',[string]$Row.filter,'-pix_fmt',[string]$Row.pix_fmt,'-f','rawvideo',$rawPath)
    $dr = Invoke-Exe -Exe $FfmpegDecode -Arguments $decArgs -LogPath (Join-Path $logDir ($base + '.normalize.log'))
    $rawBytes = if (Test-Path -LiteralPath $rawPath) { (Get-Item -LiteralPath $rawPath).Length } else { -1 }
    $result['normalize'] = [ordered]@{ exit = $dr.ExitCode; log_bytes = $dr.Output.Length; raw_bytes = $rawBytes }
    if ($dr.ExitCode -ne 0) { [void]$failures.Add("normalize exit $($dr.ExitCode)") }
    if ($rawBytes -ne [int64]$Row.raw_bytes) { [void]$failures.Add("raw bytes $rawBytes != $($Row.raw_bytes)") }

    if ($failures.Count -eq 0) {
        $gop = [int]$Row.encode_gop
        $encArgs = @('-hide_banner','-loglevel','debug','-y','-f','rawvideo','-pix_fmt',[string]$Row.pix_fmt,
            '-s',("{0}x{1}" -f [int]$Row.width, [int]$Row.height),'-r',[string]$Row.fps,'-i',$rawPath,
            '-c:v','av1_gpu','-qp',[string]$qp,'-g',[string]$gop,'-f','ivf',$ivfPath)
        $er = Invoke-Exe -Exe $FfmpegEncode -Arguments $encArgs -LogPath $encLog
        $result['encode'] = [ordered]@{ exit = $er.ExitCode; log = $encLog; seconds = [math]::Round($er.Seconds, 3) }
        if ($er.ExitCode -ne 0) { [void]$failures.Add("native encode exit $($er.ExitCode)") }
        if (-not (Test-Path -LiteralPath $ivfPath)) {
            [void]$failures.Add('IVF output missing')
        } else {
            $ivf = Read-Ivf -Path $ivfPath
            $result['encode']['ivf_bytes'] = (Get-Item -LiteralPath $ivfPath).Length
            $result['encode']['ivf_header_frames'] = $ivf.HeaderFrames
            $result['encode']['packets'] = $ivf.PacketSizes.Count
            $result['encode']['packet_pts'] = $ivf.Pts
            $result['encode']['flush_logged'] = $false
            $result['encode']['flush_count'] = -1
            if ($gop -ne 1) {
                $matches = [regex]::Matches($er.Output, 'av1_gpu: flushing multi-frame session \((\d+) packets so far\)')
                if ($matches.Count -gt 0) {
                    $result['encode']['flush_logged'] = $true
                    $result['encode']['flush_count'] = [int]$matches[$matches.Count - 1].Groups[1].Value
                } else {
                    [void]$failures.Add('multi-frame flush log missing')
                }
                if ($result['encode']['flush_count'] -ne [int]$Row.frames) {
                    [void]$failures.Add("flush count $($result['encode']['flush_count']) != $($Row.frames)")
                }
            }
            if ($ivf.HeaderFrames -ne [int64]$Row.frames) { [void]$failures.Add("IVF header frames $($ivf.HeaderFrames) != $($Row.frames)") }
            if ($ivf.PacketSizes.Count -ne [int]$Row.frames) { [void]$failures.Add("IVF packets $($ivf.PacketSizes.Count) != $($Row.frames)") }
            $wantPts = @(0..([int]$Row.frames - 1))
            $gotPts = @($ivf.Pts | ForEach-Object { [int]$_ })
            if (($wantPts -join ',') -ne ($gotPts -join ',')) { [void]$failures.Add("IVF pts $($gotPts -join ',') != $($wantPts -join ',')") }
            if ($ivf.Width -ne [int]$Row.width -or $ivf.Height -ne [int]$Row.height) {
                [void]$failures.Add("IVF dimensions $($ivf.Width)x$($ivf.Height) != $($Row.width)x$($Row.height)")
            }

            # Independent decoder 1: premade FFmpeg default AV1 decoder (libdav1d).
            $d1 = Invoke-Exe -Exe $FfmpegDecode -Arguments @('-hide_banner','-loglevel','error','-y','-i',$ivfPath,'-f','rawvideo','-pix_fmt',[string]$Row.pix_fmt,$decRaw) -LogPath $decLog
            # Independent decoder 2: libaom-av1.
            $d2 = Invoke-Exe -Exe $FfmpegDecode -Arguments @('-hide_banner','-loglevel','error','-y','-c:v','libaom-av1','-i',$ivfPath,'-f','rawvideo','-pix_fmt',[string]$Row.pix_fmt,$aomRaw) -LogPath (Join-Path $logDir ($base + '.libaom.log'))
            $b1 = if (Test-Path -LiteralPath $decRaw) { (Get-Item -LiteralPath $decRaw).Length } else { -1 }
            $b2 = if (Test-Path -LiteralPath $aomRaw) { (Get-Item -LiteralPath $aomRaw).Length } else { -1 }
            $same = $false
            if ($b1 -ge 0 -and $b2 -ge 0) {
                $same = ((Get-FileHash -LiteralPath $decRaw -Algorithm SHA256).Hash -eq (Get-FileHash -LiteralPath $aomRaw -Algorithm SHA256).Hash)
            }
            $result['independent_decode'] = [ordered]@{
                default_exit = $d1.ExitCode; libaom_exit = $d2.ExitCode
                default_bytes = $b1; libaom_bytes = $b2
                decoders_identical = $same
                default_sha256 = if ($b1 -ge 0) { (Get-FileHash -LiteralPath $decRaw -Algorithm SHA256).Hash.ToLowerInvariant() } else { '' }
            }
            if ($d1.ExitCode -ne 0) { [void]$failures.Add("default decode exit $($d1.ExitCode)") }
            if ($d2.ExitCode -ne 0) { [void]$failures.Add("libaom decode exit $($d2.ExitCode)") }
            if ($b1 -ne [int64]$Row.raw_bytes -or $b2 -ne [int64]$Row.raw_bytes) { [void]$failures.Add("decoded bytes $b1/$b2 != $($Row.raw_bytes)") }
            if (-not $same) { [void]$failures.Add('default and libaom decoded raws differ') }

            $pr = Invoke-Exe -Exe $Ffprobe -Arguments @('-v','error','-select_streams','v:0','-count_frames','-show_entries','stream=codec_name,pix_fmt,width,height,nb_read_frames','-of','json',$ivfPath)
            $st = $null
            try {
                $pj = $pr.Output | ConvertFrom-Json
                $st = @($pj.streams)[0]
            } catch {
                [void]$failures.Add('ffprobe stream JSON parse failed')
            }
            if ($null -ne $st) {
                $result['independent_decode']['stream'] = [ordered]@{ codec_name = [string]$st.codec_name; pix_fmt = [string]$st.pix_fmt; width = [int]$st.width; height = [int]$st.height; nb_read_frames = [int]$st.nb_read_frames }
                if ([string]$st.codec_name -ne 'av1') { [void]$failures.Add("codec $($st.codec_name) != av1") }
                if ([string]$st.pix_fmt -ne [string]$Row.pix_fmt) { [void]$failures.Add("pix_fmt $($st.pix_fmt) != $($Row.pix_fmt)") }
                if ([int]$st.width -ne [int]$Row.width -or [int]$st.height -ne [int]$Row.height) { [void]$failures.Add('ffprobe dimensions mismatch') }
                if ([int]$st.nb_read_frames -ne [int]$Row.frames) { [void]$failures.Add("ffprobe frames $($st.nb_read_frames) != $($Row.frames)") }
            }
            $pp = Invoke-Exe -Exe $Ffprobe -Arguments @('-v','error','-select_streams','v:0','-show_entries','frame=pts,best_effort_timestamp','-of','csv=p=0',$ivfPath)
            $ptsList = @()
            foreach ($ln in ($pp.Output -split "`r?`n")) {
                if ($ln.Trim().Length -eq 0) { continue }
                $first = ($ln.Trim() -split ',')[0]
                if ($first -match '^-?\d+$') { $ptsList += [int]$first }
            }
            $result['independent_decode']['ffprobe_pts'] = $ptsList
            $wantPts = @(0..([int]$Row.frames - 1))
            if (($ptsList -join ',') -ne ($wantPts -join ',')) { [void]$failures.Add("ffprobe pts $($ptsList -join ',') != $($wantPts -join ',')") }
        }
    }

    $result['failures'] = @($failures)
    if ($failures.Count -eq 0) { $result['status'] = 'PASS' }
    return [PSCustomObject]$result
}

function Get-FidelityMetrics {
    param([string]$SrcRaw, [string]$DecRaw, [int]$W, [int]$H, [string]$Pix, [string]$Fps)
    $out = [ordered]@{ psnr = $null; ssim = $null }
    foreach ($metric in @('psnr', 'ssim')) {
        $args = @('-hide_banner','-loglevel','info','-f','rawvideo','-pix_fmt',$Pix,'-s',("{0}x{1}" -f $W,$H),
            '-r',$Fps,'-i',$SrcRaw,'-f','rawvideo','-pix_fmt',$Pix,'-s',("{0}x{1}" -f $W,$H),'-r',$Fps,
            '-i',$DecRaw,'-lavfi',("[0:v][1:v]" + $metric),'-f','null','-')
        $r = Invoke-Exe -Exe $FfmpegDecode -Arguments $args
        if ($r.ExitCode -ne 0) { continue }
        if ($metric -eq 'psnr') {
            $m = [regex]::Match($r.Output, 'average:([0-9.]+|inf)')
            if ($m.Success) { $out.psnr = $m.Groups[1].Value }
        } else {
            $m = [regex]::Match($r.Output, 'All:([0-9.]+)')
            if ($m.Success) { $out.ssim = $m.Groups[1].Value }
        }
    }
    return [PSCustomObject]$out
}

$rows = New-Object System.Collections.ArrayList
if (-not $MultiOnly) {
    foreach ($r in @($doc.single_frame)) { [void]$rows.Add((Invoke-Row -Row $r -Kind 'single_frame' -Multi $false)) }
}
if (-not $SingleOnly) {
    foreach ($r in @($doc.multi_frame)) { [void]$rows.Add((Invoke-Row -Row $r -Kind 'multi_frame' -Multi $true)) }
}

$cudaProbes = New-Object System.Collections.ArrayList
if ($CudaFrames) {
    foreach ($r in @($rows)) {
        if ([string]$r.normalized.pix_fmt -ne 'yuv420p') { continue }
        $base = [string]$r.id + $(if ($r.kind -eq 'multi_frame') { '.multi' } else { '.single' })
        $rawPath = Join-Path $rawDir ($base + '.raw')
        $softIvf = Join-Path $ivfDir ($base + '.ivf')
        $cudaIvf = Join-Path $ivfDir ($base + '.cuda.ivf')
        if (Test-Path -LiteralPath $cudaIvf) { Remove-Item -LiteralPath $cudaIvf -Force }
        if (-not (Test-Path -LiteralPath $rawPath) -or -not (Test-Path -LiteralPath $softIvf)) { continue }
        $w = [int]$r.normalized.width
        $h = [int]$r.normalized.height
        $fps = [string]$r.normalized.fps
        $filter = [string]$r.normalized.filter + ',hwupload_cuda'
        $args = @('-hide_banner','-loglevel','error','-y','-init_hw_device','cuda=cu:0',
            '-f','rawvideo','-pix_fmt','yuv420p','-s',("{0}x{1}" -f $w,$h),'-r',$fps,'-i',$rawPath)
        if ($r.kind -eq 'single_frame') { $args += @('-frames:v','1') }
        $args += @('-vf',$filter,'-c:v','av1_gpu','-qp',[string]$qp,'-g',[string]([int]$r.encode_gop),'-f','ivf',$cudaIvf)
        $er = Invoke-Exe -Exe $FfmpegEncode -Arguments $args -LogPath (Join-Path $logDir ($base + '.cuda.encode.log'))
        $same = $false
        $softHash = ''
        $cudaHash = ''
        if ($er.ExitCode -eq 0 -and (Test-Path -LiteralPath $cudaIvf)) {
            $softHash = (Get-FileHash -LiteralPath $softIvf -Algorithm SHA256).Hash
            $cudaHash = (Get-FileHash -LiteralPath $cudaIvf -Algorithm SHA256).Hash
            $same = ($softHash -eq $cudaHash)
        }
        $status = if ($er.ExitCode -eq 0 -and $same) { 'PASS' } else { 'FAIL' }
        [void]$cudaProbes.Add([ordered]@{
            id = [string]$r.id; kind = [string]$r.kind; status = $status
            encode_exit = $er.ExitCode; software_equal = $same
            software_sha256 = $softHash; cuda_sha256 = $cudaHash
        })
        Write-Host ("[{0}] cuda_frame {1} {2}: software_equal={3}" -f $status, $r.kind, $r.id, $same)
    }
}

$referenceResults = New-Object System.Collections.ArrayList
if ($ReferenceEncoders) {
    foreach ($r in @($rows)) {
        $base = [string]$r.id + $(if ($r.kind -eq 'multi_frame') { '.multi' } else { '.single' })
        $rawPath = Join-Path $rawDir ($base + '.raw')
        $cuRaw = Join-Path $decDir ($base + '.default.raw')
        $w = [int]$r.normalized.width
        $h = [int]$r.normalized.height
        $pix = [string]$r.normalized.pix_fmt
        $fps = [string]$r.normalized.fps
        if (Test-Path -LiteralPath $rawPath) {
            $cuMetrics = Get-FidelityMetrics -SrcRaw $rawPath -DecRaw $cuRaw -W $w -H $h -Pix $pix -Fps $fps
            $softIvf = Join-Path $ivfDir ($base + '.ivf')
            $cuBytes = if (Test-Path -LiteralPath $softIvf) { (Get-Item -LiteralPath $softIvf).Length } else { 0 }
            [void]$referenceResults.Add([ordered]@{
                id = [string]$r.id; kind = [string]$r.kind; encoder = 'CuSV1 av1_gpu'
                status = 'PASS'; encoded_bytes = $cuBytes; decoded_bytes = [int64]$r.normalized.raw_bytes
                psnr = $cuMetrics.psnr; ssim = $cuMetrics.ssim
                options = @('-c:v','av1_gpu','-qp',[string]$qp,'-g',[string]([int]$r.encode_gop))
            })
        }
        foreach ($ref in @('libaom-av1', 'libsvtav1')) {
            $safeRef = $ref -replace '[^A-Za-z0-9_]', '_'
            $refIvf = Join-Path $ivfDir ($base + '.' + $safeRef + '.ivf')
            $refRaw = Join-Path $decDir ($base + '.' + $safeRef + '.raw')
            if (Test-Path -LiteralPath $refIvf) { Remove-Item -LiteralPath $refIvf -Force }
            if (Test-Path -LiteralPath $refRaw) { Remove-Item -LiteralPath $refRaw -Force }
            $encArgs = @('-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt',$pix,
                '-s',("{0}x{1}" -f $w,$h),'-r',$fps,'-i',$rawPath)
            if ($r.kind -eq 'single_frame') { $encArgs += @('-frames:v','1') }
            if ($ref -eq 'libaom-av1') {
                $refOpts = @('-c:v','libaom-av1','-usage','realtime','-cpu-used','8','-crf','35')
            } else {
                $refOpts = @('-c:v','libsvtav1','-preset','10','-crf','35')
            }
            $encArgs += $refOpts
            $encArgs += @('-f','ivf',$refIvf)
            $er = Invoke-Exe -Exe $FfmpegDecode -Arguments $encArgs -LogPath (Join-Path $logDir ($base + '.' + $safeRef + '.encode.log'))
            $dr = $null
            $decBytes = -1
            $metrics = $null
            if ($er.ExitCode -eq 0 -and (Test-Path -LiteralPath $refIvf)) {
                $dr = Invoke-Exe -Exe $FfmpegDecode -Arguments @('-hide_banner','-loglevel','error','-y','-i',$refIvf,'-f','rawvideo','-pix_fmt',$pix,$refRaw) -LogPath (Join-Path $logDir ($base + '.' + $safeRef + '.decode.log'))
                if (Test-Path -LiteralPath $refRaw) { $decBytes = (Get-Item -LiteralPath $refRaw).Length }
                if ($dr.ExitCode -eq 0 -and $decBytes -eq [int64]$r.normalized.raw_bytes) {
                    $metrics = Get-FidelityMetrics -SrcRaw $rawPath -DecRaw $refRaw -W $w -H $h -Pix $pix -Fps $fps
                }
            }
            $ok = ($er.ExitCode -eq 0 -and $null -ne $dr -and $dr.ExitCode -eq 0 -and $decBytes -eq [int64]$r.normalized.raw_bytes)
            $refBytes = if (Test-Path -LiteralPath $refIvf) { (Get-Item -LiteralPath $refIvf).Length } else { 0 }
            [void]$referenceResults.Add([ordered]@{
                id = [string]$r.id; kind = [string]$r.kind; encoder = $ref
                status = if ($ok) { 'PASS' } else { 'FAIL' }
                encode_exit = $er.ExitCode; decode_exit = if ($null -ne $dr) { $dr.ExitCode } else { $null }
                encoded_bytes = $refBytes; decoded_bytes = $decBytes
                psnr = if ($null -ne $metrics) { $metrics.psnr } else { $null }
                ssim = if ($null -ne $metrics) { $metrics.ssim } else { $null }
                options = @($refOpts)
            })
            Write-Host ("[{0}] reference {1} {2} {3}: bytes={4} psnr={5} ssim={6}" -f $(if ($ok) { 'PASS' } else { 'FAIL' }), $ref, $r.kind, $r.id, $refBytes, $(if ($null -ne $metrics) { $metrics.psnr } else { '' }), $(if ($null -ne $metrics) { $metrics.ssim } else { '' }))
        }
    }
}

$timestampProbes = New-Object System.Collections.ArrayList
if (-not $SingleOnly) {
    $probeRow = @($rows | Where-Object { $_.id -eq 'h264-b-reorder-64x64-gop4' })[0]
    if ($null -eq $probeRow) {
        $probeRow = @($rows | Where-Object { $_.kind -eq 'multi_frame' -and [int]$_.normalized.frames -ge 4 })[0]
    }
    if ($null -ne $probeRow) {
        $probeRaw = Join-Path $rawDir ($probeRow.id + '.multi.raw')
        $pw = [int]$probeRow.normalized.width
        $ph = [int]$probeRow.normalized.height
        $ppix = [string]$probeRow.normalized.pix_fmt
        $pfps = [string]$probeRow.normalized.fps
        $probeA = Join-Path $outAbs 'timestamp_offset100.ivf'
        $probeB = Join-Path $outAbs 'timestamp_tb1000.ivf'
        foreach ($p in @($probeA, $probeB)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }
        $runA = Invoke-Exe -Exe $FfmpegEncode -Arguments @('-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt',$ppix,'-s',("{0}x{1}" -f $pw,$ph),'-r',$pfps,'-i',$probeRaw,'-frames:v','4','-vf','setpts=PTS+100','-r',$pfps,'-c:v','av1_gpu','-qp',[string]$qp,'-g','0','-f','ivf',$probeA)
        $runB = Invoke-Exe -Exe $FfmpegEncode -Arguments @('-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt',$ppix,'-s',("{0}x{1}" -f $pw,$ph),'-r',$pfps,'-i',$probeRaw,'-frames:v','4','-vf','settb=1/1000,setpts=250+N*40','-fps_mode','passthrough','-enc_time_base','1/1000','-c:v','av1_gpu','-qp',[string]$qp,'-g','0','-f','ivf',$probeB)
        $ptsA = @(); $ptsB = @(); $tbB = ''
        if ($runA.ExitCode -eq 0 -and (Test-Path -LiteralPath $probeA)) {
            $pa = Invoke-Exe -Exe $Ffprobe -Arguments @('-v','error','-select_streams','v:0','-show_entries','frame=pts','-of','csv=p=0',$probeA)
            foreach ($ln in ($pa.Output -split "`r?`n")) { if ($ln.Trim() -match '^-?\d+') { $ptsA += [int]$ln.Trim() } }
        }
        if ($runB.ExitCode -eq 0 -and (Test-Path -LiteralPath $probeB)) {
            $pb = Invoke-Exe -Exe $Ffprobe -Arguments @('-v','error','-select_streams','v:0','-show_entries','frame=pts','-of','csv=p=0',$probeB)
            foreach ($ln in ($pb.Output -split "`r?`n")) { if ($ln.Trim() -match '^-?\d+') { $ptsB += [int]$ln.Trim() } }
            $tb = Invoke-Exe -Exe $Ffprobe -Arguments @('-v','error','-select_streams','v:0','-show_entries','stream=time_base','-of','default=nw=1:nk=1',$probeB)
            $tbB = $tb.Output.Trim()
        }
        $okA = ($runA.ExitCode -eq 0 -and (($ptsA -join ',') -eq '100,101,102,103'))
        $okB = ($runB.ExitCode -eq 0 -and (($ptsB -join ',') -eq '250,290,330,370') -and $tbB -eq '1/1000')
        [void]$timestampProbes.Add([ordered]@{
            name = 'arbitrary_pts_offset'; status = if ($okA) { 'PASS' } else { 'FAIL' }
            encode_exit = $runA.ExitCode; expected_pts = @(100,101,102,103); got_pts = $ptsA
        })
        [void]$timestampProbes.Add([ordered]@{
            name = 'arbitrary_pts_timebase'; status = if ($okB) { 'PASS' } else { 'FAIL' }
            encode_exit = $runB.ExitCode; expected_time_base = '1/1000'; got_time_base = $tbB
            expected_pts = @(250,290,330,370); got_pts = $ptsB
        })
        Write-Host ("[{0}] timestamp_probe arbitrary_pts_offset: pts={1}" -f $(if ($okA) { 'PASS' } else { 'FAIL' }), ($ptsA -join ','))
        Write-Host ("[{0}] timestamp_probe arbitrary_pts_timebase: time_base={1} pts={2}" -f $(if ($okB) { 'PASS' } else { 'FAIL' }), $tbB, ($ptsB -join ','))
    }
}

$rowPass = @($rows | Where-Object { $_.status -eq 'PASS' }).Count
$rowFail = @($rows | Where-Object { $_.status -eq 'FAIL' }).Count
$cudaFail = @($cudaProbes | Where-Object { $_.status -ne 'PASS' }).Count
$refFail = @($referenceResults | Where-Object { $_.status -ne 'PASS' }).Count
$tsFail = @($timestampProbes | Where-Object { $_.status -ne 'PASS' }).Count
$pass = $rowPass
$fail = $rowFail + $tsFail + $cudaFail + $refFail
foreach ($r in $rows) {
    Write-Host ("[{0}] {1} {2}: frames={3} failures={4}" -f $r.status, $r.kind, $r.id, $r.normalized.frames, (@($r.failures) -join '; '))
}
$summary = [ordered]@{
    timestamp_utc = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ')
    classification = 'fate_regression (not AV1 specification conformance; not SVT-AV1 parity)'
    matrix = $matrixAbs; cache_dir = $cacheAbs; out_dir = $outAbs
    ffmpeg_encode = $FfmpegEncode; ffmpeg_decode = $FfmpegDecode; ffprobe = $Ffprobe
    pass = $pass; fail = $fail; rows = @($rows); timestamp_probes = @($timestampProbes); cuda_frame_probes = @($cudaProbes); reference_comparison = @($referenceResults)
}
$summaryPath = Join-Path $outAbs 'fate_results.json'
[IO.File]::WriteAllText($summaryPath, ($summary | ConvertTo-Json -Depth 12), (New-Object Text.UTF8Encoding $false))
Write-Host ("fate_matrix: PASS {0} FAIL {1} (results {2})" -f $pass, $fail, $summaryPath)
if ($fail -gt 0) { exit 1 }
exit 0
