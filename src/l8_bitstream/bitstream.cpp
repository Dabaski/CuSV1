// l8_bitstream - host port of the SVT raw-bit writer + container ground
// floor (BSF2). Source: Source/Lib/Codec/entropy_coding.{h,c} (pinned
// vendored tree). Bodies are verbatim ports with camelCase names; NOINLINE
// is an icache hint, dropped (l7 precedent). Integer only, bit-exact.

#include "bitstream.h"

#include "header_symbols.h"

#include <cassert>
#include <climits>

namespace bitstream {

// svt_aom_wb_is_byte_aligned (entropy_coding.c:1343-1345)
std::int32_t wbIsByteAligned(const AomWriteBitBuffer* wb) {
    return (wb->bit_offset % CHAR_BIT == 0);
}

// svt_aom_wb_bytes_written (entropy_coding.c:1347-1349)
std::uint32_t wbBytesWritten(const AomWriteBitBuffer* wb) {
    return wb->bit_offset / CHAR_BIT + (wb->bit_offset % CHAR_BIT > 0);
}

// svt_aom_wb_write_bit_inlined (entropy_coding.c:1351-1363)
static inline void wbWriteBitInlined(AomWriteBitBuffer* wb, std::int32_t bit) {
    const std::int32_t off = static_cast<std::int32_t>(wb->bit_offset);
    const std::int32_t p   = off / CHAR_BIT;
    const std::int32_t q   = CHAR_BIT - 1 - off % CHAR_BIT;
    if (q == CHAR_BIT - 1) {
        // zero next char and write bit
        wb->bit_buffer[p] = static_cast<std::uint8_t>(bit << q);
    } else {
        wb->bit_buffer[p] = static_cast<std::uint8_t>(wb->bit_buffer[p] & ~(1 << q));
        wb->bit_buffer[p] = static_cast<std::uint8_t>(wb->bit_buffer[p] | (bit << q));
    }
    wb->bit_offset = static_cast<std::uint32_t>(off + 1);
}

// svt_aom_wb_write_literal_inlined (entropy_coding.c:1365-1370)
static inline void wbWriteLiteralInlined(AomWriteBitBuffer* wb, std::int32_t data, std::int32_t bits) {
    for (std::int32_t bit = bits - 1; bit >= 0; bit--) {
        wbWriteBit(wb, (data >> bit) & 1);
    }
}

// svt_aom_wb_write_bit (entropy_coding.c:1372-1374)
void wbWriteBit(AomWriteBitBuffer* wb, std::int32_t bit) {
    wbWriteBitInlined(wb, bit);
}

// svt_aom_wb_write_literal (entropy_coding.c:1376-1378)
void wbWriteLiteral(AomWriteBitBuffer* wb, std::int32_t data, std::int32_t bits) {
    wbWriteLiteralInlined(wb, data, bits);
}

// svt_aom_wb_write_inv_signed_literal (entropy_coding.c:1380-1382)
void wbWriteInvSignedLiteral(AomWriteBitBuffer* wb, std::int32_t data, std::int32_t bits) {
    wbWriteLiteralInlined(wb, data, bits + 1);
}

// svt_aom_uleb_size_in_bytes (entropy_coding.c:1313-1319)
std::size_t ulebSizeInBytes(std::uint64_t value) {
    std::size_t size = 0;
    do {
        ++size;
    } while ((value >>= 7) != 0);
    return size;
}

// svt_aom_uleb_encode (entropy_coding.c:1321-1341); the file-scope constants
// k_maximum_leb_128_size/value (:1310-1311) folded in as literals (verbatim
// values 8 / 0xFFFFFFFFFFFFFF).
std::int32_t ulebEncode(std::uint64_t value, std::size_t available, std::uint8_t* coded_value,
                        std::size_t* coded_size) {
    const std::size_t leb_size = ulebSizeInBytes(value);
    if (value > 0xFFFFFFFFFFFFFFull || leb_size > 8 || leb_size > available || !coded_value ||
        !coded_size) {
        return -1;
    }

    for (std::size_t i = 0; i < leb_size; ++i) {
        std::uint8_t byte = static_cast<std::uint8_t>(value & 0x7f);
        value >>= 7;

        if (value != 0) {
            byte |= 0x80;  // Signal that more bytes follow.
        }

        *(coded_value + i) = byte;
    }

    *coded_size = leb_size;
    return 0;
}

// write_obu_header (entropy_coding.c:3639-3654)
std::uint32_t writeObuHeader(ObuType obu_type, std::int32_t obuExtension, std::uint8_t* const dst) {
    AomWriteBitBuffer wb = {dst, 0};
    std::uint32_t size = 0;

    wbWriteLiteral(&wb, 0, 1);  // forbidden bit.
    wbWriteLiteral(&wb, static_cast<std::int32_t>(obu_type), 4);
    wbWriteLiteral(&wb, obuExtension ? 1 : 0, 1);
    wbWriteLiteral(&wb, 1, 1);  // obu_has_payload_length_field
    wbWriteLiteral(&wb, 0, 1);  // reserved

    if (obuExtension) {
        wbWriteLiteral(&wb, obuExtension & 0xFF, 8);
    }
    size = wbBytesWritten(&wb);
    return size;
}

// write_uleb_obu_size (entropy_coding.c:3656-3666)
std::int32_t writeUlebObuSize(std::uint32_t obu_header_size, std::uint32_t obu_payload_size,
                              std::uint8_t* dest) {
    const std::uint32_t obu_size       = obu_payload_size;
    const std::uint32_t offset         = obu_header_size;
    std::size_t         coded_obu_size = 0;

    if (ulebEncode(obu_size, sizeof(obu_size), dest + offset, &coded_obu_size) != 0) {
        return SVT_AOM_CODEC_ERROR;
    }

    return SVT_AOM_CODEC_OK;
}

// svt_aom_encode_td_av1 (entropy_coding.c:3953-3960)
std::int32_t encodeTdAv1(std::uint8_t* output_bitstream_ptr) {
    assert(output_bitstream_ptr != nullptr);

    // move data and insert OBU_TD preceded by optional 4 byte size
    // OBUs are preceded/succeeded by an unsigned leb128 coded integer.
    writeUlebObuSize(writeObuHeader(OBU_TEMPORAL_DELIMITER, 0, output_bitstream_ptr), 0,
                     output_bitstream_ptr);
    return 0;  // EB_ErrorNone (API/EbSvtAv1.h:123)
}

// ---------------------------------------------------------------------------
// BSF3: structural keyframe assembly. Field values are the ratified BSF0(g)
// config; the D1 mono patch spans are named in bitstream.h and below.
// ---------------------------------------------------------------------------
// add_trailing_bits (entropy_coding.c:3668-3675): byte-aligned -> 0x80,
// else a single 1 bit (the trailing zeros are assumed - buffer zeros).
// Deviation named: file-local static in the reference; exported here for
// the packetizer's write_obu_metadata (entropy_coding.c:3688) - declared in
// bitstream.h, defined once, no duplicate.
void wbAddTrailingBits(AomWriteBitBuffer* wb) {
    if (wbIsByteAligned(wb)) {
        wbWriteLiteral(wb, 0x80, 8);
    } else {
        // assumes that the other bits are already 0s
        wbWriteBit(wb, 1);
    }
}

// write_sequence_header (entropy_coding.c:2754-2839), ratified values
static void bsf3SequenceHeader(AomWriteBitBuffer* wb, int maxDim, int enableMaskedCompound,
                               int enableWarpedMotion, int enableInterintraCompound = 0,
                               int enableDualFilter = 0) {
    // FS5b: maxDim parameterizes the max dims (a power of two):
    // frame_width_bits = msb(maxDim) (the generator's svtd_bsf3_sequence_header
    // formula, :2757-2764). 32 -> 5 (the committed walk); 4/8/16/64 -> 2/3/4/6.
    int bits = 0;
    for (int v = maxDim; v > 1; v >>= 1) ++bits;
    wbWriteLiteral(wb, bits - 1, 4);       // frame_width_bits - 1 (:2775)
    wbWriteLiteral(wb, bits - 1, 4);       // frame_height_bits - 1 (:2776)
    wbWriteLiteral(wb, maxDim - 1, bits);  // max_frame_width - 1 (:2777)
    wbWriteLiteral(wb, maxDim - 1, bits);  // max_frame_height - 1 (:2778)
    wbWriteBit(wb, 0);              // frame_id_numbers_present_flag (:2784; sequence_control_set.c:85)
    wbWriteBit(wb, 0);              // use_128x128 (:2795; sb 64, enc_handle.c:4072-4090)
    wbWriteBit(wb, 1);              // filter_intra_level (:2797; ratified BSF0(g))
    wbWriteBit(wb, 1);              // enable_intra_edge_filter (:2798; enc_mode_config.c:2877)
    wbWriteBit(wb, enableInterintraCompound ? 1 : 0);  // enable_interintra_compound (:2801; P2-15)
    wbWriteBit(wb, enableMaskedCompound ? 1 : 0);  // enable_masked_compound (:2802; P2-12a)
    wbWriteBit(wb, enableWarpedMotion ? 1 : 0);    // enable_warped_motion (:2804; P2-13)
    wbWriteBit(wb, enableDualFilter ? 1 : 0);  // enable_dual_filter (:2805; P2-15)
    wbWriteBit(wb, 0);              // enable_order_hint = 0 (D3; SVT default 1, sequence_control_set.c:104; :2807)
    wbWriteBit(wb, 1);              // seq_force_screen_content_tools == 2 -> choose bit 1 (:2814-2815)
    wbWriteBit(wb, 1);              // seq_force_integer_mv == 2 -> choose bit 1 (:2821-2823)
    wbWriteBit(wb, 0);              // enable_superres (:2836; enc_mode_config.c:2824)
    wbWriteBit(wb, 0);              // cdef_level (:2837)
    wbWriteBit(wb, 0);              // enable_restoration (:2838)
}

// write_color_config (entropy_coding.c:2687-2752) + D1 spans 1 and 2
static void bsf3ColorConfig(AomWriteBitBuffer* wb) {
    wbWriteBit(wb, 0);  // high_bitdepth: 8-bit (:2676-2679)
    // D1 span 1: :2689 const is_monochrome = 0 -> ratified 1; the bit IS
    // written (profile != HIGH_PROFILE, :2691-2692).
    wbWriteBit(wb, 1);  // is_monochrome = 1 (D1)
    wbWriteBit(wb, 0);  // color_description_present (:2696-2699; CP/TC/MC unspecified)
    // D1 span 2: the commented-out mono branch (:2706-2710) live:
    wbWriteBit(wb, 1);  // color_range = 1 (court-ratified full range; :2708)
    return;             // mono return (:2709): skips subsampling (:2720-2745)
                        // and separate_uv_delta_q (:2747-2751)
}

// write_sequence_header_obu (:3699-3763), ratified reduced=0 path
std::uint32_t writeSequenceHeaderObu(std::uint8_t* dst, int maxDim) {
    AomWriteBitBuffer wb = {dst, 0};
    wbWriteLiteral(&wb, 0, 3);  // profile = MAIN_PROFILE (:3705; enc_settings.c:989)
    wbWriteBit(&wb, 1);         // still_picture (:3708)
    wbWriteBit(&wb, 0);         // reduced_still_picture_header (:3712; ratified D2)
    wbWriteBit(&wb, 0);         // timing_info_present (:3717; never set in the pinned tree)
    wbWriteBit(&wb, 0);         // initial_display_delay_present_flag (:3726; ratified BSF0(g))
    wbWriteLiteral(&wb, 0, 5);  // operating_points_cnt_minus_1 (:3728-3729)
    wbWriteLiteral(&wb, 0, 12); // operating_point[0].op_idc (:3732)
    wbWriteLiteral(&wb, 0, 5);  // seq_level_idx = 0 (level 2.0, :121-129 + entropy_coding.h:81-84; :3733)
    // tier skipped (level major 2 <= 3, :3734-3736); decoder model / initial
    // display delay skipped (:3737-3750)
    bsf3SequenceHeader(&wb, maxDim, 0, 0);
    bsf3ColorConfig(&wb);
    wbWriteBit(&wb, 0);  // film_grain_params_present (:3757; enc_handle.c:4449)
    wbAddTrailingBits(&wb);  // (:3759)
    return wbBytesWritten(&wb);
}

// write_uncompressed_header_obu (:3294-3637), ratified structural KF walk
// (BSF0(b): 22 bits)
std::uint32_t writeFrameHeader(std::uint8_t* dst) {
    AomWriteBitBuffer wb = {dst, 0};
    wbWriteBit(&wb, 0);          // show_existing_frame (:3333)
    wbWriteLiteral(&wb, 0, 2);   // frame_type = KEY_FRAME (:3336)
    wbWriteBit(&wb, 1);          // show_frame (:3338)
    wbWriteBit(&wb, 0);          // disable_cdf_update (:3350; BSF4-fix: SVT keyframe default 0, resource_coordination_process.c:360 - the ec coupling ec_process.c:101 allow_update_cdf = !disable_cdf_update requires 0 for the adapted emission)
    wbWriteBit(&wb, 0);          // allow_screen_content_tools (force == 2 -> bit written, :3352-3353)
    wbWriteBit(&wb, 0);          // frame_size_override_flag (:3386; frame == max)
    wbWriteBit(&wb, 0);          // render_and_frame_size_different (:2616-2624)
    wbWriteBit(&wb, 1);          // refresh_frame_context == DISABLED (BSF4-fix: might_bwd_adapt = !reduced && !disable_cdf_update = 1, :3548; default DISABLED per resource_coordination_process.c:381; :3553)
    wbWriteBit(&wb, 1);          // uniform_tile_spacing_flag (:2405; increments 0 bits for 1 tile, :2410-2425)
    wbWriteLiteral(&wb, 0, 8);   // base_q_idx (encode_quantization :2376)
    wbWriteBit(&wb, 0);          // delta_q Y dc (:2365-2372)
    // D1 span 3: U/V delta_q writes (:2385-2386) SKIPPED for mono
    wbWriteBit(&wb, 0);          // using_qmatrix (:2391)
    wbWriteBit(&wb, 0);          // segmentation_enabled (:2255)
    wbWriteBit(&wb, 1);          // reduced_tx_set (:3626)
    // NO trailing bits: appendTrailingBits = show_existing = 0 (:3858)
    return wbBytesWritten(&wb);
}

// TS4: the lossy header v2 (write_uncompressed_header_obu :3294-3637
// lossy walk). The 22 structural bits with base_q_idx = 100 (VALUE change,
// still 8 bits), then the delta_q block LIVE (base_q_idx > 0,
// :3565-3587): delta_q_present 1 bit = 0 (delta_lf is nested INSIDE
// delta_q_present - not written at 0, court-verified nesting), then
// all_lossless = 0 -> encode_loopfilter (:2290-2299): loop_filter_level[0]
// 6 bits = 0, loop_filter_level[1] 6 bits = 0 (the level[2]/[3] U/V pair
// skipped at zero AND for mono, :2296-2299), sharpness 3 bits = 0,
// mode_ref_delta_enabled 1 bit = 0 (deltas skipped), CDEF/restoration
// still skipped (seq cdef_level = 0 / enable_restoration = 0),
// tx_mode_select 1 bit = 0 = TX_MODE_LARGEST (:3603-3607), reduced_tx_set
// 1 bit = 1. Total 22 + 18 = 40 bits = exactly 5 bytes, NO byte_alignment
// padding.
std::uint32_t writeFrameHeaderV2(std::uint8_t* dst) {
    AomWriteBitBuffer wb = {dst, 0};
    wbWriteBit(&wb, 0);           // show_existing_frame (:3333)
    wbWriteLiteral(&wb, 0, 2);    // frame_type = KEY_FRAME (:3336)
    wbWriteBit(&wb, 1);           // show_frame (:3338)
    wbWriteBit(&wb, 0);           // disable_cdf_update (:3350; BSF4-fix)
    wbWriteBit(&wb, 0);           // allow_screen_content_tools (:3352-3353)
    wbWriteBit(&wb, 0);           // frame_size_override_flag (:3386)
    wbWriteBit(&wb, 0);           // render_and_frame_size_different (:2616-2624)
    wbWriteBit(&wb, 1);           // refresh_frame_context == DISABLED (:3553)
    wbWriteBit(&wb, 1);           // uniform_tile_spacing_flag (:2405)
    wbWriteLiteral(&wb, 100, 8);  // base_q_idx = 100 (encode_quantization :2376)
    wbWriteBit(&wb, 0);           // delta_q Y dc (:2365-2372)
    // D1 span 3: U/V delta_q writes (:2385-2386) SKIPPED for mono
    wbWriteBit(&wb, 0);           // using_qmatrix (:2391)
    wbWriteBit(&wb, 0);           // segmentation_enabled (:2255)
    wbWriteBit(&wb, 0);           // delta_q_present (:3565-3587; delta_lf nested)
    wbWriteLiteral(&wb, 0, 6);    // loop_filter_level[0] (:2290-2299)
    wbWriteLiteral(&wb, 0, 6);    // loop_filter_level[1] (U/V pair [2]/[3] skipped)
    wbWriteLiteral(&wb, 0, 3);    // loop_filter_sharpness
    wbWriteBit(&wb, 0);           // loop_filter_delta_enabled (deltas skipped)
    wbWriteBit(&wb, 0);           // tx_mode_select = 0 -> TX_MODE_LARGEST (:3603-3607)
    wbWriteBit(&wb, 1);           // reduced_tx_set (:3626)
    // NO trailing bits: appendTrailingBits = show_existing = 0 (:3858)
    return wbBytesWritten(&wb);
}

// svt_aom_encode_sps_av1 (:3925-3948) structure: phase 1 measure, phase 2
// rewrite (the payload size depends on its own content; the content is
// stable across the two writes)
static std::uint32_t bsf3EncodeSps(std::uint8_t* dst, int maxDim) {
    const std::uint32_t obu_header_size = writeObuHeader(OBU_SEQUENCE_HEADER, 0, dst);
    const std::uint32_t obu_payload_size = writeSequenceHeaderObu(dst + obu_header_size, maxDim);
    const std::size_t length_field_size = ulebSizeInBytes(obu_payload_size);
    std::size_t coded_size = 0;
    ulebEncode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    writeSequenceHeaderObu(dst + obu_header_size + length_field_size,
                           maxDim);  // phase 2 rewrite
    return obu_header_size + static_cast<std::uint32_t>(length_field_size) + obu_payload_size;
}

// svt_aom_write_frame_header_av1 (:3843-3920) structure for the single-tile
// OBU_FRAME
static std::uint32_t bsf3FrameObu(std::uint8_t* dst, const std::uint8_t* tile_data,
                                  std::uint32_t tile_size) {
    const std::uint32_t obu_header_size = writeObuHeader(OBU_FRAME, 0, dst);
    const std::uint32_t frame_hdr_size = writeFrameHeader(dst + obu_header_size);
    const std::uint32_t tg_hdr_size = 0;  // single tile: write_tile_group_header writes 0 bytes (:3770-3772)
    const std::uint32_t obu_payload_size = frame_hdr_size + tg_hdr_size + tile_size;
    const std::size_t length_field_size = ulebSizeInBytes(obu_payload_size);
    std::size_t coded_size = 0;
    ulebEncode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    const std::uint32_t write_offset = obu_header_size + static_cast<std::uint32_t>(length_field_size);
    writeFrameHeader(dst + write_offset);  // phase 2 rewrite (:3896)
    // tile data copy (:3902-3915); no per-tile size prefix at tile_cnt == 1
    // (:3906-3908)
    for (std::uint32_t i = 0; i < tile_size; ++i) {
        dst[write_offset + frame_hdr_size + tg_hdr_size + i] = tile_data[i];
    }
    return write_offset + obu_payload_size;
}

// TS4 v2 packer: identical structure with the lossy header v2. The SPS is
// shared (byte-identical at lossy - qidx is frame-header state; the
// generator HALTs if sps_obu_v2 moves).
static std::uint32_t bsf3FrameObuV2(std::uint8_t* dst, const std::uint8_t* tile_data,
                                    std::uint32_t tile_size) {
    const std::uint32_t obu_header_size = writeObuHeader(OBU_FRAME, 0, dst);
    const std::uint32_t frame_hdr_size = writeFrameHeaderV2(dst + obu_header_size);
    const std::uint32_t tg_hdr_size = 0;  // single tile: 0 bytes (:3770-3772)
    const std::uint32_t obu_payload_size = frame_hdr_size + tg_hdr_size + tile_size;
    const std::size_t length_field_size = ulebSizeInBytes(obu_payload_size);
    std::size_t coded_size = 0;
    ulebEncode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    const std::uint32_t write_offset = obu_header_size + static_cast<std::uint32_t>(length_field_size);
    writeFrameHeaderV2(dst + write_offset);  // phase 2 rewrite (:3896)
    for (std::uint32_t i = 0; i < tile_size; ++i) {
        dst[write_offset + frame_hdr_size + tg_hdr_size + i] = tile_data[i];
    }
    return write_offset + obu_payload_size;
}

std::uint32_t assembleStructuralKeyframeTUv2(std::uint8_t* dst, const std::uint8_t* tile_data,
                                             std::uint32_t tile_size, int maxDim) {
    // Zero the region first: the byte-aligned 40-bit header needs no pad
    // bits, but the tile offset must be exact; zeroing guarantees the spec's
    // zero state for any future pad (named, as in the v1 assembler).
    // Upper bound: 2 (TD) + SPS (<= 16) + FRAME (<= 96); zero 128 to cover
    // every ratified-config TU.
    for (std::uint32_t i = 0; i < 128; ++i) dst[i] = 0;
    std::uint32_t offset = 0;
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE (packetization_process.c:300)
    offset += bsf3EncodeSps(dst + offset, maxDim);
    offset += bsf3FrameObuV2(dst + offset, tile_data, tile_size);
    return offset;
}

std::uint32_t assembleStructuralKeyframeTU(std::uint8_t* dst, const std::uint8_t* tile_data,
                                           std::uint32_t tile_size) {
    // Zero the region first: the 3 pad bits after the 21-bit frame header
    // must be the spec's byte_alignment zero bits (the SVT packer relies on
    // its OutputBitStreamUnit buffer state; we guarantee zeros - named).
    // Upper bound: 2 (TD) + SPS (<= 16) + FRAME (<= 64); zero 128 to cover
    // every ratified-config TU.
    for (std::uint32_t i = 0; i < 128; ++i) dst[i] = 0;
    std::uint32_t offset = 0;
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE (packetization_process.c:300)
    offset += bsf3EncodeSps(dst + offset, 32);
    offset += bsf3FrameObu(dst + offset, tile_data, tile_size);
    return offset;
}

// ---- CS3: the color header v3 (the D1 un-patch) ----------------------------
// write_color_config (entropy_coding.c:2687-2752) spec-faithful non-mono.
// D1 span 1 (:2689 const is_monochrome 0 -> 1) INVERTED - the vendored const
// 0 is correct as-is; the mono bit writes 0. D1 span 2 (:2706-2710 the
// commented mono branch live) DEAD - the subsampling region (:2720-2745) and
// separate_uv_delta_q (:2747-2751) flow through. Color section = 7 bits
// (mono wrote 4): high_bitdepth 0 (:2676-2679), monochrome 0 (the bit IS
// written, profile != HIGH_PROFILE :2691-2692), color_description_present 0
// (:2696-2699; CP/TC/MC unspecified), NOT the sRGB/IDENTITY branch (the
// :2705 condition fails on unspecified TC/MC) -> the else region:
// color_range 1 (:2718; the ratified full-range value), profile MAIN -> NO
// subsampling bits (the :2721-2723 assert only), matrix != IDENTITY -> the
// :2744-2746 guard no-op, chroma_sample_position 2 bits = EB_CSP_UNKNOWN 0
// (the SVT default, enc_settings.c:1028; EbSvtAv1Formats.h:114),
// separate_uv_delta_q 0 (:2747-2751; all four chroma qindex offsets 0).
static void bsf3ColorConfigV3(AomWriteBitBuffer* wb) {
    wbWriteBit(wb, 0);          // high_bitdepth: 8-bit (:2676-2679)
    wbWriteBit(wb, 0);          // monochrome = 0 (D1 span 1 inverted)
    wbWriteBit(wb, 0);          // color_description_present (:2696-2699)
    wbWriteBit(wb, 1);          // color_range = 1 (:2718)
    wbWriteLiteral(wb, 0, 2);   // chroma_sample_position = UNKNOWN (:2744-2745)
    wbWriteBit(wb, 0);          // separate_uv_delta_q (:2747-2751)
}

// write_sequence_header_obu (:3699-3763) v3: the pinned walk with the
// spec-faithful color config (maxDim 64 = the CS2 fixture's parent 64x64
// 4:2:0 frame; the UV plane is the 32x32 CH3 template). stillPicture
// parameterizes the still_picture bit (:3708): 1 = the single-frame keyframe
// v3 SPS (CS3/CS5, bytes unchanged); 0 = the M1-a4a multi-frame SPS.
std::uint32_t writeSequenceHeaderObuV3(std::uint8_t* dst, int maxDim, int stillPicture,
                                       int enableMaskedCompound, int enableWarpedMotion,
                                       int enableInterintraCompound, int enableDualFilter) {
    AomWriteBitBuffer wb = {dst, 0};
    wbWriteLiteral(&wb, 0, 3);  // profile = MAIN_PROFILE (:3705)
    wbWriteBit(&wb, stillPicture ? 1 : 0);  // still_picture (:3708)
    wbWriteBit(&wb, 0);         // reduced_still_picture_header (:3712; D2)
    wbWriteBit(&wb, 0);         // timing_info_present (:3717)
    wbWriteBit(&wb, 0);         // initial_display_delay_present (:3726)
    wbWriteLiteral(&wb, 0, 5);  // operating_points_cnt_minus_1 (:3728-3729)
    wbWriteLiteral(&wb, 0, 12);  // operating_point[0].op_idc (:3732)
    wbWriteLiteral(&wb, 0, 5);  // seq_level_idx = 0 (:3733)
    bsf3SequenceHeader(&wb, maxDim, enableMaskedCompound, enableWarpedMotion,
                       enableInterintraCompound, enableDualFilter);
    bsf3ColorConfigV3(&wb);
    wbWriteBit(&wb, 0);      // film_grain_params_present (:3757)
    wbAddTrailingBits(&wb);  // (:3759)
    return wbBytesWritten(&wb);
}

// CS3: the 42-bit frame header v3 (the v2 walk + D1 span 3 reverted). The
// U/V delta_q writes (:2385-2386) are unconditional per the vendored
// encode_quantization; write_delta_q (:2365-2372) = 1 bit each at delta 0.
// NO diff_uv_delta bit (equal deltas; the writer :2379-2381 emits it only
// at 1, the aom reader decodeframe.c:1823-1825 reads it only when
// separate_uv_delta_q). 42 bits -> 6 bytes (6 zero pad bits).
std::uint32_t writeFrameHeaderV3(std::uint8_t* dst) {
    AomWriteBitBuffer wb = {dst, 0};
    wbWriteBit(&wb, 0);           // show_existing_frame (:3333)
    wbWriteLiteral(&wb, 0, 2);    // frame_type = KEY_FRAME (:3336)
    wbWriteBit(&wb, 1);           // show_frame (:3338)
    wbWriteBit(&wb, 0);           // disable_cdf_update (:3350; BSF4-fix)
    wbWriteBit(&wb, 0);           // allow_screen_content_tools (:3352-3353)
    wbWriteBit(&wb, 0);           // frame_size_override_flag (:3386)
    wbWriteBit(&wb, 0);           // render_and_frame_size_different (:2616-2624)
    wbWriteBit(&wb, 1);           // refresh_frame_context == DISABLED (:3553)
    wbWriteBit(&wb, 1);           // uniform_tile_spacing_flag (:2405)
    wbWriteLiteral(&wb, 100, 8);  // base_q_idx = 100 (encode_quantization :2376)
    wbWriteBit(&wb, 0);           // delta_q Y dc (:2365-2372)
    wbWriteBit(&wb, 0);           // delta_q U dc (:2385; D1 span 3 reverted)
    wbWriteBit(&wb, 0);           // delta_q U ac (:2386)
    // diff_uv_delta: no bit (equal deltas; :2379-2381 writer / the reader's
    // separate_uv_delta_q guard, aom decodeframe.c:1823-1825)
    wbWriteBit(&wb, 0);           // using_qmatrix (:2391)
    wbWriteBit(&wb, 0);           // segmentation_enabled (:2255)
    wbWriteBit(&wb, 0);           // delta_q_present (:3565-3587; delta_lf nested)
    wbWriteLiteral(&wb, 0, 6);    // loop_filter_level[0] (:2290-2299)
    wbWriteLiteral(&wb, 0, 6);    // loop_filter_level[1] (U/V pair [2]/[3] skipped)
    wbWriteLiteral(&wb, 0, 3);    // loop_filter_sharpness
    wbWriteBit(&wb, 0);           // loop_filter_delta_enabled (deltas skipped)
    wbWriteBit(&wb, 0);           // tx_mode_select = 0 -> TX_MODE_LARGEST (:3603-3607)
    wbWriteBit(&wb, 1);           // reduced_tx_set (:3626)
    // NO trailing bits: appendTrailingBits = show_existing = 0 (:3858)
    return wbBytesWritten(&wb);
}

// M1-a4a: the 88-bit (11-byte) inter frame header v3
// (docs/m1_a4_design_2026-12-17.md section 2). l8 fills the forced-inter
// carriers (section 2.2) and calls the l7 port of
// write_uncompressed_header_obu (header_symbols.cpp:1058-1335) - one header
// source keeps the generator gate and the decoder in step. The bit count
// is exactly 88 (the generator's independent walk and the decoder agree);
// the walk is byte-aligned so the header is 11 bytes with no pad bits.
// M1-a4a / P2-10b: the shared 88-bit inter frame header walk. The only
// parameter is allow_high_precision_mv: 0 = the forced inter v3 header
// (NEARESTMV, MV 0), 1 = the P2-10b searched-inter v4 header (a fractional
// NEWMV needs the high-precision bit written 1; the bit is always written
// because force_integer_mv = 0, so both headers are exactly 88 bits / 11
// bytes and differ in that one bit only).
static std::uint32_t writeInterFrameHeaderParams(std::uint8_t* dst, int allowHighPrecisionMv,
                                                 std::uint8_t refreshMask,
                                                 const std::uint8_t refDpb[7], int referenceMode,
                                                 int isMotionModeSwitchable = 0,
                                                 int allowWarpedMotion = 0,
                                                 int enableWarpedMotion = 0,
                                                 const std::int32_t* gmWmtype = nullptr,
                                                 const std::int32_t (*gmWmmat)[6] = nullptr,
                                                 int interpolationFilter = 0,
                                                 int enableInterintraCompound = 0,
                                                 int enableDualFilter = 0,
                                                 int txModeSelect = 0) {
    entropy::HdrSeqHeader sh{};
    entropy::HdrAv1Common cm{};
    entropy::HdrPcs pcs{};
    // Sequence header carriers (the same SPS config as the multi-frame SPS):
    // profile 0 MAIN, 8-bit, 4:2:0, full range, CP/TC/MC unspecified,
    // chroma_sample_position 0, separate_uv_delta_q 0 (all four chroma
    // offsets 0), max 64x64, sb 64, filter-intra 1, intra-edge 1, no
    // interintra/masked/warped/dual-filter, no order hint, force screen
    // content tools / integer mv = 2 (choose bits written), no superres /
    // cdef / restoration / film grain, level 2.0, op_idc 0, no frame ids,
    // no initial display delay.
    sh.profile = entropy::HD_MAIN_PROFILE;
    sh.encoder_bit_depth = entropy::HD_EB_EIGHT_BIT;
    sh.color_primaries = 2;           // EB_CICP_CP_UNSPECIFIED
    sh.transfer_characteristics = 2;  // EB_CICP_TC_UNSPECIFIED
    sh.matrix_coefficients = 2;       // EB_CICP_MC_UNSPECIFIED
    sh.color_range = 1;               // full range (ratified fixture value)
    sh.chroma_sample_position = 0;    // EB_CSP_UNKNOWN 0 (SVT default)
    sh.chroma_u_dc_qindex_offset = 0;
    sh.chroma_u_ac_qindex_offset = 0;
    sh.chroma_v_dc_qindex_offset = 0;
    sh.chroma_v_ac_qindex_offset = 0;
    sh.subsampling_x = 1;
    sh.subsampling_y = 1;
    sh.still_picture = 0;                  // multi-frame SPS
    sh.reduced_still_picture_header = 0;
    sh.max_frame_width = 64;
    sh.max_frame_height = 64;
    sh.frame_id_numbers_present_flag = 0;
    sh.sb_size_is_128 = 0;                 // sb 64
    sh.sb_size_log2 = 4;
    sh.filter_intra_level = 1;
    sh.enable_intra_edge_filter = 1;
    sh.enable_interintra_compound = enableInterintraCompound ? 1 : 0;
    sh.enable_masked_compound = 0;
    sh.enable_warped_motion = enableWarpedMotion ? 1 : 0;
    sh.enable_dual_filter = enableDualFilter ? 1 : 0;
    sh.enable_order_hint = 0;
    sh.enable_jnt_comp = 0;
    sh.enable_ref_frame_mvs = 0;
    sh.order_hint_bits = 0;
    sh.seq_force_screen_content_tools = 2;
    sh.seq_force_integer_mv = 2;
    sh.enable_superres = 0;
    sh.cdef_level = 0;
    sh.enable_restoration = 0;
    sh.film_grain_params_present = 0;
    sh.decoder_model_info_present_flag = 0;
    sh.initial_display_delay_present_flag = 0;
    sh.op_idc = 0;
    sh.level_major = 2;
    sh.level_minor = 0;
    // Frame size carrier: 64x64 == max dims -> frame_size_override_flag 0;
    // superres denominator 8 (SCALE_NUMERATOR) with superres disabled.
    cm.frm_size.frame_width = 64;
    cm.frm_size.frame_height = 64;
    cm.frm_size.render_width = 64;
    cm.frm_size.render_height = 64;
    cm.frm_size.superres_denominator = 8;
    cm.frm_size.superres_upscaled_width = 64;
    cm.frm_size.superres_upscaled_height = 64;
    cm.mi_cols = 16;
    cm.mi_rows = 16;
    // PCS carriers: the forced inter frame config (section 0/2.2).
    pcs.scs = &sh;
    pcs.av1_cm = &cm;
    pcs.log2_sb_size = 4;        // sb 64
    pcs.log2_tile_cols = 0;      // one tile
    pcs.log2_tile_rows = 0;
    pcs.frame_resize_enabled = 0;
    pcs.large_scale_tile = 0;
    pcs.refresh_frame_mask = refreshMask;
    for (int i = 0; i < 7; ++i) pcs.ref_dpb_index[i] = refDpb[i];  // LAST..ALTREF
    // Trap (design R2): the reference_mode bit is written for a non-intra
    // frame only when allow_comp_inter_inter is 1 (:3610-3614; decoder
    // decodeframe.c:145-151 reads it unconditionally for non-intra). The
    // keyframe carriers use 0; this inter frame MUST use 1.
    pcs.allow_comp_inter_inter = 1;
    pcs.refresh_frame_context = 0;  // REFRESH_FRAME_CONTEXT_DISABLED -> bit 1 (:3553)
    pcs.frame_context_idx = 0;
    pcs.monochrome = 0;
    pcs.nb_cdef_strengths = 1;
    pcs.frm_hdr.frame_type = entropy::HD_INTER_FRAME;
    pcs.frm_hdr.show_frame = 1;
    pcs.frm_hdr.error_resilient_mode = 0;
    pcs.frm_hdr.disable_cdf_update = 0;
    pcs.frm_hdr.allow_screen_content_tools = 0;
    pcs.frm_hdr.force_integer_mv = 0;
    pcs.frm_hdr.primary_ref_frame = HD_PRIMARY_REF_NONE;  // 7 (macro -> 7)
    pcs.frm_hdr.allow_high_precision_mv = (std::uint8_t)(allowHighPrecisionMv != 0);
    pcs.frm_hdr.interpolation_filter = interpolationFilter;
    pcs.frm_hdr.is_motion_mode_switchable = isMotionModeSwitchable ? 1 : 0;
    pcs.frm_hdr.use_ref_frame_mvs = 0;
    pcs.frm_hdr.frame_refs_short_signaling = 0;
    pcs.frm_hdr.reference_mode = referenceMode;
    pcs.frm_hdr.skip_mode_params.skip_mode_allowed = 0;
    pcs.frm_hdr.skip_mode_params.skip_mode_flag = 0;
    pcs.frm_hdr.allow_warped_motion = allowWarpedMotion ? 1 : 0;
    pcs.frm_hdr.reduced_tx_set = 1;
    // P4-3b: tx_mode_select 1 bit = 1 -> HD_TX_MODE_SELECT; the tile then
    // carries the tx-size/txfm-partition symbols (write_modes_b :5369-5379).
    pcs.frm_hdr.tx_mode = txModeSelect ? entropy::HD_TX_MODE_SELECT
                                       : entropy::HD_TX_MODE_LARGEST;
    pcs.frm_hdr.coded_lossless = 0;
    pcs.frm_hdr.all_lossless = 0;
    pcs.frm_hdr.allow_intrabc = 0;
    pcs.frm_hdr.quantization_params.base_q_idx = 100;
    pcs.frm_hdr.quantization_params.using_qmatrix = 0;
    pcs.frm_hdr.delta_q_params.delta_q_present = 0;
    pcs.frm_hdr.loop_filter_params.filter_level[0] = 0;
    pcs.frm_hdr.loop_filter_params.filter_level[1] = 0;
    pcs.frm_hdr.loop_filter_params.sharpness_level = 0;
    pcs.frm_hdr.loop_filter_params.mode_ref_delta_enabled = 0;
    // P2-14a: the frame-level global motion (write_global_motion,
    // entropy_coding.c:3064-:3097). gmWmtype/gmWmmat carry the
    // pcs->global_motion[LAST..ALTREF] model after set_global_motion_field;
    // null leaves every reference IDENTITY (the pre-P2-14 headers).
    if (gmWmtype != nullptr && gmWmmat != nullptr) {
        for (int frame = 1 /* LAST_FRAME */; frame <= 7 /* ALTREF_FRAME */; ++frame) {
            pcs.global_motion[frame].wmtype = (entropy::TransformationType)gmWmtype[frame];
            for (int k = 0; k < 6; ++k) pcs.global_motion[frame].wmmat[k] = gmWmmat[frame][k];
        }
    }
    // The remaining carriers stay zero from value-initialisation:
    // segmentation_params (disabled), delta_q_dc/ac (0), qm (0),
    // global_motion[0..7] (identity unless filled above), fg/fg_ref_*
    // (film grain off), epb etc.
    // Tile machinery: setTileInfo sets uniform_tile_spacing_flag = 1 and
    // derives tiles_info.tile_cols = tile_rows = 1 (getTileLimits inside
    // writeTileInfo does not set the flag). The single uniform bit is the
    // only tile-info bit for this 1-tile 64x64 frame.
    entropy::setTileInfo(&pcs);
    return entropy::writeFrameHeaderObu(&sh, &pcs, dst, 0, 0);
}

static const std::uint8_t kInterRefDpbAllSlot0[7] = {0, 0, 0, 0, 0, 0, 0};

std::uint32_t writeInterFrameHeaderV3(std::uint8_t* dst) {
    return writeInterFrameHeaderParams(dst, 0, 0x01, kInterRefDpbAllSlot0,
                                       (int)entropy::SINGLE_REFERENCE);
}

std::uint32_t writeInterFrameHeaderV4(std::uint8_t* dst) {
    return writeInterFrameHeaderParams(dst, 1, 0x01, kInterRefDpbAllSlot0,
                                       (int)entropy::SINGLE_REFERENCE);
}

// P4-3b: the artifact-A v4 header with tx_mode_select = 1 (allow-high-
// precision bit unchanged; same 88 bits / 11 bytes, one bit flipped).
static std::uint32_t writeInterFrameHeaderV4Tx(std::uint8_t* dst) {
    return writeInterFrameHeaderParams(dst, 1, 0x01, kInterRefDpbAllSlot0,
                                       (int)entropy::SINGLE_REFERENCE, 0, 0, 0, nullptr, nullptr,
                                       0, 0, 0, /*txModeSelect*/ 1);
}

std::uint32_t writeInterFrameHeaderV5(std::uint8_t* dst, const InterFrameHeaderParams& p) {
    return writeInterFrameHeaderParams(dst, p.allowHighPrecisionMv != 0, p.refreshFrameMask,
                                       p.refDpbIndex, p.referenceMode,
                                       p.isMotionModeSwitchable != 0, p.allowWarpedMotion != 0,
                                       p.enableWarpedMotion != 0, p.gmWmtype, p.gmWmmat,
                                       p.interpolationFilter, p.enableInterintraCompound,
                                       p.enableDualFilter, p.txModeSelect != 0);
}

std::uint32_t writeInterFrameHeaderV6(std::uint8_t* dst, const InterFrameHeaderParams& p) {
    return writeInterFrameHeaderParams(dst, p.allowHighPrecisionMv != 0, p.refreshFrameMask,
                                       p.refDpbIndex, p.referenceMode,
                                       p.isMotionModeSwitchable != 0, p.allowWarpedMotion != 0,
                                       p.enableWarpedMotion != 0, p.gmWmtype, p.gmWmmat,
                                       p.interpolationFilter, p.enableInterintraCompound,
                                       p.enableDualFilter, p.txModeSelect != 0);
}

// svt_aom_encode_sps_av1 structure with the v3 payload (phase 1 measure,
// phase 2 rewrite)
static std::uint32_t bsf3EncodeSpsV3(std::uint8_t* dst, int maxDim, int stillPicture,
                                     int enableMaskedCompound, int enableWarpedMotion = 0,
                                     int enableInterintraCompound = 0, int enableDualFilter = 0) {
    const std::uint32_t obu_header_size = writeObuHeader(OBU_SEQUENCE_HEADER, 0, dst);
    const std::uint32_t obu_payload_size =
        writeSequenceHeaderObuV3(dst + obu_header_size, maxDim, stillPicture,
                                 enableMaskedCompound, enableWarpedMotion,
                                 enableInterintraCompound, enableDualFilter);
    const std::size_t length_field_size = ulebSizeInBytes(obu_payload_size);
    std::size_t coded_size = 0;
    ulebEncode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    writeSequenceHeaderObuV3(dst + obu_header_size + length_field_size,
                             maxDim, stillPicture, enableMaskedCompound,
                             enableWarpedMotion, enableInterintraCompound,
                             enableDualFilter);  // phase 2 rewrite
    return obu_header_size + static_cast<std::uint32_t>(length_field_size) + obu_payload_size;
}

// svt_aom_write_frame_header_av1 twin (entropy_coding.c:3843-3920) over a
// frame-header writer: the v3 keyframe 42-bit header or the a4a 88-bit
// inter header. The OBU structure is the same (OBU_FRAME header + uleb
// payload size + tile-group header 0 bytes at tile_cnt == 1 + tile data,
// :3902-3915). The OBU prefix (header + uleb + frame header) is zeroed
// here so a header's byte_alignment pad bits (the 42-bit keyframe header's
// bits 42..47) are the spec's zero bits regardless of caller state.
typedef std::uint32_t (*FrameHeaderWriter)(std::uint8_t*);
typedef std::uint32_t (*InterHeaderWriter)(std::uint8_t*, const InterFrameHeaderParams&);
// The packer body. write_header != nullptr selects that 88-bit/42-bit header
// writer; params != nullptr selects write_inter_header (P2-12a V5 for
// artifacts C/C2, P2-13a V6 for artifact D).
static std::uint32_t bsf3FrameObuV3WithParams(std::uint8_t* dst, const std::uint8_t* tile_data,
                                              std::uint32_t tile_size,
                                              FrameHeaderWriter write_header,
                                              InterHeaderWriter write_inter_header,
                                              const InterFrameHeaderParams* params) {
    // P2-14b: the frame-header byte-size probe needs the full header scratch.
    // The 16-byte buffer was enough for the pre-GM headers and the P2-14a
    // TRANSLATION GM header (14 bytes), but a ROTZOOM/AFFINE global-motion
    // header adds alpha + translation subexpfin symbols (the E2 ROTZOOM header
    // is 22 bytes -> 176 bits; the worst case is 88 bits + 7 refs *
    // ~132 bits = ~127 bytes). 256 bytes covers the maximal 8-ref GM header.
    std::uint8_t scrub[256] = {0};
    const std::uint32_t hdr_size = params ? write_inter_header(scrub, *params)
                                          : write_header(scrub);
    const std::uint32_t prefix =
        1 + static_cast<std::uint32_t>(ulebSizeInBytes(hdr_size + tile_size)) + hdr_size;
    for (std::uint32_t i = 0; i < prefix; ++i) dst[i] = 0;
    const std::uint32_t obu_header_size = writeObuHeader(OBU_FRAME, 0, dst);
    const std::uint32_t frame_hdr_size = params ? write_inter_header(dst + obu_header_size, *params)
                                                : write_header(dst + obu_header_size);
    const std::uint32_t tg_hdr_size = 0;  // single tile: 0 bytes (:3770-3772)
    const std::uint32_t obu_payload_size = frame_hdr_size + tg_hdr_size + tile_size;
    const std::size_t length_field_size = ulebSizeInBytes(obu_payload_size);
    std::size_t coded_size = 0;
    ulebEncode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    const std::uint32_t write_offset = obu_header_size + static_cast<std::uint32_t>(length_field_size);
    if (params)
        write_inter_header(dst + write_offset, *params);  // phase 2 rewrite (:3896)
    else
        write_header(dst + write_offset);  // phase 2 rewrite (:3896)
    for (std::uint32_t i = 0; i < tile_size; ++i) {
        dst[write_offset + frame_hdr_size + tg_hdr_size + i] = tile_data[i];
    }
    return write_offset + obu_payload_size;
}

static std::uint32_t bsf3FrameObuV3With(std::uint8_t* dst, const std::uint8_t* tile_data,
                                        std::uint32_t tile_size, FrameHeaderWriter write_header) {
    return bsf3FrameObuV3WithParams(dst, tile_data, tile_size, write_header, nullptr, nullptr);
}

// P2-12a: the same OBU packer over the v5 inter header params (non-null
// params selects writeInterFrameHeaderV5; write_header is then unused).
static std::uint32_t bsf3FrameObuV5(std::uint8_t* dst, const std::uint8_t* tile_data,
                                    std::uint32_t tile_size,
                                    const InterFrameHeaderParams& params) {
    return bsf3FrameObuV3WithParams(dst, tile_data, tile_size, nullptr, &writeInterFrameHeaderV5,
                                    &params);
}

// P2-13a: the same OBU packer over the v6 inter header writer (the
// is_motion_mode_switchable / allow_warped_motion header; artifact D).
static std::uint32_t bsf3FrameObuV6(std::uint8_t* dst, const std::uint8_t* tile_data,
                                    std::uint32_t tile_size,
                                    const InterFrameHeaderParams& params) {
    return bsf3FrameObuV3WithParams(dst, tile_data, tile_size, nullptr, &writeInterFrameHeaderV6,
                                    &params);
}

// CS3 v3 packer: the v2 structure with the 42-bit header.
static std::uint32_t bsf3FrameObuV3(std::uint8_t* dst, const std::uint8_t* tile_data,
                                    std::uint32_t tile_size) {
    return bsf3FrameObuV3With(dst, tile_data, tile_size, &writeFrameHeaderV3);
}

std::uint32_t assembleStructuralKeyframeTUv3(std::uint8_t* dst, const std::uint8_t* tile_data,
                                             std::uint32_t tile_size, int maxDim) {
    // Zero first: the 42-bit header's 6 byte_alignment pad bits must be the
    // spec's zero bits (named, as in the v1/v2 assemblers). Upper bound:
    // 2 (TD) + SPS (<= 16) + FRAME (<= 96); zero 128 covers it.
    for (std::uint32_t i = 0; i < 128; ++i) dst[i] = 0;
    std::uint32_t offset = 0;
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE (packetization_process.c:300)
    offset += bsf3EncodeSpsV3(dst + offset, maxDim, 1, 0);
    offset += bsf3FrameObuV3(dst + offset, tile_data, tile_size);
    return offset;
}

std::uint32_t assembleTwoFrameTUv3(std::uint8_t* dst, const std::uint8_t* key_tile_data,
                                   std::uint32_t key_tile_size, const std::uint8_t* inter_tile_data,
                                   std::uint32_t inter_tile_size, int maxDim) {
    // TD + SPS(still_picture=0) + OBU_FRAME(key, unchanged 42-bit v3 header)
    // + TD + OBU_FRAME(inter, 88-bit header). The SPS and OBU writers write
    // every byte of their spans; the frame-OBU packer zeroes its own prefix
    // (the keyframe pad bits), so no caller-side zeroing is required.
    std::uint32_t offset = 0;
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE (packetization_process.c:300)
    offset += bsf3EncodeSpsV3(dst + offset, maxDim, 0, 0);  // multi-frame SPS
    offset += bsf3FrameObuV3With(dst + offset, key_tile_data, key_tile_size, &writeFrameHeaderV3);
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE
    offset += bsf3FrameObuV3With(dst + offset, inter_tile_data, inter_tile_size,
                                 &writeInterFrameHeaderV3);
    return offset;
}

std::uint32_t assembleTwoFrameTUv4(std::uint8_t* dst, const std::uint8_t* key_tile_data,
                                   std::uint32_t key_tile_size, const std::uint8_t* inter_tile_data,
                                   std::uint32_t inter_tile_size, int maxDim,
                                   int txModeSelect) {
    // P2-10b: the same two-frame temporal unit as assembleTwoFrameTUv3, with
    // the inter frame header v4 (allow_high_precision_mv = 1) for the searched
    // fractional-MV cell. Keyframe header, SPS and OBU structure unchanged.
    std::uint32_t offset = 0;
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE
    offset += bsf3EncodeSpsV3(dst + offset, maxDim, 0, 0);
    offset += bsf3FrameObuV3With(dst + offset, key_tile_data, key_tile_size, &writeFrameHeaderV3);
    encodeTdAv1(dst + offset);
    offset += 2;
    if (txModeSelect)
        offset += bsf3FrameObuV3With(dst + offset, inter_tile_data, inter_tile_size,
                                     &writeInterFrameHeaderV4Tx);
    else
        offset += bsf3FrameObuV3With(dst + offset, inter_tile_data, inter_tile_size,
                                     &writeInterFrameHeaderV4);
    return offset;
}

std::uint32_t assembleThreeFrameTUv5(std::uint8_t* dst, const std::uint8_t* key_tile_data,
                                     std::uint32_t key_tile_size,
                                     const std::uint8_t* inter1_tile_data,
                                     std::uint32_t inter1_tile_size,
                                     const InterFrameHeaderParams& inter1_hdr,
                                     const std::uint8_t* inter2_tile_data,
                                     std::uint32_t inter2_tile_size,
                                     const InterFrameHeaderParams& inter2_hdr, int maxDim) {
    // P2-12a artifact C: TD + SPS(multi, enable_masked_compound = 1) + key
    // OBU (unchanged 42-bit v3 header) + TD + inter1 OBU (v5 header) + TD +
    // inter2 OBU (v5 header). The multi SPS is the only sequence-level change
    // versus the two-frame streams (masked compound enabled, jnt comp and
    // order hints off).
    std::uint32_t offset = 0;
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE (packetization_process.c:300)
    offset += bsf3EncodeSpsV3(dst + offset, maxDim, 0, 1);  // multi SPS + masked compound
    offset += bsf3FrameObuV3With(dst + offset, key_tile_data, key_tile_size, &writeFrameHeaderV3);
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE
    offset += bsf3FrameObuV5(dst + offset, inter1_tile_data, inter1_tile_size, inter1_hdr);
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE
    offset += bsf3FrameObuV5(dst + offset, inter2_tile_data, inter2_tile_size, inter2_hdr);
    return offset;
}

std::uint32_t assembleTwoFrameTUv6(std::uint8_t* dst, const std::uint8_t* key_tile_data,
                                   std::uint32_t key_tile_size,
                                   const std::uint8_t* inter_tile_data,
                                   std::uint32_t inter_tile_size,
                                   const InterFrameHeaderParams& inter_hdr, int maxDim) {
    // P2-13a: TD + SPS(multi, enable_warped_motion = p.enableWarpedMotion) +
    // key OBU (unchanged 42-bit v3 header) + TD + inter OBU (v6 header:
    // is_motion_mode_switchable / allow_warped_motion per the params).
    std::uint32_t offset = 0;
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE (packetization_process.c:300)
    offset += bsf3EncodeSpsV3(dst + offset, maxDim, 0, 0,
                              inter_hdr.enableWarpedMotion != 0,
                              inter_hdr.enableInterintraCompound != 0,
                              inter_hdr.enableDualFilter != 0);
    offset += bsf3FrameObuV3With(dst + offset, key_tile_data, key_tile_size, &writeFrameHeaderV3);
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE
    offset += bsf3FrameObuV6(dst + offset, inter_tile_data, inter_tile_size, inter_hdr);
    return offset;
}

}  // namespace bitstream
