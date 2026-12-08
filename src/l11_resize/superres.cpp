// l11_resize - A11F: the resize.c superres decision surface.
// The 1:1 reference is third_party/SVT-AV1
// (commit fd116158a00986d923db8a1fdddd0dbd5fd0e240).

#include <superres.h>

#include <algorithm>
#include <cmath>
#include <cospi_tables.inc>

#include <ac_qlookup.inc>

namespace resize {

namespace {

// round_shift (inv_transforms.h:265-:268), verbatim minus the assert.
// half_btf (inv_transforms.h:270-:291), verbatim minus the
// CONFIG_COEFFICIENT_RANGE_CHECKING assert (dead in this build).

}  // namespace

// 1:1 port of svt_aom_get_denom_idx (resize.c:1444-:1447).
std::uint8_t getDenomIdx(std::uint8_t scale_denom) {
    std::uint8_t denom_idx = (std::uint8_t)(scale_denom - kScaleNumerator);
    return denom_idx;
}

// 1:1 port of coded_to_superres_mi (resize.h:71-73).
std::int32_t codedToSuperresMi(std::int32_t mi_col, std::int32_t denom) {
    return (mi_col * denom + kScaleNumerator / 2) / kScaleNumerator;
}

// 1:1 port of round_shift (inv_transforms.h:265-:268); the assert(bit >= 1)
// is dead under NDEBUG.
std::int32_t roundShift(std::int64_t value, std::int32_t bit) {
    return (std::int32_t)((value + (1ll << (bit - 1))) >> bit);
}

// 1:1 port of half_btf (inv_transforms.h:270-:291); the
// CONFIG_COEFFICIENT_RANGE_CHECKING assert is dead in this build.
std::int32_t halfBtf(std::int32_t w0, std::int32_t in0, std::int32_t w1, std::int32_t in1,
                     std::int32_t bit) {
    std::int64_t result_64 = (std::int64_t)(w0 * in0) + (std::int64_t)(w1 * in1);
    std::int64_t intermediate = result_64 + (1LL << (bit - 1));
    return (std::int32_t)(intermediate >> bit);
}

// 1:1 port of svt_av1_round_shift_array_c (inv_transforms.c:2449-:2464).
void roundShiftArray(std::int32_t* arr, std::int32_t size, std::int32_t bit) {
    if (bit == 0) {
        return;
    }
    if (bit > 0) {
        for (std::int32_t i = 0; i < size; i++) {
            arr[i] = roundShift(arr[i], bit);
        }
    } else {
        for (std::int32_t i = 0; i < size; i++) {
            arr[i] = arr[i] * (1 << (-bit));
        }
    }
}

// cospi_arr (inv_transforms.h:245-:246) restricted to the two bits the 16x4
// DCT-only path consumes: 12 and 13.
const std::int32_t* cospiRow(std::int32_t bit) {
    return bit == 12 ? kCospiBit12 : kCospiBit13;
}

void fdct4(const std::int32_t* input, std::int32_t* output, std::int8_t cos_bit, const std::int8_t* stage_range) {
    (void)stage_range;
    const std::int32_t* cospi;

    std::int32_t *bf0, *bf1;
    std::int32_t step[4];

    // stage 0;

    // stage 1;
    bf1    = output;
    bf1[0] = input[0] + input[3];
    bf1[1] = input[1] + input[2];
    bf1[2] = -input[2] + input[1];
    bf1[3] = -input[3] + input[0];

    // stage 2
    cospi  = cospiRow(cos_bit);
    bf0    = output;
    bf1    = step;
    bf1[0] = halfBtf(cospi[32], bf0[0], cospi[32], bf0[1], cos_bit);
    bf1[1] = halfBtf(-cospi[32], bf0[1], cospi[32], bf0[0], cos_bit);
    bf1[2] = halfBtf(cospi[48], bf0[2], cospi[16], bf0[3], cos_bit);
    bf1[3] = halfBtf(cospi[48], bf0[3], -cospi[16], bf0[2], cos_bit);

    // stage 3
    bf0    = step;
    bf1    = output;
    bf1[0] = bf0[0];
    bf1[1] = bf0[2];
    bf1[2] = bf0[1];
    bf1[3] = bf0[3];
}

// 1:1 port of svt_av1_fdct16_new (transforms.c:268-:420), mechanically
// extracted (see the file header for the rename map).

void fdct16(const std::int32_t* input, std::int32_t* output, std::int8_t cos_bit, const std::int8_t* stage_range) {
    (void)stage_range;
    const std::int32_t* cospi;

    std::int32_t *bf0, *bf1;
    std::int32_t step[16];

    // stage 0;

    // stage 1;
    bf1     = output;
    bf1[0]  = input[0] + input[15];
    bf1[1]  = input[1] + input[14];
    bf1[2]  = input[2] + input[13];
    bf1[3]  = input[3] + input[12];
    bf1[4]  = input[4] + input[11];
    bf1[5]  = input[5] + input[10];
    bf1[6]  = input[6] + input[9];
    bf1[7]  = input[7] + input[8];
    bf1[8]  = -input[8] + input[7];
    bf1[9]  = -input[9] + input[6];
    bf1[10] = -input[10] + input[5];
    bf1[11] = -input[11] + input[4];
    bf1[12] = -input[12] + input[3];
    bf1[13] = -input[13] + input[2];
    bf1[14] = -input[14] + input[1];
    bf1[15] = -input[15] + input[0];

    // stage 2
    cospi   = cospiRow(cos_bit);
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0] + bf0[7];
    bf1[1]  = bf0[1] + bf0[6];
    bf1[2]  = bf0[2] + bf0[5];
    bf1[3]  = bf0[3] + bf0[4];
    bf1[4]  = -bf0[4] + bf0[3];
    bf1[5]  = -bf0[5] + bf0[2];
    bf1[6]  = -bf0[6] + bf0[1];
    bf1[7]  = -bf0[7] + bf0[0];
    bf1[8]  = bf0[8];
    bf1[9]  = bf0[9];
    bf1[10] = halfBtf(-cospi[32], bf0[10], cospi[32], bf0[13], cos_bit);
    bf1[11] = halfBtf(-cospi[32], bf0[11], cospi[32], bf0[12], cos_bit);
    bf1[12] = halfBtf(cospi[32], bf0[12], cospi[32], bf0[11], cos_bit);
    bf1[13] = halfBtf(cospi[32], bf0[13], cospi[32], bf0[10], cos_bit);
    bf1[14] = bf0[14];
    bf1[15] = bf0[15];

