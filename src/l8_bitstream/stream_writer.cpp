// P4-1: the parameterized stream surface. StreamConfig/FrameConfig ->
// HdrSeqHeader/HdrAv1Common/HdrPcs -> the landed l7 writers -> OBU/stream.
// Everything here is additive: the pre-P4-1 v1..v6 writers and assemblers in
// bitstream.cpp are untouched.
#include "stream_writer.h"

#include <cstring>

#include "bitstream.h"

namespace bitstream {

namespace {

bool isFlag(int v) { return v == 0 || v == 1; }

int msbOf(int n) {
    int k = 0;
    while ((n >> k) > 1) ++k;
    return k;
}
// The derived frame_size_bits literals (reference write_sequence_header,
// entropy_coding.c:2757-2771): msb(max), bumped when max > 2^msb, at least 1.
// write_sequence_header writes these back to the carrier (:2772-2773) and
// write_frame_size reads them (:2660-2661); buildSeqHeader derives them here
// so a frame header with frame_size_override_flag = 1 has them available.
int frameDimsBits(int maxDim) {
    int bits = msbOf(maxDim);
    if (maxDim > (1 << bits)) ++bits;
    if (bits < 1) bits = 1;
    return bits;
}

// The reference superres width formula (super_res.c:41-56): width only.
int scaledSuperresWidth(const StreamConfig& cfg) {
    int w = cfg.width;
    if (cfg.enableSuperres && cfg.superresDenominator != HD_SCALE_NUMERATOR) {
        const int denom = cfg.superresDenominator;
        const int minDim = w < 16 ? w : 16;
        w = (w * HD_SCALE_NUMERATOR + denom / 2) / denom;
        if (w < minDim) w = minDim;
    }
    return w;
}

bool validateStream(const StreamConfig& cfg) {
    if (cfg.profile != 0) return false;            // MAIN only (P4-10 adds HBD)
    if (cfg.encoderBitDepth != 8) return false;    // 8-bit only (P4-10)
    if (!isFlag(cfg.monochrome) || !isFlag(cfg.stillPicture)) return false;
    if (!isFlag(cfg.enableMaskedCompound) || !isFlag(cfg.enableWarpedMotion) ||
        !isFlag(cfg.enableInterintraCompound) || !isFlag(cfg.enableDualFilter))
        return false;
    if (!isFlag(cfg.enableSuperres)) return false;
    if (cfg.width < 1 || cfg.height < 1 || cfg.maxWidth < 1 || cfg.maxHeight < 1) return false;
    if (cfg.width > cfg.maxWidth || cfg.height > cfg.maxHeight) return false;
    if (cfg.maxWidth > 65536 || cfg.maxHeight > 65536) return false;
    if (cfg.superresDenominator < HD_SCALE_NUMERATOR ||
        cfg.superresDenominator > HD_SCALE_NUMERATOR + (1 << HD_SUPERRES_SCALE_BITS))
        return false;
    if (!cfg.enableSuperres && cfg.superresDenominator != HD_SCALE_NUMERATOR) return false;
    if (cfg.tileColsLog2 != 0 || cfg.tileRowsLog2 != 0) return false;  // P4-4
    // P4-2: level is the reference static_config.level (0 = derive, else
    // major*10+minor with major 2..6, minor 0..3 -> a valid seq_level_idx).
    if (cfg.level != 0) {
        const int major = cfg.level / 10;
        const int minor = cfg.level % 10;
        if (major < 2 || major > 6 || minor < 0 || minor > 3) return false;
    }
    if (!(cfg.frameRate > 0.0) || cfg.frameRate > 1.0e9) return false;
    if (cfg.colorPrimaries < 0 || cfg.colorPrimaries > 255) return false;
    if (cfg.transferCharacteristics < 0 || cfg.transferCharacteristics > 255) return false;
    if (cfg.matrixCoefficients < 0 || cfg.matrixCoefficients > 255) return false;
    if (cfg.chromaSamplePosition < 0 || cfg.chromaSamplePosition > 3) return false;
    // Single-tile surface: the frame must fit the max tile width/area so
    // setTileInfo keeps exactly one tile.
    if (cfg.maxWidth > HD_MAX_TILE_WIDTH || cfg.maxHeight > HD_MAX_TILE_WIDTH) return false;
    const int sbCols = (cfg.maxWidth + 63) / 64;
    const int sbRows = (cfg.maxHeight + 63) / 64;
    if (sbCols > HD_MAX_TILE_COLS || sbRows > HD_MAX_TILE_ROWS) return false;
    if (sbCols * sbRows > (HD_MAX_TILE_AREA / (64 * 64))) return false;
    return true;
}

int resolveRenderW(const StreamConfig& cfg) {
    return cfg.renderWidth > 0 ? cfg.renderWidth : cfg.width;
}
int resolveRenderH(const StreamConfig& cfg) {
    return cfg.renderHeight > 0 ? cfg.renderHeight : cfg.height;
}

bool validateFrame(const FrameConfig& frame) {
    if (frame.frameType != 0 && frame.frameType != 1) return false;
    if (frame.baseQIdx < 0 || frame.baseQIdx > 255) return false;
    if (frame.referenceMode != 0 && frame.referenceMode != 2) return false;
    if (frame.interpolationFilter < 0 || frame.interpolationFilter > 4) return false;
    if (!isFlag(frame.allowHighPrecisionMv) || !isFlag(frame.isMotionModeSwitchable) ||
        !isFlag(frame.allowWarpedMotion))
        return false;
    if (frame.primaryRefFrame < 0 || frame.primaryRefFrame > 7) return false;
    if (!isFlag(frame.refreshFrameContextBackward)) return false;
    if (frame.refreshFrameMask < 0 || frame.refreshFrameMask > 0xff) return false;
    for (int i = 0; i < 7; ++i) {
        if (frame.refDpbIndex[i] < 0 || frame.refDpbIndex[i] > 7) return false;
    }
    for (int r = 0; r < 8; ++r) {
        if (frame.gmWmtype[r] < 0 || frame.gmWmtype[r] > 3) return false;
    }
    return true;
}

}  // namespace

int codedWidth(const StreamConfig& cfg) { return scaledSuperresWidth(cfg); }
int codedHeight(const StreamConfig& cfg) { return cfg.height; }

int buildSeqHeader(const StreamConfig& cfg, entropy::HdrSeqHeader* sh) {
    if (sh == nullptr) return 0;
    std::memset(sh, 0, sizeof(*sh));
    if (!validateStream(cfg)) return 0;
    sh->profile = cfg.profile;
    sh->encoder_bit_depth = cfg.encoderBitDepth;
    sh->color_primaries = cfg.colorPrimaries;
    sh->transfer_characteristics = cfg.transferCharacteristics;
    sh->matrix_coefficients = cfg.matrixCoefficients;
    sh->color_range = cfg.colorRange;
    sh->chroma_sample_position = cfg.chromaSamplePosition;
    sh->chroma_u_dc_qindex_offset = 0;
    sh->chroma_u_ac_qindex_offset = 0;
    sh->chroma_v_dc_qindex_offset = 0;
    sh->chroma_v_ac_qindex_offset = 0;
    // Mono carries the reference's "mono override" convention (subsampling
    // 0/0; the color writer returns before any profile subsampling assert).
    if (cfg.monochrome) {
        sh->subsampling_x = 0;
        sh->subsampling_y = 0;
    } else {
        sh->subsampling_x = 1;
        sh->subsampling_y = 1;
    }
    sh->monochrome = cfg.monochrome;
    sh->still_picture = cfg.stillPicture;
    sh->reduced_still_picture_header = 0;
    sh->max_frame_width = cfg.maxWidth;
    sh->max_frame_height = cfg.maxHeight;
    sh->frame_width_bits = frameDimsBits(cfg.maxWidth);
    sh->frame_height_bits = frameDimsBits(cfg.maxHeight);
    sh->frame_id_numbers_present_flag = 0;
    sh->sb_size_is_128 = 0;
    sh->sb_size_log2 = 4;
    sh->filter_intra_level = 1;
    sh->enable_intra_edge_filter = 1;
    sh->enable_interintra_compound = cfg.enableInterintraCompound;
    sh->enable_masked_compound = cfg.enableMaskedCompound;
    sh->enable_warped_motion = cfg.enableWarpedMotion;
    sh->enable_dual_filter = cfg.enableDualFilter;
    sh->enable_order_hint = 0;
    sh->enable_jnt_comp = 0;
    sh->enable_ref_frame_mvs = 0;
    sh->order_hint_bits = 0;
    sh->seq_force_screen_content_tools = 2;
    sh->seq_force_integer_mv = 2;
    sh->enable_superres = cfg.enableSuperres;
    sh->cdef_level = 0;
    sh->enable_restoration = 0;
    sh->film_grain_params_present = 0;
    sh->decoder_model_info_present_flag = 0;
    sh->initial_display_delay_present_flag = 0;
    sh->initial_display_delay_present_for_this_op = 0;
    sh->initial_display_delay = 0;
    sh->op_idc = 0;
    // P4-2: reference set_bitstream_level_tier(scs) reads the SPS max dims,
    // scs->frame_rate and static_config.level, then writes every operating
    // point's level and main tier. The one emitted operating point is [0].
    entropy::HdrLevelScs lscs{};
    lscs.static_config.level = cfg.level;
    lscs.seq_header.max_frame_width = cfg.maxWidth;
    lscs.seq_header.max_frame_height = cfg.maxHeight;
    lscs.frame_rate = cfg.frameRate;
    entropy::setBitstreamLevelTier(&lscs);
    sh->level_major = lscs.level[0].major;
    sh->level_minor = lscs.level[0].minor;
    sh->seq_tier = lscs.seq_header.operating_point[0].seq_tier;
    return 1;
}

int buildFramePcs(const StreamConfig& cfg, const FrameConfig& frame, entropy::HdrSeqHeader* sh,
                  entropy::HdrAv1Common* cm, entropy::HdrPcs* pcs) {
    if (sh == nullptr || cm == nullptr || pcs == nullptr) return 0;
    std::memset(cm, 0, sizeof(*cm));
    std::memset(pcs, 0, sizeof(*pcs));
    if (!buildSeqHeader(cfg, sh)) return 0;
    if (!validateFrame(frame)) return 0;
    const int rw = resolveRenderW(cfg);
    const int rh = resolveRenderH(cfg);
    if (rw < 1 || rh < 1 || rw > 65536 || rh > 65536) return 0;
    const int cw = codedWidth(cfg);
    const int ch = codedHeight(cfg);
    // FrameSize (av1_structs.h:269-286): frame_width/height are the CODED
    // dims, superres_upscaled_* the bitstream frame dims.
    cm->frm_size.frame_width = (std::uint16_t)cw;
    cm->frm_size.frame_height = (std::uint16_t)ch;
    cm->frm_size.render_width = (std::uint16_t)rw;
    cm->frm_size.render_height = (std::uint16_t)rh;
    cm->frm_size.superres_denominator = (std::uint8_t)cfg.superresDenominator;
    cm->frm_size.superres_upscaled_width = (std::uint16_t)cfg.width;
    cm->frm_size.superres_upscaled_height = (std::uint16_t)cfg.height;
    // Spec MiCols/MiRows from the coded dimensions (2 * ((FrameWidth+7)>>3)).
    cm->mi_cols = 2 * ((cw + 7) >> 3);
    cm->mi_rows = 2 * ((ch + 7) >> 3);
    pcs->scs = sh;
    pcs->av1_cm = cm;
    pcs->log2_sb_size = 4;  // sb 64
    pcs->log2_tile_cols = 0;
    pcs->log2_tile_rows = 0;
    pcs->frame_resize_enabled = (rw != cfg.width || rh != cfg.height) ? 1 : 0;
    pcs->render_width = rw;
    pcs->render_height = rh;
    pcs->monochrome = cfg.monochrome ? 1 : 0;
    pcs->nb_cdef_strengths = 1;
    pcs->sb_size_is_128 = 0;
    pcs->large_scale_tile = 0;
    // P4-6 F1: REFRESH_FRAME_CONTEXT_BACKWARD (1) writes header bit 0 and
    // saves the adapted CDFs into the refreshed slots; DISABLED (0) writes
    // bit 1 (the pre-F1 default).
    pcs->refresh_frame_context = frame.refreshFrameContextBackward ? 1 : 0;
    pcs->frame_context_idx = 0;
    const bool inter = frame.frameType == 1;
    pcs->allow_comp_inter_inter = inter ? 1 : 0;
    pcs->refresh_frame_mask = (std::uint8_t)frame.refreshFrameMask;
    for (int i = 0; i < 7; ++i) pcs->ref_dpb_index[i] = (std::uint8_t)frame.refDpbIndex[i];
    for (int r = 1; r <= 7; ++r) {
        pcs->global_motion[r].wmtype = (entropy::TransformationType)frame.gmWmtype[r];
        for (int k = 0; k < 6; ++k) pcs->global_motion[r].wmmat[k] = frame.gmWmmat[r][k];
    }
    entropy::HdrFrameHeader& fh = pcs->frm_hdr;
    fh.show_existing_frame = 0;
    fh.frame_type = inter ? entropy::HD_INTER_FRAME : entropy::HD_KEY_FRAME;
    fh.show_frame = 1;
    fh.showable_frame = 0;
    fh.error_resilient_mode = 0;
    fh.disable_cdf_update = 0;
    fh.allow_screen_content_tools = 0;
    fh.force_integer_mv = 0;
    fh.current_frame_id = 0;
    // P4-6 F1: inter primary_ref_frame defaults to PRIMARY_REF_NONE (7); the
    // low-delay P session projects primary_ref 0 (ref_index 0 = LAST) from
    // pd::rpsHeaderState with frame_end_cdf_update_mode = 1.
    fh.primary_ref_frame = inter ? frame.primaryRefFrame : 0;
    fh.allow_high_precision_mv = inter ? (frame.allowHighPrecisionMv ? 1 : 0) : 0;
    fh.interpolation_filter = inter ? frame.interpolationFilter : 0;
    fh.is_motion_mode_switchable = inter ? (frame.isMotionModeSwitchable ? 1 : 0) : 0;
    fh.use_ref_frame_mvs = 0;
    fh.frame_refs_short_signaling = 0;
    // P4-3b: tx_mode_select 1 bit (inter only; a keyframe never writes it).
    fh.tx_mode = (inter && frame.txModeSelect) ? entropy::HD_TX_MODE_SELECT
                                               : entropy::HD_TX_MODE_LARGEST;
    fh.reference_mode = inter ? frame.referenceMode : 0;
    fh.skip_mode_params.skip_mode_allowed = 0;
    fh.skip_mode_params.skip_mode_flag = 0;
    fh.allow_warped_motion = inter ? (frame.allowWarpedMotion ? 1 : 0) : 0;
    fh.reduced_tx_set = 1;
    // Lossless derivation (md_config_process.c:1020-1024): coded_lossless =
    // base_q_idx == 0 with segmentation off; all_lossless also requires
    // superres unscaled.
    fh.coded_lossless = frame.baseQIdx == 0 ? 1 : 0;
    fh.all_lossless =
        (fh.coded_lossless && (!cfg.enableSuperres || cfg.superresDenominator == HD_SCALE_NUMERATOR))
        ? 1
        : 0;
    fh.allow_intrabc = 0;
    fh.quantization_params.base_q_idx = frame.baseQIdx;
    for (int p = 0; p < 3; ++p) {
        fh.quantization_params.delta_q_dc[p] = 0;
        fh.quantization_params.delta_q_ac[p] = 0;
    }
    fh.quantization_params.using_qmatrix = 0;
    fh.delta_q_params.delta_q_present = 0;
    fh.loop_filter_params.filter_level[0] = 0;
    fh.loop_filter_params.filter_level[1] = 0;
    fh.loop_filter_params.sharpness_level = 0;
    fh.loop_filter_params.mode_ref_delta_enabled = 0;
    // Tile machinery: one tile (validated above); setTileInfo sets the
    // uniform_tile_spacing_flag and derives tiles_info.tile_cols/rows = 1.
    entropy::setTileInfo(pcs);
    if (cm->tiles_info.tile_cols != 1 || cm->tiles_info.tile_rows != 1) return 0;
    return 1;
}

std::uint32_t writeSequenceHeaderObu(std::uint8_t* dst, const StreamConfig& cfg) {
    if (dst == nullptr) return 0;
    entropy::HdrSeqHeader sh{};
    if (!buildSeqHeader(cfg, &sh)) return 0;
    const std::uint32_t obuHeaderSize = writeObuHeader(OBU_SEQUENCE_HEADER, 0, dst);
    // Phase 1: measure the payload size at dst + obu_header_size (the
    // svt_aom_encode_sps_av1 structure; the payload bytes are overwritten by
    // the uleb + the phase-2 rewrite below).
    const std::uint32_t payloadSize = entropy::writeSequenceHeaderObu(&sh, dst + obuHeaderSize, 1);
    const std::size_t lengthFieldSize = ulebSizeInBytes(payloadSize);
    std::size_t codedSize = 0;
    if (ulebEncode(payloadSize, sizeof(payloadSize), dst + obuHeaderSize, &codedSize) != 0)
        return 0;
    // Phase 2: rewrite at the final offset.
    entropy::HdrSeqHeader sh2{};
    if (!buildSeqHeader(cfg, &sh2)) return 0;
    entropy::writeSequenceHeaderObu(&sh2, dst + obuHeaderSize + lengthFieldSize, 1);
    return obuHeaderSize + static_cast<std::uint32_t>(lengthFieldSize) + payloadSize;
}

std::uint32_t writeFrameHeaderObu(std::uint8_t* dst, const StreamConfig& cfg,
                                  const FrameConfig& frame) {
    if (dst == nullptr) return 0;
    entropy::HdrSeqHeader sh{};
    entropy::HdrAv1Common cm{};
    entropy::HdrPcs pcs{};
    if (!buildFramePcs(cfg, frame, &sh, &cm, &pcs)) return 0;
    return entropy::writeFrameHeaderObu(&sh, &pcs, dst, 0, 0);
}

std::uint32_t assembleFrameObu(std::uint8_t* dst, const StreamConfig& cfg, const FrameConfig& frame,
                               const std::uint8_t* tileData, std::uint32_t tileSize) {
    if (dst == nullptr) return 0;
    if (tileSize > 0 && tileData == nullptr) return 0;
    // Measure the frame-header byte length first (the payload size depends on
    // it), then zero the whole OBU prefix so the byte_alignment pad bits are
    // the spec's zero bits.
    std::uint8_t scratch[256] = {0};
    const std::uint32_t hdrSize = writeFrameHeaderObu(scratch, cfg, frame);
    if (hdrSize == 0 || hdrSize > sizeof(scratch)) return 0;
    const std::uint32_t payloadSize = hdrSize + tileSize;
    const std::size_t lengthFieldSize = ulebSizeInBytes(payloadSize);
    const std::uint32_t prefix = 1 + static_cast<std::uint32_t>(lengthFieldSize) + hdrSize;
    for (std::uint32_t i = 0; i < prefix; ++i) dst[i] = 0;
    const std::uint32_t obuHeaderSize = writeObuHeader(OBU_FRAME, 0, dst);
    std::size_t codedSize = 0;
    if (ulebEncode(payloadSize, sizeof(payloadSize), dst + obuHeaderSize, &codedSize) != 0)
        return 0;
    const std::uint32_t writeOffset =
        obuHeaderSize + static_cast<std::uint32_t>(lengthFieldSize);
    if (writeFrameHeaderObu(dst + writeOffset, cfg, frame) != hdrSize) return 0;
    for (std::uint32_t i = 0; i < tileSize; ++i) dst[writeOffset + hdrSize + i] = tileData[i];
    return writeOffset + payloadSize;
}

std::uint32_t assembleStream(std::uint8_t* dst, const StreamConfig& cfg, const FrameConfig* frames,
                             const std::uint8_t* const* tiles, const std::uint32_t* tileSizes,
                             int frameCount) {
    if (dst == nullptr || frames == nullptr || tiles == nullptr || tileSizes == nullptr)
        return 0;
    if (frameCount < 1) return 0;
    if (cfg.stillPicture && frameCount != 1) return 0;
    if (!validateStream(cfg)) return 0;
    for (int i = 0; i < frameCount; ++i) {
        if (!validateFrame(frames[i])) return 0;
        if (tileSizes[i] > 0 && tiles[i] == nullptr) return 0;
    }
    std::uint32_t offset = 0;
    // TD + SPS once, then the first frame; TD + frame for each later frame.
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE (packetization_process.c:300)
    const std::uint32_t spsSize = writeSequenceHeaderObu(dst + offset, cfg);
    if (spsSize == 0) return 0;
    offset += spsSize;
    for (int i = 0; i < frameCount; ++i) {
        if (i > 0) {
            encodeTdAv1(dst + offset);
            offset += 2;
        }
        const std::uint32_t frameSize =
            assembleFrameObu(dst + offset, cfg, frames[i], tiles[i], tileSizes[i]);
        if (frameSize == 0) return 0;
        offset += frameSize;
    }
    return offset;
}

// P4-6: one per-frame temporal unit (TD + [SPS when KEY_FRAME] + OBU_FRAME).
// Reference packetization_process.c: one TU per frame; the SPS is written for
// every KEY_FRAME (:779-785), so a 4-frame all-intra stream repeats the same
// SPS in each frame's TU. assembleStream's single-TU layout (SPS once) is
// untouched for the P4-1 oracle cells and the legacy single-frame session.
std::uint32_t assembleFrameTu(std::uint8_t* dst, const StreamConfig& cfg, const FrameConfig& frame,
                              const std::uint8_t* tileData, std::uint32_t tileSize) {
    if (dst == nullptr) return 0;
    if (tileSize > 0 && tileData == nullptr) return 0;
    if (!validateStream(cfg) || !validateFrame(frame)) return 0;
    std::uint32_t offset = 0;
    encodeTdAv1(dst + offset);
    offset += 2;  // TD_SIZE (packetization_process.c:300)
    if (frame.frameType == 0) {
        const std::uint32_t spsSize = writeSequenceHeaderObu(dst + offset, cfg);
        if (spsSize == 0) return 0;
        offset += spsSize;
    }
    const std::uint32_t frameSize =
        assembleFrameObu(dst + offset, cfg, frame, tileData, tileSize);
    if (frameSize == 0) return 0;
    return offset + frameSize;
}

}  // namespace bitstream
