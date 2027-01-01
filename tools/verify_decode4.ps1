# FS5c: the per-geometry decode gate, parameterized from TD5c's decode
# attempt #4. Decodes one committed v3 artifact with the machine's ffmpeg
# (libdav1d) and compares the decoded picture against the generator's
# fs2S_recon gate line - the content-1:1 check per geometry. Exits 0 on
# full success (decode + byte-exact content).
#
# CS5: the COLOR mode - decodes one committed color artifact to yuv420p
# raw, SPLITS the Y/U/V planes (4:2:0: Y = 64x64 = 4096 B at [0, 4096);
# U = 32x32 = 1024 B at [4096, 5120); V = 32x32 = 1024 B at [5120, 6144)),
# and compares each plane SEPARATELY against the gate's ecs4S_recon_y /
# recon_u / recon_v lines. Exits 0 on full success (decode + all three
# planes byte-exact).
#
# M1-a4b: the INTER mode - decodes the committed two-frame artifact
# src/l8_bitstream/tests/goldens/structural_inter_64.obu to yuv420p raw
# (12,288 B = 2 x 6,144 B frames: each frame 4096 Y + 1024 U + 1024 V) and
# compares SIX planes separately: frame 0 [0,6144) against the gate's
# ecs432_recon_y/u/v (the c32 keyframe recon) and frame 1 [6144,12288) against
# inter64_recon_y/u/v (the generator's forced-inter walk recon). Exits 0 only
# when all six planes are byte-exact; prints per-plane diff counts and the
# first divergence index.
#
# M1-a4c: the INTER2 mode - the 2x2-of-32x32 grid two-frame stream. Decodes
# the committed src/l8_bitstream/tests/goldens/structural_inter_64_g32.obu to
# yuv420p raw (12,288 B = 2 x 6,144 B) and compares SIX planes separately:
# frame 0 [0,6144) against the gate's ecs416_recon_y/u/v (the c16 / lumaB=32
# keyframe recon) and frame 1 [6144,12288) against inter2x2_recon_y/u/v (the
# generator's forced 2x2 32x32 inter walk recon). Exits 0 only when all six
# planes are byte-exact. The a4b -Inter 64 mode and its artifact are unchanged.
#
# Usage:  pwsh tools/verify_decode4.ps1 [-Geometry 4|8|16|32|64]
#   (default: 32 = the committed 47-byte four-16x16-leaves artifact)
#         pwsh tools/verify_decode4.ps1 [-Color 4|8|16|32]
#   (the color mode: the committed color keyframe artifacts)
#         pwsh tools/verify_decode4.ps1 [-Inter 64]
#   (the inter mode: the committed two-frame stream, six planes)
#         pwsh tools/verify_decode4.ps1 [-Inter2 64]
#   (the 2x2 grid inter mode: the committed g32 two-frame stream, six planes)
#         pwsh tools/verify_decode4.ps1 [-InterSearch 64]
#   (the searched-decision inter mode: artifact A - the committed
#    structural_inter_search64.obu two-frame stream; frame 0 vs the gate's
#    ecs432 keyframe recon, frame 1 vs the committed inter_search64_recon.raw
#    (the P2-10b driver's searched-leaf recon, pinned by the l19 test))
#         pwsh tools/verify_decode4.ps1 [-InterSearch2 64]
#   (the P2-11b searched 2x2-of-32x32 inter mode: artifact B - the committed
#    structural_inter_search64_g32.obu two-frame stream; frame 0 vs the gate's
#    ecs432 keyframe recon, frame 1 vs the committed
#    inter_search64_g32_recon.raw (the searched-grid driver's recon, pinned by
#    the l19 test))
#         pwsh tools/verify_decode4.ps1 [-InterSearchC 64]
#   (the P2-12b multi-reference + compound inter mode: artifact C - the
#    committed structural_inter_search64_compound.obu THREE-frame stream;
#    frame 0 vs the gate's ecs432 keyframe recon, frame 1 vs the committed
#    inter_search64_recon.raw (the artifact-A frame-1 walk is byte-identical),
#    frame 2 vs the committed inter_search64_compound_recon.raw (the compound
#    driver's frame-2 recon, pinned by the l19 test))
#         pwsh tools/verify_decode4.ps1 [-InterSearchM 64]
#   (the P2-12d decoded masked-compound inter mode: artifact C2 - the
#    committed structural_inter_search64_masked.obu THREE-frame stream;
#    frame 0 vs the gate's ecs432 keyframe recon, frame 1 vs the committed
#    inter_search64_recon.raw (the same frame-1 walk as artifact C), frame 2
#    vs the committed inter_search64_masked_recon.raw (the masked-compound
#    driver's frame-2 recon, pinned by the l19 test). Frame 2's block is the
#    group-1 COMPOUND_DIFFWTD candidate (comp_group_idx = 1 + diffwtd mask
#    literal), so the decoder exercises the masked-compound symbols and the
#    mask rebuild through the real dav1d path)
#         pwsh tools/verify_decode4.ps1 [-InterSearchO 64]
#   (the P2-13a OBMC motion-mode inter mode: artifact D - the committed
#    structural_inter_search64_obmc.obu two-frame stream; frame 0 vs the
#    gate's ecs432 keyframe recon, frame 1 vs the committed
#    inter_search64_obmc_recon.raw (the OBMC driver's recon, pinned by the
#    l19 test). The inter header sets is_motion_mode_switchable = 1 and the
#    tile carries the write_motion_mode symbols: TR SIMPLE (bit 0), BL and
#    BR OBMC_CAUSAL (bit 1), so the decoder exercises the obmc_cdf bit and
#    the OBMC prediction/blend through the real dav1d path)
#         pwsh tools/verify_decode4.ps1 [-InterSearchW 64]
#   (the P2-13b warped-motion inter mode: artifact D2 - the committed
#    structural_inter_search64_warped.obu two-frame stream; frame 0 vs the
#    gate's ecs432 keyframe recon, frame 1 vs the committed
#    inter_search64_warped_recon.raw (the warped driver's recon, pinned by the
#    l19 test). The inter header sets is_motion_mode_switchable = 1 and
#    allow_warped_motion = 1 (SPS enable_warped_motion = 1, 89-bit header), and
#    the tile carries the 3-symbol motion_mode_cdf symbols: TR WARPED (2), BL
#    WARPED (2), BR OBMC (1), so the decoder exercises the motion_mode_cdf and
#    the warped prediction through the real dav1d path)
#         pwsh tools/verify_decode4.ps1 [-InterSearchG 64]
#   (the P2-14a global-motion + GLOBALMV inter mode: artifact E - the
#    committed structural_inter_search64_gm.obu two-frame stream; frame 0 is
#    the hash-block keyframe walk (not an ecs4 gate fixture) and frame 1 the
#    searched 2x2 inter walk with the recovered GM model in the header
#    (write_global_motion LAST TRANSLATION) and TL GLOBALMV (-32,-32) /
#    TR-BL-BR NEARESTMV (-32,-32). Both frames are compared plane-by-plane
#    (6 planes) against the committed inter_search64_gm_recon.raw (12,288 B
#    = frame 0 Y/U/V + frame 1 Y/U/V, pinned by the l19 P2-14a test), so the
#    decoder exercises the global-motion header symbols and the GLOBALMV
#    inter-mode symbol through the real dav1d path)
#         pwsh tools/verify_decode4.ps1 [-InterSearchG2 64]
#   (the P2-14b ROTZOOM global-motion + shear-quad GLOBALMV inter mode:
#    artifact E2 - the committed structural_inter_search64_gm_rot.obu
#    two-frame stream; frame 0 is the hash-block keyframe walk and frame 1 the
#    searched 2x2 inter walk over the 6-degree rotated hash source, with the
#    recovered GM model in the header (write_global_motion LAST ROTZOOM
#    (-221184, 228352, 65418, 6908, -6908, 65418)) and all four leaves
#    GLOBALMV at the shear-quad MVs (-15,15) / (-15,-12) / (12,15) / (12,-12).
#    Both frames are compared plane-by-plane (6 planes) against the committed
#    inter_search64_gm_rot_recon.raw (12,288 B = frame 0 Y/U/V + frame 1
#    Y/U/V, pinned by the l19 P2-14b test), so the decoder exercises the
#    ROTZOOM header symbols (alpha + ROTZOOM translation subexpfin) and the
#    shear-quad GLOBALMV prediction through the real dav1d path)
#         pwsh tools/verify_decode4.ps1 [-InterSearchF 64]
#   (the P2-15a interpolation filter search (IFS) inter mode: artifact F1 -
#    the committed structural_inter_search64_ifs.obu two-frame stream; frame 0
#    is the CS4 S=32 keyframe walk (same fixture as artifact B) and frame 1 the
#    searched 2x2 inter walk over the CS4-shift source with the frame-header
#    interpolation_filter = SWITCHABLE (4) and enable_dual_filter = 0. All
#    four leaves pick EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH (pack 0x00010001) and
#    the tile carries write_mb_interp_filter symbols per leaf (TL/TR/BL/BR
#    symbol 1 = EIGHTTAP_SMOOTH), so the decoder exercises the switchable
#    interpolation filter header field, the per-block filter symbols and the
#    smooth-filter subpel prediction. Both frames are compared plane-by-plane
#    (6 planes) against the committed inter_search64_ifs_recon.raw (12,288 B
#    = frame 0 Y/U/V + frame 1 Y/U/V, pinned by the l19 P2-15a test))
#         pwsh tools/verify_decode4.ps1 [-InterSearchII 64]
#   (the P2-15b inter-intra inter mode: artifact F2 - the committed
#    structural_inter_search64_interintra.obu two-frame stream; frame 0 is the
#    CS4 S=32 keyframe walk (same fixture as artifact B/F1) and frame 1 the
#    searched 2x2 inter walk over the (CS4 shift + 128 + 1) >> 1 source with
#    SPS enable_interintra_compound = 1 (SPS payload ...9c 30 21) and regular
#    interpolation filter. The top-left 32x32 leaf is decoded as an
#    inter-intra block (is_interintra_used 1, interintra_mode DC 0, wedge flag
#    0, NEWMV mv (26,-4)); TR/BL/BR are ordinary inter leaves carrying the
#    interintra session flag 0 (TR NEWMV (36,-6); BL/BR NEARESTMV (26,-4)).
#    Both frames are compared plane-by-plane (6 planes) against the committed
#    inter_search64_interintra_recon.raw (12,288 B = frame 0 Y/U/V + frame 1
#    Y/U/V, pinned by the l19 P2-15b test), so the decoder exercises the
#    interintra_cdf mode/mode-cdf symbols at the TL and the combineInterintra
#    prediction through the real dav1d path)
#         pwsh tools/verify_decode4.ps1 [-F0AllIntra 64]
#   (the P4-6 F0 4-frame all-intra mode: the committed
#    structural_f0_4frame.obu multi-frame stream - 64x64 4:2:0 q100,
#    still_picture=0, every frame a KEY_FRAME with its own TD + SPS + OBU_FRAME
#    TU; all-intra RPS refresh_frame_mask 0xFF / primary_ref none / fresh
#    default CDFs per frame. Decodes 24,576 B = 4 x 6,144 B and compares
#    every frame/plane against the committed f0_4frame_recon.raw (24,576 B,
#    per frame Y 4096 + U 1024 + V 1024); no frame may drift)
#         pwsh tools/verify_decode4.ps1 [-F1LowDelay 64]
#   (the P4-6 F1 4-frame low-delay P mode: the committed
#    structural_f1_4frame.obu stream - 64x64 4:2:0 q100, still_picture=0; TU 0
#    = TD + SPS + OBU_FRAME (KEY_FRAME, refresh 0xFF, primary_ref none,
#    refresh_frame_context BACKWARD); TUs 1..3 = TD + OBU_FRAME (INTER_FRAME
#    P_SLICE, single ref LAST, primary_ref 0, refresh_frame_context BACKWARD,
#    LD-CQP refresh masks 0x02/0x04/0x01 cycling; carried adapted CDFs with
#    counters reset between frames). Decodes 24,576 B = 4 x 6,144 B and
#    compares every frame/plane against the committed f1_4frame_recon.raw
#    (24,576 B, per frame Y 4096 + U 1024 + V 1024); no frame may drift)
#         pwsh tools/verify_decode4.ps1 [-Tiles2 64]
#   (the P4-4 2-tile-column keyframe mode: the committed
#    structural_keyframe_128x128_tiles2.obu - 128x128 4:2:0 q100, uniform
#    2x1 tiles (two 64x128 tiles, each 2 SB rows x 1 SB column), tile_info
#    cols_log2=1/rows_log2=0, tile id + tile_size_bytes_minus_1 in the frame
#    header, 1-byte tile group header and 2-byte LE tile size-1 prefixes.
#    Decodes 24,576 B = Y 16,384 + U 4,096 + V 4,096 and compares every plane
#    against the committed keyframe_128x128_tiles2_recon.raw (24,576 B))
#         pwsh tools/verify_decode4.ps1 [-Tiles4 64]
#   (the P4-4 2x2-tile keyframe mode: the committed
#    structural_keyframe_256x128_tiles4.obu - 256x128 4:2:0 q100, uniform
#    2x2 tiles (four 128x64 tiles, each 1 SB row x 2 SB columns), tile_info
#    cols_log2=1/rows_log2=1, tile id 3 over 2 bits + tile_size_bytes_minus_1,
#    1-byte tile group header, 2-byte LE tile size-1 prefixes for 3 of 4
#    tiles. Decodes 49,152 B = Y 32,768 + U 8,192 + V 8,192 and compares every
#    plane against the committed keyframe_256x128_tiles4_recon.raw (49,152 B))
#         pwsh tools/verify_decode4.ps1 [-TenBit128 128]
#   (the P4-10a 10-bit keyframe mode: the committed
#    structural_keyframe_10bit_128.obu - 128x128 4:2:0 10-bit q100, 64x64-leaf
#    intra mode search walk, 2 bytes/sample LE. Decodes to yuv420p10le raw 49,152 B =
#    Y 32,768 + U 8,192 + V 8,192 and compares every plane sample-exactly
#    (16-bit LE) against the committed keyframe_10bit_128_recon.raw)
param(
    [int]$Geometry = -1,
    [int]$Color = -1,
    [int]$Inter = -1,
    [int]$Inter2 = -1,
    [int]$InterSearch = -1,
    [int]$InterSearch2 = -1,
    [int]$InterSearchC = -1,
    [int]$InterSearchM = -1,
    [int]$InterSearchO = -1,
    [int]$InterSearchW = -1,
    [int]$InterSearchG = -1,
    [int]$InterSearchG2 = -1,
    [int]$InterSearchF = -1,
    [int]$InterSearchII = -1,
    [int]$F0AllIntra = -1,
    [int]$F1LowDelay = -1,
    [int]$Tiles2 = -1,
    [int]$Tiles4 = -1,
    [int]$Lossless64 = -1,
    [int]$Lossless128 = -1,
    [int]$LosslessF0 = -1,
    [int]$TenBit128 = -1
)