    // stage 3
    cospi   = cospiRow(cos_bit);
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0] + bf0[3];
    bf1[1]  = bf0[1] + bf0[2];
    bf1[2]  = -bf0[2] + bf0[1];
    bf1[3]  = -bf0[3] + bf0[0];
    bf1[4]  = bf0[4];
    bf1[5]  = halfBtf(-cospi[32], bf0[5], cospi[32], bf0[6], cos_bit);
    bf1[6]  = halfBtf(cospi[32], bf0[6], cospi[32], bf0[5], cos_bit);
    bf1[7]  = bf0[7];
    bf1[8]  = bf0[8] + bf0[11];
    bf1[9]  = bf0[9] + bf0[10];
    bf1[10] = -bf0[10] + bf0[9];
    bf1[11] = -bf0[11] + bf0[8];
    bf1[12] = -bf0[12] + bf0[15];
    bf1[13] = -bf0[13] + bf0[14];
    bf1[14] = bf0[14] + bf0[13];
    bf1[15] = bf0[15] + bf0[12];

    // stage 4
    cospi   = cospiRow(cos_bit);
    bf0     = output;
    bf1     = step;
    bf1[0]  = halfBtf(cospi[32], bf0[0], cospi[32], bf0[1], cos_bit);
    bf1[1]  = halfBtf(-cospi[32], bf0[1], cospi[32], bf0[0], cos_bit);
    bf1[2]  = halfBtf(cospi[48], bf0[2], cospi[16], bf0[3], cos_bit);
    bf1[3]  = halfBtf(cospi[48], bf0[3], -cospi[16], bf0[2], cos_bit);
    bf1[4]  = bf0[4] + bf0[5];
    bf1[5]  = -bf0[5] + bf0[4];
    bf1[6]  = -bf0[6] + bf0[7];
    bf1[7]  = bf0[7] + bf0[6];
    bf1[8]  = bf0[8];
    bf1[9]  = halfBtf(-cospi[16], bf0[9], cospi[48], bf0[14], cos_bit);
    bf1[10] = halfBtf(-cospi[48], bf0[10], -cospi[16], bf0[13], cos_bit);
    bf1[11] = bf0[11];
    bf1[12] = bf0[12];
    bf1[13] = halfBtf(cospi[48], bf0[13], -cospi[16], bf0[10], cos_bit);
    bf1[14] = halfBtf(cospi[16], bf0[14], cospi[48], bf0[9], cos_bit);
    bf1[15] = bf0[15];

    // stage 5
    cospi   = cospiRow(cos_bit);
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[1];
    bf1[2]  = bf0[2];
    bf1[3]  = bf0[3];
    bf1[4]  = halfBtf(cospi[56], bf0[4], cospi[8], bf0[7], cos_bit);
    bf1[5]  = halfBtf(cospi[24], bf0[5], cospi[40], bf0[6], cos_bit);
    bf1[6]  = halfBtf(cospi[24], bf0[6], -cospi[40], bf0[5], cos_bit);
    bf1[7]  = halfBtf(cospi[56], bf0[7], -cospi[8], bf0[4], cos_bit);
    bf1[8]  = bf0[8] + bf0[9];
    bf1[9]  = -bf0[9] + bf0[8];
    bf1[10] = -bf0[10] + bf0[11];
    bf1[11] = bf0[11] + bf0[10];
    bf1[12] = bf0[12] + bf0[13];
    bf1[13] = -bf0[13] + bf0[12];
    bf1[14] = -bf0[14] + bf0[15];
    bf1[15] = bf0[15] + bf0[14];

    // stage 6
    cospi   = cospiRow(cos_bit);
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[1];
    bf1[2]  = bf0[2];
    bf1[3]  = bf0[3];
    bf1[4]  = bf0[4];
    bf1[5]  = bf0[5];
    bf1[6]  = bf0[6];
    bf1[7]  = bf0[7];
    bf1[8]  = halfBtf(cospi[60], bf0[8], cospi[4], bf0[15], cos_bit);
    bf1[9]  = halfBtf(cospi[28], bf0[9], cospi[36], bf0[14], cos_bit);
    bf1[10] = halfBtf(cospi[44], bf0[10], cospi[20], bf0[13], cos_bit);
    bf1[11] = halfBtf(cospi[12], bf0[11], cospi[52], bf0[12], cos_bit);
    bf1[12] = halfBtf(cospi[12], bf0[12], -cospi[52], bf0[11], cos_bit);
    bf1[13] = halfBtf(cospi[44], bf0[13], -cospi[20], bf0[10], cos_bit);
    bf1[14] = halfBtf(cospi[28], bf0[14], -cospi[36], bf0[9], cos_bit);
    bf1[15] = halfBtf(cospi[60], bf0[15], -cospi[4], bf0[8], cos_bit);

    // stage 7
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[8];
    bf1[2]  = bf0[4];
    bf1[3]  = bf0[12];
    bf1[4]  = bf0[2];
    bf1[5]  = bf0[10];
    bf1[6]  = bf0[6];
    bf1[7]  = bf0[14];
    bf1[8]  = bf0[1];
    bf1[9]  = bf0[9];
    bf1[10] = bf0[5];
    bf1[11] = bf0[13];
    bf1[12] = bf0[3];
    bf1[13] = bf0[11];
    bf1[14] = bf0[7];
    bf1[15] = bf0[15];
}

