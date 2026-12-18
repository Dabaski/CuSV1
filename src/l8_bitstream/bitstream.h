#pragma once

#include <cstddef>
#include <cstdint>

// l8_bitstream - host port of the SVT raw-bit writer + container ground
// floor (BSF2). Source: Source/Lib/Codec/entropy_coding.{h,c} (pinned
// vendored tree). Bodies are verbatim ports with camelCase names; integer
// only, bit-exact.

namespace bitstream {

// AomWriteBitBuffer (entropy_coding.h:116-119, verbatim layout)
struct AomWriteBitBuffer {
    std::uint8_t* bit_buffer;
    std::uint32_t bit_offset;
};

// ObuType (av1_structs.h:22-32, verbatim order and values)
enum ObuType {
    OBU_SEQUENCE_HEADER        = 1,
    OBU_TEMPORAL_DELIMITER     = 2,
    OBU_FRAME_HEADER           = 3,
    OBU_TILE_GROUP             = 4,
    OBU_METADATA               = 5,
    OBU_FRAME                  = 6,
    OBU_REDUNDANT_FRAME_HEADER = 7,
    OBU_PADDING                = 15,
};

// AomCodecErr slice (definitions.h:1493-1497): only the two values consumed
// by write_uleb_obu_size (:3656-3666).
enum AomCodecErr {
    SVT_AOM_CODEC_OK = 0,
    SVT_AOM_CODEC_ERROR = 1,
};

// svt_aom_wb_is_byte_aligned (entropy_coding.c:1343-1345)
std::int32_t wbIsByteAligned(const AomWriteBitBuffer* wb);

// svt_aom_wb_bytes_written (entropy_coding.c:1347-1349)
std::uint32_t wbBytesWritten(const AomWriteBitBuffer* wb);

// svt_aom_wb_write_bit (entropy_coding.c:1372-1374; body via the inlined
// static :1351-1363)
void wbWriteBit(AomWriteBitBuffer* wb, std::int32_t bit);

// svt_aom_wb_write_literal (entropy_coding.c:1376-1378; body via the
// inlined static :1365-1370, MSB-first)
void wbWriteLiteral(AomWriteBitBuffer* wb, std::int32_t data, std::int32_t bits);

// svt_aom_wb_write_inv_signed_literal (entropy_coding.c:1380-1382): writes
// bits+1 two's-complement bits
void wbWriteInvSignedLiteral(AomWriteBitBuffer* wb, std::int32_t data, std::int32_t bits);

// svt_aom_uleb_size_in_bytes (entropy_coding.c:1313-1319)
std::size_t ulebSizeInBytes(std::uint64_t value);

// add_trailing_bits (entropy_coding.c:3668-3675). Deviation named:
// file-local static in the reference; exported for the packetizer's
// write_obu_metadata (:3688) - defined once in bitstream.cpp.
void wbAddTrailingBits(AomWriteBitBuffer* wb);

// svt_aom_uleb_encode (entropy_coding.c:1321-1341). Returns
// SVT_AOM_CODEC_OK (0) or -1 on the :1323-1326 guard.
std::int32_t ulebEncode(std::uint64_t value, std::size_t available, std::uint8_t* coded_value,
                        std::size_t* coded_size);

// write_obu_header (entropy_coding.c:3639-3654): forbidden 0 / type 4b /
// obuExtension 1b / has_payload_length 1 hardcoded / reserved 0. Deviation:
// static in SVT, public here (consumed directly by the tests and by BSF3
// assembly).
std::uint32_t writeObuHeader(ObuType obu_type, std::int32_t obuExtension, std::uint8_t* const dst);

// write_uleb_obu_size (entropy_coding.c:3656-3666): uleb-encodes the payload
// size at dst + obu_header_size. Returns SVT_AOM_CODEC_OK/ERROR.
std::int32_t writeUlebObuSize(std::uint32_t obu_header_size, std::uint32_t obu_payload_size,
                              std::uint8_t* dest);

// svt_aom_encode_td_av1 (entropy_coding.c:3953-3960): OBU_TD = header byte +
// uleb size 0 = exactly 2 bytes (0x12 0x00). Return flattened from
// EbErrorType: always EB_ErrorNone (0, API/EbSvtAv1.h:123).
std::int32_t encodeTdAv1(std::uint8_t* output_bitstream_ptr);

// ---------------------------------------------------------------------------
// BSF3: structural keyframe assembly (SVT packer structure + court-ratified
// D1 mono patch). Every field value is the ratified BSF0(g) config: profile
// 0, still_picture=1, reduced_still_picture_header=0, monochrome=1 (D1),
// use_128x128=0, enable_filter_intra=1, enable_intra_edge_filter=1,
// enable_order_hint=0 (D3), seq_force_screen_content_tools=2 /
// seq_force_integer_mv=2 (choose bits written), seq_level_idx=0, 32x32
// frame == max dims, single tile, base_q_idx 0.
//
// THE D1 MONO PATCH spans in the pinned writer (see bitstream.cpp):
//   1. entropy_coding.c:2689 is_monochrome const 0 -> 1;
//   2. :2706-2710 the commented-out spec mono branch live (color_range bit,
//      then return - skipping subsampling :2720-2745 and
//      separate_uv_delta_q :2747-2751);
//   3. :2385-2386 the quantization U/V delta writes skipped for mono (the
//      spec's num_planes guard the pinned writer lacks; aom
//      setup_quantization is num_planes-aware, decodeframe.c:5121-5122) -
//      NOT a commented branch, named for the court audit; required by the
//      ratified 21-bit frame-header walk.
// ---------------------------------------------------------------------------

// write_sequence_header_obu (:3699-3763) payload only - no OBU header, no
// uleb size. Returns the payload size in bytes (trailing bits included,
// add_trailing_bits :3668-3675). FS5b: maxDim parameterizes the max frame
// dims (a power of two; frame_width_bits = msb(maxDim), the generator's
// svtd_bsf3_sequence_header formula); the default 32 is the ratified
// committed-artifact walk.
std::uint32_t writeSequenceHeaderObu(std::uint8_t* dst, int maxDim = 32);

// write_frame_header_obu (:3784-3802 -> write_uncompressed_header_obu
// :3294-3637) with appendTrailingBits = show_existing = 0 (:3858): the
// ratified 21-bit walk, NO trailing-bits marker. Returns the size in bytes
// (ceil of the bit count, wb_bytes_written :1347-1349).
std::uint32_t writeFrameHeader(std::uint8_t* dst);

// Full temporal unit: TD (encode_td_av1 :3953-3960) + SPS OBU
// (encode_sps_av1 :3925-3948 phase-1 measure / phase-2 rewrite) + OBU_FRAME
// (write_frame_header_av1 :3843-3920: uleb payload size, tile-group header
// 0 bytes for the single tile :3770-3772, tile data copied with no per-tile
// prefix at tile_cnt == 1 :3902-3915). tile_data is the l7 writer output
// (decode-order symbols). dst is zeroed first so the pad bits after the
// 21-bit uncompressed header are the spec's byte_alignment zero bits (the
// SVT packer relies on its buffer state; we guarantee zeros - named).
// Returns the total TU length in bytes.
std::uint32_t assembleStructuralKeyframeTU(std::uint8_t* dst, const std::uint8_t* tile_data,
                                           std::uint32_t tile_size);

// TS4: the lossy header v2 (write_uncompressed_header_obu :3294-3637 lossy
// walk). The 22 structural bits with base_q_idx = 100, then the delta_q
// block LIVE (base_q_idx > 0, :3565-3587): delta_q_present 1 bit = 0
// (delta_lf is nested INSIDE delta_q_present - not written at 0,
// court-verified nesting), then all_lossless = 0 -> encode_loopfilter
// (:2290-2299): loop_filter_level[0]/[1] 6+6 bits = 0 (the level[2]/[3]
// U/V pair skipped at zero AND for mono, :2296-2299), sharpness 3 bits = 0,
// mode_ref_delta_enabled 1 bit = 0, CDEF/restoration still skipped (seq
// cdef_level = 0 / enable_restoration = 0), tx_mode_select 1 bit = 0 =
// TX_MODE_LARGEST (:3603-3607), reduced_tx_set 1 bit = 1. Total 22 + 18 =
// 40 bits = exactly 5 bytes, NO byte_alignment padding. Returns the header
// length in bytes.
std::uint32_t writeFrameHeaderV2(std::uint8_t* dst);

// TS4 v2 full temporal unit: identical packer structure with the lossy
// header v2. The SPS is shared (byte-identical at lossy - qidx is
// frame-header state; the generator HALTs if sps_obu_v2 moves). tile_data
// is the l7 writer output (decode-order symbols with skip = 0 + the
// TS3-proven token chains). dst is zeroed first. FS5b: maxDim parameterizes
// the SPS's max frame dims (the default 32 = the committed-artifact walk).
// Returns the total TU length in bytes.
std::uint32_t assembleStructuralKeyframeTUv2(std::uint8_t* dst, const std::uint8_t* tile_data,
                                             std::uint32_t tile_size, int maxDim = 32);

// CS3: the color header v3 - the D1 un-patch lands as the spec-faithful
// non-mono walks; the D1 mono producers (writeSequenceHeaderObu /
// writeFrameHeaderV2 / assembleStructuralKeyframeTUv2) stay pinned (the
// committed mono artifact set's format; their gate lines remain diff-0).
// SPS v3: write_sequence_header_obu (:3699-3763) with the spec-faithful
// color config (write_color_config :2687-2752, non-mono path): monochrome 0
// (D1 span 1 inverted - the vendored const 0 correct as-is), the mono
// early-return DEAD (D1 span 2 - the subsampling region :2720-2745 and
// separate_uv_delta_q :2747-2751 flow through), profile MAIN -> no
// subsampling bits, chroma_sample_position 2 bits = EB_CSP_UNKNOWN 0 (the
// SVT default, enc_settings.c:1028 / EbSvtAv1Formats.h:114),
// separate_uv_delta_q 0; color section 4 -> 7 bits (+3). maxDim
// parameterizes the max frame dims as in the pinned walk (64 = the CS2
// fixture's parent 64x64 4:2:0 frame). stillPicture parameterizes
// still_picture (:3708): 1 (default) = the single-frame keyframe v3 SPS
// pinned by CS3/CS5 (bytes unchanged); 0 = the M1-a4a multi-frame SPS
// (sps_obu_v3_multi, one bit apart at payload byte 0 bit 3).
// P2-12a: enableMaskedCompound (default 0) sets the SPS
// enable_masked_compound bit (:2802) for the artifact-C multi-reference /
// compound stream; the default keeps the committed v3 SPS bytes unchanged.
std::uint32_t writeSequenceHeaderObuV3(std::uint8_t* dst, int maxDim, int stillPicture = 1,
                                       int enableMaskedCompound = 0,
                                       int enableWarpedMotion = 0,
                                       int enableInterintraCompound = 0,
                                       int enableDualFilter = 0);

// CS3: the 42-bit frame header v3 - the 40-bit v2 walk + the U/V delta_q
// writes (:2385-2386) unconditional per the vendored encode_quantization
// (D1 span 3 reverted): write_delta_q (:2365-2372) = 1 bit each at delta 0.
// NO diff_uv_delta bit - equal deltas, the vendored writer emits it only at
// 1 (:2379-2381) and the aom reader reads it only when separate_uv_delta_q
// (aom decodeframe.c:1823-1825; the SPS carries separate_uv_delta_q = 0).
// 42 bits -> 6 bytes at byte_alignment (6 zero pad bits, guaranteed by the
// assembler's zeroing - named as in v1/v2).
std::uint32_t writeFrameHeaderV3(std::uint8_t* dst);

// CS3 v3 full temporal unit: TD + SPS_v3 + OBU_FRAME (the v2 packer
// structure; tile_data = the CS2 chroma tile - the generator-captured
// stream). Returns the total TU length in bytes.
std::uint32_t assembleStructuralKeyframeTUv3(std::uint8_t* dst, const std::uint8_t* tile_data,
                                             std::uint32_t tile_size, int maxDim);

// ---------------------------------------------------------------------------
// M1-a4a: the 2-frame stream (docs/m1_a4_design_2026-12-17.md section 2).
// 64x64 4:2:0 q100, one tile, two shown frames: TD + SPS(still_picture=0) +
// OBU_FRAME(key) + TD + OBU_FRAME(inter). The forced inter frame config is
// reference LAST only (single reference), MV = (0,0), EIGHTTAP_REGULAR,
// primary_ref_frame PRIMARY_REF_NONE (7), refresh_frame_context DISABLED,
// refresh_frame_flags 0x01, ref_frame_idx[0..6] = 0, tx_mode
// TX_MODE_LARGEST, reduced_tx_set 1, allow_high_precision_mv 0,
// segmentation/delta_q/loop filter/CDEF/restoration off.
// ---------------------------------------------------------------------------

// The 88-bit (11-byte, byte-aligned) inter frame header v3: fills the l7
// HdrSeqHeader/HdrAv1Common/HdrPcs carriers for the forced config and calls
// entropy::writeFrameHeaderObu (header_symbols.cpp:1058 write order, one
// header source shared with the decoder). Returns the header length in
// bytes (11; 88 bits exactly, no trailing bits).
std::uint32_t writeInterFrameHeaderV3(std::uint8_t* dst);

// The two-frame temporal unit: TD + SPS(multi, still_picture 0) +
// OBU_FRAME(key, the unchanged 42-bit v3 keyframe header) + TD +
// OBU_FRAME(inter, the 88-bit inter header). maxDim parameterizes the SPS
// max frame dims as in the single-frame v3 assembler. The OBU packer body
// is the single-frame v3 one (svt_aom_write_frame_header_av1 structure);
// the key frame's 6 byte_alignment pad bits are zeroed internally. Returns
// the total TU length in bytes.
std::uint32_t assembleTwoFrameTUv3(std::uint8_t* dst, const std::uint8_t* key_tile_data,
                                   std::uint32_t key_tile_size, const std::uint8_t* inter_tile_data,
                                   std::uint32_t inter_tile_size, int maxDim);

// P2-10b: the searched-inter v4 header (88 bits, allow_high_precision_mv = 1 -
// the fractional NEWMV cell of artifact A) and its two-frame temporal unit.
// Identical to v3 / assembleTwoFrameTUv3 except that one header bit. The v3
// forced-inter artifacts (structural_inter_64.obu, ..._g32.obu) are unchanged.
std::uint32_t writeInterFrameHeaderV4(std::uint8_t* dst);
// P4-3b: txModeSelect != 0 flips the header's tx_mode_select bit to 1
// (TX_MODE_SELECT; the tile then carries the per-block tx-size /
// txfm-partition symbols). Default 0 keeps every existing v4 stream
// byte-identical.
std::uint32_t assembleTwoFrameTUv4(std::uint8_t* dst, const std::uint8_t* key_tile_data,
                                   std::uint32_t key_tile_size, const std::uint8_t* inter_tile_data,
                                   std::uint32_t inter_tile_size, int maxDim,
                                   int txModeSelect = 0);

// ---------------------------------------------------------------------------
// P2-12a: artifact C's multi-reference / compound headers (3-frame stream).
// ---------------------------------------------------------------------------
// The 88-bit inter frame header v5: the v4 walk with the per-frame fields
// threaded from the caller (entropy_coding.c :3548-:3614):
//   refreshFrameMask    -> refresh_frame_flags (:3550-:3552)
//   refDpbIndex[0..6]   -> ref_frame_idx[LAST..ALTREF] (:3605-:3608)
//   referenceMode       -> frm_hdr.reference_mode; the use_hybrid_pred bit
//                          (:3610-:3614) is 1 iff REFERENCE_MODE_SELECT
//   allowHighPrecisionMv-> allow_high_precision_mv (:3600)
// The v4 params (mask 0x01, all refs slot 0, SINGLE_REFERENCE, hp 1) are
// byte-identical to writeInterFrameHeaderV4; the v3 filter config, primary
// ref NONE, refresh_frame_context DISABLED, EIGHTTAP_REGULAR and the SPS
// bits of the frame header are unchanged.
struct InterFrameHeaderParams {
    std::uint8_t refreshFrameMask;  // refresh_frame_flags
    std::uint8_t refDpbIndex[7];    // [0]=LAST .. [6]=ALTREF
    int referenceMode;              // 0 SINGLE_REFERENCE, 2 REFERENCE_MODE_SELECT
    std::uint8_t allowHighPrecisionMv;
    // P2-13a/b: the motion-mode frame-header flags. isMotionModeSwitchable
    // writes the already-present 88-bit header bit (entropy_coding.c:3539);
    // allowWarpedMotion is written only when the SPS enable_warped_motion is
    // set (frame_might_allow_warped_motion, entropy_coding.h:77-:79, so the
    // header grows by one bit to 89 bits -> 12 bytes when enableWarpedMotion
    // is 1). All three default to 0: the P2-10/P2-12 v4/v5 headers are
    // byte-identical.
    std::uint8_t isMotionModeSwitchable;
    std::uint8_t allowWarpedMotion;
    std::uint8_t enableWarpedMotion;  // SPS enable_warped_motion (:2804)
    // P2-14a: the frame-level global motion written by write_global_motion
    // (entropy_coding.c:3064-:3097): per reference frame LAST..ALTREF the
    // estimated wmtype (0 = IDENTITY) and wmmat[6] (the pcs->global_motion
    // model after set_global_motion_field). All-zero defaults keep the
    // P2-10..P2-13 headers byte-identical (identity gets one 0 bit per ref).
    std::int32_t gmWmtype[8];
    std::int32_t gmWmmat[8][6];
    // P2-15: frame-level IFS / inter-intra flags. interpolationFilter is the
    // frame-header InterpFilter value (0 EIGHTTAP_REGULAR .. 3 BILINEAR,
    // 4 SWITCHABLE = entropy::SWITCHABLE); enableInterintraCompound and
    // enableDualFilter set the matching SPS bits. All zero keeps every
    // P2-10..P2-14 header and SPS byte-identical.
    std::uint8_t interpolationFilter;
    std::uint8_t enableInterintraCompound;
    std::uint8_t enableDualFilter;
    // P4-3b: the frame-header tx_mode_select bit (TX_MODE_SELECT = 1;
    // default 0 = the pinned TX_MODE_LARGEST of every pre-P4-3b header).
    // Set only by the carried-state searched paths; the header writer emits
    // tx-size/txfm-partition symbols in the tile only when this is 1.
    std::uint8_t txModeSelect;
};
std::uint32_t writeInterFrameHeaderV5(std::uint8_t* dst, const InterFrameHeaderParams& p);

// P2-13a: the motion-mode inter header. Same writer as v5 over the extended
// InterFrameHeaderParams: isMotionModeSwitchable=1 sets the frame-header bit
// (artifact D OBMC, 88 bits / 11 bytes; SPS enable_warped_motion stays 0);
// enableWarpedMotion=1 also sets SPS enable_warped_motion and writes the
// allow_warped_motion bit (artifact D warped, 89 bits / 12 bytes).
std::uint32_t writeInterFrameHeaderV6(std::uint8_t* dst, const InterFrameHeaderParams& p);

// The 3-frame temporal unit (artifact C): TD + SPS(multi,
// enable_masked_compound = 1) + OBU_FRAME(key, v3 42-bit header) + TD +
// OBU_FRAME(inter1, v5 header h1) + TD + OBU_FRAME(inter2, v5 header h2).
// maxDim parameterizes the SPS max frame dims. Returns the total TU length
// in bytes.
std::uint32_t assembleThreeFrameTUv5(std::uint8_t* dst, const std::uint8_t* key_tile_data,
                                     std::uint32_t key_tile_size,
                                     const std::uint8_t* inter1_tile_data,
                                     std::uint32_t inter1_tile_size,
                                     const InterFrameHeaderParams& inter1_hdr,
                                     const std::uint8_t* inter2_tile_data,
                                     std::uint32_t inter2_tile_size,
                                     const InterFrameHeaderParams& inter2_hdr, int maxDim);

// P2-13a: the 2-frame motion-mode TU: TD + SPS(multi, enable_warped_motion =
// p.enableWarpedMotion) + OBU_FRAME(key, v3 42-bit header) + TD +
// OBU_FRAME(inter, v6 header p). With p.enableWarpedMotion = 0 and
// p.isMotionModeSwitchable = 1 this is the OBMC artifact-D stream (SPS
// unchanged, one flipped header bit); with enableWarpedMotion = 1 the SPS
// warped bit and the 89-bit allow_warped_motion header are emitted.
std::uint32_t assembleTwoFrameTUv6(std::uint8_t* dst, const std::uint8_t* key_tile_data,
                                   std::uint32_t key_tile_size,
                                   const std::uint8_t* inter_tile_data,
                                   std::uint32_t inter_tile_size,
                                   const InterFrameHeaderParams& inter_hdr, int maxDim);

}  // namespace bitstream