$ErrorActionPreference = "Continue"
$repo = Split-Path $PSScriptRoot -Parent
$gatePath = Join-Path $repo "tools\golden_gen\expected_primitives.txt"
$temp = Join-Path $env:TEMP "decode4"
New-Item -ItemType Directory $temp -Force | Out-Null

$ffmpeg = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source
if (-not $ffmpeg) { Write-Output "FAIL: ffmpeg not on PATH"; exit 2 }

if ($F1LowDelay -ge 0) {
    if ($F1LowDelay -ne 64) {
        Write-Output ("FAIL: unknown F1-low-delay geometry " + $F1LowDelay + " (only 64 is committed)"); exit 1
    }
    # P4-6 F1: the 4-frame low-delay P stream (64x64 4:2:0 q100, still_picture=0;
    # TU 0 KEY_FRAME (TD + SPS + OBU_FRAME), TUs 1..3 P_SLICE (TD + OBU_FRAME)
    # with primary_ref 0 + refresh_frame_context BACKWARD + carried CDFs).
    # Decodes 24,576 B = 4 x 6,144 B; every frame/plane compares against the
    # committed per-frame recon raw f1_4frame_recon.raw.
    $artifactName = "structural_f1_4frame.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\f1_4frame_recon.raw"
    $raw = Join-Path $temp "decode4_f1_4frame.raw"
    Write-Output ("f1 4-frame low-delay P i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 4 frames)"

    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 24576) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 24576 = 4 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 24576) {
        Write-Output ("FAIL: committed F1 recon has " + $recon.Length + " bytes (want 24576)"); exit 5
    }
    $fail = 0
    for ($f = 0; $f -lt 4; $f++) {
        $base = $f * 6144
        $planes = @(
            @{ name = ("F" + $f + ".Y"); off = $base;        pixels = 4096 },
            @{ name = ("F" + $f + ".U"); off = $base + 4096; pixels = 1024 },
            @{ name = ("F" + $f + ".V"); off = $base + 5120; pixels = 1024 })
        foreach ($p in $planes) {
            $diff = 0
            $first = -1
            for ($i = 0; $i -lt $p.pixels; $i++) {
                if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
            }
            if ($diff -eq 0) {
                Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed F1 recon")
            } else {
                Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                              " bytes differ, first at " + $first)
                $fail = 1
            }
        }
    }
    if ($fail -eq 0) {
        Write-Output "F1 CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

# P4-9: lossless keyframe modes. Decodes the committed coded_lossless q0
# keyframe artifact (ONLY_4X4 4x4 WHT walk) to yuv420p and compares all
# planes byte-exactly against the committed recon raw, which IS the source
# frame (Y/U/V 100% equal to source; the CLI test and the matrix rows pin
# decoded == source).
if ($Lossless64 -ge 0 -or $Lossless128 -ge 0) {
    if ($Lossless64 -ge 0 -and $Lossless128 -ge 0) {
        Write-Output "FAIL: choose one of -Lossless64 / -Lossless128"; exit 1
    }
    if ($Lossless64 -ge 0) {
        if ($Lossless64 -ne 64) {
            Write-Output ("FAIL: unknown lossless-64 geometry " + $Lossless64 + " (only 64 is committed)"); exit 1
        }
        $artifactName = "structural_keyframe_lossless_64.obu"
        $reconName = "keyframe_lossless_64_recon.raw"
        $raw = Join-Path $temp "decode4_lossless_64.raw"
        $label = "LOSSLESS64"
        $desc = "64x64 lossless keyframe (q0, ONLY_4X4 WHT; Y/U/V == source)"
        $total = 6144
        $planes = @(
            @{ name = "Y"; off = 0;    pixels = 4096 },
            @{ name = "U"; off = 4096; pixels = 1024 },
            @{ name = "V"; off = 5120; pixels = 1024 })
    } else {
        if ($Lossless128 -ne 128) {
            Write-Output ("FAIL: unknown lossless-128 geometry " + $Lossless128 + " (only 128 is committed)"); exit 1
        }
        $artifactName = "structural_keyframe_lossless_128.obu"
        $reconName = "keyframe_lossless_128_recon.raw"
        $raw = Join-Path $temp "decode4_lossless_128.raw"
        $label = "LOSSLESS128"
        $desc = "128x128 lossless keyframe (q0, ONLY_4X4 WHT; Y/U/V == source)"
        $total = 24576
        $planes = @(
            @{ name = "Y"; off = 0;     pixels = 16384 },
            @{ name = "U"; off = 16384; pixels = 4096 },
            @{ name = "V"; off = 20480; pixels = 4096 })
    }
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $reconName)
    Write-Output ($label + " lossless keyframe : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 1 frame)"

    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne $total) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want " + $total + ")"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne $total) {
        Write-Output ("FAIL: committed " + $label + " recon has " + $recon.Length + " bytes (want " + $total + ")"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed " + $label + " recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output ($label + " CONTENT 1:1: " + $desc + " (Y, U, V) all byte-exact")
        exit 0
    }
    exit 6
}