// 1:1 port of the TX_16X4 + H_DCT specialization of av1_tranform_two_d_core_c
// (transforms.c:2398-:2469) as configured by svt_aom_transform_config
// (:2494-:2510) for (TX_16X4, H_DCT): ud_flip = lr_flip = 0 (set_flip_cfg,
// inv_transforms.h:139-:181), shift = fwd_txfm_shift_ls[TX_16X4] = {2,-1,0}
// (transforms.c:142-:160), cos_bit_col = fwd_cos_bit_col[2][0] = 13 and
// cos_bit_row = fwd_cos_bit_row[2][0] = 13 (transforms.c:19-:22; txw_idx =
// tx_size_wide_log2[TX_16X4] - 2 = 2, txh_idx = tx_size_high_log2[TX_16X4] -
// 2 = 0). H_DCT means DCT along the HORIZONTAL axis only: vtx_tab[H_DCT] =
// IDTX_1D and htx_tab[H_DCT] = DCT_1D (inv_transforms.h:45-:80), so
// txfm_type_col = av1_txfm_type_ls[0][IDTX_1D] = TXFM_TYPE_IDENTITY4 and
// txfm_type_row = av1_txfm_type_ls[2][DCT_1D] = TXFM_TYPE_DCT16. The
// identity4 kernel carries the sqrt2 scaling itself
// (svt_av1_fidentity4_c: output[i] = round_shift(input[i] * new_sqrt2, 12),
// transforms.c:2318-:2326); the two_d_core sqrt2 stage is dead here because
// rect_type = get_rect_tx_log_ratio(16, 4) = 2 (abs != 1). The forward
// kernels void the stage ranges, so they are not materialized. The
// reference uses the output buffer as scratch (temp_in = output, temp_out =
// output + txfm_size_row); the aliasing is preserved.
// (The first draft of this port read H_DCT as DCT_DCT - DCT4 columns at
// cos_bit 13 / DCT16 rows at cos_bit 12 - a misreading shared with the
// port's self-authored oracle; caught and fixed by the independent
// compiled-SVT golden, expected_a11.txt tx164 lines.)
void fwdDct2d16x4(const std::int16_t* input, std::uint32_t input_stride, std::int32_t* output) {
    std::int32_t buf[16 * 4];
    const std::int32_t txfm_size_col = 16;
    const std::int32_t txfm_size_row = 4;
    // shift = {2,-1,0}: -shift[0] = -2, -shift[1] = +1, -shift[2] = 0.

    // Columns: TXFM_TYPE_IDENTITY4 (the sqrt2-scaled identity kernel)
    for (std::int32_t c = 0; c < txfm_size_col; ++c) {
        for (std::int32_t r = 0; r < txfm_size_row; ++r) {
            output[r] = input[r * input_stride + c];
        }
        roundShiftArray(output, txfm_size_row, -2);
        for (std::int32_t i2 = 0; i2 < txfm_size_row; ++i2) {
            output[txfm_size_row + i2] =
                roundShift((std::int64_t)output[i2] * 5793, 12);  // svt_av1_fidentity4_c
        }
        roundShiftArray(output + txfm_size_row, txfm_size_row, 1);
        for (std::int32_t r = 0; r < txfm_size_row; ++r) {
            buf[r * txfm_size_col + c] = output[txfm_size_row + r];
        }
    }

    // Rows: TXFM_TYPE_DCT16 at cos_bit_row 13
    for (std::int32_t r = 0; r < txfm_size_row; ++r) {
        fdct16(buf + r * txfm_size_col, output + r * txfm_size_col, 13, nullptr);
        roundShiftArray(output + r * txfm_size_col, txfm_size_col, 0);
    }
}

