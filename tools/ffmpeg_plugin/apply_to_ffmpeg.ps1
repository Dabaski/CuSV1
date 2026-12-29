# Apply the CuSV1 av1_gpu encoder changes to an FFmpeg 7.1 source checkout.
# Idempotent; does not vendor FFmpeg into this repository. ASCII-only.
param(
    [Parameter(Mandatory = $true)][string]$FfmpegDir
)

$ErrorActionPreference = 'Stop'
$utf8 = New-Object System.Text.UTF8Encoding($false)
$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$ff = [IO.Path]::GetFullPath($FfmpegDir)
$adapter = Join-Path $repoRoot 'tools\ffmpeg_plugin\av1_gpuenc.c'
if (-not (Test-Path -LiteralPath $adapter)) { throw "adapter missing: $adapter" }
foreach ($rel in @('configure', 'libavcodec\allcodecs.c', 'libavcodec\Makefile')) {
    if (-not (Test-Path -LiteralPath (Join-Path $ff $rel))) { throw "not an FFmpeg source tree (missing $rel): $ff" }
}

$dstAdapter = Join-Path $ff 'libavcodec\av1_gpuenc.c'
Copy-Item -LiteralPath $adapter -Destination $dstAdapter -Force
Write-Output ("copied adapter -> " + $dstAdapter)

$allcodecs = Join-Path $ff 'libavcodec\allcodecs.c'
$text = [IO.File]::ReadAllText($allcodecs)
if (-not $text.Contains('extern const FFCodec ff_av1_gpu_encoder;')) {
    $needle = "extern const FFCodec ff_av1_nvenc_encoder;`n"
    if (-not $text.Contains($needle)) { throw 'allcodecs.c: av1_nvenc_encoder anchor not found' }
    $text = $text.Replace($needle, $needle + "extern const FFCodec ff_av1_gpu_encoder;`n")
    [IO.File]::WriteAllText($allcodecs, $text, $utf8)
    Write-Output 'patched libavcodec/allcodecs.c'
} else {
    Write-Output 'already patched: libavcodec/allcodecs.c'
}

$makefile = Join-Path $ff 'libavcodec\Makefile'
$text = [IO.File]::ReadAllText($makefile)
if (-not $text.Contains('av1_gpuenc.o')) {
    $needle = "OBJS-`$(CONFIG_AV1_NVENC_ENCODER)       += nvenc_av1.o nvenc.o`n"
    if (-not $text.Contains($needle)) { throw 'Makefile: av1_nvenc_encoder anchor not found' }
    $text = $text.Replace($needle, $needle + "OBJS-`$(CONFIG_AV1_GPU_ENCODER)        += av1_gpuenc.o`n")
    [IO.File]::WriteAllText($makefile, $text, $utf8)
    Write-Output 'patched libavcodec/Makefile'
} else {
    Write-Output 'already patched: libavcodec/Makefile'
}

$configure = Join-Path $ff 'configure'
$text = [IO.File]::ReadAllText($configure)
$changed = $false
if (-not $text.Contains('# CuSV1: the native av1_gpu encoder is opt-in.')) {
    $anchor = @'
for n in $COMPONENT_LIST; do
    v=$(toupper ${n%s})_LIST
    eval enable \$$v
    eval ${n}_if_any="\$$v"
done

enable $ARCH_EXT_LIST
'@
    $new = @'
for n in $COMPONENT_LIST; do
    v=$(toupper ${n%s})_LIST
    eval enable \$$v
    eval ${n}_if_any="\$$v"
done

# CuSV1: the native av1_gpu encoder is opt-in.
disable av1_gpu_encoder

enable $ARCH_EXT_LIST
'@
    if (-not $text.Contains($anchor)) { throw 'configure: component-default anchor not found' }
    $text = $text.Replace($anchor, $new)
    $changed = $true
}
if (-not $text.Contains('--enable-av1-gpu)')) {
    $anchor = @'
        --enable-sdl)
            enable sdl2
        ;;
'@
    $new = @'
        --enable-av1-gpu)
            enable av1_gpu_encoder
        ;;
        --disable-av1-gpu)
            disable av1_gpu_encoder
        ;;
        --enable-sdl)
            enable sdl2
        ;;
'@
    if (-not $text.Contains($anchor)) { throw 'configure: option anchor not found' }
    $text = $text.Replace($anchor, $new)
    $changed = $true
}
if ($changed) {
    [IO.File]::WriteAllText($configure, $text, $utf8)
    Write-Output 'patched configure (--enable-av1-gpu, disabled by default)'
} else {
    Write-Output 'already patched: configure'
}
Write-Output 'done'