# P4-9: 2-frame all-intra lossless (F0 multi-frame): frame 0 = CS4 64x64
# 4:2:0, frame 1 = grid 64x64 4:2:0; both coded_lossless q0 ONLY_4X4 WHT
# keyframes (still_picture=0, SPS repeated per KEY_FRAME). Decodes 12,288 B =
# 2 x 6,144 B; both frames/planes compare byte-exactly against the committed
# recon raw, which IS the two source frames.
if ($LosslessF0 -ge 0) {
    if ($LosslessF0 -ne 64) {
        Write-Output ("FAIL: unknown lossless-F0 geometry " + $LosslessF0 + " (only 64 is committed)"); exit 1
    }
    $artifact = Join-Path $repo "src\l8_bitstream\tests\goldens\structural_f0_lossless_2frame.obu"
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\f0_lossless_2frame_recon.raw"
    $raw = Join-Path $temp "decode4_f0_lossless_2frame.raw"
    Write-Output ("f0 2-frame lossless i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")
    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 12288) {
        Write-Output ("FAIL: committed F0 lossless recon has " + $recon.Length + " bytes (want 12288)"); exit 5
    }
    $fail = 0
    for ($f = 0; $f -lt 2; $f++) {
        $base = $f * 6144
        $planes = @(
            @{ name = ("F" + $f + ".Y"); off = $base;        pixels = 4096 },
            @{ name = ("F" + $f + ".U"); off = $base + 4096; pixels = 1024 },
            @{ name = ("F" + $f + ".V"); off = $base + 5120; pixels = 1024 })
        foreach ($p in $planes) {
            $diff = 0
            $first = -1
            for ($i = 0; $i -lt $p.pixels; $i++) {
                if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
            }
            if ($diff -eq 0) {
                Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed F0 lossless recon")
            } else {
                Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                              " bytes differ, first at " + $first)
                $fail = 1
            }
        }
    }
    if ($fail -eq 0) {
        Write-Output "F0 LOSSLESS CONTENT 1:1: frames 0 and 1 (Y, U, V) all byte-exact (== source)"
        exit 0
    }
    exit 6
}