// 1:1 port of analyze_hor_freq (resize.c:1165-:1210). The pcs/enhanced_pic
// wall is threaded as scalars; the CONFIG_ENABLE_RESIZE gate is live in the
// pinned non-RTC build (EbConfigMacros.h:237-:239). DECLARE_ALIGNED(64)
// stacks become plain arrays (named deviation).
void analyzeHorFreq(const std::uint8_t* in, std::int32_t width, std::int32_t height,
                    std::int32_t y_stride, double* energy) {
    std::uint64_t freq_energy[16] = {0};

    const std::int32_t w = width;
    const std::int32_t h = height;

    std::int32_t coeff[16 * 4];
    std::int32_t n = 0;

    // All treated as 8-bit input. For 10-bit input, uses high 8 bit (pointed by input_pic->y_buffer)
    std::int16_t src16[16 * 4];
    for (std::int32_t i = 0; i < h - 4; i += 4) {
        for (std::int32_t j = 0; j < w - 16; j += 16) {
            for (std::int32_t ii = 0; ii < 4; ++ii) {
                for (std::int32_t jj = 0; jj < 16; ++jj) {
                    src16[ii * 16 + jj] = in[(i + ii) * y_stride + (j + jj)];
                }
            }
            fwdDct2d16x4(src16, 16, coeff);
            for (std::int32_t k = 1; k < 16; ++k) {
                const std::uint64_t this_energy = ((std::int64_t)coeff[k] * coeff[k]) +
                    ((std::int64_t)coeff[k + 16] * coeff[k + 16]) +
                    ((std::int64_t)coeff[k + 32] * coeff[k + 32]) +
                    ((std::int64_t)coeff[k + 48] * coeff[k + 48]);
                freq_energy[k] += (this_energy + 2) >> 2;  // ROUND_POWER_OF_TWO(x, 2) = (x + 2) >> 2
            }
            n++;
        }
    }

    if (n) {
        for (std::int32_t k = 1; k < 16; ++k) {
            energy[k] = (double)freq_energy[k] / n;
        }
        // Convert to cumulative energy
        for (std::int32_t k = 14; k > 0; --k) {
            energy[k] += energy[k + 1];
        }
    } else {
        for (std::int32_t k = 1; k < 16; ++k) {
            energy[k] = 1e+20;
        }
    }
}

// A11F R3: the SUPERRES_ENERGY_BY_Q2_THRESH / AC defines
// (resize.c:1212-:1215).
constexpr double kSuperresEnergyByQ2ThreshKeyframeSolo = 0.012;
constexpr double kSuperresEnergyByQ2ThreshKeyframe = 0.008;
constexpr double kSuperresEnergyByQ2ThreshArfframe = 0.008;
constexpr double kSuperresEnergyByAcThresh = 0.2;

// SvtAv1FrameUpdateType (EbSvtAv1Enc.h:181-:190).
constexpr std::int32_t kSvtAv1KfUpdate = 0;
constexpr std::int32_t kSvtAv1LfUpdate = 1;
constexpr std::int32_t kSvtAv1GfUpdate = 2;
constexpr std::int32_t kSvtAv1ArfUpdate = 3;

// FrameType (definitions.h:1585-:1590).
constexpr std::int32_t kKeyFrame = 0;

// 1:1 port of svt_aom_get_frame_update_type (resize.c:1261-:1281). The
// pcs->frm_hdr.frame_type / pcs->hierarchical_levels /
// pcs->temporal_layer_index walls are threaded as scalars.
std::int32_t getFrameUpdateType(std::int32_t frame_type, std::int32_t hierarchical_levels,
                                std::int32_t temporal_layer_index) {
    if (frame_type == kKeyFrame) {
        return kSvtAv1KfUpdate;
    }

    if (hierarchical_levels > 0) {
        if (temporal_layer_index == 0) {
            return kSvtAv1ArfUpdate;
        } else if (temporal_layer_index == hierarchical_levels) {
            return kSvtAv1LfUpdate;
        } else {
            return 6;  // SVT_AV1_INTNL_ARF_UPDATE
        }
    } else {
        return kSvtAv1LfUpdate;
    }
}

// 1:1 port of get_energy_by_q2_thresh (resize.c:1218-:1234). frames_to_key
// is threaded from the RATE_CONTROL wall as a scalar. The assert(0)
// fallthrough for non-KF/ARF types is dead under NDEBUG and returns 0 -
// the reference's own behavior.
double getEnergyByQ2Thresh(std::int32_t frames_to_key, std::int32_t frame_update_type) {
    if (frame_update_type == kSvtAv1ArfUpdate) {
        return kSuperresEnergyByQ2ThreshArfframe;
    } else if (frame_update_type == kSvtAv1KfUpdate) {
        if (frames_to_key <= 1) {
            return kSuperresEnergyByQ2ThreshKeyframeSolo;
        } else {
            return kSuperresEnergyByQ2ThreshKeyframe;
        }
    } else {
        assert(0);
    }
    return 0;
}

// 1:1 port of av1_superres_in_recode_allowed (resize.c:1235-:1243). The
// scs->static_config fields are threaded as scalars.
std::int32_t superresInRecodeAllowed(std::uint8_t superres_mode,
                                     std::uint8_t superres_auto_search_type) {
    // Empirically found to not be beneficial for image coding.
    return superres_mode == 4 /* SUPERRES_AUTO */ &&
        superres_auto_search_type != 2 /* SUPERRES_AUTO_SOLO */;
}

