#pragma once

#include <cstdint>

#include "header_symbols.h"

// P4-1: the parameterized stream surface (additive; the v1..v6 assemblers and
// every pre-P4-1 writer are untouched).
//
// One StreamConfig describes the sequence (SPS) plus the frame-independent
// geometry/color configuration; one FrameConfig describes one shown frame's
// header state (keyframe or inter). buildSeqHeader/buildFramePcs map them
// onto the landed l7 carriers (HdrSeqHeader / HdrAv1Common / HdrPcs); the
// generic writers emit through the landed l7 writer family
// (entropy::writeSequenceHeaderObu / entropy::writeSequenceHeader /
// entropy::writeUncompressedHeaderObu), so the SPS and uncompressed-header
// walks have one source shared with the decoder.
//
// P4-1 supported surface (the union of what the 21 committed artifacts and
// the new header cells exercise):
//   - 8-bit MAIN profile, 4:2:0 or monochrome (10/12-bit is P4-10);
//   - single tile (P4-4 parameterizes tile layouts and per-tile data);
//   - shown KEY_FRAME / INTER_FRAME only; no show_existing / S / INTRA_ONLY;
//   - segmentation, delta-q, qmatrix, CDEF, restoration, film grain off;
//   - loop filter levels 0; tx_mode TX_MODE_LARGEST; reduced_tx_set 1;
//   - inter: error_resilient 0, ref_frame_mvs off, order hints off;
//     the committed inter header feature set (single/hybrid reference mode,
//     high-precision MV, switchable interpolation filter, motion-mode
//     switchable, warped-motion flag, ROTZOOM/AFFINE/TRANSLATION global
//     motion, masked/warped/inter-intra/dual-filter SPS bits). FrameConfig
//     defaults keep the pre-F1 header shape: inter primary_ref_frame
//     PRIMARY_REF_NONE (7) and refresh_frame_context DISABLED (0); P4-6 F1's
//     low-delay P sets primaryRefFrame = 0 and refreshFrameContextBackward = 1
//     (header bit 0 = BACKWARD; keyframes also save their adapted CDFs).
// Any config outside that surface is refused (return 0) rather than emitted.
//
// P4-2 owns the level derivation (does_level_match / set_bitstream_level_tier):
// HdrSeqHeader.level_major/level_minor/seq_tier are derived from the SPS max
// dims + frameRate + the explicit `level` input; levels above 3.3 emit the
// seq_tier bit (main tier = 0 from set_bitstream_level_tier).
namespace bitstream {

struct StreamConfig {
    // Frame (superres-upscaled) dimensions and the SPS maximum dimensions.
    // The coded dimensions derive from the superres denominator
    // (codedWidth/codedHeight below).
    int width = 64;
    int height = 64;
    int maxWidth = 64;
    int maxHeight = 64;
    // Render dimensions: 0 means "same as width/height". A different render
    // size sets pcs->frame_resize_enabled (reference write_render_size,
    // entropy_coding.c:2616-2629) and therefore frame_size_override_flag = 1.
    int renderWidth = 0;
    int renderHeight = 0;
    // SCALE_NUMERATOR = 8 is unscaled; 9..16 is a superres denominator
    // (super_res.c:41-56: width only, height unchanged). enableSuperres is
    // the SPS enable_superres flag (the frame header then carries the
    // use_superres bit / coded_denom).
    int superresDenominator = 8;
    int enableSuperres = 0;
    // P4-2 level-derivation inputs. frameRate is the reference scs->frame_rate
    // (static_config.frame_rate_numerator / frame_rate_denominator,
    // resource_coordination_process.c:808). level is static_config.level in
    // the reference's encoding: 0 = derive from SPS max dims + frameRate;
    // 20..63 = explicit major*10+minor (e.g. 40 = 4.0). The derived
    // major/minor/tier land in HdrSeqHeader through setBitstreamLevelTier.
    double frameRate = 30.0;
    int level = 0;
    int encoderBitDepth = 8;  // 8 only in P4-1
    int profile = 0;          // MAIN_PROFILE 0 only in P4-1
    int monochrome = 0;       // 1 = mono color section (D1 / spec 5.5.2)
    int colorPrimaries = 2;   // EB_CICP_CP_UNSPECIFIED
    int transferCharacteristics = 2;
    int matrixCoefficients = 2;
    int colorRange = 1;       // full range (ratified fixture value)
    int chromaSamplePosition = 0;  // EB_CSP_UNKNOWN
    int stillPicture = 1;     // 1 = single-frame stream; 0 = multi-frame
    int enableMaskedCompound = 0;
    int enableWarpedMotion = 0;
    int enableInterintraCompound = 0;
    int enableDualFilter = 0;
    // P5-2b: the SPS cdef/restoration gates (entropy_coding.c:2837-2838;
    // the frame header carries the cdef params only when cdefLevel=1 and
    // the restoration mode only when enableRestoration=1). 0/1 each; the
    // zero defaults keep every pre-P5-2b stream byte-identical.
    int cdefLevel = 0;
    int enableRestoration = 0;
    // P4-4: uniform tile spacing (reference tile_info / setTileInfo,
    // entropy_coding.c:2403-2614). tileColsLog2/tileRowsLog2 are log2 tile
    // counts; 0/0 is the single-tile surface (every pre-P4-4 stream is
    // byte-identical). Validated against the reference get_tile_limits and
    // the power-of-two uniform layout by validateTileConfig.
    int tileColsLog2 = 0;
    int tileRowsLog2 = 0;
    // Checkpoint 1: 8-bit 4:4:4 lossless keyframes (HIGH profile, subsampling
    // 0/0). 0 keeps every 4:2:0/monochrome stream byte-identical.
    int chroma444 = 0;
    // Checkpoint 1: 8-bit 4:2:2 lossless keyframes (PROFESSIONAL profile,
    // subsampling 1/0).
    int chroma422 = 0;
};

struct FrameConfig {
    int frameType = 0;  // 0 = KEY_FRAME, 1 = INTER_FRAME
    int showFrame = 1;
    int baseQIdx = 100;
    // Inter frame state (ignored for a keyframe).
    int refreshFrameMask = 0x01;
    int refDpbIndex[7] = {0, 0, 0, 0, 0, 0, 0};  // [0] = LAST .. [6] = ALTREF
    int referenceMode = 0;   // 0 SINGLE_REFERENCE, 2 REFERENCE_MODE_SELECT
    int allowHighPrecisionMv = 0;
    int isMotionModeSwitchable = 0;
    int allowWarpedMotion = 0;
    int interpolationFilter = 0;  // 0..3 EIGHTTAP_REGULAR..BILINEAR, 4 SWITCHABLE
    // P4-6 F1: inter-frame primary_ref_frame (0..7; 7 = PRIMARY_REF_NONE,
    // the pre-F1 default for every inter stream) and the refresh_frame_context
    // backward-adaptation bit (1 = REFRESH_FRAME_CONTEXT_BACKWARD -> header bit
    // 0; 0 = DISABLED -> header bit 1, the pre-F1 default for all streams).
    // Both are ignored for a keyframe except refreshFrameContextBackward
    // (a keyframe may still save its adapted CDFs into the refreshed slots).
    int primaryRefFrame = 7;
    int refreshFrameContextBackward = 0;
    // P4-3b / P3-9a: frame-header tx_mode_select bit (1 = TX_MODE_SELECT: the
    // tile carries tx-size / txfm-partition symbols). Used by inter frames
    // (P4-3b) and by the 8-bit generic keyframe grid (P3-9a). Default 0 keeps
    // every TX_MODE_LARGEST stream byte-identical.
    int txModeSelect = 0;
    // Frame-level global motion (write_global_motion, entropy_coding.c:
    // 3064-3097): per reference frame LAST..ALTREF (index 1..7) the wmtype
    // (0 IDENTITY, 1 TRANSLATION, 2 ROTZOOM, 3 AFFINE) and wmmat[6].
    int gmWmtype[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    int gmWmmat[8][6] = {{0}};
    // P4-12j: the reference picture's global motion (pcs->ref_global_motion),
    // the predictor write_global_motion uses when primary_ref_frame != NONE
    // (entropy_coding.c:3070-3073). In the low-delay P chain the reference
    // picture is the previous frame, whose LAST model is the previous frame's
    // gmWmtype[1]/gmWmmat[1]; the keyframe reference has identity GM (zeros).
    int refGmWmtype[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    int refGmWmmat[8][6] = {{0}};
    // P4-4: per-frame uniform tile override. -1 = use StreamConfig's
    // tileColsLog2/tileRowsLog2; >= 0 overrides (the tile layout is a frame
    // header property; the SPS is unaffected).
    int tileColsLog2 = -1;
    int tileRowsLog2 = -1;
    // P5-2a: the loop-filter frame-header surface (encodeLoopfilter,
    // entropy_coding.c:2284-2342). All-zero defaults keep every pre-P5-2a
    // stream byte-identical. When either Y level is nonzero the reference
    // writes the U/V level pair (:2293-2297); mode_ref_delta_enabled stays
    // 0 (the reference writer errors out on it, :2305-2340, writes nothing).
    int loopFilterLevel[2] = {0, 0};
    int loopFilterLevelU = 0;
    int loopFilterLevelV = 0;
    int loopFilterSharpness = 0;
    // P5-2b: the cdef frame params (encodeCdef, entropy_coding.c:2344-2363;
    // written only when SPS cdefLevel=1) and the per-plane restoration mode
    // (encodeRestorationMode; written only when SPS enableRestoration=1).
    // The defaults preserve the pre-P5-2b zero surface.
    int cdefDamping = 3;  // encoded as cdef_damping - 3 (2 bits)
    int cdefBits = 0;     // 2 bits
    int nbCdefStrengths = 1;
    int cdefYStrength[HD_CDEF_MAX_STRENGTHS] = {0};
    int cdefUVStrength[HD_CDEF_MAX_STRENGTHS] = {0};
    int restorationType[3] = {0, 0, 0};     // HdRestorationType (0 = NONE)
    int restorationUnitSize[3] = {0, 0, 0};  // unconsumed while the type is NONE
};

// Geometry helpers: the coded dimensions (the reference superres width
// formula on width only; height unchanged).
int codedWidth(const StreamConfig& cfg);
int codedHeight(const StreamConfig& cfg);

// P4-4: uniform-tile validation. Mirrors the reference
// svt_av1_get_tile_limits (entropy_coding.c:2450-2467), the log2 clamps in
// set_tile_info (:2537-2579) and the uniform-spacing tile count in
// calculate_tile_cols/rows (:2469-2535), on the coded frame dims:
//   - tileColsLog2/tileRowsLog2 must be the effective (unclamped) values and
//     the uniform formula must yield exactly 2^cols x 2^rows tiles (the
//     header tile-id field is cols+rows bits, so non-power-of-two uniform
//     layouts are refused rather than mis-signalled);
//   - tile count <= HD_MAX_TILE_CNTS (128); tile width <= 4096 px and tile
//     area <= 4096*2304 (the min-tile-count arm);
//   - cols/rows capped by the 64x64 max tile grid and the frame's SB grid.
// Returns true iff the requested pair is valid for cfg's coded frame dims.
bool validateTileConfig(const StreamConfig& cfg, int tileColsLog2, int tileRowsLog2);

// P4-4: the effective tile log2 pair for a frame (FrameConfig override when
// >= 0, else StreamConfig).
void effectiveTileLog2(const StreamConfig& cfg, const FrameConfig& frame, int* tileColsLog2,
                       int* tileRowsLog2);

// P4-4: the tile count (2^(cols+rows)) when the effective tile config is
// valid, else 0.
int tileCountFor(const StreamConfig& cfg, const FrameConfig& frame);

// StreamConfig -> HdrSeqHeader. Returns 1 on success, 0 on an unsupported
// config (the caller's sh is untouched/zeroed on failure).
int buildSeqHeader(const StreamConfig& cfg, entropy::HdrSeqHeader* sh);

// StreamConfig + FrameConfig -> HdrSeqHeader + HdrAv1Common + HdrPcs.
// Fills sh, cm and pcs; pcs->scs = sh and pcs->av1_cm = cm, so sh and cm must
// outlive pcs. Returns 1 on success, 0 on an unsupported config.
// P4-4: for a multi-tile frame the caller passes the per-tile entropy coder
// sizes (tileSizes, tileCount == effective tile count) so write_tile_info can
// derive tile_size_bytes_minus_1 from the non-last tiles
// (entropy_coding.c:2598-2612); single-tile callers may omit them.
int buildFramePcs(const StreamConfig& cfg, const FrameConfig& frame,
                  entropy::HdrSeqHeader* sh, entropy::HdrAv1Common* cm, entropy::HdrPcs* pcs,
                  const std::uint32_t* tileSizes = nullptr, int tileCount = 0);

// SPS OBU: OBU header + uleb size + payload (svt_aom_encode_sps_av1 structure,
// entropy_coding.c:3925-3948: phase-1 measure at dst+1, then the uleb and the
// phase-2 rewrite at dst+1+uleb_size). Returns the OBU byte count, or 0 on an
// unsupported config / null dst.
std::uint32_t writeSequenceHeaderObu(std::uint8_t* dst, const StreamConfig& cfg);

// The uncompressed frame header payload only (what sits between the OBU_FRAME
// uleb size and the tile data): entropy::writeFrameHeaderObu(sh, pcs, dst, 0,
// 0) - NO OBU header, NO trailing-bits marker. Returns the header byte count
// (ceil of the bit count), or 0 on an unsupported config. P4-4: a multi-tile
// header requires tileSizes/tileCount for tile_size_bytes_minus_1.
std::uint32_t writeFrameHeaderObu(std::uint8_t* dst, const StreamConfig& cfg,
                                  const FrameConfig& frame,
                                  const std::uint32_t* tileSizes = nullptr,
                                  int tileCount = 0);

// Single-tile OBU_FRAME (svt_aom_write_frame_header_av1 structure,
// entropy_coding.c:3843-3920): OBU header + uleb payload size + frame header
// + tile bytes (no per-tile size prefix at one tile). The OBU prefix is
// zeroed before the header so the byte_alignment pad bits are the spec's zero
// bits. Returns the OBU byte count, or 0 on an unsupported config / null tile
// with nonzero size.
std::uint32_t assembleFrameObu(std::uint8_t* dst, const StreamConfig& cfg, const FrameConfig& frame,
                               const std::uint8_t* tileData, std::uint32_t tileSize);

// P4-4: multi-tile OBU_FRAME (svt_aom_write_frame_header_av1,
// entropy_coding.c:3843-3918): OBU header + uleb payload size + frame header
// (tile_info: uniform flag, cols/rows unary, tile id, tile_size_bytes_minus_1)
// + [1-byte tile group header 0x00 when tileCount > 1
//    (write_tile_group_header, entropy_coding.c:3765-3782, flag 0)]
// + tile data: each non-last tile prefixed by its size-1 in
//   (tile_size_bytes_minus_1 + 1) little-endian bytes (mem_put_varsize
//   :32-53), the last tile raw. tiles/tileSizes have tileCount entries; the
// effective tile count must equal tileCount. Returns the OBU byte count or 0.
std::uint32_t assembleFrameTilesObu(std::uint8_t* dst, const StreamConfig& cfg,
                                    const FrameConfig& frame, const std::uint8_t* const* tiles,
                                    const std::uint32_t* tileSizes, int tileCount);

// P4-4: one per-frame temporal unit for a multi-tile frame: TD + [SPS when
// frameType == 0] + multi-tile OBU_FRAME (mirrors assembleFrameTu).
std::uint32_t assembleFrameTilesTu(std::uint8_t* dst, const StreamConfig& cfg,
                                   const FrameConfig& frame, const std::uint8_t* const* tiles,
                                   const std::uint32_t* tileSizes, int tileCount);

// N-frame stream (packetization_process.c structure): TD + SPS + OBU_FRAME(0),
// then TD + OBU_FRAME(i) for each subsequent frame. stillPicture = 1 requires
// frameCount == 1 (spec still_picture); frameCount == 0 is refused. The tile
// pointer/size arrays have frameCount entries (a NULL tile is legal only with
// size 0). Returns the total stream byte count, or 0 on an unsupported config.
std::uint32_t assembleStream(std::uint8_t* dst, const StreamConfig& cfg, const FrameConfig* frames,
                             const std::uint8_t* const* tiles, const std::uint32_t* tileSizes,
                             int frameCount);

// P4-6: one per-frame temporal unit (reference packetizer: one TU per frame,
// TD + [SPS when frame_type == KEY_FRAME] + OBU_FRAME; the reference writes
// the SPS for every KEY_FRAME, packetization_process.c:779-785). The session
// emits one TU per frame so an IVF container carries one packet per frame and
// a concatenated .obu stream is still TD-delimited. Returns the TU byte count,
// or 0 on an unsupported config / null tile with nonzero size.
std::uint32_t assembleFrameTu(std::uint8_t* dst, const StreamConfig& cfg, const FrameConfig& frame,
                              const std::uint8_t* tileData, std::uint32_t tileSize);

}  // namespace bitstream