# P4-10a: 10-bit keyframe mode. Decodes the committed
# structural_keyframe_10bit_128.obu (128x128 4:2:0 10-bit q100, 64x64-leaf
# intra mode search walk, 2 bytes/sample LE) to yuv420p10le raw (49,152 B = Y 32,768 +
# U 8,192 + V 8,192) and compares all three planes sample-exactly (16-bit LE)
# against the committed keyframe_10bit_128_recon.raw (49,152 B).
if ($TenBit128 -ge 0) {
    if ($TenBit128 -ne 128) {
        Write-Output ("FAIL: unknown 10-bit geometry " + $TenBit128 + " (only 128 is committed)"); exit 1
    }
    $artifact = Join-Path $repo "src\l8_bitstream\tests\goldens\structural_keyframe_10bit_128.obu"
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\keyframe_10bit_128_recon.raw"
    $raw = Join-Path $temp "decode4_10bit_128.raw"
    Write-Output ("TENBIT128 keyframe : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")
    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p10le $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p10le, 1 frame, 2 bytes/sample LE)"
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 49152) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 49152 = Y 32768 + U 8192 + V 8192)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 49152) {
        Write-Output ("FAIL: committed TENBIT128 recon has " + $recon.Length + " bytes (want 49152)"); exit 5
    }
    $planes = @(
        @{ name = "Y"; off = 0;     samples = 16384 },
        @{ name = "U"; off = 32768; samples = 4096 },
        @{ name = "V"; off = 40960; samples = 4096 })
    $fail = 0
    foreach ($p in $planes) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.samples; $i++) {
            $a = [BitConverter]::ToUInt16($got, $p.off + 2 * $i)
            $b = [BitConverter]::ToUInt16($recon, $p.off + 2 * $i)
            if ($a -ne $b) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.samples + " samples, " + (2 * $p.samples) + " B) vs committed TENBIT128 recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.samples +
                          " samples differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "TENBIT128 CONTENT 1:1: 128x128 10-bit 4:2:0 keyframe (Y, U, V) all sample-exact"
        exit 0
    }
    exit 6
}

if ($Tiles2 -ge 0 -or $Tiles4 -ge 0) {
    if ($Tiles2 -ge 0 -and $Tiles4 -ge 0) {
        Write-Output "FAIL: choose one of -Tiles2 / -Tiles4"; exit 1
    }
    if ($Tiles2 -ge 0) {
        if ($Tiles2 -ne 64) {
            Write-Output ("FAIL: unknown tiles-2 geometry " + $Tiles2 + " (only 64 is committed)"); exit 1
        }
        # P4-4: 128x128 2-tile-column keyframe (two 64x128 tiles; uniform 2x1).
        $artifactName = "structural_keyframe_128x128_tiles2.obu"
        $reconName = "keyframe_128x128_tiles2_recon.raw"
        $raw = Join-Path $temp "decode4_tiles2_128x128.raw"
        $label = "TILES2"
        $desc = "128x128 2 tile columns (2 tiles)"
        $total = 24576
        $planes = @(
            @{ name = "Y"; off = 0;     pixels = 16384 },
            @{ name = "U"; off = 16384; pixels = 4096 },
            @{ name = "V"; off = 20480; pixels = 4096 })
    } else {
        if ($Tiles4 -ne 64) {
            Write-Output ("FAIL: unknown tiles-4 geometry " + $Tiles4 + " (only 64 is committed)"); exit 1
        }
        # P4-4: 256x128 2x2-tile keyframe (four 128x64 tiles; uniform 2x2).
        $artifactName = "structural_keyframe_256x128_tiles4.obu"
        $reconName = "keyframe_256x128_tiles4_recon.raw"
        $raw = Join-Path $temp "decode4_tiles4_256x128.raw"
        $label = "TILES4"
        $desc = "256x128 2x2 tiles (4 tiles)"
        $total = 49152
        $planes = @(
            @{ name = "Y"; off = 0;     pixels = 32768 },
            @{ name = "U"; off = 32768; pixels = 8192 },
            @{ name = "V"; off = 40960; pixels = 8192 })
    }
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $reconName)
    Write-Output ($label + " tile keyframe i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 1 frame)"

    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne $total) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want " + $total + ")"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne $total) {
        Write-Output ("FAIL: committed " + $label + " recon has " + $recon.Length + " bytes (want " + $total + ")"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed " + $label + " recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output ($label + " CONTENT 1:1: " + $desc + " (Y, U, V) all byte-exact")
        exit 0
    }
    exit 6
}