// 1:1 port of svt_aom_ac_quant_qtx (inv_transforms.c:3484-:3499) restricted
// to the 8-bit case the pinned build compiles (the 10/12-bit rows are
// #if CONFIG_ENABLE_HIGH_BIT_DEPTH, dead here); the default branch keeps
// the assert-removed -> -1 behavior.
std::int16_t acQuantQtx(std::int32_t qindex, std::int32_t delta, std::int32_t bit_depth) {
    const std::int32_t q_clamped =
        qindex + delta < 0 ? 0 : (qindex + delta > 255 ? 255 : qindex + delta);
    switch (bit_depth) {
    case 8 /* EB_EIGHT_BIT */: return kAcQLookupQtx[q_clamped];
    default: return -1;
    }
}

// 1:1 port of svt_av1_convert_qindex_to_q (rc_process.c:185-:198) restricted
// to the depths the pinned build compiles (HBD dead).
double convertQindexToQ(std::int32_t qindex, std::int32_t bit_depth) {
    switch (bit_depth) {
    case 8: return acQuantQtx(qindex, 0, bit_depth) / 4.0;
    default: return -1.0;
    }
}

// 1:1 port of get_superres_denom_from_qindex_energy (resize.c:1246-:1259).
std::uint8_t getSuperresDenomFromQindexEnergy(std::int32_t qindex, const double* energy,
                                              double threshq, double threshp) {
    const double q = convertQindexToQ(qindex, 8 /* EB_EIGHT_BIT */);
    const double tq = threshq * q * q;
    const double tp = threshp * energy[1];
    const double thresh = tq < tp ? tq : tp;
    std::int32_t k;
    for (k = kScaleNumerator * 2; k > kScaleNumerator; --k) {
        if (energy[k - 1] > thresh) {
            break;
        }
    }
    return (std::uint8_t)(3 * kScaleNumerator - k);
}

// A11F R4: quantizer_to_qindex (md_process.c:20-:23), mechanically
// extracted - byte-identical values.
const std::uint8_t kQuantizerToQindex[64] = {
    0,   4,   8,   12,  16,  20,  24,  28,  32,  36,  40,  44,  48,  52,  56,  60,  64,  68,  72,  76,  80,  84,
    88,  92,  96,  100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144, 148, 152, 156, 160, 164, 168, 172,
    176, 180, 184, 188, 192, 196, 200, 204, 208, 212, 216, 220, 224, 228, 232, 236, 240, 244, 249, 255};

// 1:1 port of lcg_rand16 (random.h:23-:31) - the reference's own static
// INLINE header copy (every includer carries a duplicate); the A13U l14
// twin is a prior port of the same header.
std::uint32_t lcgRand16(std::uint32_t* state) {
    *state = (std::uint32_t)(*state * 1103515245ULL + 12345);
    return (*state / 65536) % 32768;
}

// 1:1 port of frame_is_intra_only (entropy_coding.h:61-:63); the
// pcs->frm_hdr.frame_type field is threaded as a scalar.
std::int32_t frameIsIntraOnly(std::int32_t frame_type) {
    return frame_type == 0 /* KEY_FRAME */ || frame_type == 2 /* INTRA_ONLY_FRAME */;
}

// 1:1 port of get_superres_denom_for_qindex (resize.c:1283-:1322). The
// scs/pcs walls are threaded: pcs carries the enhanced picture +
// frm_hdr/pyramid fields, cfg carries the static_config pair the recode
// nudge reads.
std::uint8_t getSuperresDenomForQindex(const SuperresPcsCarrier* pcs, const SuperresCfgCarrier* cfg,
                                       std::int32_t qindex, std::int32_t sr_kf, std::int32_t sr_arf) {
    // Use superres for Key-frames and Alt-ref frames only.
    const std::int32_t update_type =
        getFrameUpdateType(pcs->frameType, pcs->hierarchicalLevels, pcs->temporalLayerIndex);
    if (update_type != kSvtAv1KfUpdate && update_type != kSvtAv1ArfUpdate) {
        return kScaleNumerator;
    }
    if (update_type == kSvtAv1KfUpdate && !sr_kf) {
        return kScaleNumerator;
    }
    if (update_type == kSvtAv1ArfUpdate && !sr_arf) {
        return kScaleNumerator;
    }

    double energy[16];
    analyzeHorFreq(pcs->enhancedY, pcs->enhancedWidth, pcs->enhancedHeight, pcs->enhancedYStride,
                   energy);

    const double energy_by_q2_thresh = getEnergyByQ2Thresh(2 /* the rc wall: frames_to_key */, update_type);
    std::int32_t denom = getSuperresDenomFromQindexEnergy(qindex, energy, energy_by_q2_thresh,
                                                          kSuperresEnergyByAcThresh);

    if (superresInRecodeAllowed(cfg->superresMode, cfg->superresAutoSearchType)) {
        // Force superres to be tried in the recode loop, as full-res is also
        // going to be tried anyway.
        denom = denom > kScaleNumerator + 1 ? denom : (std::int32_t)kScaleNumerator + 1;
    }
    return (std::uint8_t)denom;
}

