#pragma once

#include <cstdint>
#include <string>

namespace transforms {

std::int32_t cospi13(int index);

std::int32_t sinpi13(int index);

std::int32_t halfBtf(std::int32_t w0, std::int32_t in0, std::int32_t w1, std::int32_t in1, int bit);

std::int32_t roundShift(std::int64_t value, int bit);

void fdct4(const std::int32_t input[4], std::int32_t output[4]);

// TX1: the same kernel with the reference's cos_bit parameter (12 at the
// TX_4X16 row pass per fwd_cos_bit_row[0][2])
void fdct4B(const std::int32_t input[4], std::int32_t output[4], int cosBit);

void fadst4(const std::int32_t input[4], std::int32_t output[4]);

// TX1: the same kernel with the reference's cos_bit parameter (12 at the
// TX_4X16 ADST row pass per fwd_cos_bit_row[0][2]); sinpi row follows the bit
void fadst4B(const std::int32_t input[4], std::int32_t output[4], int cosBit);

void fdct8(const std::int32_t input[8], std::int32_t output[8]);

// TX1: the same kernel with the reference's cos_bit parameter (12 at the
// TX_8X32 row pass per fwd_cos_bit_row[1][3])
void fdct8B(const std::int32_t input[8], std::int32_t output[8], int cosBit);

void fadst8(const std::int32_t input[8], std::int32_t output[8]);

// TX1: the same kernel with the reference's cos_bit parameter (12 at the
// TX_8X32 ADST row pass per fwd_cos_bit_row[1][3])
void fadst8B(const std::int32_t input[8], std::int32_t output[8], int cosBit);

// W21/S2: the N2 PF-shape 1D kernels at 4x4/8x8 (transforms.c:4379-4609).
// The N2 kernels are structurally distinct from the base kernels (measured:
// fdct64 vs fdct64_N2 differ on 410 of 766 lines), ported 1:1 with the
// reference's own (cos_bit, stage_range) parameters; stage_range is (void)'d
// everywhere except the fidentity4 assert (kept 1:1). The N2 dispatch/core/
// wrappers (S6/S7) route through these.
void fidentity4N2(const std::int32_t* input, std::int32_t* output, int cosBit,
                  const std::int8_t* stageRange);
void fadst4N2(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
void fdct4N2(const std::int32_t* input, std::int32_t* output, int cosBit,
             const std::int8_t* stageRange);
void fidentity8N2(const std::int32_t* input, std::int32_t* output, int cosBit,
                  const std::int8_t* stageRange);
void fadst8N2(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
void fdct8N2(const std::int32_t* input, std::int32_t* output, int cosBit,
             const std::int8_t* stageRange);
// W21/S3: the N2 1D kernels at 16x16 (transforms.c:4059-4377); same shape
// and parameters as the S2 family. The reference fadst16_new_N2 indexes
// cospi_arr (not sinpi) - the N2 ADST factorization is its own.
void fidentity16N2(const std::int32_t* input, std::int32_t* output, int cosBit,
                   const std::int8_t* stageRange);
void fadst16N2(const std::int32_t* input, std::int32_t* output, int cosBit,
               const std::int8_t* stageRange);
void fdct16N2(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
// W21/S4: the N2 1D kernels at 32x32 (transforms.c:4610-4903); same shape and
// parameters. fidentity32_N2 is input*4 (NOT the sqrt2 form of the 4/16-wide
// identities), carried 1:1.
void fidentity32N2(const std::int32_t* input, std::int32_t* output, int cosBit,
                   const std::int8_t* stageRange);
void fdct32N2(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
// W21/S5: the N2 1D kernels at 64x64 (transforms.c:4912-5592); same shape and
// parameters. fidentity64_N2 is the sqrt2 form input*4*5793 >> 12 over the
// first 32 slots (the reference declares it static there; public here like
// the rest of the family).
void fidentity64N2(const std::int32_t* input, std::int32_t* output, int cosBit,
                   const std::int8_t* stageRange);
void fdct64N2(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);

// W21/S8: the N4 1D kernels at 4x4/8x8 (transforms.c:5860-6053). The 4-wide
// pair produces ONE output, the 8-wide pair TWO (the reference runs them
// output-as-scratch through the pointer swaps; the caller's output buffer
// must hold the full width). fidentity4_N4 is the sqrt2 form with the
// reference's stage-range assert; fidentity8_N4 is input*2 over the first
// two slots.
void fdct4N4(const std::int32_t* input, std::int32_t* output, int cosBit,
             const std::int8_t* stageRange);
void fadst4N4(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
void fidentity4N4(const std::int32_t* input, std::int32_t* output, int cosBit,
                  const std::int8_t* stageRange);
void fdct8N4(const std::int32_t* input, std::int32_t* output, int cosBit,
             const std::int8_t* stageRange);
void fadst8N4(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
void fidentity8N4(const std::int32_t* input, std::int32_t* output, int cosBit,
                  const std::int8_t* stageRange);
// W21/S9: the N4 1D kernels at 16x16 (transforms.c:6054-6330). The pair
// produces FOUR outputs (output-as-scratch through the pointer swaps;
// fadst16_N4 indexes cospi, NOT sinpi). fidentity16_N4 is the sqrt2 form
// round_shift(in*2*5793,12) over four slots with the reference's assert.
void fdct16N4(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
void fadst16N4(const std::int32_t* input, std::int32_t* output, int cosBit,
               const std::int8_t* stageRange);
void fidentity16N4(const std::int32_t* input, std::int32_t* output, int cosBit,
                   const std::int8_t* stageRange);
// W21/S10: the N4 1D kernels at 32x32 (transforms.c:6331-6587). The pair
// produces EIGHT outputs (output-as-scratch through the pointer swaps; the
// reference carries no assert(output != input) here). fidentity32_N4 is
// input*4 over eight slots (NOT the sqrt2 form, no assert) - carried 1:1.
void fdct32N4(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
void fidentity32N4(const std::int32_t* input, std::int32_t* output, int cosBit,
                   const std::int8_t* stageRange);
// W21/S11: the N4 1D kernels at 64x64 (transforms.c:6588-7189). The pair
// produces SIXTEEN outputs (output-as-scratch through the pointer swaps).
// fidentity64_N4 is the sqrt2 form round_shift(in*4*5793,12) over sixteen
// slots with the reference's assert; the reference declares it static there,
// public here like the rest of the family (the S5 named deviation).
void fdct64N4(const std::int32_t* input, std::int32_t* output, int cosBit,
              const std::int8_t* stageRange);
void fidentity64N4(const std::int32_t* input, std::int32_t* output, int cosBit,
                   const std::int8_t* stageRange);

// svt_av1_fdct16_new (transforms.c:268), cos_bit = 13
void fdct16(const std::int32_t input[16], std::int32_t output[16]);

// TX1: the cos_bit-parameterized form the cfg machinery dispatches through
void fdct16B(const std::int32_t input[16], std::int32_t output[16], int cosBit);

// svt_av1_fadst16_new (transforms.c:1714), cos_bit = 13
void fadst16(const std::int32_t input[16], std::int32_t output[16]);

// TX1: the cos_bit-parameterized form the cfg machinery dispatches through
void fadst16B(const std::int32_t input[16], std::int32_t output[16], int cosBit);

// svt_av1_fdct32_new (transforms.c:422), cos_bit = 12 (fwd_cos_bit[3][3])
void fdct32(const std::int32_t input[32], std::int32_t output[32]);

// TX1: the same kernel with the reference's cos_bit parameter (13 at the
// TX_32X16 row pass, 11 at the TX_32X64 / TX_64X32 row passes)
void fdct32B(const std::int32_t input[32], std::int32_t output[32], int cosBit);

// static av1_fadst32_new (transforms.c:1908), cos_bit = 12
void fadst32(const std::int32_t input[32], std::int32_t output[32]);

// TX1: the same kernel with the reference's cos_bit parameter (13 at the
// TX_32X16 ADST row pass, 11 at the TX_32X64 / TX_64X32 ADST row passes)
void fadst32B(const std::int32_t input[32], std::int32_t output[32], int cosBit);

// svt_av1_idct32_new (inv_transforms.c:378), cos_bit = 12; stage_range
// consumed at the butterfly stages per the C3-style audit (L3 slice)
void idct32(const std::int32_t input[32], std::int32_t output[32]);

// static av1_iadst32_new (inv_transforms.c:1132), cos_bit = 12
void iadst32(const std::int32_t input[32], std::int32_t output[32]);

// svt_av1_fdct64_new (transforms.c:762), cos_bit = 13 (fwd_cos_bit_col[4][4]);
// verbatim body (pointer-swap structure preserved). B variant takes cos_bit
// (TX_64X64 row pass uses 10 per fwd_cos_bit_row[4][4])
void fdct64(const std::int32_t input[64], std::int32_t output[64]);
void fdct64B(const std::int32_t input[64], std::int32_t output[64], int cosBit);

// svt_av1_idct64_new (inv_transforms.c:1567), cos_bit = 12; clamp stages per
// the source audit; DCT-only (no ADST at 64x64, inv_transforms.h:196)
void idct64(const std::int32_t input[64], std::int32_t output[64]);

void idct4(const std::int32_t input[4], std::int32_t output[4]);

void iadst4(const std::int32_t input[4], std::int32_t output[4]);

void idct8(const std::int32_t input[8], std::int32_t output[8]);

void iadst8(const std::int32_t input[8], std::int32_t output[8]);

// svt_av1_idct16_new (inv_transforms.c:215), cos_bit = 12 (INV_COS_BIT);
// stage_range consumed at stages 3-7 only (clamp_value on the butterfly
// adds), shim {16,...} proven by gen_inv_range_16x16_dct
void idct16(const std::int32_t input[16], std::int32_t output[16]);

// svt_av1_iadst16_new (inv_transforms.c:927), cos_bit = 12; stage_range
// consumed at stages 3/5/7; no all-zero early-out at 16
void iadst16(const std::int32_t input[16], std::int32_t output[16]);

// TXH1: the stage-range-parameterized forms of the landed inverse 1D kernels
// (the reference's own signature: svt_av1_idct16_new(input, output, cos_bit,
// stage_range)). The landed 2-arg forms above are the {16,...} bd-8 overloads
// (gen_inv_stage_range at bd=8 writes 16 into every stage); the Hb forms
// consume the bd-dependent opt arrays (row 18 at bd 10 / 20 at bd 12, col 16
// at bd 10 / 18 at bd 12). The bodies are the landed verbatim bodies.
void idct4Hb(const std::int32_t input[4], std::int32_t output[4], const std::int8_t* stageRange);
void iadst4Hb(const std::int32_t input[4], std::int32_t output[4], const std::int8_t* stageRange);
void idct8Hb(const std::int32_t input[8], std::int32_t output[8], const std::int8_t* stageRange);
void iadst8Hb(const std::int32_t input[8], std::int32_t output[8], const std::int8_t* stageRange);
void idct16Hb(const std::int32_t input[16], std::int32_t output[16], const std::int8_t* stageRange);
void iadst16Hb(const std::int32_t input[16], std::int32_t output[16], const std::int8_t* stageRange);
void idct32Hb(const std::int32_t input[32], std::int32_t output[32], const std::int8_t* stageRange);
void iadst32Hb(const std::int32_t input[32], std::int32_t output[32], const std::int8_t* stageRange);
void idct64Hb(const std::int32_t input[64], std::int32_t output[64], const std::int8_t* stageRange);

// TXH1: the identity kernels take a stage_range pointer for signature
// uniformity with the Hb 1D table and ignore it (the reference iidentity*_c
// carry the parameter without consuming it)
void invIdentity4Hb(const std::int32_t input[4], std::int32_t output[4], const std::int8_t* stageRange);
void invIdentity8Hb(const std::int32_t input[8], std::int32_t output[8], const std::int8_t* stageRange);
void invIdentity16Hb(const std::int32_t input[16], std::int32_t output[16], const std::int8_t* stageRange);
void invIdentity32Hb(const std::int32_t input[32], std::int32_t output[32], const std::int8_t* stageRange);
void invIdentity64Hb(const std::int32_t input[64], std::int32_t output[64], const std::int8_t* stageRange);

// TX2: the full TxType list, verbatim order of definitions.h:1031-1047 (the
// landed four are the first four; the enum values are the reference's, so
// vtx_tab/htx_tab and the ext-tx tables index correctly)
enum class TxType {
    DCT_DCT,
    ADST_DCT,
    DCT_ADST,
    ADST_ADST,
    FLIPADST_DCT,
    DCT_FLIPADST,
    FLIPADST_FLIPADST,
    ADST_FLIPADST,
    FLIPADST_ADST,
    IDTX,
    V_DCT,
    H_DCT,
    V_ADST,
    H_ADST,
    V_FLIPADST,
    H_FLIPADST,
};

// The square-up transform size class, i.e. the range of txsize_sqr_up_map
// (definitions.h). l3 is a per-size layer with no TxSize enum, so the LUT
// takes the square-up class directly rather than a TxSize; the gate
// comparisons below are SVT's own, in the same order.
enum class TxSizeSqUp {
    TX_4X4,
    TX_8X8,
    TX_16X16,
    TX_32X32,
    TX_64X64,
};

// TX1: the full TxSize shape list, verbatim order of definitions.h:955-974
// (the fwd_txfm_shift_ls / inv_txfm_shift_ls indexing order)
enum class TxSize {
    TX_4X4,
    TX_8X8,
    TX_16X16,
    TX_32X32,
    TX_64X64,
    TX_4X8,
    TX_8X4,
    TX_8X16,
    TX_16X8,
    TX_16X32,
    TX_32X16,
    TX_32X64,
    TX_64X32,
    TX_4X16,
    TX_16X4,
    TX_8X32,
    TX_32X8,
    TX_16X64,
    TX_64X16,
};

// tx_size_wide / tx_size_high (common_utils.c:116-122)
int txSizeWide(TxSize size);
int txSizeHigh(TxSize size);

// get_rect_tx_log_ratio (inv_transforms.h:293-315)
int rectTxLogRatio(int col, int row);

// TX1: TxfmType (inv_transforms.h:84-101), the 1D kernel classes the cfg
// tables name. IDENTITY* and the ADST-at-64 entry are carried for table
// fidelity; our TxType scope can only reach DCT* and ADST4..ADST32.
enum class TxfmTypeLs {
    DCT4,
    DCT8,
    DCT16,
    DCT32,
    DCT64,
    ADST4,
    ADST8,
    ADST16,
    ADST32,
    IDENTITY4,
    IDENTITY8,
    IDENTITY16,
    IDENTITY32,
    IDENTITY64,
    INVALID,
};

// TX1: Txfm2dFlipCfg (inv_transforms.h:103-116). stageRangeCol/Row hold the
// NON-SCALE ranges (set_fwd_txfm_non_scale_range, transforms.c:2471-2492);
// the cores compute the final bd-8 ranges locally.
struct Txfm2dFlipCfg {
    TxSize txSize;
    int udFlip;
    int lrFlip;
    const std::int8_t* shift;
    std::int8_t cosBitCol;
    std::int8_t cosBitRow;
    std::int8_t stageRangeCol[12];
    std::int8_t stageRangeRow[12];
    TxfmTypeLs txfmTypeCol;
    TxfmTypeLs txfmTypeRow;
    int stageNumCol;
    int stageNumRow;
};

// W21/S6: svt_av1_gen_fwd_stage_range (transforms.c:148-160). NOT landed on
// the lbd side (the TX1 fwd core skipped it; the hbd twin genFwdStageRangeHb
// is a different function), so it is duplicated here per Ruling 3. Converts
// the cfg's non-scale ranges + the fwd shift + bd into the final stage-range
// arrays the N2 1D kernels take.
void genFwdStageRange(std::int8_t* stageRangeCol, std::int8_t* stageRangeRow,
                      const Txfm2dFlipCfg& cfg, int bd);

// W21/S6: av1_tranform_two_d_core_N2_c (transforms.c:5629-5706) - the N2
// (PF-shape) 2D core. Named deviations: the reference's uint8_t bit_depth /
// Txfm2dFlipCfg* boundary collapses to int bitDepth / const Txfm2dFlipCfg&
// (the landed fwdTxfm2dCore convention); the reference's output-as-scratch
// becomes local temps with the stale half zero-initialized (the landed TX1
// core convention; the scratch is invisible - the stale values land in the
// unread buf region either way).
void fwdTxfm2dCoreN2(const std::int16_t* input, std::uint32_t stride, std::int32_t* output,
                     const Txfm2dFlipCfg& cfg, std::int32_t* buf, int bitDepth);

// W21/S12: av1_tranform_two_d_core_N4_c (transforms.c:7226-7302) - the N4
// 2D core. The N4 1D kernels write n/4 outputs, so the post-column shift
// covers row/4, the row loop runs row/4 passes, and the trailing loop zeroes
// outside the top-left (col/4)x(row/4) quadrant. The boundary collapses and
// the local-temp scratch deviation are the S6 named ones.
void fwdTxfm2dCoreN4(const std::int16_t* input, std::uint32_t stride, std::int32_t* output,
                     const Txfm2dFlipCfg& cfg, std::int32_t* buf, int bitDepth);

// W21/S7: the 19 N2 wrappers (transforms.c:5708-5859). Each is the reference's
// three-statement shape: local intermediate buffer + fwdTransformConfig +
// fwdTxfm2dCoreN2. Named deviation: the reference's uint8_t bit_depth /
// non-const int16_t* boundary collapses to int bitDepth / const input (the
// landed fwdTxfm2d convention); the square wrappers keep the reference's
// svt_aom_transform_two_d_*_N2_c names under the fwdTxfm2d prefix.
void fwdTxfm2d4x4N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d8x8N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x16N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d32x32N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d64x64N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d64x32N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d32x64N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d64x16N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x64N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d32x16N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x32N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d32x8N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d8x32N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x8N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d8x16N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x4N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d4x16N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d8x4N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d4x8N2(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);

// W21/S13: the 19 N4 wrappers (transforms.c:7304-7454). Same three-statement
// shape as the N2 wrappers, routing through fwdTransformConfig +
// fwdTxfm2dCoreN4; the boundary collapses are the S7 named deviations.
void fwdTxfm2d4x4N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d8x8N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x16N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d32x32N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d64x64N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d64x32N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d32x64N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d64x16N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x64N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d32x16N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x32N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d32x8N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d8x32N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x8N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d8x16N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d16x4N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d4x16N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d8x4N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);
void fwdTxfm2d4x8N4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type, int bitDepth);

// TX2: svt_av1_fidentity4_c (transforms.c:2318-2325): round_shift(in*5793,12)
void fwdIdentity4(const std::int32_t input[4], std::int32_t output[4], int cosBit);

// TX2: svt_av1_fidentity8_c (transforms.c:2327-2333): in*2
void fwdIdentity8(const std::int32_t input[8], std::int32_t output[8], int cosBit);

// TX2: svt_av1_fidentity16_c (transforms.c:2335-2342): round_shift(in*2*5793,12)
void fwdIdentity16(const std::int32_t input[16], std::int32_t output[16], int cosBit);

// TX2: svt_av1_fidentity32_c (transforms.c:2344-2350): in*4
void fwdIdentity32(const std::int32_t input[32], std::int32_t output[32], int cosBit);

// TX2: av1_fidentity64_c (transforms.c:2352-2359): round_shift(in*4*5793,12)
void fwdIdentity64(const std::int32_t input[64], std::int32_t output[64], int cosBit);

// TX2: svt_av1_iidentity4_c (inv_transforms.c:2346-2355): round_shift(5793*in,12)
void invIdentity4(const std::int32_t input[4], std::int32_t output[4], int cosBit);

// TX2: svt_av1_iidentity8_c (inv_transforms.c:2357-2363): in*2
void invIdentity8(const std::int32_t input[8], std::int32_t output[8], int cosBit);

// TX2: svt_av1_iidentity16_c (inv_transforms.c:2365-2372): round_shift(5793*2*in,12)
void invIdentity16(const std::int32_t input[16], std::int32_t output[16], int cosBit);

// TX2: svt_av1_iidentity32_c (inv_transforms.c:2374-2380): in*4
void invIdentity32(const std::int32_t input[32], std::int32_t output[32], int cosBit);

// TX2: av1_iidentity64_c (inv_transforms.c:2382-2389): round_shift(5793*4*in,12)
void invIdentity64(const std::int32_t input[64], std::int32_t output[64], int cosBit);

// TX1: svt_aom_transform_config (transforms.c:2494-2510)
void fwdTransformConfig(TxType type, TxSize size, Txfm2dFlipCfg& cfg);

// TX1: svt_av1_get_inv_txfm_cfg (inv_transforms.c:2470-2494)
void invTransformConfig(TxType type, TxSize size, Txfm2dFlipCfg& cfg);

// TX1: inv_txfm2d_add_c (inv_transforms.c:2496-2579); txfmBuf is the
// caller-provided w*h + 2*max(w,h) scratch
void invTxfm2dAddCore(const std::int32_t* input, std::uint8_t* dst, std::uint32_t stride,
                      const Txfm2dFlipCfg& cfg, std::int32_t* txfmBuf);

// TX1: svt_av1_inv_txfm2d_add_4x8_c (inv_transforms.c:2630-2635)
void invTxfm2dAdd4x8(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_8x4_c (inv_transforms.c:2637-2642)
void invTxfm2dAdd8x4(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_8x16_c (inv_transforms.c:2644-2650)
void invTxfm2dAdd8x16(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_16x8_c (inv_transforms.c:2652-2658)
void invTxfm2dAdd16x8(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_16x32_c (inv_transforms.c:2660-2666)
void invTxfm2dAdd16x32(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_32x16_c (inv_transforms.c:2668-2674)
void invTxfm2dAdd32x16(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_4x16_c (inv_transforms.c:2736-2742)
void invTxfm2dAdd4x16(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_16x4_c (inv_transforms.c:2743-2749)
void invTxfm2dAdd16x4(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_8x32_c (inv_transforms.c:2750-2756)
void invTxfm2dAdd8x32(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_32x8_c (inv_transforms.c:2758-2764)
void invTxfm2dAdd32x8(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_64x32_c (inv_transforms.c:2676-2690); coeffs is
// the COMPACTED 32x32 block (max_eob 1024, inv_transforms.h:129-137)
void invTxfm2dAdd64x32(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_32x64_c (inv_transforms.c:2692-2704); coeffs is
// the COMPACTED 32x32 block (max_eob 1024)
void invTxfm2dAdd32x64(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_16x64_c (inv_transforms.c:2706-2718); coeffs is
// the COMPACTED 16x32 block (max_eob 512)
void invTxfm2dAdd16x64(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: svt_av1_inv_txfm2d_add_64x16_c (inv_transforms.c:2720-2734); coeffs is
// the COMPACTED 32x16 block (max_eob 512)
void invTxfm2dAdd64x16(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// TX1: the dispatch admissible-set predicates: fwd mirrors the dispatch
// asserts of av1_estimate_transform_default, inv mirrors the type table plus
// the square-wrapper asserts
bool fwdTxfmSupported(TxSize size, TxType type);
bool invTxfmSupported(TxSize size, TxType type);

// TX1: the dispatch switches, av1_estimate_transform_default
// (transforms.c:3185-3360) and highbd_inv_txfm_add (inv_transforms.c:3167-3236)
void fwdTxfm2d(TxSize size, const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);
void invTxfm2dAdd(TxSize size, const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// A1R slice 2: the energy/repack helpers of av1_estimate_transform_default.
// energy_computation (transforms.c:2512-2523) is file-local static in the
// reference; exported here for testability (the CDEF1 cdefSign precedent).
// The handle_transform family (:2525-:2539, :2604-:2614, :2627-:2631,
// :2643-:2653, :2666-:2670) computes three_quad_energy over the non-DC
// quadrants and compacts the non-zero coeffs into the first 32 columns; the
// N2_N4 variants (:2672-2698) stay parked with the N2/N4 PF-shape family.
std::uint64_t energyComputation(std::int32_t* coeff, std::uint32_t coeffStride,
                                std::uint32_t areaWidth, std::uint32_t areaHeight);
std::uint64_t handleTransform64x64(std::int32_t* output);
std::uint64_t handleTransform64x32(std::int32_t* output);
std::uint64_t handleTransform32x64(std::int32_t* output);
std::uint64_t handleTransform64x16(std::int32_t* output);
std::uint64_t handleTransform16x64(std::int32_t* output);

// W21/S1: svt_handle_transform{16x64,32x64,64x16,64x32,64x64}_N2_N4_c
// (transforms.c:2672-2708). The N2/N4 PF-shape repack family: 16x64/32x64
// are the reference's no-ops ((void)output + return 0); 64x16 repacks rows
// 1..15 of the 64-wide buffer into the 32-wide prefix; 64x32/64x64 repack
// rows 1..31. All return 0 (the energy lives in the caller's quad sum).
std::uint64_t handleTransform16x64N2N4(std::int32_t* output);
std::uint64_t handleTransform32x64N2N4(std::int32_t* output);
std::uint64_t handleTransform64x16N2N4(std::int32_t* output);
std::uint64_t handleTransform64x32N2N4(std::int32_t* output);
std::uint64_t handleTransform64x64N2N4(std::int32_t* output);

// W21/S14: the est drivers (transforms.c:2800-3173, 292 nb measured):
// av1_estimate_transform_N2 (:2800-2955, reference-guarded with
// #if CONFIG_ENABLE_TX_PF_N2 - EbConfigMacros.h:241-243 default 1, the
// MINIMAL_BUILD block :106-108 sets 0; the port lands it unguarded, matching
// the default build), av1_estimate_transform_N4 (:2958-3147, the
// CONFIG_ENABLE_NON_DCT_LARGE_TX arms - :245-247 default 1 - carried as live
// code) and av1_estimate_transform_ONLY_DC (:3149-3172). The reference's rtcd
// non-_c calls route to the landed _c wrappers (the landed rtcd convention);
// the reference's static linkage becomes public (the S5 named deviation, for
// testability); uint32_t bit_depth / PlaneType component_type collapse to
// int bitDepth / int componentType (the reference voids component_type;
// PlaneType is definitions.h:685, an l7 enum l3 does not carry).
// EbErrorType mirror (API/EbSvtAv1.h:122-141; the l10_filters
// cdef_driver.h:668-676 precedent): the est drivers always return
// EB_ErrorNone.
enum EbErrorType {
    EB_ErrorNone = 0,
};

EbErrorType estimateTransformN2(const std::int16_t* residual, std::uint32_t residualStride,
                                std::int32_t* coeff, std::uint32_t coeffStride, TxSize size,
                                std::uint64_t* threeQuadEnergy, int bitDepth, TxType type,
                                int componentType);
EbErrorType estimateTransformN4(const std::int16_t* residual, std::uint32_t residualStride,
                                std::int32_t* coeff, std::uint32_t coeffStride, TxSize size,
                                std::uint64_t* threeQuadEnergy, int bitDepth, TxType type,
                                int componentType);
EbErrorType estimateTransformOnlyDc(const std::int16_t* residual, std::uint32_t residualStride,
                                    std::int32_t* coeff, std::uint32_t coeffStride, TxSize size,
                                    std::uint64_t* threeQuadEnergy, int bitDepth, TxType type,
                                    int componentType);
EbErrorType estimateTransformDefault(const std::int16_t* residual, std::uint32_t residualStride,
                                     std::int32_t* coeff, std::uint32_t coeffStride, TxSize size,
                                     std::uint64_t* threeQuadEnergy, int bitDepth, TxType type,
                                     int componentType);

// TX1: av1_tranform_two_d_core_c (transforms.c:2398-2469); `buf` is the
// caller-provided w*h intermediate (the facade's intermediate_transform_buffer)
void fwdTxfm2dCore(const std::int16_t* input, std::uint32_t stride, std::int32_t* output,
                   const Txfm2dFlipCfg& cfg, std::int32_t* buf);

// TX1: svt_av1_fwd_txfm2d_4x8_c (transforms.c:2790-2797)
void fwdTxfm2d4x8(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_8x4_c (transforms.c:2781-2788)
void fwdTxfm2d8x4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_8x16_c (transforms.c:2736-2743)
void fwdTxfm2d8x16(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_16x8_c (transforms.c:2727-2734)
void fwdTxfm2d16x8(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_16x32_c (transforms.c:2718-2725)
void fwdTxfm2d16x32(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_32x16_c (transforms.c:2709-2716)
void fwdTxfm2d32x16(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_32x64_c (transforms.c:2616-2625)
void fwdTxfm2d32x64(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_64x32_c (transforms.c:2594-2602)
void fwdTxfm2d64x32(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_4x16_c (transforms.c:2772-2779)
void fwdTxfm2d4x16(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_16x4_c (transforms.c:2763-2770)
void fwdTxfm2d16x4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_8x32_c (transforms.c:2754-2761)
void fwdTxfm2d8x32(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_32x8_c (transforms.c:2745-2752)
void fwdTxfm2d32x8(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_16x64_c (transforms.c:2655-2664)
void fwdTxfm2d16x64(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// TX1: svt_av1_fwd_txfm2d_64x16_c (transforms.c:2633-2641)
void fwdTxfm2d64x16(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// svt_aom_get_intra_uv_tx_type (mode_decision.c:2985-2997). `mode` is the
// ALREADY-FOLDED luma-space intra mode (0..12): the reference folds internally
// via get_uv_mode, but l3 must not depend on l4, so the caller folds with
// intra::uv2y (the port's 1:1 copy of get_uv_mode, common_utils.h:130-133).
// That fold is the one place the SVT shape is bent; it is a pure table lookup
// with an identical value. `reduced_tx_set` is 1 (the ratified config, entropy.cpp
// writeTxType) and `is_inter` is 0, so get_ext_tx_set_type can only return
// DCTONLY or DTT4_IDTX.
TxType intraUvTxType(int mode, TxSizeSqUp sqrUp);

void fwdTxfm2d4x4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

void fwdTxfm2d8x8(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// av1_tranform_two_d_core_c at TX_16X16: fwd_shift_16x16 = {2,-2,0}
// (transforms.c:124), cos_bit col 13 / row 12 (fwd_cos_bit_col/row[2][2],
// transforms.c:19-22)
void fwdTxfm2d16x16(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// av1_tranform_two_d_core_c at TX_32X32: fwd_shift_32x32 = {2,-4,0}
// (transforms.c:125), cos_bit col 12 / row 12 (fwd_cos_bit_col/row[3][3],
// transforms.c:19-22)
void fwdTxfm2d32x32(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// av1_tranform_two_d_core_c at TX_64X64: fwd_shift_64x64 = {0,-2,-2}
// (transforms.c:126), cos_bit col 13 / row 10 (fwd_cos_bit_col/row[4][4],
// transforms.c:19-22). DCT-ONLY at 64x64 (no ADST exists in this tree,
// inv_transforms.h:196) - type must be DCT_DCT.
void fwdTxfm2d64x64(const std::int16_t* input, std::int32_t* output, std::uint32_t stride, TxType type);

// svt_av1_inv_txfm2d_add_64x64_c / inv_txfm2d_add_c, TX_64X64:
// inv_shift_64x64 = {-2,-4} (inv_transforms.c:22), cos_bit 12/12, rows then
// columns with clamps 16/16; add via clip_pixel_highbd(pred +
// round_shift(out, 4), 8). DCT-only.
void invTxfm2dAdd64x64(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// W21/S1: svt_av1_inv_txfm2d_add_facade (inv_transforms.c:2581-2590) -
// config + inv_txfm2d_add in one call, the reference's own factoring. The
// port's 8-bit in-place convention (the reference's uint16 r/w twin is the
// landed TXH1 hbd chain); the caller allocates txfmBuf (w*h + 2*max(w,h)),
// the reference's caller-allocated shape. The 64x64 facade keeps its landed
// uncompacted form (TX2 named deviation); it does NOT route through here.
void invTxfmAddFacade(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride,
                      std::int32_t* txfmBuf, TxType type, TxSize size);

// W21/S1: get_txw_idx / get_txh_idx (inv_transforms.h:183-189) - the
// [5][...] table index is the log2 width/height minus the 4x4 base
// (common_utils.c:125-133). Carry-on-demand, coverage-only: the landed cfg
// machinery folds the subtraction inline (transform.cpp kTxSize*Log2 sites).
std::int32_t getTxwIdx(TxSize txSize);
std::int32_t getTxhIdx(TxSize txSize);

// svt_av1_inv_txfm2d_add_4x4_c (inv_transforms.c:2591), 8-bit: coeffs -> inv
// 2D -> add onto pred block in place with clip to [0,255]
void invTxfm2dAdd4x4(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

void invTxfm2dAdd8x8(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// svt_av1_inv_txfm2d_add_16x16_c / inv_txfm2d_add_c, TX_16X16: inv_shift_16x16
// = {-2,-4} (inv_transforms.c:20), cos_bit 12/12 (inv_cos_bit_col/row[2][2]),
// rows then columns with clamps 16/16; add via clip_pixel_highbd(pred +
// round_shift(out, 4), 8)
void invTxfm2dAdd16x16(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

// svt_av1_inv_txfm2d_add_32x32_c / inv_txfm2d_add_c, TX_32X32: inv_shift_32x32
// = {-2,-4} (inv_transforms.c:21), cos_bit 12/12 (inv_cos_bit_col/row[3][3]),
// rows then columns with clamps 16/16; add via clip_pixel_highbd(pred +
// round_shift(out, 4), 8)
void invTxfm2dAdd32x32(const std::int32_t* coeffs, std::uint8_t* dst, std::uint32_t stride, TxType type);

std::string invTxfmCuSource();

std::string fwdTxfmCuSource();

// Luma quantizer tables at sharpness == 0, mirroring the luma rows of
// svt_av1_build_quantizer (md_config_process.c:106-135). Index 0 = dc,
// index 1 = ac (the "dc path" is table index 0 - this SVT tree has no
// separate av1_quantize_dc).
struct QuantTables {
    std::int16_t quant[2];        // y_quant (:130 via svt_aom_invert_quant)
    std::int16_t quantShift[2];   // y_quant_shift (:130)
    std::int16_t quantFp[2];      // y_quant_fp (:131)
    std::int16_t roundFp[2];      // y_round_fp (:127, :132)
    std::int16_t zbin[2];         // y_zbin (:133)
    std::int16_t round[2];        // y_round (:108, :134)
    std::int16_t dequant[2];      // y_dequant_qtx (:135)
};

void buildQuantTables(std::int32_t qindex, QuantTables& tables);

// svt_aom_invert_quant (inv_transforms.c:3516-3526) - exposed for the QH1
// bd-parameterized twin in transform_hbd.cpp
void invertQuant(std::int16_t* quant, std::int16_t* shift, std::int32_t d);

// svt_aom_dc_quant_qtx (inv_transforms.c:3467) at EB_EIGHT_BIT, delta 0 -
// exposed for the QH1 bd-parameterized twin in transform_hbd.cpp
std::int16_t dcQuantQtx(std::int32_t qindex);

// svt_aom_ac_quant_qtx (inv_transforms.c:3484) at EB_EIGHT_BIT, delta 0 -
// exposed for the QH1 bd-parameterized twin in transform_hbd.cpp
std::int16_t acQuantQtx(std::int32_t qindex);

// default (up-right diagonal) scan for 4x4, svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=4
void defaultScan4x4(std::int16_t scan[16]);

// quantize_fp_helper_c (full_loop.c:222) at log_scale 0 = TX_4X4
// (svt_av1_quantize_fp_c, full_loop.c:286). qm/iqm NULL branch.
void quantizeFp4x4(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                   std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// svt_aom_quantize_b_c (full_loop.c:31) at log_scale 0, qm/iqm NULL branch.
void quantizeB4x4(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                  std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// TX_8X8 entries: same helpers at n_coeffs=64, log_scale 0
// (av1_get_tx_scale_tab[TX_8X8] = 0, full_loop.c:22 + :1617).
void quantizeFp8x8(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                   std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

void quantizeB8x8(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                  std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// TX_8X16 entries: quantize_fp_helper_c at n_coeffs=128, log_scale 0
// (av1_get_tx_scale_tab[TX_8X16] = 0, full_loop.c:22); qm/iqm NULL branch.
void quantizeFp8x16(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                    std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// default (up-right diagonal) scan for 8x8, same svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=8
void defaultScan8x8(std::int16_t scan[64]);

// default scan for the tall 8x16 transform: svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=8, H=16 (tall blocks are r-increasing per
// up-right diagonal).
void defaultScan8x16(std::int16_t scan[128]);

// default scan for the tall 4x8 transform: svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=4, H=8 (tall blocks are r-increasing per
// up-right diagonal).
void defaultScan4x8(std::int16_t scan[32]);

// TX_4X8 entries: quantize_fp_helper_c at n_coeffs=32, log_scale 0
// (av1_get_tx_scale_tab[TX_4X8] = 0); qm/iqm NULL branch.
void quantizeFp4x8(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                   std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// TX_16X16 entries: same helpers at n_coeffs=256, log_scale 0
// (av1_get_tx_scale_tab[TX_16X16] = 0, full_loop.c:22 + :1617).
void quantizeFp16x16(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                     std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

void quantizeB16x16(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                    std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// default (up-right diagonal) scan for 16x16, same svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=16
void defaultScan16x16(std::int16_t scan[256]);

// TX_32X32 entries (L5): same helpers at n_coeffs=1024, log_scale 1
// (av1_get_tx_scale_tab[TX_32X32] = 1, full_loop.c:22)
void quantizeFp32x32(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                     std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

void quantizeB32x32(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                    std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// default (up-right diagonal) scan for 32x32, same svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=32
void defaultScan32x32(std::int16_t scan[1024]);

// TX_64X64 entries (L9): same helpers at n_coeffs=4096, log_scale 2
// (av1_get_tx_scale_tab[TX_64X64] = 2, full_loop.c:22). DCT-only at 64x64
// (no ADST exists in this tree), but the fp/b helpers are TxType-agnostic.
void quantizeFp64x64(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                     std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

void quantizeB64x64(const std::int32_t* coeff, const QuantTables& tables, const std::int16_t* scan,
                    std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// W21/S1: svt_av1_quantize_fp_{32x32,64x64}_c (full_loop.c:420-461) - the
// log_scale-parameterized fp facades (1 for 32x32, 2 for 64x64) over the
// landed size-parameterized quantizeFpN helper. n_coeffs passes through (the
// reference's own parameter); iscan is the reference helper's dead (void)
// parameter (full_loop.c:231), carried 1:1 as a dead branch.
void quantizeFp32x32Facade(const std::int32_t* coeff, int nCoeffs, const QuantTables& tables,
                           const std::int16_t* scan, const std::int16_t* iscan,
                           std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);
void quantizeFp64x64Facade(const std::int32_t* coeff, int nCoeffs, const QuantTables& tables,
                           const std::int16_t* scan, const std::int16_t* iscan,
                           std::int32_t* qcoeff, std::int32_t* dqcoeff, std::uint16_t* eob);

// FS4: the TX_64X64 EMISSION-domain quantize (the FS2 scan contract):
// n_coeffs = 1024 over the COMPACTED 32-wide quadrant (full_loop.c:1262
// passes n_coeffs = av1_get_max_eob(TX_64X64) = 1024; inv_transforms.h:129-137),
// log_scale 2 (av1_get_tx_scale_tab, full_loop.c:22). The caller compacts the
// fwd64 output's top-left 32x32 first (transforms.c:2700-2707) and passes the
// normative 1024-position token scan (the W=H=32 scan pool,
// coefficients.c:331-337).
void quantizeFp64x64Token(const std::int32_t* coeff, const QuantTables& tables,
                          const std::int16_t* scan, std::int32_t* qcoeff, std::int32_t* dqcoeff,
                          std::uint16_t* eob);

// FS5d: the host wrapper around the GPU quant_dequant_64x64_token kernel.
// Launches the 1024-position token kernel (1 block, 1024 threads, pos = t) and
// writes the 1024-position qc/dq/eob - the GPU twin of quantizeFp64x64Token,
// bit-exact against it (the l3 GPU test pins the pair).
void quantDequant64x64Token(const std::int32_t* coeff, const QuantTables& tables,
                            const std::int16_t* scan, std::int32_t* qcoeff, std::int32_t* dqcoeff,
                            std::uint16_t* eob);

// default (up-right diagonal) scan for 64x64, same svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=64
void defaultScan64x64(std::int16_t scan[4096]);

// W21/S17: svt_av1_compute_cul_level_c (full_loop.c:1356-1373, 18 nb) - the
// cul_level/eob helper the carrier-walled quantize_inv_quantize drivers call
// (parked at the pcs/ctx wall, lead ruling W21). Carry-on-demand, coverage-only:
// no live l3 consumer. set_dc_sign duplicated from l7 entropy.cpp:2502 (l3
// cannot link l7; the SYM1 precedent). COEFF_CONTEXT_MASK 63
// (cabac_context_model.h:127-128).
std::uint8_t computeCulLevel(const std::int16_t* scan, const std::int32_t* quantCoeff,
                             std::uint16_t* eob);

std::string quantCuSource();

}  // namespace transforms