if ($F0AllIntra -ge 0) {
    if ($F0AllIntra -ne 64) {
        Write-Output ("FAIL: unknown F0-all-intra geometry " + $F0AllIntra + " (only 64 is committed)"); exit 1
    }
    # P4-6 F0: the 4-frame all-intra stream (64x64 4:2:0 q100, still_picture=0;
    # every frame a KEY_FRAME with its own TD + SPS + OBU_FRAME TU). Decodes
    # 24,576 B = 4 x 6,144 B; every frame/plane compares against the committed
    # per-frame recon raw f0_4frame_recon.raw (4 x [Y 4096, U 1024, V 1024]).
    $artifactName = "structural_f0_4frame.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\f0_4frame_recon.raw"
    $raw = Join-Path $temp "decode4_f0_4frame.raw"
    Write-Output ("f0 4-frame all-intra i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 4 frames)"

    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 24576) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 24576 = 4 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 24576) {
        Write-Output ("FAIL: committed F0 recon has " + $recon.Length + " bytes (want 24576)"); exit 5
    }
    $fail = 0
    for ($f = 0; $f -lt 4; $f++) {
        $base = $f * 6144
        $planes = @(
            @{ name = ("F" + $f + ".Y"); off = $base;        pixels = 4096 },
            @{ name = ("F" + $f + ".U"); off = $base + 4096; pixels = 1024 },
            @{ name = ("F" + $f + ".V"); off = $base + 5120; pixels = 1024 })
        foreach ($p in $planes) {
            $diff = 0
            $first = -1
            for ($i = 0; $i -lt $p.pixels; $i++) {
                if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
            }
            if ($diff -eq 0) {
                Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed F0 recon")
            } else {
                Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                              " bytes differ, first at " + $first)
                $fail = 1
            }
        }
    }
    if ($fail -eq 0) {
        Write-Output "F0 CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearchM -ge 0) {
    if ($InterSearchM -ne 64) {
        Write-Output ("FAIL: unknown inter-search-masked geometry " + $InterSearchM + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_masked.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $recon1File = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_recon.raw"
    $recon2File = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_masked_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_masked.raw"
    Write-Output ("inter-search-masked i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 3 frames)"

    # 18,432 B = 3 x 6,144 B. Frame 0 = [0,6144) vs the gate's c32 keyframe
    # recon (ecs432_recon_*); frame 1 = [6144,12288) vs the committed
    # inter_search64_recon.raw (artifact-A frame-1 recon: same keyframe, same
    # frame-1 source/decision/walk); frame 2 = [12288,18432) vs the committed
    # inter_search64_masked_recon.raw (the P2-12d masked-compound driver's
    # frame-2 recon).
    $f0 = @(
        @{ name = "F0.Y"; tag = "ecs432_recon_y"; off = 0;    pixels = 4096 },
        @{ name = "F0.U"; tag = "ecs432_recon_u"; off = 4096; pixels = 1024 },
        @{ name = "F0.V"; tag = "ecs432_recon_v"; off = 5120; pixels = 1024 })
    $f1 = @(
        @{ name = "F1.Y"; roff = 0;    off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; roff = 4096; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; roff = 5120; off = 11264; pixels = 1024 })
    $f2 = @(
        @{ name = "F2.Y"; roff = 0;    off = 12288; pixels = 4096 },
        @{ name = "F2.U"; roff = 4096; off = 16384; pixels = 1024 },
        @{ name = "F2.V"; roff = 5120; off = 17408; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 18432) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 18432 = 3 x 6144)"); exit 5
    }
    $recon1 = [System.IO.File]::ReadAllBytes($recon1File)
    $recon2 = [System.IO.File]::ReadAllBytes($recon2File)
    if ($recon1.Length -ne 6144) {
        Write-Output ("FAIL: committed artifact-A recon has " + $recon1.Length + " bytes (want 6144)"); exit 5
    }
    if ($recon2.Length -ne 6144) {
        Write-Output ("FAIL: committed masked recon has " + $recon2.Length + " bytes (want 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $f0) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs gate " + $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    foreach ($p in $f1) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon1[$p.roff + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed artifact-A recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    foreach ($p in $f2) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon2[$p.roff + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed masked recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH-MASKED CONTENT 1:1: frames 0, 1 and 2 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearchO -ge 0) {
    if ($InterSearchO -ne 64) {
        Write-Output ("FAIL: unknown inter-search-obmc geometry " + $InterSearchO + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_obmc.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_obmc_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_obmc.raw"
    Write-Output ("inter-search-obmc i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Frame 0 = [0,6144) vs the gate's c32 keyframe
    # recon (ecs432_recon_*); frame 1 = [6144,12288) vs the committed OBMC
    # driver recon inter_search64_obmc_recon.raw (Y 4096 + U 1024 + V 1024),
    # pinned by the l19 P2-13a three-way test.
    $f0 = @(
        @{ name = "F0.Y"; tag = "ecs432_recon_y"; off = 0;    pixels = 4096 },
        @{ name = "F0.U"; tag = "ecs432_recon_u"; off = 4096; pixels = 1024 },
        @{ name = "F0.V"; tag = "ecs432_recon_v"; off = 5120; pixels = 1024 })
    $f1 = @(
        @{ name = "F1.Y"; roff = 0;    off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; roff = 4096; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; roff = 5120; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 6144) {
        Write-Output ("FAIL: committed OBMC recon has " + $recon.Length + " bytes (want 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $f0) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs gate " + $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    foreach ($p in $f1) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.roff + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed OBMC recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH-OBMC CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearchG -ge 0) {
    if ($InterSearchG -ne 64) {
        Write-Output ("FAIL: unknown inter-search-gm geometry " + $InterSearchG + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_gm.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_gm_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_gm.raw"
    Write-Output ("inter-search-gm i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Both frames compare against the committed
    # inter_search64_gm_recon.raw: frame 0 = hash-block keyframe recon (the
    # keyframe is not an ecs4 gate fixture); frame 1 = GM inter walk recon.
    $planes = @(
        @{ name = "F0.Y"; off = 0;    pixels = 4096 },
        @{ name = "F0.U"; off = 4096; pixels = 1024 },
        @{ name = "F0.V"; off = 5120; pixels = 1024 },
        @{ name = "F1.Y"; off = 6144; pixels = 4096 },
        @{ name = "F1.U"; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 12288) {
        Write-Output ("FAIL: committed GM recon has " + $recon.Length + " bytes (want 12288)"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed GM recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH-GM CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearchF -ge 0) {
    if ($InterSearchF -ne 64) {
        Write-Output ("FAIL: unknown inter-search-ifs geometry " + $InterSearchF + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_ifs.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_ifs_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_ifs.raw"
    Write-Output ("inter-search-ifs i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Both frames compare against the committed
    # inter_search64_ifs_recon.raw: frame 0 = CS4 keyframe recon; frame 1 =
    # IFS inter walk recon (the switchable filter symbols select EIGHTTAP_SMOOTH
    # per leaf, matching the encoder's per-leaf prediction).
    $planes = @(
        @{ name = "F0.Y"; off = 0;     pixels = 4096 },
        @{ name = "F0.U"; off = 4096;  pixels = 1024 },
        @{ name = "F0.V"; off = 5120;  pixels = 1024 },
        @{ name = "F1.Y"; off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 12288) {
        Write-Output ("FAIL: committed IFS recon has " + $recon.Length + " bytes (want 12288)"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed IFS recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH-IFS CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearchII -ge 0) {
    if ($InterSearchII -ne 64) {
        Write-Output ("FAIL: unknown inter-search-interintra geometry " + $InterSearchII + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_interintra.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_interintra_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_interintra.raw"
    Write-Output ("inter-search-interintra i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Both frames compare against the committed
    # inter_search64_interintra_recon.raw: frame 0 = CS4 keyframe recon;
    # frame 1 = inter-intra inter walk recon (TL DC inter-intra block, other
    # leaves ordinary inter; the decoder derives the same combineInterintra
    # prediction as the l19 adapter).
    $planes = @(
        @{ name = "F0.Y"; off = 0;     pixels = 4096 },
        @{ name = "F0.U"; off = 4096;  pixels = 1024 },
        @{ name = "F0.V"; off = 5120;  pixels = 1024 },
        @{ name = "F1.Y"; off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 12288) {
        Write-Output ("FAIL: committed inter-intra recon has " + $recon.Length + " bytes (want 12288)"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed inter-intra recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH-INTERINTRA CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearchG2 -ge 0) {
    if ($InterSearchG2 -ne 64) {
        Write-Output ("FAIL: unknown inter-search-gm-rotzoom geometry " + $InterSearchG2 + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_gm_rot.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_gm_rot_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_gm_rot.raw"
    Write-Output ("inter-search-gm-rotzoom i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Both frames compare against the committed
    # inter_search64_gm_rot_recon.raw: frame 0 = hash-block keyframe recon;
    # frame 1 = ROTZOOM GLOBALMV inter walk recon. The decoder reconstructs
    # the ROTZOOM wmmat from the header and warps the reference for all four
    # GLOBALMV leaves (is_global_mv_block).
    $planes = @(
        @{ name = "F0.Y"; off = 0;     pixels = 4096 },
        @{ name = "F0.U"; off = 4096;  pixels = 1024 },
        @{ name = "F0.V"; off = 5120;  pixels = 1024 },
        @{ name = "F1.Y"; off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 12288) {
        Write-Output ("FAIL: committed GM-ROT recon has " + $recon.Length + " bytes (want 12288)"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.off + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed GM-ROT recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH-GM-ROTZOOM CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearchW -ge 0) {
    if ($InterSearchW -ne 64) {
        Write-Output ("FAIL: unknown inter-search-warped geometry " + $InterSearchW + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_warped.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_warped_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_warped.raw"
    Write-Output ("inter-search-warped i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Frame 0 = [0,6144) vs the gate's c32 keyframe
    # recon (ecs432_recon_*); frame 1 = [6144,12288) vs the committed warped
    # driver recon inter_search64_warped_recon.raw (Y 4096 + U 1024 + V 1024),
    # pinned by the l19 P2-13b three-way test.
    $f0 = @(
        @{ name = "F0.Y"; tag = "ecs432_recon_y"; off = 0;    pixels = 4096 },
        @{ name = "F0.U"; tag = "ecs432_recon_u"; off = 4096; pixels = 1024 },
        @{ name = "F0.V"; tag = "ecs432_recon_v"; off = 5120; pixels = 1024 })
    $f1 = @(
        @{ name = "F1.Y"; roff = 0;    off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; roff = 4096; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; roff = 5120; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 6144) {
        Write-Output ("FAIL: committed warped recon has " + $recon.Length + " bytes (want 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $f0) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs gate " + $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    foreach ($p in $f1) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.roff + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed warped recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH-WARPED CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearchC -ge 0) {
    if ($InterSearchC -ne 64) {
        Write-Output ("FAIL: unknown inter-search-compound geometry " + $InterSearchC + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_compound.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $recon1File = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_recon.raw"
    $recon2File = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_compound_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_compound.raw"
    Write-Output ("inter-search-compound i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 3 frames)"

    # 18,432 B = 3 x 6,144 B. Frame 0 = [0,6144) vs the gate's c32 keyframe
    # recon (ecs432_recon_*); frame 1 = [6144,12288) vs the committed
    # inter_search64_recon.raw (artifact-A frame-1 recon: same keyframe, same
    # frame-1 source/decision/walk); frame 2 = [12288,18432) vs the committed
    # inter_search64_compound_recon.raw (the P2-12b driver's frame-2 recon).
    $f0 = @(
        @{ name = "F0.Y"; tag = "ecs432_recon_y"; off = 0;    pixels = 4096 },
        @{ name = "F0.U"; tag = "ecs432_recon_u"; off = 4096; pixels = 1024 },
        @{ name = "F0.V"; tag = "ecs432_recon_v"; off = 5120; pixels = 1024 })
    $f1 = @(
        @{ name = "F1.Y"; roff = 0;    off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; roff = 4096; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; roff = 5120; off = 11264; pixels = 1024 })
    $f2 = @(
        @{ name = "F2.Y"; roff = 0;    off = 12288; pixels = 4096 },
        @{ name = "F2.U"; roff = 4096; off = 16384; pixels = 1024 },
        @{ name = "F2.V"; roff = 5120; off = 17408; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 18432) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 18432 = 3 x 6144)"); exit 5
    }
    $recon1 = [System.IO.File]::ReadAllBytes($recon1File)
    $recon2 = [System.IO.File]::ReadAllBytes($recon2File)
    if ($recon1.Length -ne 6144) {
        Write-Output ("FAIL: committed artifact-A recon has " + $recon1.Length + " bytes (want 6144)"); exit 5
    }
    if ($recon2.Length -ne 6144) {
        Write-Output ("FAIL: committed compound recon has " + $recon2.Length + " bytes (want 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $f0) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs gate " + $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    foreach ($p in $f1) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon1[$p.roff + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed artifact-A recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    foreach ($p in $f2) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon2[$p.roff + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed compound recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH-COMPOUND CONTENT 1:1: frames 0, 1 and 2 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearch2 -ge 0) {
    if ($InterSearch2 -ne 64) {
        Write-Output ("FAIL: unknown inter-search2 geometry " + $InterSearch2 + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64_g32.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_g32_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64_g32.raw"
    Write-Output ("inter-search2 i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Frame 0 = [0,6144) vs the gate's c32 keyframe
    # recon (ecs432_recon_*); frame 1 = [6144,12288) vs the committed searched
    # grid recon inter_search64_g32_recon.raw (Y 4096 + U 1024 + V 1024), the
    # P2-11b driver's frame-1 recon pinned by the l19 test.
    $f0 = @(
        @{ name = "F0.Y"; tag = "ecs432_recon_y"; off = 0;    pixels = 4096 },
        @{ name = "F0.U"; tag = "ecs432_recon_u"; off = 4096; pixels = 1024 },
        @{ name = "F0.V"; tag = "ecs432_recon_v"; off = 5120; pixels = 1024 })
    $f1 = @(
        @{ name = "F1.Y"; roff = 0;    off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; roff = 4096; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; roff = 5120; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 6144) {
        Write-Output ("FAIL: committed searched grid recon has " + $recon.Length + " bytes (want 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $f0) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs gate " + $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    foreach ($p in $f1) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.roff + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed searched grid recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH2 CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($InterSearch -ge 0) {
    if ($InterSearch -ne 64) {
        Write-Output ("FAIL: unknown inter-search geometry " + $InterSearch + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_search64.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $reconFile = Join-Path $repo "src\l8_bitstream\tests\goldens\inter_search64_recon.raw"
    $raw = Join-Path $temp "decode4_inter_search64.raw"
    Write-Output ("inter-search i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Frame 0 = [0,6144) vs the gate's c32 keyframe
    # recon (ecs432_recon_*); frame 1 = [6144,12288) vs the committed searched
    # recon inter_search64_recon.raw (Y 4096 + U 1024 + V 1024), the P2-10b
    # driver's frame-1 recon pinned by the l19 test.
    $f0 = @(
        @{ name = "F0.Y"; tag = "ecs432_recon_y"; off = 0;    pixels = 4096 },
        @{ name = "F0.U"; tag = "ecs432_recon_u"; off = 4096; pixels = 1024 },
        @{ name = "F0.V"; tag = "ecs432_recon_v"; off = 5120; pixels = 1024 })
    $f1 = @(
        @{ name = "F1.Y"; roff = 0;    off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; roff = 4096; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; roff = 5120; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $recon = [System.IO.File]::ReadAllBytes($reconFile)
    if ($recon.Length -ne 6144) {
        Write-Output ("FAIL: committed searched recon has " + $recon.Length + " bytes (want 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $f0) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs gate " + $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    foreach ($p in $f1) {
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $recon[$p.roff + $i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        if ($diff -eq 0) {
            Write-Output ("plane " + $p.name + ": CONTENT 1:1 (" + $p.pixels + " B) vs committed searched recon")
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER-SEARCH CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($Inter2 -ge 0) {
    if ($Inter2 -ne 64) {
        Write-Output ("FAIL: unknown inter2 geometry " + $Inter2 + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_64_g32.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $raw = Join-Path $temp "decode4_inter2_64.raw"
    Write-Output ("inter2 i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Frame 0 = [0,6144), frame 1 = [6144,12288);
    # within each frame the 4:2:0 planes are contiguous Y[0,4096) U[4096,5120)
    # V[5120,6144). Frame 0's expected = the c16 (ecs416) keyframe recon;
    # frame 1's = the forced 2x2 32x32 inter walk recon.
    $planes = @(
        @{ name = "F0.Y"; tag = "ecs416_recon_y";  off = 0;     pixels = 4096 },
        @{ name = "F0.U"; tag = "ecs416_recon_u";  off = 4096;  pixels = 1024 },
        @{ name = "F0.V"; tag = "ecs416_recon_v";  off = 5120;  pixels = 1024 },
        @{ name = "F1.Y"; tag = "inter2x2_recon_y"; off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; tag = "inter2x2_recon_u"; off = 10240; pixels = 1024 },
        @{ name = "F1.V"; tag = "inter2x2_recon_v"; off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        $fp = ($want[0..3] | ForEach-Object { $_.ToString("x2") }) -join " "
        Write-Output ("plane " + $p.name + " [" + $p.off + "," + ($p.off + $p.pixels) +
                      ") (" + $p.pixels + " B): expected fingerprint " + $fp)
        if ($diff -eq 0) {
            Write-Output ("  CONTENT 1:1: all " + $p.pixels + " decoded bytes match the generator's " +
                          $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER2 CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($Inter -ge 0) {
    if ($Inter -ne 64) {
        Write-Output ("FAIL: unknown inter geometry " + $Inter + " (only 64 is committed)"); exit 1
    }
    $artifactName = "structural_inter_64.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $raw = Join-Path $temp "decode4_inter64.raw"
    Write-Output ("inter i64 : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p, 2 frames)"

    # 12,288 B = 2 x 6,144 B. Frame 0 = [0,6144), frame 1 = [6144,12288);
    # within each frame the 4:2:0 planes are contiguous Y[0,4096) U[4096,5120)
    # V[5120,6144). Frame 0's expected = the c32 keyframe recon; frame 1's =
    # the forced-inter walk recon.
    $planes = @(
        @{ name = "F0.Y"; tag = "ecs432_recon_y";   off = 0;     pixels = 4096 },
        @{ name = "F0.U"; tag = "ecs432_recon_u";   off = 4096;  pixels = 1024 },
        @{ name = "F0.V"; tag = "ecs432_recon_v";   off = 5120;  pixels = 1024 },
        @{ name = "F1.Y"; tag = "inter64_recon_y";  off = 6144;  pixels = 4096 },
        @{ name = "F1.U"; tag = "inter64_recon_u";  off = 10240; pixels = 1024 },
        @{ name = "F1.V"; tag = "inter64_recon_v";  off = 11264; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 12288) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 12288 = 2 x 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        $fp = ($want[0..3] | ForEach-Object { $_.ToString("x2") }) -join " "
        Write-Output ("plane " + $p.name + " [" + $p.off + "," + ($p.off + $p.pixels) +
                      ") (" + $p.pixels + " B): expected fingerprint " + $fp)
        if ($diff -eq 0) {
            Write-Output ("  CONTENT 1:1: all " + $p.pixels + " decoded bytes match the generator's " +
                          $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) {
        Write-Output "INTER CONTENT 1:1: frame 0 (Y, U, V) and frame 1 (Y, U, V) all byte-exact"
        exit 0
    }
    exit 6
}

if ($Color -ge 0) {
    if ($Color -notin 4, 8, 16, 32) {
        Write-Output ("FAIL: unknown color geometry " + $Color); exit 1
    }
    $artifactName = "structural_keyframe_color$Color.obu"
    $artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
    $raw = Join-Path $temp ("decode4_color$Color.raw")
    Write-Output ("color c$Color : artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt yuv420p $raw 2>$null
    $ffExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
    Write-Output "ffmpeg decode exit 0 (yuv420p)"

    # the 4:2:0 split arithmetic: the raw frame is 64*64 (Y) + 32*32 (U) +
    # 32x32 (V) = 6144 bytes, planes contiguous in that order
    $planes = @(
        @{ name = "Y"; tag = "ecs4${Color}_recon_y"; off = 0;    pixels = 4096 },
        @{ name = "U"; tag = "ecs4${Color}_recon_u"; off = 4096; pixels = 1024 },
        @{ name = "V"; tag = "ecs4${Color}_recon_v"; off = 5120; pixels = 1024 })
    $got = [System.IO.File]::ReadAllBytes($raw)
    if ($got.Length -ne 6144) {
        Write-Output ("FAIL: decoded " + $got.Length + " bytes (want 6144)"); exit 5
    }
    $fail = 0
    foreach ($p in $planes) {
        $rec = (Get-Content $gatePath | Select-String ("^" + $p.tag + " ")).Line -split " " |
            Select-Object -Skip 1
        if ($rec.Count -ne $p.pixels) {
            Write-Output ("FAIL: gate " + $p.tag + " has " + $rec.Count + " values (want " +
                          $p.pixels + ")"); $fail = 1; break
        }
        $want = [byte[]][int[]]$rec
        $diff = 0
        $first = -1
        for ($i = 0; $i -lt $p.pixels; $i++) {
            if ($got[$p.off + $i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
        }
        $fp = ($want[0..3] | ForEach-Object { $_.ToString("x2") }) -join " "
        Write-Output ("plane " + $p.name + " (" + $p.pixels + " B): expected fingerprint " + $fp)
        if ($diff -eq 0) {
            Write-Output ("  CONTENT 1:1: all " + $p.pixels + " decoded bytes match the generator's " +
                          $p.tag)
        } else {
            Write-Output ("  FAIL: plane " + $p.name + " diverges - $diff/" + $p.pixels +
                          " bytes differ, first at " + $first)
            $fail = 1
        }
    }
    if ($fail -eq 0) { Write-Output "COLOR CONTENT 1:1: Y, U, V all byte-exact"; exit 0 }
    exit 6
}

# the mono mode (the FS5c instrument, unchanged)
switch ($Geometry) {
    # FS5c: the 4x4 TU exists only as a partition leaf (the decoder aligns
    # frame dims to 8 px), so the d4 artifact is the 8x8 frame coded as
    # [part@8 SPLIT][4x 4x4-TU leaf walks] - the fs5g4 gate set (64 pixels).
    4 { $artifactName = "structural_keyframe_d4.obu"; $reconTag = "fs5g4_recon"; $pixels = 64 }
    8 { $artifactName = "structural_keyframe_d8.obu"; $reconTag = "fs28_recon"; $pixels = 64 }
    16 { $artifactName = "structural_keyframe_d16.obu"; $reconTag = "fs216_recon"; $pixels = 256 }
    32 { $artifactName = "structural_keyframe.obu"; $reconTag = "ecfrm_recon"; $pixels = 1024 }
    64 { $artifactName = "structural_keyframe_d64.obu"; $reconTag = "fs264_recon"; $pixels = 4096 }
    default { Write-Output ("FAIL: unknown geometry " + $Geometry); exit 1 }
}
$artifact = Join-Path $repo ("src\l8_bitstream\tests\goldens\" + $artifactName)
$raw = Join-Path $temp ("decode4_d" + $Geometry + ".raw")

Write-Output ("geometry d" + $Geometry + ": artifact " + $artifact + " (" + (Get-Item $artifact).Length + " bytes)")

$previousEap = $ErrorActionPreference
$ErrorActionPreference = "Continue"
& $ffmpeg -hide_banner -loglevel error -y -i $artifact -f rawvideo -pix_fmt gray $raw 2>$null
$ffExit = $LASTEXITCODE
$ErrorActionPreference = $previousEap
if ($ffExit -ne 0) { Write-Output "FAIL: ffmpeg decode exit $ffExit"; exit 3 }
Write-Output "ffmpeg decode exit 0"

# the expected recon = the gate's fs2S_recon line (the geometry's pixels)
$rec = (Get-Content $gatePath | Select-String ("^" + $reconTag + " ")).Line -split " " | Select-Object -Skip 1
if ($rec.Count -ne $pixels) {
    Write-Output ("FAIL: gate " + $reconTag + " has " + $rec.Count + " values (want " + $pixels + ")"); exit 4
}
$want = [byte[]][int[]]$rec
$got = [System.IO.File]::ReadAllBytes($raw)
if ($got.Length -ne $pixels) {
    Write-Output ("FAIL: decoded " + $got.Length + " bytes (want " + $pixels + ")"); exit 5
}

$diff = 0
$first = -1
for ($i = 0; $i -lt $pixels; $i++) {
    if ($got[$i] -ne $want[$i]) { if ($first -lt 0) { $first = $i }; $diff++ }
}
$fp = ($want[0..3] | ForEach-Object { $_.ToString("x2") }) -join " "
Write-Output ("expected fingerprint (" + $reconTag + " first pixels): " + $fp)
if ($diff -eq 0) {
    Write-Output ("CONTENT 1:1: all " + $pixels + " decoded bytes match the generator's " + $reconTag)
    exit 0
}
Write-Output ("FAIL: content diverges - $diff/$pixels bytes differ, first at $first")
exit 6