// 1:1 port of calc_superres_params (resize.c:1329-:1417). The pcs walls are
// threaded as carriers; the function-local static seed (34567) becomes an
// explicit caller-owned cell (named deviation); the quantizer_to_qindex /
// frame_is_intra_only / lcg_rand16 walls resolve to the landed twins.
void calcSuperresParams(SuperresPcsCarrier* pcs, const SuperresCfgCarrier& cfg,
                        SuperresOutCarrier* spr_params, std::uint32_t* seed) {
    pcs->superresTotalRecodeLoop = 0;
    pcs->superresRecodeLoop = 0;
    spr_params->superresDenom = kScaleNumerator;
    static std::uint32_t defaultSeed = 34567;
    if (seed == nullptr) {
        seed = &defaultSeed;
    }

    const std::uint8_t superres_mode = cfg.superresMode;
    const std::uint8_t cfg_denom = cfg.superresDenom;
    const std::uint8_t cfg_kf_denom = cfg.superresKfDenom;
    const std::uint8_t superres_qthres = kQuantizerToQindex[cfg.superresQthres];
    const std::uint8_t superres_kf_qthres = kQuantizerToQindex[cfg.superresKfQthres];

    // super-res can only be enabled in case allow_intrabc is disabled
    if (pcs->allowIntrabc) {
        return;
    }

    switch (superres_mode) {
    case 0 /* SUPERRES_NONE */:
        spr_params->superresDenom = kScaleNumerator;
        break;
    case 1 /* SUPERRES_FIXED */:
        if (pcs->frameType == 0 /* KEY_FRAME */) {
            spr_params->superresDenom = cfg_kf_denom;
        } else {
            spr_params->superresDenom = cfg_denom;
        }
        break;
    case 2 /* SUPERRES_RANDOM */:
        spr_params->superresDenom = (std::uint8_t)(lcgRand16(seed) % 9 + 8);
        break;
    case 3 /* SUPERRES_QTHRESH */: {
        // Do not use superres when screen content tools are used.
        if (pcs->allowScreenContentTools) {
            break;
        }

        const std::int32_t q = kQuantizerToQindex[pcs->pictureQp];
        const std::int32_t qthresh =
            frameIsIntraOnly(pcs->frameType) ? superres_kf_qthres : superres_qthres;
        if (q <= qthresh) {
            spr_params->superresDenom = kScaleNumerator;
        } else {
            spr_params->superresDenom =
                getSuperresDenomForQindex(pcs, &cfg, q, 1, 1);
        }
        break;
    }
    case 4 /* SUPERRES_AUTO */: {
        const std::int32_t q = kQuantizerToQindex[pcs->pictureQp];

        const std::int32_t sr_search_type = cfg.superresAutoSearchType;
        const std::int32_t qthresh = (sr_search_type == 2 /* SUPERRES_AUTO_SOLO */) ? 128 : 0;
        if (q <= qthresh) {
            spr_params->superresDenom = kScaleNumerator;  // Don't use superres.
        } else {
            if (sr_search_type == 2 /* SUPERRES_AUTO_SOLO */) {
                spr_params->superresDenom = getSuperresDenomForQindex(pcs, &cfg, q, 1, 1);
            } else if (sr_search_type == 1 /* SUPERRES_AUTO_DUAL */) {
                pcs->superresDenomArray[0] = getSuperresDenomForQindex(pcs, &cfg, q, 1, 1);
                if (pcs->superresDenomArray[0] != kScaleNumerator) {
                    pcs->superresDenomArray[1] = kScaleNumerator;
                    spr_params->superresDenom = pcs->superresDenomArray[0];
                    pcs->superresTotalRecodeLoop = 2;
                }
            } else {  // SUPERRES_AUTO_ALL
                const std::int32_t update_type = getFrameUpdateType(
                    pcs->frameType, pcs->hierarchicalLevels, pcs->temporalLayerIndex);
                if (update_type == kSvtAv1KfUpdate || update_type == kSvtAv1ArfUpdate) {
                    for (std::int32_t i = 0; i < (std::int32_t)kNumSrScales + 1; i++) {
                        if (i < (std::int32_t)kScaleNumerator) {
                            pcs->superresDenomArray[i] = (std::uint8_t)(kScaleNumerator + 1 + i);
                        } else {
                            pcs->superresDenomArray[i] = kScaleNumerator;
                        }
                    }
                    spr_params->superresDenom = pcs->superresDenomArray[0];
                    pcs->superresTotalRecodeLoop = kScaleNumerator + 1;
                }
            }
        }
        break;
    }
    default:
        break;
    }
}

// 1:1 port of dimension_is_ok (resize.c:1930-1932): the innermost pure
// predicate of the validate_size_scales chain. The integer left-to-right
// arithmetic is preserved exactly - (resized * SCALE_NUMERATOR) compared
// against (orig * denom) / 2 with truncating division. SCALE_NUMERATOR = 8.
std::int32_t dimensionIsOk(std::int32_t origDim, std::int32_t resizedDim, std::int32_t denom) {
    return (resizedDim * kScaleNumerator >= origDim * denom / 2) ? 1 : 0;
}

// 1:1 port of dimensions_are_ok (resize.c:1936-1940): the width-only check
// that consumes dimension_is_ok. The reference ignores oheight ("Only need to
// check the width, as scaling is horizontal only") via its own (void)oheight;
// the port keeps that faithful ignore.
std::int32_t dimensionsAreOk(std::int32_t owidth, std::int32_t oheight, const SuperresParams& rsz) {
    (void)oheight;
    return dimensionIsOk(owidth, rsz.encodingWidth, rsz.superresDenom);
}

namespace {

// DIVIDE_AND_ROUND (resize.c:29), verbatim: (((x) + ((y) >> 1)) / (y)).
std::int32_t divideAndRound(std::int32_t x, std::int32_t y) {
    return (x + (y >> 1)) / y;
}

}  // namespace

// 1:1 port of validate_size_scales (resize.c:1944-1997). NAMED signature
// deviation: the reference calls calculate_scaled_size_helper (super_res.c:51-
// 70) directly at resize.c:1967-1968, :1974-1975 and :1988-1989; l11 cannot
// link l10_filters (the av1_core-only design at CMakeLists.txt:3), so the
// helper is threaded as the calcScaledSize function parameter (the seam). The
// production caller (svt_aom_init_resize_picture, resize.c:2052) binds
// l10_filters::super_res::calculateScaledSizeHelper. dimensionsAreOk is a
// same-layer l11 call (SR4a-2) and is invoked directly.
std::int32_t validateSizeScales(ResizeMode resizeMode, SuperresMode superresMode,
                                std::int32_t owidth, std::int32_t oheight,
                                SuperresParams* rsz, std::uint8_t* resizeDenom,
                                ScaledSizeHelperFn calcScaledSize) {
    if (dimensionsAreOk(owidth, oheight, *rsz)) {  // Nothing to do.
        return 1;
    }

    // Calculate current resize scale.
    *resizeDenom = (std::uint8_t)std::max(
        divideAndRound(owidth * (std::int32_t)kScaleNumerator, (std::int32_t)rsz->encodingWidth),
        divideAndRound(oheight * (std::int32_t)kScaleNumerator, (std::int32_t)rsz->encodingHeight));

    if (resizeMode != RESIZE_RANDOM && superresMode == SUPERRES_RANDOM) {
        // Alter superres scale as needed to enforce conformity.
        rsz->superresDenom =
            (std::uint8_t)((2 * (std::int32_t)kScaleNumerator * (std::int32_t)kScaleNumerator) / *resizeDenom);
        if (!dimensionsAreOk(owidth, oheight, *rsz)) {
            if (rsz->superresDenom > kScaleNumerator) {
                --rsz->superresDenom;
            }
        }
    } else if (resizeMode == RESIZE_RANDOM && superresMode != SUPERRES_RANDOM) {
        // Alter resize scale as needed to enforce conformity.
        *resizeDenom =
            (std::uint8_t)((2 * (std::int32_t)kScaleNumerator * (std::int32_t)kScaleNumerator) / rsz->superresDenom);
        rsz->encodingWidth = (std::uint16_t)owidth;
        rsz->encodingHeight = (std::uint16_t)oheight;
        calcScaledSize(&rsz->encodingWidth, *resizeDenom);
        calcScaledSize(&rsz->encodingHeight, *resizeDenom);
        if (!dimensionsAreOk(owidth, oheight, *rsz)) {
            if (*resizeDenom > kScaleNumerator) {
                --(*resizeDenom);
                rsz->encodingWidth = (std::uint16_t)owidth;
                rsz->encodingHeight = (std::uint16_t)oheight;
                calcScaledSize(&rsz->encodingWidth, *resizeDenom);
                calcScaledSize(&rsz->encodingHeight, *resizeDenom);
            }
        }
    } else if (resizeMode == RESIZE_RANDOM && superresMode == SUPERRES_RANDOM) {
        // Alter both resize and superres scales as needed to enforce conformity.
        do {
            if (*resizeDenom > rsz->superresDenom) {
                --(*resizeDenom);
            } else {
                --rsz->superresDenom;
            }
            rsz->encodingWidth = (std::uint16_t)owidth;
            rsz->encodingHeight = (std::uint16_t)oheight;
            calcScaledSize(&rsz->encodingWidth, *resizeDenom);
            calcScaledSize(&rsz->encodingHeight, *resizeDenom);
        } while (!dimensionsAreOk(owidth, oheight, *rsz) &&
                 (*resizeDenom > kScaleNumerator || rsz->superresDenom > kScaleNumerator));
    } else {  // We are allowed to alter neither resize scale nor superres scale.
        return 0;
    }
    return dimensionsAreOk(owidth, oheight, *rsz);
}

// 1:1 port of calculate_next_resize_scale (resize.c:1877-1926). The scs/pcs
// walls are threaded as the ResizeScaleCarrier; the function-static seed
// (56789, resize.c:1879) becomes a caller-owned cell with the
// calcSuperresParams nullptr fallback (:532-535). The reference's uint32
// resize_evt denoms narrow to uint8 via explicit casts (the reference
// converts implicitly). Both svt_aom_assert_err defaults (:1918, :1923)
// become plain asserts - the SVT_ERROR print wall is dropped (named
// log-wall deviation, the l18 picmgmt.cpp:694-695 precedent) and the assert
// is dead under NDEBUG, so the default falls through returning the initial
// kScaleNumerator - the reference's own behavior (the getEnergyByQ2Thresh
// precedent at :401-417).
std::uint8_t calculateNextResizeScale(const ResizeScaleCarrier& in, std::uint32_t* seed) {
    static std::uint32_t defaultSeed = 56789;
    if (seed == nullptr) {
        seed = &defaultSeed;
    }

    std::uint8_t newDenom = kScaleNumerator;
    switch (in.resizeMode) {
    case 0 /* RESIZE_NONE */:
        newDenom = kScaleNumerator;
        break;
    case 1 /* RESIZE_FIXED */:
        if (in.frameType == kKeyFrame) {
            newDenom = in.resizeKfDenom;
        } else {
            newDenom = in.resizeDenom;
        }
        break;
    case 2 /* RESIZE_RANDOM */:
        newDenom = (std::uint8_t)(lcgRand16(seed) % 9 + 8);
        break;
    case 3 /* RESIZE_DYNAMIC */:
        newDenom = in.pendingResizeDenom;
        break;
    case 4 /* RESIZE_RANDOM_ACCESS */: {
        switch (in.scaleMode) {
        case 0 /* RESIZE_NONE */:
            newDenom = kScaleNumerator;
            break;
        case 1 /* RESIZE_FIXED */:
            if (in.frameType == kKeyFrame) {
                newDenom = (std::uint8_t)in.scaleKfDenom;
            } else {
                newDenom = (std::uint8_t)in.scaleDenom;
            }
            break;
        case 2 /* RESIZE_RANDOM */:
            newDenom = (std::uint8_t)(lcgRand16(seed) % 9 + 8);
            break;
        default:
            // svt_aom_assert_err(0, "unknown resize random access mode")
            // (:1918) - the print wall is dropped; dead under NDEBUG, the
            // default falls through to the initial numerator.
            assert(0);
        }
        break;
    }
    default:
        // svt_aom_assert_err(0, "unknown resize mode") (:1923) - the print
        // wall is dropped; dead under NDEBUG, the default falls through to
        // the initial numerator.
        assert(0);
    }
    return newDenom;
}

// SR6a: svt_aom_use_scaled_rec_refs_if_needed (resize.c:1822-1834). The
// pcs/ppcs walls thread as the two denom scalars (:1825-1826 reads
// pcs->ppcs->superres_denom / resize_denom); the desc widths thread as
// uint16 scalars (the reference fields are uint16_t, pic_buffer_desc.h:95;
// :1824/:1833 read them); hbd_md is UNUSED in the reference (:1827) -
// threaded + (void) per the l11 convention. The NULL assert (:1829) is a
// plain assert (dead under NDEBUG, the getEnergyByQ2Thresh precedent); the
// trailing width assert (:1833) is dead under NDEBUG and cannot read the
// swapped desc's width through the opaque contract - omitted (named
// deviation).
void useScaledRecRefsIfNeeded(std::uint16_t refPicWidth, std::uint16_t inputPicWidth,
                              std::uint8_t superresDenom, std::uint8_t resizeDenom,
                              void** refPic, ScaledRefSlots downscaledReferencePicture,
                              std::uint8_t hbdMd) {
    (void)hbdMd;
    if (refPicWidth != inputPicWidth) {
        std::uint8_t srDenomIdx = getDenomIdx(superresDenom);
        std::uint8_t rsDenomIdx = getDenomIdx(resizeDenom);
        // resize.c:1829 - plain assert, dead under NDEBUG.
        assert(downscaledReferencePicture[srDenomIdx][rsDenomIdx] != nullptr);
        // resize.c:1830.
        *refPic = downscaledReferencePicture[srDenomIdx][rsDenomIdx];
    }
    // resize.c:1833 trailing width assert: omitted (named deviation).
}

// SR6a: svt_aom_use_scaled_source_refs_if_needed (resize.c:1841-1856). The
// trio swap (:1851-1853) from the three caller-owned EbPaReferenceObject
// arrays (reference_object.h:78-80); the NULL assert checks the padded slot
// only (:1849) - the reference does not assert the quarter/sixteenth slots
// either (faithful). No hbd_md parameter (the reference has none here). The
// trailing width assert (:1855) is omitted, same named deviation.
void useScaledSourceRefsIfNeeded(std::uint16_t refPicWidth, std::uint16_t inputPicWidth,
                                 std::uint8_t superresDenom, std::uint8_t resizeDenom,
                                 void** refPic, void** quarterRefPic, void** sixteenthRefPic,
                                 ScaledRefSlots downscaledInputPaddedPicture,
                                 ScaledRefSlots downscaledQuarterDownsampledPicture,
                                 ScaledRefSlots downscaledSixteenthDownsampledPicture) {
    if (refPicWidth != inputPicWidth) {
        std::uint8_t srDenomIdx = getDenomIdx(superresDenom);
        std::uint8_t rsDenomIdx = getDenomIdx(resizeDenom);
        // resize.c:1849 - plain assert, dead under NDEBUG, padded slot only.
        assert(downscaledInputPaddedPicture[srDenomIdx][rsDenomIdx] != nullptr);
        // resize.c:1851-1853.
        *refPic = downscaledInputPaddedPicture[srDenomIdx][rsDenomIdx];
        *quarterRefPic = downscaledQuarterDownsampledPicture[srDenomIdx][rsDenomIdx];
        *sixteenthRefPic = downscaledSixteenthDownsampledPicture[srDenomIdx][rsDenomIdx];
    }
    // resize.c:1855 trailing width assert: omitted (named deviation).
}

} // namespace resize
