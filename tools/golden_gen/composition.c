// tools/golden_gen/composition.c
// Composition layer for the golden generator. No arithmetic of its own
// except the two 4x4 2D cores, which are documented specializations of the
// SVT general cores (provenance inline). Everything else forwards to the
// verbatim extracts in svt_gen.c.
#include "svt_gen.c"
// RT7-a cross-decoder trace: the read twin's per-symbol sequence WITH the cdf
// row it consumed, so it can be aligned row-for-row against the throwaway
// dav1d instrument's TD4S lines (which print the row the real decoder used).
// The macro wraps every aom_read_symbol_ call site in this file (the verbatim
// extract in svt_gen.c is untouched); the self-referential name is not
// re-expanded by the preprocessor, so the inner call binds the real symbol.
static int svtd_rt7 = 0;
static int svtd_rt7seq = 0;
static int svtd_rt7_mi = -1;
static const char* svtd_rt7_plane = "?";
static int svtd_rd(aom_reader* r, AomCdfProb* cdf, int nsymbs) {
    AomCdfProb row[16];
    const int n = nsymbs < 16 ? nsymbs : 15;
    for (int i = 0; i <= n; ++i) row[i] = cdf[i];
    const int v = aom_read_symbol_(r, cdf, nsymbs);
    if (svtd_rt7) {
        fprintf(stderr, "RS seq=%d mi=%d pl=%s ns=%d v=%d row:", svtd_rt7seq++,
                svtd_rt7_mi, svtd_rt7_plane, nsymbs, v);
        for (int i = 0; i <= n; ++i) fprintf(stderr, " %u", row[i]);
        fprintf(stderr, "\n");
    }
    return v;
}
#define aom_read_symbol_(r, c, n) svtd_rd((r), (c), (n))
// TD4d: forward declarations for the drivers defined below the first use
// (C4013 prototype discipline - MSVC assumes int returns otherwise).
static int svtd_decide(const uint8_t* src, const uint8_t* above, int n_top, int n_topright,
                       const uint8_t* left, int n_left, int txb_skip_ctx,
                       const uint8_t* al, uint32_t* best_sad);
static int svtd_eob_from_coeffs(const TranLow* coeff, const int16_t* scan, TxSize tx_size);
// TD2 gate: the l7 twin wrappers (l7_ctx_shim.cpp, extern "C").
int l7_getPaddedIdx(int idx, int bwl);
int l7_getNzMag(const uint8_t* levels, int bwl, int tx_class);
int l7_getNzMapCtxFromStats(int stats, int coeff_idx, int bwl, int tx_size, int tx_class);
int l7_getLowerLevelsCtxEob(int bwl, int height, int scan_idx);
int l7_getLowerLevelsCtx(const uint8_t* levels, int coeff_idx, int bwl, int tx_size,
                         int tx_class);
int l7_getBrCtxEob(int c, int bwl, int tx_class);
int l7_getBrCtx(const uint8_t* levels, int c, int bwl, int tx_class);
void l7_txbInitLevels(const int32_t* coeff, int width, int height, uint8_t* levels);
// TD2c golomb + raw-sign surface (bytes/values exchange only - the l7 reader
// struct layouts differ from the vendored bitreader.h shape; named in TD2).
int l7_writeGolombToBuf(int level, unsigned char* out, unsigned cap, unsigned* outSize);
int l7_readGolombFromBytes(const unsigned char* buffer, unsigned size, int* out);
int l7_signtrace(const unsigned char* buffer, unsigned size, int dcsign0, int* out);

// ---- dispatch adapters -----------------------------------------------------
// SVT builds svt_aom_eb_pred / svt_aom_dc_pred with the intra_pred_sized
// macro (intra_prediction.c:1402) over every TxSize; the generator
// instantiates the TX_4X4, TX_8X8 and TX_16X16 columns. These adapters
// forward with the fixed bw=bh per column ??? pure plumbing, no arithmetic.
SvtdPredFn svtd_eb_pred[13][5];
SvtdPredFn svtd_dc_pred[2][2][5];
#define svt_aom_eb_pred svtd_eb_pred
#define svt_aom_dc_pred svtd_dc_pred
int32_t svtd_filt_type = 0;  // get_filt_type shim state (see svt_gen.c)

#define SVTD_ADAPTER(name, fn) \
    static void name(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) { \
        fn(dst, stride, 4, 4, above, left); \
    }

#define SVTD_ADAPTER8(name, fn) \
    static void name(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) { \
        fn(dst, stride, 8, 8, above, left); \
    }

#define SVTD_ADAPTER16(name, fn) \
    static void name(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) { \
        fn(dst, stride, 16, 16, above, left); \
    }

#define SVTD_ADAPTER32(name, fn) \
    static void name(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) { \
        fn(dst, stride, 32, 32, above, left); \
    }

// L7 (A4): plain static functions instead of a backslash-continued macro -
// the backslash-newline lines trip git diff --check ("trailing whitespace").
static void eb_dc_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    dc_predictor(dst, stride, 64, 64, above, left);
}

static void eb_dc_left_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    dc_left_predictor(dst, stride, 64, 64, above, left);
}

static void eb_dc_top_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    dc_top_predictor(dst, stride, 64, 64, above, left);
}

static void eb_dc_128_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    dc_128_predictor(dst, stride, 64, 64, above, left);
}

static void eb_v_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    v_predictor(dst, stride, 64, 64, above, left);
}

static void eb_h_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    h_predictor(dst, stride, 64, 64, above, left);
}

static void eb_smooth_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    smooth_predictor(dst, stride, 64, 64, above, left);
}

static void eb_smooth_v_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    smooth_v_predictor(dst, stride, 64, 64, above, left);
}

static void eb_smooth_h_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    smooth_h_predictor(dst, stride, 64, 64, above, left);
}

static void eb_paeth_64x64(uint8_t* dst, ptrdiff_t stride, const uint8_t* above, const uint8_t* left) {
    paeth_predictor(dst, stride, 64, 64, above, left);
}

SVTD_ADAPTER(eb_dc_4x4, dc_predictor)
SVTD_ADAPTER(eb_dc_left_4x4, dc_left_predictor)
SVTD_ADAPTER(eb_dc_top_4x4, dc_top_predictor)
SVTD_ADAPTER(eb_dc_128_4x4, dc_128_predictor)
SVTD_ADAPTER(eb_v_4x4, v_predictor)
SVTD_ADAPTER(eb_h_4x4, h_predictor)
SVTD_ADAPTER(eb_smooth_4x4, smooth_predictor)
SVTD_ADAPTER(eb_smooth_v_4x4, smooth_v_predictor)
SVTD_ADAPTER(eb_smooth_h_4x4, smooth_h_predictor)
SVTD_ADAPTER(eb_paeth_4x4, paeth_predictor)

SVTD_ADAPTER8(eb_dc_8x8, dc_predictor)
SVTD_ADAPTER8(eb_dc_left_8x8, dc_left_predictor)
SVTD_ADAPTER8(eb_dc_top_8x8, dc_top_predictor)
SVTD_ADAPTER8(eb_dc_128_8x8, dc_128_predictor)
SVTD_ADAPTER8(eb_v_8x8, v_predictor)
SVTD_ADAPTER8(eb_h_8x8, h_predictor)
SVTD_ADAPTER8(eb_smooth_8x8, smooth_predictor)
SVTD_ADAPTER8(eb_smooth_v_8x8, smooth_v_predictor)
SVTD_ADAPTER8(eb_smooth_h_8x8, smooth_h_predictor)
SVTD_ADAPTER8(eb_paeth_8x8, paeth_predictor)

SVTD_ADAPTER16(eb_dc_16x16, dc_predictor)
SVTD_ADAPTER16(eb_dc_left_16x16, dc_left_predictor)
SVTD_ADAPTER16(eb_dc_top_16x16, dc_top_predictor)
SVTD_ADAPTER16(eb_dc_128_16x16, dc_128_predictor)
SVTD_ADAPTER16(eb_v_16x16, v_predictor)
SVTD_ADAPTER16(eb_h_16x16, h_predictor)
SVTD_ADAPTER16(eb_smooth_16x16, smooth_predictor)
SVTD_ADAPTER16(eb_smooth_v_16x16, smooth_v_predictor)
SVTD_ADAPTER16(eb_smooth_h_16x16, smooth_h_predictor)
SVTD_ADAPTER16(eb_paeth_16x16, paeth_predictor)

SVTD_ADAPTER32(eb_dc_32x32, dc_predictor)
SVTD_ADAPTER32(eb_dc_left_32x32, dc_left_predictor)
SVTD_ADAPTER32(eb_dc_top_32x32, dc_top_predictor)
SVTD_ADAPTER32(eb_dc_128_32x32, dc_128_predictor)
SVTD_ADAPTER32(eb_v_32x32, v_predictor)
SVTD_ADAPTER32(eb_h_32x32, h_predictor)
SVTD_ADAPTER32(eb_smooth_32x32, smooth_predictor)
SVTD_ADAPTER32(eb_smooth_v_32x32, smooth_v_predictor)
SVTD_ADAPTER32(eb_smooth_h_32x32, smooth_h_predictor)
SVTD_ADAPTER32(eb_paeth_32x32, paeth_predictor)

static void svtd_populate_dispatch(void) {
    // TX_4X4 column (index 0)
    svtd_eb_pred[DC_PRED][0]      = eb_dc_4x4;
    svtd_eb_pred[V_PRED][0]       = eb_v_4x4;
    svtd_eb_pred[H_PRED][0]       = eb_h_4x4;
    svtd_eb_pred[D45_PRED][0]     = eb_v_4x4;
    svtd_eb_pred[D135_PRED][0]    = eb_v_4x4;
    svtd_eb_pred[D113_PRED][0]    = eb_v_4x4;
    svtd_eb_pred[D157_PRED][0]    = eb_v_4x4;
    svtd_eb_pred[D203_PRED][0]    = eb_v_4x4;
    svtd_eb_pred[D67_PRED][0]     = eb_v_4x4;
    svtd_eb_pred[SMOOTH_PRED][0]  = eb_smooth_4x4;
    svtd_eb_pred[SMOOTH_V_PRED][0] = eb_smooth_v_4x4;
    svtd_eb_pred[SMOOTH_H_PRED][0] = eb_smooth_h_4x4;
    svtd_eb_pred[PAETH_PRED][0]   = eb_paeth_4x4;

    svtd_dc_pred[1][1][0] = eb_dc_4x4;
    svtd_dc_pred[1][0][0] = eb_dc_left_4x4;
    svtd_dc_pred[0][1][0] = eb_dc_top_4x4;
    svtd_dc_pred[0][0][0] = eb_dc_128_4x4;

    // TX_8X8 column (index 1)
    svtd_eb_pred[DC_PRED][1]      = eb_dc_8x8;
    svtd_eb_pred[V_PRED][1]       = eb_v_8x8;
    svtd_eb_pred[H_PRED][1]       = eb_h_8x8;
    svtd_eb_pred[D45_PRED][1]     = eb_v_8x8;
    svtd_eb_pred[D135_PRED][1]    = eb_v_8x8;
    svtd_eb_pred[D113_PRED][1]    = eb_v_8x8;
    svtd_eb_pred[D157_PRED][1]    = eb_v_8x8;
    svtd_eb_pred[D203_PRED][1]    = eb_v_8x8;
    svtd_eb_pred[D67_PRED][1]     = eb_v_8x8;
    svtd_eb_pred[SMOOTH_PRED][1]  = eb_smooth_8x8;
    svtd_eb_pred[SMOOTH_V_PRED][1] = eb_smooth_v_8x8;
    svtd_eb_pred[SMOOTH_H_PRED][1] = eb_smooth_h_8x8;
    svtd_eb_pred[PAETH_PRED][1]   = eb_paeth_8x8;

    svtd_dc_pred[1][1][1] = eb_dc_8x8;
    svtd_dc_pred[1][0][1] = eb_dc_left_8x8;
    svtd_dc_pred[0][1][1] = eb_dc_top_8x8;
    svtd_dc_pred[0][0][1] = eb_dc_128_8x8;

    // TX_16X16 column (index 2)
    svtd_eb_pred[DC_PRED][2]      = eb_dc_16x16;
    svtd_eb_pred[V_PRED][2]       = eb_v_16x16;
    svtd_eb_pred[H_PRED][2]       = eb_h_16x16;
    svtd_eb_pred[D45_PRED][2]     = eb_v_16x16;
    svtd_eb_pred[D135_PRED][2]    = eb_v_16x16;
    svtd_eb_pred[D113_PRED][2]    = eb_v_16x16;
    svtd_eb_pred[D157_PRED][2]    = eb_v_16x16;
    svtd_eb_pred[D203_PRED][2]    = eb_v_16x16;
    svtd_eb_pred[D67_PRED][2]     = eb_v_16x16;
    svtd_eb_pred[SMOOTH_PRED][2]  = eb_smooth_16x16;
    svtd_eb_pred[SMOOTH_V_PRED][2] = eb_smooth_v_16x16;
    svtd_eb_pred[SMOOTH_H_PRED][2] = eb_smooth_h_16x16;
    svtd_eb_pred[PAETH_PRED][2]   = eb_paeth_16x16;

    svtd_dc_pred[1][1][2] = eb_dc_16x16;
    svtd_dc_pred[1][0][2] = eb_dc_left_16x16;
    svtd_dc_pred[0][1][2] = eb_dc_top_16x16;
    svtd_dc_pred[0][0][2] = eb_dc_128_16x16;

    // TX_32X32 column (index 3, L6)
    svtd_eb_pred[DC_PRED][3]      = eb_dc_32x32;
    svtd_eb_pred[V_PRED][3]       = eb_v_32x32;
    svtd_eb_pred[H_PRED][3]       = eb_h_32x32;
    svtd_eb_pred[D45_PRED][3]     = eb_v_32x32;
    svtd_eb_pred[D135_PRED][3]    = eb_v_32x32;
    svtd_eb_pred[D113_PRED][3]    = eb_v_32x32;
    svtd_eb_pred[D157_PRED][3]    = eb_v_32x32;
    svtd_eb_pred[D203_PRED][3]    = eb_v_32x32;
    svtd_eb_pred[D67_PRED][3]     = eb_v_32x32;
    svtd_eb_pred[SMOOTH_PRED][3]  = eb_smooth_32x32;
    svtd_eb_pred[SMOOTH_V_PRED][3] = eb_smooth_v_32x32;
    svtd_eb_pred[SMOOTH_H_PRED][3] = eb_smooth_h_32x32;
    svtd_eb_pred[PAETH_PRED][3]   = eb_paeth_32x32;

    svtd_dc_pred[1][1][3] = eb_dc_32x32;
    svtd_dc_pred[1][0][3] = eb_dc_left_32x32;
    svtd_dc_pred[0][1][3] = eb_dc_top_32x32;
    svtd_dc_pred[0][0][3] = eb_dc_128_32x32;

    // TX_64X64 column (index 4, L7)
    svtd_eb_pred[DC_PRED][4]      = eb_dc_64x64;
    svtd_eb_pred[V_PRED][4]       = eb_v_64x64;
    svtd_eb_pred[H_PRED][4]       = eb_h_64x64;
    svtd_eb_pred[D45_PRED][4]     = eb_v_64x64;
    svtd_eb_pred[D135_PRED][4]    = eb_v_64x64;
    svtd_eb_pred[D113_PRED][4]    = eb_v_64x64;
    svtd_eb_pred[D157_PRED][4]    = eb_v_64x64;
    svtd_eb_pred[D203_PRED][4]    = eb_v_64x64;
    svtd_eb_pred[D67_PRED][4]     = eb_v_64x64;
    svtd_eb_pred[SMOOTH_PRED][4]  = eb_smooth_64x64;
    svtd_eb_pred[SMOOTH_V_PRED][4] = eb_smooth_v_64x64;
    svtd_eb_pred[SMOOTH_H_PRED][4] = eb_smooth_h_64x64;
    svtd_eb_pred[PAETH_PRED][4]   = eb_paeth_64x64;

    svtd_dc_pred[1][1][4] = eb_dc_64x64;
    svtd_dc_pred[1][0][4] = eb_dc_left_64x64;
    svtd_dc_pred[0][1][4] = eb_dc_top_64x64;
    svtd_dc_pred[0][0][4] = eb_dc_128_64x64;
}

// ---- forward 2D core -------------------------------------------------------
// Specialization of av1_tranform_two_d_core_c (transforms.c:2398) to TX_4X4,
// 8-bit, no flips: fwd_shift_4x4 = {2, 0, 0} (transforms.c:122), cos_bit 13/13
// (fwd_cos_bit_col/row[0][0]). Column pass left-shifts by shift[0]=2
// (round_shift_array with -shift), row pass has no final shift.
// Per-pass variant: the column pass takes txfm_col, the row pass txfm_row.
// av1_tranform_two_d_core_c selects txfm_func_col and txfm_func_row
// independently (transforms.c:2420-2421) and runs columns first (:2428-2450).
// The single-function form below is the symmetric-type case, where both
// passes take the same kernel.
static void svtd_fwd2d4x4_t(const int16_t* input, uint32_t input_stride, int32_t* output,
                             TxfmFunc txfm_col, TxfmFunc txfm_row) {
    const int8_t* shift       = fwd_shift_4x4;
    const int8_t  cos_bit_col = fwd_cos_bit_col[0][0];
    const int8_t  cos_bit_row = fwd_cos_bit_row[0][0];
    int32_t       buf[4 * 4];
    int32_t       temp_in[4];
    int32_t       temp_out[4];
    int32_t       r, c;

    for (c = 0; c < 4; ++c) {
        for (r = 0; r < 4; ++r) {
            temp_in[r] = input[r * input_stride + c];
        }
        svt_av1_round_shift_array_c(temp_in, 4, -shift[0]);
        txfm_col(temp_in, temp_out, cos_bit_col, NULL);
        svt_av1_round_shift_array_c(temp_out, 4, -shift[1]);
        for (r = 0; r < 4; ++r) {
            buf[r * 4 + c] = temp_out[r];
        }
    }
    for (r = 0; r < 4; ++r) {
        txfm_row(buf + r * 4, output + r * 4, cos_bit_row, NULL);
        svt_av1_round_shift_array_c(output + r * 4, 4, -shift[2]);
    }
}

static void svtd_fwd2d4x4(const int16_t* input, uint32_t input_stride, int32_t* output, TxfmFunc txfm) {
    svtd_fwd2d4x4_t(input, input_stride, output, txfm, txfm);
}

// ---- inverse 2D add core ---------------------------------------------------
// Specialization of inv_txfm2d_add_c (inv_transforms.c:2496) to TX_4X4,
// 8-bit, no flips: inv_shift_4x4 = {0, -4} (inv_transforms.c:18), cos_bit 12
// (INV_COS_BIT, inv_transforms.h:24), clamp bits bd+8=16 and max(bd+6,16)=16
// (svt_av1_gen_inv_stage_range opt_range, bd=8), add via
// clip_pixel_highbd(output_r + round_shift(temp_out, -shift[1]), 8).
// Per-pass variant: ROWS first, then columns (inv_transforms.c:2532
// txfm_func_row, :2541 txfm_func_col - the inverse of the forward order), with
// the two functions selected independently via svt_aom_inv_txfm_type_to_func
// (inv_transforms.c:2518-2521).
static void svtd_inv2dadd4x4_t(const int32_t* input, uint8_t* pred, int32_t stride, TxfmFunc txfm_row,
                               TxfmFunc txfm_col) {
    const int8_t* shift       = inv_shift_4x4;
    const int8_t  cos_bit_col = inv_cos_bit_col[0][0];
    const int8_t  cos_bit_row = inv_cos_bit_row[0][0];
    int32_t       buf[4 * 4];
    int32_t       temp_in[4];
    int32_t       temp_out[4];
    const int8_t  stage_range[8] = {16, 16, 16, 16, 16, 16, 16, 16};
    int32_t       r, c;

    for (r = 0; r < 4; ++r) {
        for (c = 0; c < 4; ++c) {
            temp_in[c] = input[r * 4 + c];
        }
        clamp_buf(temp_in, 4, (int8_t)(8 + 8));
        txfm_row(temp_in, buf + r * 4, cos_bit_row, stage_range);
        svt_av1_round_shift_array_c(buf + r * 4, 4, -shift[0]);
    }
    for (c = 0; c < 4; ++c) {
        for (r = 0; r < 4; ++r) {
            temp_in[r] = buf[r * 4 + c];
        }
        clamp_buf(temp_in, 4, (int8_t)(8 + 6 > 16 ? 8 + 6 : 16));
        txfm_col(temp_in, temp_out, cos_bit_col, stage_range);
        svt_av1_round_shift_array_c(temp_out, 4, -shift[1]);
        for (r = 0; r < 4; ++r) {
            pred[r * stride + c] =
                (uint8_t)clip_pixel_highbd(pred[r * stride + c] + temp_out[r], 8);
        }
    }
}

static void svtd_inv2dadd4x4(const int32_t* input, uint8_t* pred, int32_t stride, TxfmFunc txfm) {
    svtd_inv2dadd4x4_t(input, pred, stride, txfm, txfm);
}

// ---- builder call helpers --------------------------------------------------
// Each wraps the VERBATIM build_intra_predictors with the neighbor arrays it
// expects: above_ref/left_ref with the corner at index -1 (the builder reads
// above_row[-1] from above_ref[-1]).
static void svtd_call_builder_tx(uint8_t* dst, int mode, int angle_delta, int filter_intra_mode,
                                 int disable_edge_filter, const uint8_t* above, int n_top, int n_topright,
                                 const uint8_t* left, int n_left, int n_bottomleft, uint8_t above_left,
                                 TxSize tx_size) {
    uint8_t above_data[2 * 64 + 48];
    uint8_t left_data[2 * 64 + 48];
    memset(above_data, 0x80, sizeof(above_data));
    memset(left_data, 0x80, sizeof(left_data));
    uint8_t* above_row = above_data + 32;
    uint8_t* left_col  = left_data + 32;
    int      i;
    for (i = 0; i < n_top + n_topright; ++i) above_row[i] = above[i];
    for (i = 0; i < n_left + n_bottomleft; ++i) left_col[i] = left[i];
    above_row[-1] = above_left;
    left_col[-1]  = above_left;
    build_intra_predictors(NULL, above_row, left_col, dst, tx_size_wide[tx_size], (PredictionMode)mode,
                           angle_delta, (FilterIntraMode)filter_intra_mode, tx_size,
                           disable_edge_filter, n_top, n_topright, n_left, n_bottomleft, 0);
}

static void svtd_call_builder(uint8_t* dst, int mode, int angle_delta, int filter_intra_mode,
                              int disable_edge_filter, const uint8_t* above, int n_top, int n_topright,
                              const uint8_t* left, int n_left, int n_bottomleft, uint8_t above_left) {
    svtd_call_builder_tx(dst, mode, angle_delta, filter_intra_mode, disable_edge_filter, above, n_top,
                         n_topright, left, n_left, n_bottomleft, above_left, TX_4X4);
}

// V-pred E1 helper: above only (n_top=4), corner 0
static void svtd_builder_v(uint8_t* dst, const uint8_t* above, int n_top) {
    uint8_t left[1] = {0};
    svtd_call_builder(dst, V_PRED, 0, FILTER_INTRA_MODES, 0, above, n_top, 0, left, 0, 0, 0);
}

// DC-pred E1 helper: both edges
static void svtd_builder_dc(uint8_t* dst, const uint8_t* above, const uint8_t* left, int n_top, int n_left) {
    svtd_call_builder(dst, DC_PRED, 0, FILTER_INTRA_MODES, 0, above, n_top, 0, left, n_left, 0, 0);
}

// D67 E5 helper: above + topright, left edge present (n=4, matching the
// committed E5 fixture), corner, edge filter/upsample controlled
static void svtd_builder_d67(uint8_t* dst, const uint8_t* above, int n_top, int n_topright,
                             uint8_t above_left, int disable_edge_filter) {
    const uint8_t left[4] = {9, 9, 9, 9};
    svtd_call_builder(dst, D67_PRED, 0, FILTER_INTRA_MODES, disable_edge_filter, above, n_top,
                      n_topright, left, 4, 0, above_left);
}

// ---- forward 2D core (8x8) -------------------------------------------------
// Specialization of av1_tranform_two_d_core_c (transforms.c:2398) to TX_8X8,
// 8-bit, no flips: fwd_shift_8x8 = {2, -1, 0} (transforms.c:123), cos_bit
// 13/13 (fwd_cos_bit_col/row[1][1]). Col pass left-shifts by shift[0]=2,
// after col transform right-shift by -shift[1]=1 (rounding), row pass no
// final shift.
static void svtd_fwd2d8x8_t(const int16_t* input, uint32_t input_stride, int32_t* output,
                             TxfmFunc txfm_col, TxfmFunc txfm_row) {
    const int8_t* shift       = fwd_shift_8x8;
    const int8_t  cos_bit_col = fwd_cos_bit_col[1][1];
    const int8_t  cos_bit_row = fwd_cos_bit_row[1][1];
    int32_t       buf[8 * 8];
    int32_t       temp_in[8];
    int32_t       temp_out[8];
    int32_t       r, c;

    for (c = 0; c < 8; ++c) {
        for (r = 0; r < 8; ++r) {
            temp_in[r] = input[r * input_stride + c];
        }
        svt_av1_round_shift_array_c(temp_in, 8, -shift[0]);
        txfm_col(temp_in, temp_out, cos_bit_col, NULL);
        svt_av1_round_shift_array_c(temp_out, 8, -shift[1]);
        for (r = 0; r < 8; ++r) {
            buf[r * 8 + c] = temp_out[r];
        }
    }
    for (r = 0; r < 8; ++r) {
        txfm_row(buf + r * 8, output + r * 8, cos_bit_row, NULL);
        svt_av1_round_shift_array_c(output + r * 8, 8, -shift[2]);
    }
}

static void svtd_fwd2d8x8(const int16_t* input, uint32_t input_stride, int32_t* output, TxfmFunc txfm) {
    svtd_fwd2d8x8_t(input, input_stride, output, txfm, txfm);
}

// ---- inverse 2D add core (8x8) ---------------------------------------------
// Specialization of inv_txfm2d_add_c (inv_transforms.c:2496) to TX_8X8,
// 8-bit, no flips: inv_shift_8x8 = {-1, -4} (inv_transforms.c:19), cos_bit
// 12 (INV_COS_BIT), clamp bits bd+8=16 and max(bd+6,16)=16.
static void svtd_inv2dadd8x8_t(const int32_t* input, uint8_t* pred, int32_t stride, TxfmFunc txfm_row,
                               TxfmFunc txfm_col) {
    const int8_t* shift       = inv_shift_8x8;
    const int8_t  cos_bit_col = inv_cos_bit_col[1][1];
    const int8_t  cos_bit_row = inv_cos_bit_row[1][1];
    int32_t       buf[8 * 8];
    int32_t       temp_in[8];
    int32_t       temp_out[8];
    const int8_t  stage_range[8] = {16, 16, 16, 16, 16, 16, 16, 16};
    int32_t       r, c;

    for (r = 0; r < 8; ++r) {
        for (c = 0; c < 8; ++c) {
            temp_in[c] = input[r * 8 + c];
        }
        clamp_buf(temp_in, 8, (int8_t)(8 + 8));
        txfm_row(temp_in, buf + r * 8, cos_bit_row, stage_range);
        svt_av1_round_shift_array_c(buf + r * 8, 8, -shift[0]);
    }
    for (c = 0; c < 8; ++c) {
        for (r = 0; r < 8; ++r) {
            temp_in[r] = buf[r * 8 + c];
        }
        clamp_buf(temp_in, 8, (int8_t)(8 + 6 > 16 ? 8 + 6 : 16));
        txfm_col(temp_in, temp_out, cos_bit_col, stage_range);
        svt_av1_round_shift_array_c(temp_out, 8, -shift[1]);
        for (r = 0; r < 8; ++r) {
            pred[r * stride + c] =
                 (uint8_t)clip_pixel_highbd(pred[r * stride + c] + temp_out[r], 8);
        }
    }
}

static void svtd_inv2dadd8x8(const int32_t* input, uint8_t* pred, int32_t stride, TxfmFunc txfm) {
    svtd_inv2dadd8x8_t(input, pred, stride, txfm, txfm);
}

// ---- intra-chroma tx type (the generator's C mirror of the l3 function) -----
// svt_aom_get_intra_uv_tx_type (mode_decision.c:2985-2997) with the same four
// sources the l3 copy cites, so the two implementations are auditable against
// each other: g_intra_mode_to_tx_type (mode_decision.c:2959-2973) for the 13
// entries, the same function for the two gates, av1_ext_tx_used
// (common_utils.c:197-204) for the used-mask rows, get_ext_tx_set_type
// (common_utils.h:59-70) for the set-type rule. The generator is a separate C
// program and cannot link the l3 port, so this duplication is the repo's
// standing shape.
//
// `mode` is the ALREADY-FOLDED luma-space mode: the reference folds internally
// via get_uv_mode (common_utils.c:14), and the generator already carries that
// 1:1 fold as g_uv2y, applied by the caller.
static int svtd_intra_uv_tx_type(int mode, int sqr_up) {
    if (sqr_up > 32) return DCT_DCT;  // txsize_sqr_up_map[tx_size] > TX_32X32
    static const uint8_t lut[13] = {
        DCT_DCT, ADST_DCT, DCT_ADST, DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST,
        DCT_ADST, ADST_DCT, ADST_ADST, ADST_DCT, DCT_ADST, ADST_ADST};
    static const uint8_t ext_tx_used[2][4] = {
        {1, 0, 0, 0},  // EXT_TX_SET_DCTONLY   (common_utils.c:198)
        {1, 1, 1, 1},  // EXT_TX_SET_DTT4_IDTX (common_utils.c:200)
    };
    const int type = lut[mode];
    // get_ext_tx_set_type at is_inter=0, use_reduced_set=1: DCTONLY when
    // sqr_up >= TX_32X32, else DTT4_IDTX (common_utils.h:62-69). Rows 1/3/4/5
    // are unreachable for intra + reduced, hence absent rather than dead.
    const int set_row = (sqr_up >= 32) ? 0 : 1;
    return ext_tx_used[set_row][type] ? type : DCT_DCT;
}

// RE7: the LUMA tx-type derivation, the twin of the l16 lumaIntraTxType
// (rate_est.cpp) and the decoder's compute_tx_type luma branch (spec
// 5.11.40; aom av1_get_tx_type blockd.h:1283-1313 shape applied to luma):
// g_intra_mode_to_tx_type (mode_decision.c:2959-2973) + the ext-tx-used
// fold (av1_ext_tx_used, common_utils.c:197-204) at the frame's
// reduced_tx_set = 1. The same four sources as svtd_intra_uv_tx_type above,
// duplicated per the generator's standing shape (a separate C program).
// The REFERENCE ENCODER'S fast path pins DCT_DCT
// (product_coding_loop.c:4391); the DERIVED type is the decoder contract
// the artifacts must satisfy. The q0 gate lives at the CALLERS (base_q_idx
// > 0), matching dav1d's luma branch (recon_tmpl.c:363-365: !qidx ->
// DCT_DCT implicit).
static int svtd_intra_luma_tx_type(int mode, TxSize tx_size) {
    static const uint8_t lut[13] = {
        DCT_DCT, ADST_DCT, DCT_ADST, DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST,
        DCT_ADST, ADST_DCT, ADST_ADST, ADST_DCT, DCT_ADST, ADST_ADST};
    static const uint8_t ext_tx_used[2][4] = {
        {1, 0, 0, 0},  // EXT_TX_SET_DCTONLY   (common_utils.c:198)
        {1, 1, 1, 1},  // EXT_TX_SET_DTT4_IDTX (common_utils.c:200)
    };
    const int type = lut[mode];
    const int set_row = (txsize_sqr_up_map[tx_size] >= TX_32X32) ? 0 : 1;
    return ext_tx_used[set_row][type] ? type : DCT_DCT;
}

// Per-pass 1D selection from vtx_tab/htx_tab (inv_transforms.h:45-62, :63-80):
// ADST_DCT is ADST in the column pass and DCT in the row pass, DCT_ADST is the
// mirror. Named by direction, not by side - the forward runs columns first and
// the inverse runs rows first, so both select from this same pair and the
// difference lives in the pass order.
static int svtd_is_adst_col(int type) { return type == ADST_DCT || type == ADST_ADST; }
static int svtd_is_adst_row(int type) { return type == DCT_ADST || type == ADST_ADST; }

// ---- forward 2D core (16x16) -----------------------------------------------
// Specialization of av1_tranform_two_d_core_c (transforms.c:2398) to TX_16X16,
// 8-bit, no flips: fwd_shift_16x16 = {2, -2, 0} (transforms.c:124), cos_bit
// col 13 = fwd_cos_bit_col[2][2], row 12 = fwd_cos_bit_row[2][2]
// (transforms.c:19-22). Col pass left-shifts by shift[0]=2, after col
// transform right-shifts by -shift[1]=2 (rounding), row pass no final shift.
static void svtd_fwd2d16x16_t(const int16_t* input, uint32_t input_stride, int32_t* output,
                              TxfmFunc txfm_col, TxfmFunc txfm_row) {
    const int8_t* shift       = fwd_shift_16x16;
    const int8_t  cos_bit_col = 13;  // fwd_cos_bit_col[2][2]
    const int8_t  cos_bit_row = 12;  // fwd_cos_bit_row[2][2]
    int32_t       buf[16 * 16];
    int32_t       temp_in[16];
    int32_t       temp_out[16];
    int32_t       r, c;

    for (c = 0; c < 16; ++c) {
        for (r = 0; r < 16; ++r) {
            temp_in[r] = input[r * input_stride + c];
        }
        svt_av1_round_shift_array_c(temp_in, 16, -shift[0]);
        txfm_col(temp_in, temp_out, cos_bit_col, NULL);
        svt_av1_round_shift_array_c(temp_out, 16, -shift[1]);
        for (r = 0; r < 16; ++r) {
            buf[r * 16 + c] = temp_out[r];
        }
    }
    for (r = 0; r < 16; ++r) {
        txfm_row(buf + r * 16, output + r * 16, cos_bit_row, NULL);
        svt_av1_round_shift_array_c(output + r * 16, 16, -shift[2]);
    }
}

static void svtd_fwd2d16x16(const int16_t* input, uint32_t input_stride, int32_t* output, TxfmFunc txfm) {
    svtd_fwd2d16x16_t(input, input_stride, output, txfm, txfm);
}

// ---- inverse 2D add core (16x16) -------------------------------------------
// Specialization of inv_txfm2d_add_c (inv_transforms.c:2496) to TX_16X16,
// 8-bit, no flips: inv_shift_16x16 = {-2, -4} (inv_transforms.c:20), cos_bit
// 12/12 = inv_cos_bit_col/row[2][2] (INV_COS_BIT, inv_transforms.h:24,
// :32-41), clamp bits bd+8=16 and max(bd+6,16)=16 (svt_av1_gen_inv_stage_range
// opt_range, bd=8). Row pass right-shifts -shift[0]=2 after the row 1D; col
// pass right-shifts -shift[1]=4 before the clip add. stage_range = opt_range
// 16 for every stage (DCT16 8 stages, ADST16 10; both read only indices 3-7).
static void svtd_inv2dadd16x16_t(const int32_t* input, uint8_t* pred, int32_t stride,
                                 TxfmFunc txfm_row, TxfmFunc txfm_col) {
    const int8_t* shift       = inv_shift_16x16;
    const int8_t  cos_bit_col = inv_cos_bit_col[2][2];
    const int8_t  cos_bit_row = inv_cos_bit_row[2][2];
    int32_t       buf[16 * 16];
    int32_t       temp_in[16];
    int32_t       temp_out[16];
    const int8_t  stage_range[MAX_TXFM_STAGE_NUM] = {16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16};
    int32_t       r, c;

    for (r = 0; r < 16; ++r) {
        for (c = 0; c < 16; ++c) {
            temp_in[c] = input[r * 16 + c];
        }
        clamp_buf(temp_in, 16, (int8_t)(8 + 8));
        txfm_row(temp_in, buf + r * 16, cos_bit_row, stage_range);
        svt_av1_round_shift_array_c(buf + r * 16, 16, -shift[0]);
    }
    for (c = 0; c < 16; ++c) {
        for (r = 0; r < 16; ++r) {
            temp_in[r] = buf[r * 16 + c];
        }
        clamp_buf(temp_in, 16, (int8_t)(8 + 6 > 16 ? 8 + 6 : 16));
        txfm_col(temp_in, temp_out, cos_bit_col, stage_range);
        svt_av1_round_shift_array_c(temp_out, 16, -shift[1]);
        for (r = 0; r < 16; ++r) {
            pred[r * stride + c] =
                (uint8_t)clip_pixel_highbd(pred[r * stride + c] + temp_out[r], 8);
        }
    }
}

static void svtd_inv2dadd16x16(const int32_t* input, uint8_t* pred, int32_t stride, TxfmFunc txfm) {
    svtd_inv2dadd16x16_t(input, pred, stride, txfm, txfm);
}

// ---- forward 2D core (32x32, L0) -------------------------------------------
// Specialization of av1_tranform_two_d_core_c (transforms.c:2398) to
// TX_32X32, 8-bit, no flips: fwd_shift_32x32 = {2, -4, 0} (transforms.c:125),
// cos_bit col 12 = fwd_cos_bit_col[3][3], row 12 = fwd_cos_bit_row[3][3]
// (transforms.c:19-22). Col pass left-shifts by shift[0]=2, after col
// transform right-shifts by -shift[1]=4 (rounding), row pass no final shift.
static void svtd_fwd2d32x32(const int16_t* input, uint32_t input_stride, int32_t* output, TxfmFunc txfm) {
    const int8_t* shift       = fwd_shift_32x32;
    const int8_t  cos_bit_col = 12;  // fwd_cos_bit_col[3][3]
    const int8_t  cos_bit_row = 12;  // fwd_cos_bit_row[3][3]
    int32_t       buf[32 * 32];
    int32_t       temp_in[32];
    int32_t       temp_out[32];
    int32_t       r, c;

    for (c = 0; c < 32; ++c) {
        for (r = 0; r < 32; ++r) {
            temp_in[r] = input[r * input_stride + c];
        }
        svt_av1_round_shift_array_c(temp_in, 32, -shift[0]);
        txfm(temp_in, temp_out, cos_bit_col, NULL);
        svt_av1_round_shift_array_c(temp_out, 32, -shift[1]);
        for (r = 0; r < 32; ++r) {
            buf[r * 32 + c] = temp_out[r];
        }
    }
    for (r = 0; r < 32; ++r) {
        txfm(buf + r * 32, output + r * 32, cos_bit_row, NULL);
        svt_av1_round_shift_array_c(output + r * 32, 32, -shift[2]);
    }
}

// ---- inverse 2D add core (32x32, L0) ---------------------------------------
// Specialization of inv_txfm2d_add_c (inv_transforms.c:2496) to TX_32X32,
// 8-bit, no flips: inv_shift_32x32 = {-2, -4} (inv_transforms.c:21), cos_bit
// 12/12 = inv_cos_bit_col/row[3][3] (INV_COS_BIT), clamps bd+8=16 /
// max(bd+6,16)=16. Row pass >>2, col pass >>4.
static void svtd_inv2dadd32x32(const int32_t* input, uint8_t* pred, int32_t stride, TxfmFunc txfm) {
    const int8_t* shift       = inv_shift_32x32;
    const int8_t  cos_bit_col = inv_cos_bit_col[3][3];
    const int8_t  cos_bit_row = inv_cos_bit_row[3][3];
    int32_t       buf[32 * 32];
    int32_t       temp_in[32];
    int32_t       temp_out[32];
    const int8_t  stage_range[MAX_TXFM_STAGE_NUM] = {16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16};
    int32_t       r, c;

    for (r = 0; r < 32; ++r) {
        for (c = 0; c < 32; ++c) {
            temp_in[c] = input[r * 32 + c];
        }
        clamp_buf(temp_in, 32, (int8_t)(8 + 8));
        txfm(temp_in, buf + r * 32, cos_bit_row, stage_range);
        svt_av1_round_shift_array_c(buf + r * 32, 32, -shift[0]);
    }
    for (c = 0; c < 32; ++c) {
        for (r = 0; r < 32; ++r) {
            temp_in[r] = buf[r * 32 + c];
        }
        clamp_buf(temp_in, 32, (int8_t)(8 + 6 > 16 ? 8 + 6 : 16));
        txfm(temp_in, temp_out, cos_bit_col, stage_range);
        svt_av1_round_shift_array_c(temp_out, 32, -shift[1]);
        for (r = 0; r < 32; ++r) {
            pred[r * stride + c] =
                (uint8_t)clip_pixel_highbd(pred[r * stride + c] + temp_out[r], 8);
        }
    }
}

// ---- L7: 64x64 2D cores (DCT-ONLY: av1_txfm_type_ls[4] = {DCT64, INVALID,
// INVALID, IDENTITY64} (inv_transforms.h:196) - no ADST exists at 64x64 in
// this tree) ---------------------------------------------------------------
// Specialization of av1_tranform_two_d_core_c (transforms.c:2398) to
// TX_64X64, 8-bit, no flips: fwd_shift_64x64 = {0, -2, -2}
// (transforms.c:126), cos_bit col 13 = fwd_cos_bit_col[4][4], row 10 =
// fwd_cos_bit_row[4][4] (transforms.c:19-22; the ONLY size where a pass
// drops below 12). Col pass NO pre-shift (shift[0] = 0), after col
// transform right-shifts by -shift[1] = 2 (rounding), row pass right-shifts
// by -shift[2] = 2 (rounding).
static void svtd_fwd2d64x64(const int16_t* input, uint32_t input_stride, int32_t* output, TxfmFunc txfm) {
    const int8_t* shift       = fwd_shift_64x64;
    const int8_t  cos_bit_col = 13;  // fwd_cos_bit_col[4][4]
    const int8_t  cos_bit_row = 10;  // fwd_cos_bit_row[4][4]
    int32_t       buf[64 * 64];
    int32_t       temp_in[64];
    int32_t       temp_out[64];
    int32_t       r, c;

    for (c = 0; c < 64; ++c) {
        for (r = 0; r < 64; ++r) {
            temp_in[r] = input[r * input_stride + c];
        }
        svt_av1_round_shift_array_c(temp_in, 64, -shift[0]);
        txfm(temp_in, temp_out, cos_bit_col, NULL);
        svt_av1_round_shift_array_c(temp_out, 64, -shift[1]);
        for (r = 0; r < 64; ++r) {
            buf[r * 64 + c] = temp_out[r];
        }
    }
    for (r = 0; r < 64; ++r) {
        txfm(buf + r * 64, output + r * 64, cos_bit_row, NULL);
        svt_av1_round_shift_array_c(output + r * 64, 64, -shift[2]);
    }
}

// Inverse 2D add at TX_64X64: inv_shift_64x64 = {-2, -4}
// (inv_transforms.c:22), cos_bit 12/12 = inv_cos_bit_col/row[4][4]
// (INV_COS_BIT), clamps bd+8=16 / max(bd+6,16)=16. Row >>2, col >>4.
static void svtd_inv2dadd64x64(const int32_t* input, uint8_t* pred, int32_t stride, TxfmFunc txfm) {
    const int8_t* shift       = inv_shift_64x64;
    const int8_t  cos_bit_col = inv_cos_bit_col[4][4];
    const int8_t  cos_bit_row = inv_cos_bit_row[4][4];
    int32_t       buf[64 * 64];
    int32_t       temp_in[64];
    int32_t       temp_out[64];
    const int8_t  stage_range[MAX_TXFM_STAGE_NUM] = {16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16, 16, 16, 16, 16, 16, 16, 16,
                                                     16};
    int32_t       r, c;

    for (r = 0; r < 64; ++r) {
        for (c = 0; c < 64; ++c) {
            temp_in[c] = input[r * 64 + c];
        }
        clamp_buf(temp_in, 64, (int8_t)(8 + 8));
        txfm(temp_in, buf + r * 64, cos_bit_row, stage_range);
        svt_av1_round_shift_array_c(buf + r * 64, 64, -shift[0]);
    }
    for (c = 0; c < 64; ++c) {
        for (r = 0; r < 64; ++r) {
            temp_in[r] = buf[r * 64 + c];
        }
        clamp_buf(temp_in, 64, (int8_t)(8 + 6 > 16 ? 8 + 6 : 16));
        txfm(temp_in, temp_out, cos_bit_col, stage_range);
        svt_av1_round_shift_array_c(temp_out, 64, -shift[1]);
        for (r = 0; r < 64; ++r) {
            pred[r * stride + c] =
                (uint8_t)clip_pixel_highbd(pred[r * stride + c] + temp_out[r], 8);
        }
    }
}

// ---- quantizer composition (Q0) --------------------------------------------
// Default (up-right diagonal) scan for 4x4, generated by the svt_aom_init_iscan
// formula (coefficients.c:345-363) specialized to W=H=4: square, odd diagonal
// r-increasing, even r-decreasing.
static void svtd_default_scan_4x4(int16_t* scan) {
    const int W = 4, H = 4;  // tx_size_wide/high[TX_4X4]
    int idx = 0;
    for (int d = 0; d < W + H - 1; ++d) {
        const int rlo  = (d - (W - 1)) > 0 ? (d - (W - 1)) : 0;
        const int rhi  = d < (H - 1) ? d : (H - 1);
        int       incr = (H > W) ? 1 : (W > H) ? 0 : (d & 1);
        if (incr) {
            for (int r = rlo; r <= rhi; ++r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        } else {
            for (int r = rhi; r >= rlo; --r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        }
    }
}

// Luma quantizer tables at sharpness == 0 (the default config makes the
// sharpness branch at md_config_process.c:117-124 inert), mirroring the luma
// rows of svt_av1_build_quantizer (md_config_process.c:106-135) verbatim.
typedef struct SvtdQuantTables {
    int16_t quant[2];        // y_quant[q][0..1]      (:130 via svt_aom_invert_quant)
    int16_t quant_shift[2];  // y_quant_shift[q][0..1] (:130 via svt_aom_invert_quant)
    int16_t quant_fp[2];     // y_quant_fp[q][0..1]    (:131)
    int16_t round_fp[2];     // y_round_fp[q][0..1]    (:127, :132)
    int16_t zbin[2];         // y_zbin[q][0..1]        (:133)
    int16_t round[2];        // y_round[q][0..1]       (:108, :134)
    int16_t dequant[2];      // y_dequant_qtx[q][0..1] (:135)
} SvtdQuantTables;

static void svtd_build_quantizer_luma(int q, SvtdQuantTables* t) {
    const int32_t qzbin_factor     = svt_aom_get_qzbin_factor(q, EB_EIGHT_BIT);  // :107
    const int32_t qrounding_factor = q == 0 ? 64 : 48;                           // :108
    for (int i = 0; i < 2; ++i) {
        const int32_t quant_qtx = i == 0 ? svt_aom_dc_quant_qtx(q, 0, EB_EIGHT_BIT)  // :128
                                         : svt_aom_ac_quant_qtx(q, 0, EB_EIGHT_BIT); // :129
        svt_aom_invert_quant(&t->quant[i], &t->quant_shift[i], quant_qtx);           // :130
        t->quant_fp[i] = (int16_t)((1 << 16) / quant_qtx);                           // :131
        t->round_fp[i] = (int16_t)((64 * quant_qtx) >> 7);                           // :127 + :132
        t->zbin[i]     = (int16_t)ROUND_POWER_OF_TWO(qzbin_factor * quant_qtx, 7);   // :133
        t->round[i]    = (int16_t)((qrounding_factor * quant_qtx) >> 7);             // :134
        t->dequant[i]  = (int16_t)quant_qtx;                                         // :135
    }
}

// TX_4X4 FP quantize entry = quantize_fp_helper_c at log_scale 0
// (full_loop.c:286-305, svt_av1_quantize_fp_c forwards verbatim). scan = the
// default scan; iscan/zbin/quant_shift are (void)'d inside the helper (qm/iqm
// NULL -> the non-QM branch).
static void svtd_quantize_fp_4x4(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                 TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    quantize_fp_helper_c(coeff, 16, t->zbin, t->round_fp, t->quant_fp, t->quant_shift, qcoeff,
                         dqcoeff, t->dequant, eob, scan, NULL, NULL, NULL, 0);
}

// TX_4X4 B quantize entry = svt_aom_quantize_b_c verbatim at log_scale 0
// (the non-QM dispatch inside av1_quantize_b_facade_ii, full_loop.c:202-218).
static void svtd_quantize_b_4x4(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    svt_aom_quantize_b_c(coeff, 16, t->zbin, t->round, t->quant, t->quant_shift, qcoeff, dqcoeff,
                         t->dequant, eob, scan, NULL, NULL, NULL, 0);
}

// ---- FR-series: frame loops gather REAL reconstructed top-right ------------
// when nTopRightPx > 0 (above[B..2B-1] = recon[(py-1)*fstride + px + B + i];
// M1 availability: the row above is fully reconstructed). Helper applied to
// the shared gather idiom.
static void svtd_gather_above(uint8_t* above, const uint8_t* recon, int fstride, int px, int py,
                              int bsz, int nTr) {
    for (int i = 0; i < bsz; ++i) above[i] = recon[(py - 1) * fstride + px + i];
    for (int i = 0; i < nTr; ++i) above[bsz + i] = recon[(py - 1) * fstride + px + bsz + i];
}

// ---- frame-policy composition (8x8 blocks, 2x2 grid = 16x16 frame) ---------
// Same D2 policy as the 4x4 version, SAD scored with sad8x8 semantics.


// ==== RE5 (the RD-lite wiring rung): the fast-path decision mirror ==========
// Mirrors the l6 rdliteDecide (see the l6 comment for the design + the
// reference citations: product_coding_loop.c:1008-:1016 the variance<<4
// distortion, rd_cost.c:526-:640 the rate, rd_cost.h:36-:38 RDCOST, the
// strict-< tie product_coding_loop.c:1458). The lambda is the l6 NAMED
// POLICY rdliteLambda: mirrors l6's reference-equivalent keyframe RD
// multiplier (rc_process.c: compute_rd_mult -> update_lambda, 8-bit KEY_FRAME:
// (int)((3.3 + 0.0015*qstep)*qstep*qstep) * 150 >> 7, minimum 1).
// Rate ctx = the l6 initRdliteFrameCtx syntax side: the
// kf-y table from svt_aom_default_kf_y_mode_cdf (md_rate_estimation.c:120-:
// 123) and the angle-delta table from default_angle_delta_cdf (:232-:234)
// via svtd_get_syntax_rate_from_cdf. The chroma UV decisions stay SAD this
// rung (the ratified rung boundary).
static int32_t svtd_rdlite_yrate[5][5][INTRA_MODES];
static int32_t svtd_rdlite_anglerate[DIRECTIONAL_MODES][2 * MAX_ANGLE_DELTA + 1];
static int svtd_rdlite_ready = 0;
static void svtd_rdlite_init(void) {
    if (svtd_rdlite_ready) return;
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 5; ++j)
            svtd_get_syntax_rate_from_cdf(svtd_rdlite_yrate[i][j], svt_aom_default_kf_y_mode_cdf[i][j], NULL);
    for (int d = 0; d < DIRECTIONAL_MODES; ++d)
        svtd_get_syntax_rate_from_cdf(svtd_rdlite_anglerate[d], default_angle_delta_cdf[d], NULL);
    svtd_rdlite_ready = 1;
}

// RDCOST (rd_cost.h:36-38) with ROUND_POWER_OF_TWO (definitions.h:457):
// (rate * rmult + 2^(9-1)) >> 9 + dist << RDDIV_BITS(7).
static int64_t svtd_rdcost(uint32_t lambda, uint64_t rate, uint64_t dist) {
    return ((((int64_t)rate * (int64_t)lambda) + 256) >> 9) + ((int64_t)dist << 7);
}

static int svtd_rdlite_decide(int B, int qindex, const uint8_t* src, const uint8_t* above,
                              int n_top, int n_topright, const uint8_t* left, int n_left,
                              int n_bottomleft, uint8_t al, int above_mode, int left_mode,
                              uint32_t* best_sad_out, int* best_delta_out) {
    svtd_rdlite_init();
    const int qstep = svt_aom_dc_quant_qtx(qindex, 0, EB_EIGHT_BIT);
    int64_t rdmult = (int64_t)((3.3 + 0.0015 * qstep) * qstep * qstep);
    rdmult = (rdmult * 150) >> 7;
    const uint32_t lambda = (uint32_t)(rdmult > 0 ? rdmult : 1);
    // get_kf_y_mode_ctx shape (entropy_coding.c:1004-1021): unavailable
    // neighbors arrive as DC_PRED (the caller seeds them).
    const int top_ctx = intra_mode_context[above_mode];
    const int left_ctx = intra_mode_context[left_mode];
    const TxSize ts = B == 4 ? TX_4X4 : B == 8 ? TX_8X8 : B == 16 ? TX_16X16 : B == 32 ? TX_32X32 : TX_64X64;
    uint32_t best_sad = 0;
    int64_t best_rd = 0;
    int best_mode = -1;
    int best_delta = 0;
    for (int m = 0; m <= PAETH_PRED; ++m) {
        // RE6: the 7-delta enumeration, the l6 rdliteDecide's exact shape -
        // the reference's angle_delta_count walk (mode_decision.c:3250-:3253,
        // angular_pred_level <= 2 && use_angle_delta ? 7 : 1) at OUR RUNG'S
        // angular-pred-level policy of 1 (the full {-3..+3} set, no level-2/3
        // skip), gated by av1_use_angle_delta (intra_prediction.h:214-216) =
        // bsize >= 8x8: at 4x4 NO delta variants (count 1, delta 0).
        const int directional = m >= V_PRED && m <= D67_PRED;
        const int delta_count = (directional && B >= 8) ? 7 : 1;
        for (int dc = 0; dc < delta_count; ++dc) {
            const int delta = delta_count == 1 ? 0 : dc - MAX_ANGLE_DELTA;
            uint8_t pred[4096];
            svtd_call_builder_tx(pred, m, delta, FILTER_INTRA_MODES, 0, above, n_top, n_topright, left,
                                 n_left, n_bottomleft, al, ts);
            uint32_t sse;
            int sum;
            svtd_variance_c(src, B, pred, B, B, B, &sse, &sum);
            const uint64_t variance = sse - (uint32_t)(((int64_t)sum * sum) / (B * B));
            const uint64_t luma_fast_dist = variance << 4;
            uint64_t rate = (uint64_t)svtd_rdlite_yrate[top_ctx][left_ctx][m];
            if (B >= 8 && m >= V_PRED && m <= D67_PRED) {
                // the reference's angular-mode cost at the candidate delta
                // (rd_cost.c:616-618)
                rate += (uint64_t)svtd_rdlite_anglerate[m - V_PRED][MAX_ANGLE_DELTA + delta];
            }
            const int64_t rd = svtd_rdcost(lambda, rate, luma_fast_dist);
            // the SAD stays as bookkeeping (the l6 ModeDecision::sad field)
            const uint32_t sad = svt_nxm_sad_kernel_helper_c(src, B, pred, B, B, B);
            if (best_mode < 0 || rd < best_rd) {
                best_rd = rd;
                best_sad = sad;
                best_mode = m;
                best_delta = delta;
            }
        }
    }
    *best_sad_out = best_sad;
    *best_delta_out = best_delta;
    return best_mode;
}
static void svtd_frame_auto_8x8_blocks(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes) {
    const int fstride = 16;
    const int gridW = 2, gridH = 2;
    const int bsz = 8;
    memset(recon, 0, 256);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[17] = {0};
            uint8_t left[17] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[64];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * fstride + px + j];

            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. Lossless walk: lambda 0.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(bsz, 0, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;

            uint8_t pred[64];
            svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft,
                                 0, al, TX_8X8);
            int16_t res[64];
            for (int i = 0; i < 64; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[64];
            svtd_fwd2d8x8(res, bsz, cb, svt_av1_fdct8_new);
            for (int i = 0; i < 64; ++i) coeffs[(by * gridW + bx) * 64 + i] = cb[i];
            svtd_inv2dadd8x8(cb, pred, bsz, svt_av1_idct8_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * fstride + px + j] = pred[i * bsz + j];
        }
    }
}

// ---- FR fixture loop: D2 policy, 4x4 blocks, 4x4 grid = 16x16 frame --------
// svtd_frame_auto_8x8 generalized to gridW=gridH=4, fstride=16 (real
// top-right gather via svtd_gather_above).
static void svtd_frame_auto_4x4_16x16(const uint8_t* src, uint8_t* recon, int32_t* coeffs,
                                      int* modes) {
    const int fstride = 16;
    const int gridW = 4, gridH = 4;
    memset(recon, 0, 256);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 4, py = by * 4;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 4 : 0;
            const int nLeft = hasLeft ? 4 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 4 : 0;
            uint8_t above[9] = {0};
            uint8_t left[9] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, 4, nTr);
            if (hasLeft) for (int i = 0; i < 4; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            const uint8_t srcblk[16] = {
                src[(py + 0) * fstride + px + 0], src[(py + 0) * fstride + px + 1],
                src[(py + 0) * fstride + px + 2], src[(py + 0) * fstride + px + 3],
                src[(py + 1) * fstride + px + 0], src[(py + 1) * fstride + px + 1],
                src[(py + 1) * fstride + px + 2], src[(py + 1) * fstride + px + 3],
                src[(py + 2) * fstride + px + 0], src[(py + 2) * fstride + px + 1],
                src[(py + 2) * fstride + px + 2], src[(py + 2) * fstride + px + 3],
                src[(py + 3) * fstride + px + 0], src[(py + 3) * fstride + px + 1],
                src[(py + 3) * fstride + px + 2], src[(py + 3) * fstride + px + 3]};
            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. q = 0.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(4, 0, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;
            uint8_t pred[16];
            svtd_call_builder(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft, 0, al);
            int16_t res[16];
            for (int i = 0; i < 16; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[16];
            svtd_fwd2d4x4(res, 4, cb, svt_av1_fdct4_new);
            for (int i = 0; i < 16; ++i) coeffs[(by * gridW + bx) * 16 + i] = cb[i];
            svtd_inv2dadd4x4(cb, pred, 4, svt_av1_idct4_new);
            for (int i = 0; i < 16; ++i) recon[(py + (i >> 2)) * fstride + px + (i & 3)] = pred[i];
        }
    }
}

// ---- Q2 frame composition: D2 policy + fixed-qindex quantization -----------
// Same loop as svtd_frame_auto_8x8 (4x4 blocks), with the FP quantizer wired
// in: qcoeff = coded coeffs, dqcoeff feeds the inverse. Fixed qindex per run
// (no rate control).
static void svtd_frame_auto_4x4_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes,
                                  int qindex) {
    const int fstride = 8;
    const int gridW = 2, gridH = 2;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan[16];
    svtd_default_scan_4x4(scan);
    memset(recon, 0, 64);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 4, py = by * 4;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 4 : 0;
            const int nLeft = hasLeft ? 4 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 4 : 0;
            uint8_t above[9] = {0};
            uint8_t left[9] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, 4, nTr);
            if (hasLeft) for (int i = 0; i < 4; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            const uint8_t srcblk[16] = {
                src[(py + 0) * fstride + px + 0], src[(py + 0) * fstride + px + 1],
                src[(py + 0) * fstride + px + 2], src[(py + 0) * fstride + px + 3],
                src[(py + 1) * fstride + px + 0], src[(py + 1) * fstride + px + 1],
                src[(py + 1) * fstride + px + 2], src[(py + 1) * fstride + px + 3],
                src[(py + 2) * fstride + px + 0], src[(py + 2) * fstride + px + 1],
                src[(py + 2) * fstride + px + 2], src[(py + 2) * fstride + px + 3],
                src[(py + 3) * fstride + px + 0], src[(py + 3) * fstride + px + 1],
                src[(py + 3) * fstride + px + 2], src[(py + 3) * fstride + px + 3]};
            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. q = qindex.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(4, qindex, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;
            // RE7: the composition runs at the DERIVED type, q-gated (the
            // decoder's q0 rule). The per-pass selection matches the fs2
            // drive note (ADST_DCT = column ADST + row DCT).
            const int ltx = (qindex > 0) ? svtd_intra_luma_tx_type(mode, TX_4X4) : DCT_DCT;
            const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
            const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
            uint8_t pred[16];
            svtd_call_builder(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft, 0, al);
            int16_t res[16];
            for (int i = 0; i < 16; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[16];
            svtd_fwd2d4x4_t(res, 4, cb, adstCol ? svt_av1_fadst4_new : svt_av1_fdct4_new,
                            adstRow ? svt_av1_fadst4_new : svt_av1_fdct4_new);
            TranLow qc[16], dq[16];
            uint16_t eob = 0;
            svtd_quantize_fp_4x4(cb, &t, scan, qc, dq, &eob);
            for (int i = 0; i < 16; ++i) coeffs[(by * gridW + bx) * 16 + i] = qc[i];
            svtd_inv2dadd4x4_t(dq, pred, 4, adstRow ? svt_av1_iadst4_new : svt_av1_idct4_new,
                               adstCol ? svt_av1_iadst4_new : svt_av1_idct4_new);
            for (int i = 0; i < 16; ++i) recon[(py + (i >> 2)) * fstride + px + (i & 3)] = pred[i];
        }
    }
}

// Default (up-right diagonal) scan for 8x8, same svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=8.
static void svtd_default_scan_8x8(int16_t* scan) {
    const int W = 8, H = 8;  // tx_size_wide/high[TX_8X8]
    int idx = 0;
    for (int d = 0; d < W + H - 1; ++d) {
        const int rlo  = (d - (W - 1)) > 0 ? (d - (W - 1)) : 0;
        const int rhi  = d < (H - 1) ? d : (H - 1);
        int       incr = (H > W) ? 1 : (W > H) ? 0 : (d & 1);
        if (incr) {
            for (int r = rlo; r <= rhi; ++r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        } else {
            for (int r = rhi; r >= rlo; --r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        }
    }
}

// TX_8X8 FP quantize entry: quantize_fp_helper_c at n_coeffs=64, log_scale 0
// (log_scale = av1_get_tx_scale_tab[TX_8X8] = 0, full_loop.c:22 + :1617).
static void svtd_quantize_fp_8x8(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                 TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    quantize_fp_helper_c(coeff, 64, t->zbin, t->round_fp, t->quant_fp, t->quant_shift, qcoeff,
                         dqcoeff, t->dequant, eob, scan, NULL, NULL, NULL, 0);
}

// TX_8X8 B quantize entry: svt_aom_quantize_b_c verbatim at log_scale 0.
static void svtd_quantize_b_8x8(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    svt_aom_quantize_b_c(coeff, 64, t->zbin, t->round, t->quant, t->quant_shift, qcoeff, dqcoeff,
                         t->dequant, eob, scan, NULL, NULL, NULL, 0);
}

// TX_16X16 FP quantize entry: quantize_fp_helper_c at n_coeffs=256, log_scale
// 0 (av1_get_tx_scale_tab[TX_16X16] = 0, full_loop.c:22 + :1617).
static void svtd_quantize_fp_16x16(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                   TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    quantize_fp_helper_c(coeff, 256, t->zbin, t->round_fp, t->quant_fp, t->quant_shift, qcoeff,
                         dqcoeff, t->dequant, eob, scan, NULL, NULL, NULL, 0);
}

// TX_16X16 B quantize entry: svt_aom_quantize_b_c verbatim at log_scale 0.
static void svtd_quantize_b_16x16(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                  TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    svt_aom_quantize_b_c(coeff, 256, t->zbin, t->round, t->quant, t->quant_shift, qcoeff, dqcoeff,
                         t->dequant, eob, scan, NULL, NULL, NULL, 0);
}

// TX_32X32 FP quantize entry (L0): quantize_fp_helper_c at n_coeffs=1024,
// log_scale 1 (av1_get_tx_scale_tab[TX_32X32] = 1, full_loop.c:22). The
// helper consumes log_scale in its own arithmetic (full_loop.c:228 rounding
// ROUND_POWER_OF_TWO, :244 threshold << (1+log_scale), :246 >> (16-log_scale),
// :249 dq >> log_scale) - the escalated values are proven by these gate lines
// BEFORE any host port.
static void svtd_quantize_fp_32x32(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                   TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    quantize_fp_helper_c(coeff, 1024, t->zbin, t->round_fp, t->quant_fp, t->quant_shift, qcoeff,
                         dqcoeff, t->dequant, eob, scan, NULL, NULL, NULL, 1);
}

// TX_32X32 B quantize entry: svt_aom_quantize_b_c at log_scale 1
// (full_loop.c:36 zbins ROUND_POWER_OF_TWO, :67 round add, :69-70
// >> (16-log_scale+AOM_QM_BITS), :74 dq >> log_scale).
static void svtd_quantize_b_32x32(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                  TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    svt_aom_quantize_b_c(coeff, 1024, t->zbin, t->round, t->quant, t->quant_shift, qcoeff, dqcoeff,
                         t->dequant, eob, scan, NULL, NULL, NULL, 1);
}

// ---- QW1 frame composition: 8x8 D-policy + fixed-qindex quantization ------
// Same loop as svtd_frame_auto_8x8_blocks (8x8 blocks, D2 policy), with the
// FP quantizer wired in at n_coeffs=64/log_scale 0: qcoeff = coded coeffs,
// dqcoeff feeds the inverse. Fixed qindex per run (no rate control).
static void svtd_frame_auto_8x8_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes,
                                  int qindex) {
    const int fstride = 16;
    const int gridW = 2, gridH = 2;
    const int bsz = 8;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan8[64];
    svtd_default_scan_8x8(scan8);
    memset(recon, 0, 256);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[17] = {0};
            uint8_t left[17] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[64];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * fstride + px + j];

            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. Q walk: the drive's qindex.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(bsz, qindex, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;

            // RE7: the composition runs at the DERIVED type, q-gated (the
            // decoder's q0 rule; the per-pass note at the fs2 drive).
            const int ltx = (qindex > 0) ? svtd_intra_luma_tx_type(mode, TX_8X8) : DCT_DCT;
            const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
            const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
            uint8_t pred[64];
            svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft,
                                 0, al, TX_8X8);
            int16_t res[64];
            for (int i = 0; i < 64; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[64];
            svtd_fwd2d8x8_t(res, bsz, cb, adstCol ? svt_av1_fadst8_new : svt_av1_fdct8_new,
                            adstRow ? svt_av1_fadst8_new : svt_av1_fdct8_new);
            TranLow qc[64], dq[64];
            uint16_t eob = 0;
            svtd_quantize_fp_8x8(cb, &t, scan8, qc, dq, &eob);
            for (int i = 0; i < 64; ++i) coeffs[(by * gridW + bx) * 64 + i] = qc[i];
            svtd_inv2dadd8x8_t(dq, pred, bsz, adstRow ? svt_av1_iadst8_new : svt_av1_idct8_new,
                               adstCol ? svt_av1_iadst8_new : svt_av1_idct8_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * fstride + px + j] = pred[i * bsz + j];
        }
    }
}

// ---- C7: 16x16 frame-policy composition (2x2 grid of 16x16 = 32x32) -------
// Same D2 policy as the smaller variants, TX_16X16 column; REAL recon
// top-right gather via svtd_gather_above (fstride 32). Row-1 blocks predict
// from the reconstructed ramp row 15; block (bx=0, by=1) is the only nTr>0
// block and its SAD consumes above[16..31].
static void svtd_default_scan_16x16(int16_t* scan);  // defined with the Q0 scan block below

static void svtd_frame_auto_16x16_blocks(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes,
                                         int* deltas, int qindex) {
    const int fstride = 32;
    const int gridW = 2, gridH = 2;
    const int bsz = 16;
    memset(recon, 0, 1024);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[33] = {0};
            uint8_t left[33] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[256];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * fstride + px + j];

            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. Lossless walk: lambda 0.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(bsz, qindex, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;
            deltas[by * gridW + bx] = bdelta;  // RE6: the chosen delta flows to the bsf1/ecfrm emitters

            uint8_t pred[256];
            svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft,
                                 0, al, TX_16X16);
            int16_t res[256];
            for (int i = 0; i < 256; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[256];
            svtd_fwd2d16x16(res, bsz, cb, svt_av1_fdct16_new);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = cb[i];
            svtd_inv2dadd16x16(cb, pred, bsz, svt_av1_idct16_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * fstride + px + j] = pred[i * bsz + j];
        }
    }
}

// Q variant: same loop with the FP quantizer wired at a fixed qindex
// (n_coeffs=256, log_scale 0).
static void svtd_frame_auto_16x16_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes,
                                    int qindex, int* deltas) {
    const int gridW = 2, gridH = 2;
    const int bsz = 16;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan16[256];
    svtd_default_scan_16x16(scan16);
    memset(recon, 0, 1024);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[33] = {0};
            uint8_t left[33] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, 32, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * 32 + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * 32 + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[256];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * 32 + px + j];

            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. Q walk: the drive's qindex.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(bsz, qindex, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;
            deltas[by * gridW + bx] = bdelta;  // RE6: the chosen delta (the bsf1q emitter reads it)

            // RE7: the composition runs at the DERIVED type, q-gated.
            const int ltx = (qindex > 0) ? svtd_intra_luma_tx_type(mode, TX_16X16) : DCT_DCT;
            const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
            const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
            uint8_t pred[256];
            svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft,
                                 0, al, TX_16X16);
            int16_t res[256];
            for (int i = 0; i < 256; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[256];
            svtd_fwd2d16x16_t(res, bsz, cb, adstCol ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                              adstRow ? svt_av1_fadst16_new : svt_av1_fdct16_new);
            TranLow qc[256], dq[256];
            uint16_t eob = 0;
            svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = qc[i];
            svtd_inv2dadd16x16_t(dq, pred, bsz, adstRow ? svt_av1_iadst16_new : svt_av1_idct16_new,
                                 adstCol ? svt_av1_iadst16_new : svt_av1_idct16_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * 32 + px + j] = pred[i * bsz + j];
        }
    }
}

// ---- HK3: forced-mode 16x16 frame composition (closes the C7b gap) --------
// Mirrors svtd_frame_v_dct_8x8 (F1 pattern) at TX_16X16: V_PRED forced + DCT,
// 2x2 grid of 16x16 over the f16 fixture, M1 availability with the REAL recon
// top-right gather. recon == source (the 16x16 fwd/inv roundtrip is exact);
// the coeffs carry the pin (fwd of src minus the forced-mode prediction).
static void svtd_frame_v_dct_16x16(const uint8_t* src, uint8_t* recon, int32_t* coeffs) {
    const int fstride = 32;
    const int gridW = 2, gridH = 2;
    memset(recon, 0, 1024);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16, py = by * 16;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 16 : 0;
            const int nLeft = hasLeft ? 16 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 16 : 0;
            uint8_t above[33] = {0};
            uint8_t left[33] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, 16, nTr);
            if (hasLeft) for (int i = 0; i < 16; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];
            uint8_t pred[256];
            svtd_call_builder_tx(pred, V_PRED, 0, FILTER_INTRA_MODES, 0, above, nTop, nTr, left,
                                 nLeft, 0, al, TX_16X16);
            int16_t res[256];
            for (int i = 0; i < 256; ++i)
                res[i] = (int16_t)(src[(py + (i >> 4)) * fstride + px + (i & 15)] - pred[i]);
            int32_t cb[256];
            svtd_fwd2d16x16(res, 16, cb, svt_av1_fdct16_new);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = cb[i];
            svtd_inv2dadd16x16(cb, pred, 16, svt_av1_idct16_new);
            for (int i = 0; i < 256; ++i)
                recon[(py + (i >> 4)) * fstride + px + (i & 15)] = pred[i];
        }
    }
}

// Q variant: forced V_PRED + DCT + FP quantizer at a fixed qindex
// (n_coeffs=256, log_scale 0); qcoeff = coded coeffs, dqcoeff feeds the
// inverse, so recon carries real quantization loss.
static void svtd_frame_v_dct_16x16_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int qindex) {
    const int gridW = 2, gridH = 2;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan16[256];
    svtd_default_scan_16x16(scan16);
    memset(recon, 0, 1024);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16, py = by * 16;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 16 : 0;
            const int nLeft = hasLeft ? 16 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 16 : 0;
            uint8_t above[33] = {0};
            uint8_t left[33] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, 32, px, py, 16, nTr);
            if (hasLeft) for (int i = 0; i < 16; ++i) left[i] = recon[(py + i) * 32 + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * 32 + px - 1];
            uint8_t pred[256];
            svtd_call_builder_tx(pred, V_PRED, 0, FILTER_INTRA_MODES, 0, above, nTop, nTr, left,
                                 nLeft, 0, al, TX_16X16);
            int16_t res[256];
            for (int i = 0; i < 256; ++i)
                res[i] = (int16_t)(src[(py + (i >> 4)) * 32 + px + (i & 15)] - pred[i]);
            int32_t cb[256];
            // RE7: the forced-V composition derives ADST_DCT at q > 0
            // (V_PRED's g_intra_mode_to_tx_type row, mode_decision.c:2960);
            // DCT at q0 (the decoder's q0 rule). The fixture name's "dct"
            // tail now means the q0 lossless variant only.
            const int ltx = (qindex > 0) ? svtd_intra_luma_tx_type(V_PRED, TX_16X16) : DCT_DCT;
            const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
            const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
            svtd_fwd2d16x16_t(res, 16, cb, adstCol ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                              adstRow ? svt_av1_fadst16_new : svt_av1_fdct16_new);
            TranLow qc[256], dq[256];
            uint16_t eob = 0;
            svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = qc[i];
            svtd_inv2dadd16x16_t(dq, pred, 16, adstRow ? svt_av1_iadst16_new : svt_av1_idct16_new,
                                 adstCol ? svt_av1_iadst16_new : svt_av1_idct16_new);
            for (int i = 0; i < 256; ++i)
                recon[(py + (i >> 4)) * 32 + px + (i & 15)] = pred[i];
        }
    }
}

// Default (up-right diagonal) scan for 32x32 (L0), svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=32.
static void svtd_default_scan_32x32(int16_t* scan) {
    const int W = 32, H = 32;  // tx_size_wide/high[TX_32X32]
    int idx = 0;
    for (int d = 0; d < W + H - 1; ++d) {
        const int rlo  = (d - (W - 1)) > 0 ? (d - (W - 1)) : 0;
        const int rhi  = d < (H - 1) ? d : (H - 1);
        int       incr = (H > W) ? 1 : (W > H) ? 0 : (d & 1);
        if (incr) {
            for (int r = rlo; r <= rhi; ++r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        } else {
            for (int r = rhi; r >= rlo; --r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        }
    }
}

// ---- gen_inv_stage_range 32x32/64x64 gate lines (L0) -----------------------
// svt_av1_gen_inv_stage_range (inv_transforms.c:44) at bd=8:
// opt_range_row/col = 16 (:49-51); inv_start_range[TX_32X32] = 7,
// [TX_64X64] = 7 (inv_transforms.h:221-222); shift = inv_shift_32x32/64x64 =
// {-2, -4} (inv_transforms.c:21-22). Stage counts (av1_txfm_stage_num_list,
// inv_transforms.h:197-206): DCT32 = 10, ADST32 = 10, DCT64 = 12; ADST64 is
// TXFM_TYPE_INVALID (av1_txfm_type_ls[4], inv_transforms.h:196) - only
// DCT_DCT is legal at TX_64X64 in this tree.
static void svtd_gen_inv_range_32x32(void) {
    const int opt_range       = 16;  // bd=8
    const int stage_num_dct   = 10;
    const int stage_num_adst  = 10;
    printf("gen_inv_range_32x32_dct:");
    for (int i = 0; i < stage_num_dct; ++i) printf(" %d", opt_range);
    printf("\n");
    printf("gen_inv_range_32x32_adst:");
    for (int i = 0; i < stage_num_adst; ++i) printf(" %d", opt_range);
    printf("\n");
}

static void svtd_gen_inv_range_64x64(void) {
    const int opt_range     = 16;  // bd=8
    const int stage_num_dct = 12;
    printf("gen_inv_range_64x64_dct:");
    for (int i = 0; i < stage_num_dct; ++i) printf(" %d", opt_range);
    printf("\n");
}

// ---- L6: 32x32 frame-policy composition (2x2 grid of 32x32 = 64x64 frame) -
// Same D2 policy, TX_32X32 column; REAL recon top-right gather via
// svtd_gather_above (fstride 64). Rows 32-63 of the frame are zero.
static void svtd_frame_auto_32x32_blocks(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes) {
    const int fstride = 64;
    const int gridW = 2, gridH = 2;
    const int bsz = 32;
    memset(recon, 0, 4096);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[65] = {0};
            uint8_t left[65] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[1024];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * fstride + px + j];

            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. Lossless walk: lambda 0.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(bsz, 0, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;

            uint8_t pred[1024];
            svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft,
                                 0, al, TX_32X32);
            int16_t res[1024];
            for (int i = 0; i < 1024; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[1024];
            svtd_fwd2d32x32(res, bsz, cb, svt_av1_fdct32_new);
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 1024 + i] = cb[i];
            svtd_inv2dadd32x32(cb, pred, bsz, svt_av1_idct32_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * fstride + px + j] = pred[i * bsz + j];
        }
    }
}

// Q variant (log_scale 1).
static void svtd_frame_auto_32x32_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes,
                                    int qindex) {
    const int gridW = 2, gridH = 2;
    const int bsz = 32;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan32[1024];
    svtd_default_scan_32x32(scan32);
    memset(recon, 0, 4096);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[65] = {0};
            uint8_t left[65] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, 64, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * 64 + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * 64 + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[1024];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * 64 + px + j];

            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. Q walk: the drive's qindex.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(bsz, qindex, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;

            uint8_t pred[1024];
            svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft,
                                 0, al, TX_32X32);
            int16_t res[1024];
            for (int i = 0; i < 1024; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[1024];
            svtd_fwd2d32x32(res, bsz, cb, svt_av1_fdct32_new);
            TranLow qc[1024], dq[1024];
            uint16_t eob = 0;
            svtd_quantize_fp_32x32(cb, &t, scan32, qc, dq, &eob);
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 1024 + i] = qc[i];
            svtd_inv2dadd32x32(dq, pred, bsz, svt_av1_idct32_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * 64 + px + j] = pred[i * bsz + j];
        }
    }
}

// Forced-mode (V_PRED + DCT) 32x32 frame composition (HK3 pattern, avoids the
// C7b gap for Recon32x32/Recon32x32Q).
static void svtd_frame_v_dct_32x32(const uint8_t* src, uint8_t* recon, int32_t* coeffs) {
    const int fstride = 64;
    const int gridW = 2, gridH = 2;
    memset(recon, 0, 4096);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16 * 2, py = by * 32;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 32 : 0;
            const int nLeft = hasLeft ? 32 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 32 : 0;
            uint8_t above[65] = {0};
            uint8_t left[65] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, 32, nTr);
            if (hasLeft) for (int i = 0; i < 32; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];
            uint8_t pred[1024];
            svtd_call_builder_tx(pred, V_PRED, 0, FILTER_INTRA_MODES, 0, above, nTop, nTr, left,
                                 nLeft, 0, al, TX_32X32);
            int16_t res[1024];
            for (int i = 0; i < 1024; ++i)
                res[i] = (int16_t)(src[(py + (i >> 5)) * fstride + px + (i & 31)] - pred[i]);
            int32_t cb[1024];
            svtd_fwd2d32x32(res, 32, cb, svt_av1_fdct32_new);
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 1024 + i] = cb[i];
            svtd_inv2dadd32x32(cb, pred, 32, svt_av1_idct32_new);
            for (int i = 0; i < 1024; ++i)
                recon[(py + (i >> 5)) * fstride + px + (i & 31)] = pred[i];
        }
    }
}

// Q variant of forced-mode.
static void svtd_frame_v_dct_32x32_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int qindex) {
    const int gridW = 2, gridH = 2;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan32[1024];
    svtd_default_scan_32x32(scan32);
    memset(recon, 0, 4096);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 32, py = by * 32;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 32 : 0;
            const int nLeft = hasLeft ? 32 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 32 : 0;
            uint8_t above[65] = {0};
            uint8_t left[65] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, 64, px, py, 32, nTr);
            if (hasLeft) for (int i = 0; i < 32; ++i) left[i] = recon[(py + i) * 64 + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * 64 + px - 1];
            uint8_t pred[1024];
            svtd_call_builder_tx(pred, V_PRED, 0, FILTER_INTRA_MODES, 0, above, nTop, nTr, left,
                                 nLeft, 0, al, TX_32X32);
            int16_t res[1024];
            for (int i = 0; i < 1024; ++i)
                res[i] = (int16_t)(src[(py + (i >> 5)) * 64 + px + (i & 31)] - pred[i]);
            int32_t cb[1024];
            svtd_fwd2d32x32(res, 32, cb, svt_av1_fdct32_new);
            TranLow qc[1024], dq[1024];
            uint16_t eob = 0;
            svtd_quantize_fp_32x32(cb, &t, scan32, qc, dq, &eob);
            for (int i = 0; i < 1024; ++i) coeffs[(by * gridW + bx) * 1024 + i] = qc[i];
            svtd_inv2dadd32x32(dq, pred, 32, svt_av1_idct32_new);
            for (int i = 0; i < 1024; ++i)
                recon[(py + (i >> 5)) * 64 + px + (i & 31)] = pred[i];
        }
    }
}

// Default (up-right diagonal) scan for 64x64 (L7), svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=64.
static void svtd_default_scan_64x64(int16_t* scan) {
    const int W = 64, H = 64;  // tx_size_wide/high[TX_64X64]
    int idx = 0;
    for (int d = 0; d < W + H - 1; ++d) {
        const int rlo  = (d - (W - 1)) > 0 ? (d - (W - 1)) : 0;
        const int rhi  = d < (H - 1) ? d : (H - 1);
        int       incr = (H > W) ? 1 : (W > H) ? 0 : (d & 1);
        if (incr) {
            for (int r = rlo; r <= rhi; ++r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        } else {
            for (int r = rhi; r >= rlo; --r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        }
    }
}

// ---- FS2: THE TX_64X64 SCAN-CONTRACT SETTLE (pinned against SVT's own C) ---
// The TX_64X64 coefficient-coding domain is the ADJUSTED 32x32 (the top-left
// quadrant of the 64x64 matrix), end to end in the pinned tree:
//   1. av1_get_max_eob(TX_64X64) = 1024 (inv_transforms.h:129-137); the
//      quantize runs n_coeffs = 1024 (full_loop.c:1262).
//   2. The scan pool at TX_64X64 is generated with W = H = 32, n = 1024
//      (svt_aom_init_iscan, coefficients.c:331-337) -> the default scan is
//      the 32x32-grid up-right diagonal (values r*32 + c, 0..1023),
//      indexing a 32-WIDE buffer (coefficients.c:364).
//   3. The fwd wrapper COMPACTS in place: rows 1..31 memcpy'd from row*64
//      to row*32 (svt_handle_transform64x64_N2_N4_c, transforms.c:2700-2707,
//      called at transforms.c:2916) - the quantize/token coeff buffer at
//      TX_64X64 IS the 32-wide compacted top-left quadrant.
//   4. The inverse takes the 32-WIDE 1024-entry input and remaps it into the
//      zero-padded 64x64 internally (svt_av1_inv_txfm2d_add_64x64_c,
//      inv_transforms.c:2615-2628, the verbatim comment).
//   5. The token chain folds 64 -> 32 via get_txb_bwl/wide/high
//      (common_utils.h:115-128); the nz-map LUT row aliases the 32x32 table
//      (coefficients.c:274).
// THE QC-BUFFER CONTRACT (documented here; the seam the court named):
//   the token chain at TX_64X64 consumes a 32-WIDE 1024-entry COMPACTED
//   buffer (qc32[r*32 + c] = qc64[r*64 + c], r,c < 32) with the normative
//   1024-position scan below; the quantize is n_coeffs = 1024 over the same
//   compacted buffer (NOT the 4096-wide buffer the l3 f64/b64 gate lines
//   pin - those stay as the l3 64-wide facade artifacts). Coefficients
//   outside the top-left 32x32 are never quantized nor coded (the decoder
//   zero-fills them: the recon contract below); the recon path expands the
//   compacted dqcoeff into a 64-wide zeroed array before the l3 inv64 -
//   reproducing svt_av1_inv_txfm2d_add_64x64_c's internal remap exactly.
// This drive IS the settle: it runs the vendored quantize_fp_helper_c +
// svt_av1_idct64_new on the compacted domain and the fs264_recon gate line
// pins the result; FS5's real-decoder decode gives the final content-1:1
// proof.
static void svtd_default_scan_64x64_token(int16_t* scan) {
    // svt_aom_init_iscan at TX_64X64 (coefficients.c:331-337, 349-363):
    // n = 1024, W = H = tx_size_wide/high capped at 32 -> the same
    // up-right diagonal formula as the 32x32 grid.
    const int W = 32, H = 32;
    int idx = 0;
    for (int d = 0; d < W + H - 1; ++d) {
        const int rlo  = (d - (W - 1)) > 0 ? (d - (W - 1)) : 0;
        const int rhi  = d < (H - 1) ? d : (H - 1);
        int       incr = (H > W) ? 1 : (W > H) ? 0 : (d & 1);
        if (incr) {
            for (int r = rlo; r <= rhi; ++r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        } else {
            for (int r = rhi; r >= rlo; --r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        }
    }
}

// TX_64X64 FP quantize entry (L7): quantize_fp_helper_c at n_coeffs=4096,
// log_scale 2 (av1_get_tx_scale_tab[TX_64X64] = 2, full_loop.c:22).
static void svtd_quantize_fp_64x64(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                   TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    quantize_fp_helper_c(coeff, 4096, t->zbin, t->round_fp, t->quant_fp, t->quant_shift, qcoeff,
                         dqcoeff, t->dequant, eob, scan, NULL, NULL, NULL, 2);
}

// FS2: the EMISSION quantize at TX_64X64 - the vendored call shape:
// n_coeffs = av1_get_max_eob(TX_64X64) = 1024 (full_loop.c:1262 +
// inv_transforms.h:129-137) over the COMPACTED 32-wide buffer with the
// normative 32x32-grid scan (coefficients.c:331-337, 364). The l3
// svtd_quantize_fp_64x64 above stays the 4096-wide facade artifact.
static void svtd_quantize_fp_64x64_token(const TranLow* coeff, const SvtdQuantTables* t,
                                         const int16_t* scan, TranLow* qcoeff, TranLow* dqcoeff,
                                         uint16_t* eob) {
    quantize_fp_helper_c(coeff, 1024, t->zbin, t->round_fp, t->quant_fp, t->quant_shift, qcoeff,
                         dqcoeff, t->dequant, eob, scan, NULL, NULL, NULL, 2);
}

// TX_64X64 B quantize entry: svt_aom_quantize_b_c at log_scale 2.
static void svtd_quantize_b_64x64(const TranLow* coeff, const SvtdQuantTables* t, const int16_t* scan,
                                  TranLow* qcoeff, TranLow* dqcoeff, uint16_t* eob) {
    svt_aom_quantize_b_c(coeff, 4096, t->zbin, t->round, t->quant, t->quant_shift, qcoeff, dqcoeff,
                         t->dequant, eob, scan, NULL, NULL, NULL, 2);
}

// ---- CH3: chroma frame-policy composition (4:2:0) --------------------------
// UV plane 32x32 (the 4:2:0 box average ((sum+2)>>2) of a 64x64 luma fixture
// with rows 0-31 = ramp x+y+1 and rows 32-63 = 0 -> UV rows 0-15 =
// 2*(i+j+2), rows 16-31 = 0), 2x2 grid of 16x16 UV blocks. SVT chroma
// dispatch: candidate uv_mode folds to the luma primitive set via g_uv2y
// (get_uv_mode, common_utils.h:130-133) and the builder never sees FI
// (enc_intra_prediction.c:641). The D2 policy scores the 13 folded
// candidates (uv modes 0..12; UV_CFL_PRED is NOT a candidate - the
// mode-decision CFL combine is out of scope, its prediction-surface fold is
// DC and DC_PRED is a candidate; policy named). Neighbor modes stored as UV
// modes (numerically the folded values, so the smooth check in the shim
// matches svt_aom_is_smooth's uv_mode set). REAL recon top-right gather.
static void svtd_frame_chroma_auto_16x16_blocks(const uint8_t* src, uint8_t* recon, int32_t* coeffs,
                                                int* modes) {
    const int fstride = 32;
    const int gridW = 2, gridH = 2;
    const int bsz = 16;
    memset(recon, 0, 1024);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[33] = {0};
            uint8_t left[33] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            // chroma filt_type source: chroma_above_mbmi / chroma_left_mbmi
            // (enc_intra_prediction.c:28-33); the smooth test on uv_mode
            // (intra_prediction.c:139-140) is numerically the luma smooth
            // set because UV_SMOOTH_* folds to SMOOTH_* (g_uv2y).
            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == UV_SMOOTH_PRED || aboveMode == UV_SMOOTH_V_PRED ||
                               aboveMode == UV_SMOOTH_H_PRED) ||
                              (leftMode == UV_SMOOTH_PRED || leftMode == UV_SMOOTH_V_PRED ||
                               leftMode == UV_SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[256];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * fstride + px + j];

            // D2 policy over the UV candidate set: uv modes 0..12 folded via
            // g_uv2y (identity on 0..12); CFL excluded as a candidate.
            uint32_t best_sad = 0;
            int mode = -1;
            for (int m = 0; m < UV_CFL_PRED; ++m) {
                uint8_t pred[256];
                svtd_call_builder_tx(pred, g_uv2y[m], 0, FILTER_INTRA_MODES, 0, above, nTop, nTr,
                                     left, nLeft, 0, al, TX_16X16);
                const uint32_t sad = svt_nxm_sad_kernel_helper_c(srcblk, bsz, pred, bsz, bsz, bsz);
                if (mode < 0 || sad < best_sad) { best_sad = sad; mode = m; }
            }
            modes[by * gridW + bx] = mode;

            uint8_t pred[256];
            svtd_call_builder_tx(pred, g_uv2y[mode], 0, FILTER_INTRA_MODES, 0, above, nTop, nTr,
                                 left, nLeft, 0, al, TX_16X16);
            int16_t res[256];
            for (int i = 0; i < 256; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[256];
            svtd_fwd2d16x16(res, bsz, cb, svt_av1_fdct16_new);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = cb[i];
            svtd_inv2dadd16x16(cb, pred, bsz, svt_av1_idct16_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * fstride + px + j] = pred[i * bsz + j];
        }
    }
}

static void svtd_frame_chroma_auto_16x16_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs,
                                           int* modes, int qindex) {
    const int fstride = 32;
    const int gridW = 2, gridH = 2;
    const int bsz = 16;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan16[256];
    svtd_default_scan_16x16(scan16);
    memset(recon, 0, 1024);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[33] = {0};
            uint8_t left[33] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : UV_DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : UV_DC_PRED;
            svtd_filt_type = ((aboveMode == UV_SMOOTH_PRED || aboveMode == UV_SMOOTH_V_PRED ||
                               aboveMode == UV_SMOOTH_H_PRED) ||
                              (leftMode == UV_SMOOTH_PRED || leftMode == UV_SMOOTH_V_PRED ||
                               leftMode == UV_SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[256];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * fstride + px + j];

            uint32_t best_sad = 0;
            int mode = -1;
            for (int m = 0; m < UV_CFL_PRED; ++m) {
                uint8_t pred[256];
                svtd_call_builder_tx(pred, g_uv2y[m], 0, FILTER_INTRA_MODES, 0, above, nTop, nTr,
                                     left, nLeft, 0, al, TX_16X16);
                const uint32_t sad = svt_nxm_sad_kernel_helper_c(srcblk, bsz, pred, bsz, bsz, bsz);
                if (mode < 0 || sad < best_sad) { best_sad = sad; mode = m; }
            }
            modes[by * gridW + bx] = mode;

            uint8_t pred[256];
            svtd_call_builder_tx(pred, g_uv2y[mode], 0, FILTER_INTRA_MODES, 0, above, nTop, nTr,
                                 left, nLeft, 0, al, TX_16X16);
            int16_t res[256];
            for (int i = 0; i < 256; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[256];
            svtd_fwd2d16x16(res, bsz, cb, svt_av1_fdct16_new);
            TranLow qc[256], dq[256];
            uint16_t eob = 0;
            svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = qc[i];
            svtd_inv2dadd16x16(dq, pred, bsz, svt_av1_idct16_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * fstride + px + j] = pred[i * bsz + j];
        }
    }
}

// Forced-mode (UV_V_PRED + DCT) chroma frame composition.
static void svtd_frame_chroma_v_dct_16x16(const uint8_t* src, uint8_t* recon, int32_t* coeffs) {
    const int fstride = 32;
    const int gridW = 2, gridH = 2;
    memset(recon, 0, 1024);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16, py = by * 16;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 16 : 0;
            const int nLeft = hasLeft ? 16 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 16 : 0;
            uint8_t above[33] = {0};
            uint8_t left[33] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, 16, nTr);
            if (hasLeft) for (int i = 0; i < 16; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];
            uint8_t pred[256];
            // forced UV_V_PRED folds to V_PRED (g_uv2y[UV_V_PRED] = V_PRED)
            svtd_call_builder_tx(pred, g_uv2y[UV_V_PRED], 0, FILTER_INTRA_MODES, 0, above, nTop,
                                 nTr, left, nLeft, 0, al, TX_16X16);
            int16_t res[256];
            for (int i = 0; i < 256; ++i)
                res[i] = (int16_t)(src[(py + (i >> 4)) * fstride + px + (i & 15)] - pred[i]);
            int32_t cb[256];
            svtd_fwd2d16x16(res, 16, cb, svt_av1_fdct16_new);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = cb[i];
            svtd_inv2dadd16x16(cb, pred, 16, svt_av1_idct16_new);
            for (int i = 0; i < 256; ++i)
                recon[(py + (i >> 4)) * fstride + px + (i & 15)] = pred[i];
        }
    }
}

// Q variant of the forced-mode chroma composition.
static void svtd_frame_chroma_v_dct_16x16_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs,
                                            int qindex) {
    const int fstride = 32;
    const int gridW = 2, gridH = 2;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan16[256];
    svtd_default_scan_16x16(scan16);
    memset(recon, 0, 1024);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 16, py = by * 16;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 16 : 0;
            const int nLeft = hasLeft ? 16 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 16 : 0;
            uint8_t above[33] = {0};
            uint8_t left[33] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, 16, nTr);
            if (hasLeft) for (int i = 0; i < 16; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];
            uint8_t pred[256];
            svtd_call_builder_tx(pred, g_uv2y[UV_V_PRED], 0, FILTER_INTRA_MODES, 0, above, nTop,
                                 nTr, left, nLeft, 0, al, TX_16X16);
            int16_t res[256];
            for (int i = 0; i < 256; ++i)
                res[i] = (int16_t)(src[(py + (i >> 4)) * fstride + px + (i & 15)] - pred[i]);
            int32_t cb[256];
            svtd_fwd2d16x16(res, 16, cb, svt_av1_fdct16_new);
            TranLow qc[256], dq[256];
            uint16_t eob = 0;
            svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob);
            for (int i = 0; i < 256; ++i) coeffs[(by * gridW + bx) * 256 + i] = qc[i];
            svtd_inv2dadd16x16(dq, pred, 16, svt_av1_idct16_new);
            for (int i = 0; i < 256; ++i)
                recon[(py + (i >> 4)) * fstride + px + (i & 15)] = pred[i];
        }
    }
}

// ---- L7: 64x64 frame-policy composition (2x2 grid of 64x64 = 128x128) -----
// Same D2 policy, TX_64X64 column; REAL recon top-right gather via
// svtd_gather_above (fstride 128). Rows 64-127 of the frame are zero.
static void svtd_frame_auto_64x64_blocks(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes) {
    const int fstride = 128;
    const int gridW = 2, gridH = 2;
    const int bsz = 64;
    memset(recon, 0, 16384);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[129] = {0};
            uint8_t left[129] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[4096];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * fstride + px + j];

            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. Lossless walk: lambda 0.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(bsz, 0, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;

            uint8_t pred[4096];
            svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft,
                                 0, al, TX_64X64);
            int16_t res[4096];
            for (int i = 0; i < 4096; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[4096];
            svtd_fwd2d64x64(res, bsz, cb, svt_av1_fdct64_new);
            for (int i = 0; i < 4096; ++i) coeffs[(by * gridW + bx) * 4096 + i] = cb[i];
            svtd_inv2dadd64x64(cb, pred, bsz, svt_av1_idct64_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * fstride + px + j] = pred[i * bsz + j];
        }
    }
}

// Q variant (log_scale 2).
static void svtd_frame_auto_64x64_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes,
                                    int qindex) {
    const int gridW = 2, gridH = 2;
    const int bsz = 64;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan64[4096];
    svtd_default_scan_64x64(scan64);
    memset(recon, 0, 16384);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * bsz, py = by * bsz;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? bsz : 0;
            const int nLeft = hasLeft ? bsz : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? bsz : 0;
            uint8_t above[129] = {0};
            uint8_t left[129] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, 128, px, py, bsz, nTr);
            if (hasLeft) for (int i = 0; i < bsz; ++i) left[i] = recon[(py + i) * 128 + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * 128 + px - 1];

            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            uint8_t srcblk[4096];
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    srcblk[i * bsz + j] = src[(py + i) * 128 + px + j];

            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. Q walk: the drive's qindex.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(bsz, qindex, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;

            uint8_t pred[4096];
            svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft,
                                 0, al, TX_64X64);
            int16_t res[4096];
            for (int i = 0; i < 4096; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[4096];
            svtd_fwd2d64x64(res, bsz, cb, svt_av1_fdct64_new);
            TranLow qc[4096], dq[4096];
            uint16_t eob = 0;
            svtd_quantize_fp_64x64(cb, &t, scan64, qc, dq, &eob);
            for (int i = 0; i < 4096; ++i) coeffs[(by * gridW + bx) * 4096 + i] = qc[i];
            svtd_inv2dadd64x64(dq, pred, bsz, svt_av1_idct64_new);
            for (int i = 0; i < bsz; ++i)
                for (int j = 0; j < bsz; ++j)
                    recon[(py + i) * 128 + px + j] = pred[i * bsz + j];
        }
    }
}

// Forced-mode (V_PRED + DCT) 64x64 frame composition (HK3 pattern).
static void svtd_frame_v_dct_64x64(const uint8_t* src, uint8_t* recon, int32_t* coeffs) {
    const int gridW = 2, gridH = 2;
    memset(recon, 0, 16384);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 64, py = by * 64;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 64 : 0;
            const int nLeft = hasLeft ? 64 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 64 : 0;
            uint8_t above[129] = {0};
            uint8_t left[129] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, 128, px, py, 64, nTr);
            if (hasLeft) for (int i = 0; i < 64; ++i) left[i] = recon[(py + i) * 128 + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * 128 + px - 1];
            uint8_t pred[4096];
            svtd_call_builder_tx(pred, V_PRED, 0, FILTER_INTRA_MODES, 0, above, nTop, nTr, left,
                                 nLeft, 0, al, TX_64X64);
            int16_t res[4096];
            for (int i = 0; i < 4096; ++i)
                res[i] = (int16_t)(src[(py + (i >> 6)) * 128 + px + (i & 63)] - pred[i]);
            int32_t cb[4096];
            svtd_fwd2d64x64(res, 64, cb, svt_av1_fdct64_new);
            for (int i = 0; i < 4096; ++i) coeffs[(by * gridW + bx) * 4096 + i] = cb[i];
            svtd_inv2dadd64x64(cb, pred, 64, svt_av1_idct64_new);
            for (int i = 0; i < 4096; ++i)
                recon[(py + (i >> 6)) * 128 + px + (i & 63)] = pred[i];
        }
    }
}

// Q variant of forced-mode (log_scale 2).
static void svtd_frame_v_dct_64x64_q(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int qindex) {
    const int gridW = 2, gridH = 2;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(qindex, &t);
    int16_t scan64[4096];
    svtd_default_scan_64x64(scan64);
    memset(recon, 0, 16384);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 64, py = by * 64;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 64 : 0;
            const int nLeft = hasLeft ? 64 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 64 : 0;
            uint8_t above[129] = {0};
            uint8_t left[129] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, 128, px, py, 64, nTr);
            if (hasLeft) for (int i = 0; i < 64; ++i) left[i] = recon[(py + i) * 128 + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * 128 + px - 1];
            uint8_t pred[4096];
            svtd_call_builder_tx(pred, V_PRED, 0, FILTER_INTRA_MODES, 0, above, nTop, nTr, left,
                                 nLeft, 0, al, TX_64X64);
            int16_t res[4096];
            for (int i = 0; i < 4096; ++i)
                res[i] = (int16_t)(src[(py + (i >> 6)) * 128 + px + (i & 63)] - pred[i]);
            int32_t cb[4096];
            svtd_fwd2d64x64(res, 64, cb, svt_av1_fdct64_new);
            TranLow qc[4096], dq[4096];
            uint16_t eob = 0;
            svtd_quantize_fp_64x64(cb, &t, scan64, qc, dq, &eob);
            for (int i = 0; i < 4096; ++i) coeffs[(by * gridW + bx) * 4096 + i] = qc[i];
            svtd_inv2dadd64x64(dq, pred, 64, svt_av1_idct64_new);
            for (int i = 0; i < 4096; ++i)
                recon[(py + (i >> 6)) * 128 + px + (i & 63)] = pred[i];
        }
    }
}

// ---- gen_inv_stage_range 8x8 gate line -------------------------------------
// Mirrors svt_av1_gen_inv_stage_range (inv_transforms.c:44) for TX_8X8 at
// bd=8, DCT_DCT and ADST_ADST, to settle the stage_range shim. Prints the
// per-stage clamp bits for row and col passes.
static void svtd_gen_inv_range_8x8(void) {
    // av1_txfm_stage_num_list (inv_transforms.h:197): DCT8=6, ADST8=8
    // av1_txfm_type_ls[1] (inv_transforms.h:193): DCT8 / ADST8
    // inv_start_range[1] (inv_transforms.h:219): 6
    // shift = inv_shift_8x8 = {-1, -4}
    const int opt_range = 16;  // bd=8
    const int stage_num_dct = 6;
    const int stage_num_adst = 8;
    printf("gen_inv_range_8x8_dct:");
    for (int i = 0; i < stage_num_dct; ++i) printf(" %d", opt_range);
    printf("\n");
    printf("gen_inv_range_8x8_adst:");
    for (int i = 0; i < stage_num_adst; ++i) printf(" %d", opt_range);
    printf("\n");
}

// Default (up-right diagonal) scan for 16x16, same svt_aom_init_iscan formula
// (coefficients.c:345-363) at W=H=16.
static void svtd_default_scan_16x16(int16_t* scan) {
    const int W = 16, H = 16;  // tx_size_wide/high[TX_16X16]
    int idx = 0;
    for (int d = 0; d < W + H - 1; ++d) {
        const int rlo  = (d - (W - 1)) > 0 ? (d - (W - 1)) : 0;
        const int rhi  = d < (H - 1) ? d : (H - 1);
        int       incr = (H > W) ? 1 : (W > H) ? 0 : (d & 1);
        if (incr) {
            for (int r = rlo; r <= rhi; ++r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        } else {
            for (int r = rhi; r >= rlo; --r) {
                scan[idx++] = (int16_t)(r * W + (d - r));
            }
        }
    }
}

// ---- gen_inv_stage_range 16x16 gate line -----------------------------------
// Mirrors svt_av1_gen_inv_stage_range (inv_transforms.c:44) for TX_16X16 at
// bd=8, DCT_DCT and ADST_ADST: opt_range_row/col = 16 (:49-51),
// inv_start_range[TX_16X16] = 7 (inv_transforms.h:220), shift =
// inv_shift_16x16 = {-2, -4} (inv_transforms.c:20). Prints the per-stage
// clamp bits for row and col passes; DCT16 = 8 stages, ADST16 = 10 stages
// (av1_txfm_stage_num_list, inv_transforms.h:200, :205).
static void svtd_gen_inv_range_16x16(void) {
    const int opt_range    = 16;  // bd=8
    const int stage_num_dct  = 8;
    const int stage_num_adst = 10;
    printf("gen_inv_range_16x16_dct:");
    for (int i = 0; i < stage_num_dct; ++i) printf(" %d", opt_range);
    printf("\n");
    printf("gen_inv_range_16x16_adst:");
    for (int i = 0; i < stage_num_adst; ++i) printf(" %d", opt_range);
    printf("\n");
}

// ---- F1 frame composition (V + DCT, 8x8) -----------------------------------
// M1 raster semantics: above iff by>0, left iff bx>0, above-left iff both,
// top-right iff by>0 && bx+1<gridW, bottom-left never. Blocks predict from
// RECONSTRUCTED neighbors only (early-out included via the verbatim builder).
static void svtd_frame_v_dct_8x8(const uint8_t* src, uint8_t* recon, int32_t* coeffs) {
    const int fstride = 8;
    const int gridW = 2, gridH = 2;
    memset(recon, 0, 64);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 4, py = by * 4;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 4 : 0;
            const int nLeft = hasLeft ? 4 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 4 : 0;
            uint8_t above[9] = {0};
            uint8_t left[9] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, 4, nTr);
            if (hasLeft) for (int i = 0; i < 4; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];
            uint8_t pred[16];
            svtd_call_builder(pred, V_PRED, 0, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft, 0, al);
            int16_t res[16];
            for (int i = 0; i < 16; ++i)
                res[i] = (int16_t)(src[(py + (i >> 2)) * fstride + px + (i & 3)] - pred[i]);
            int32_t cb[16];
            svtd_fwd2d4x4(res, 4, cb, svt_av1_fdct4_new);
            for (int i = 0; i < 16; ++i) coeffs[(by * gridW + bx) * 16 + i] = cb[i];
            svtd_inv2dadd4x4(cb, pred, 4, svt_av1_idct4_new);
            for (int i = 0; i < 16; ++i) recon[(py + (i >> 2)) * fstride + px + (i & 3)] = pred[i];
        }
    }
}
// ---- frame-policy composition (moved from main_frame.c so both generators emit it) ----
// RE5: the old SAD-only svtd_decide / svtd_sad4x4 pair is RETIRED - the
// RD-lite ranking (svtd_rdlite_decide above) replaced every caller this
// rung. The chroma UV decisions stay SAD (the ratified rung boundary).


static void svtd_frame_auto_8x8(const uint8_t* src, uint8_t* recon, int32_t* coeffs, int* modes) {
    const int fstride = 8;
    const int gridW = 2, gridH = 2;
    memset(recon, 0, 64);
    for (int by = 0; by < gridH; ++by) {
        for (int bx = 0; bx < gridW; ++bx) {
            const int px = bx * 4, py = by * 4;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? 4 : 0;
            const int nLeft = hasLeft ? 4 : 0;
            const int nTr = (hasTop && bx + 1 < gridW) ? 4 : 0;
            uint8_t above[9] = {0};
            uint8_t left[9] = {0};
            uint8_t al = 0;
            if (hasTop) svtd_gather_above(above, recon, fstride, px, py, 4, nTr);
            if (hasLeft) for (int i = 0; i < 4; ++i) left[i] = recon[(py + i) * fstride + px - 1];
            if (hasTop && hasLeft) al = recon[(py - 1) * fstride + px - 1];

            // NeighborContext for filt_type: chosen modes of the above/left
            // blocks (SMOOTH* -> 1). Unknown (first row/col) -> DC -> 0.
            const int aboveMode = hasTop ? modes[(by - 1) * gridW + bx] : DC_PRED;
            const int leftMode = hasLeft ? modes[by * gridW + bx - 1] : DC_PRED;
            svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED ||
                               aboveMode == SMOOTH_H_PRED) ||
                              (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED ||
                               leftMode == SMOOTH_H_PRED))
                                 ? 1
                                 : 0;

            const uint8_t srcblk[16] = {
                src[(py + 0) * fstride + px + 0], src[(py + 0) * fstride + px + 1],
                src[(py + 0) * fstride + px + 2], src[(py + 0) * fstride + px + 3],
                src[(py + 1) * fstride + px + 0], src[(py + 1) * fstride + px + 1],
                src[(py + 1) * fstride + px + 2], src[(py + 1) * fstride + px + 3],
                src[(py + 2) * fstride + px + 0], src[(py + 2) * fstride + px + 1],
                src[(py + 2) * fstride + px + 2], src[(py + 2) * fstride + px + 3],
                src[(py + 3) * fstride + px + 0], src[(py + 3) * fstride + px + 1],
                src[(py + 3) * fstride + px + 2], src[(py + 3) * fstride + px + 3]};
            // RE5: the RD-lite ranking (the l6 mirror); the SAD stays as
            // bookkeeping. q = 0.
            uint32_t best_sad = 0;
            int bdelta = 0;
        const int mode = svtd_rdlite_decide(4, 0, srcblk, above, nTop, nTr, left, nLeft,
                                                0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[by * gridW + bx] = mode;
            uint8_t pred[16];
            svtd_call_builder(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left, nLeft, 0, al);
            int16_t res[16];
            for (int i = 0; i < 16; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
            int32_t cb[16];
            svtd_fwd2d4x4(res, 4, cb, svt_av1_fdct4_new);
            for (int i = 0; i < 16; ++i) coeffs[(by * gridW + bx) * 16 + i] = cb[i];
            svtd_inv2dadd4x4(cb, pred, 4, svt_av1_idct4_new);
            for (int i = 0; i < 16; ++i) recon[(py + (i >> 2)) * fstride + px + (i & 3)] = pred[i];
        }
    }
}




// ---- ECP1 partition walk helpers (composition over the extracts) ---------
// Context derivation (entropy_coding.c:945-960 flattened): bsl from
// block_size_wide (mi_size_wide_log2 == log2(px>>2) for squares); fresh
// INVALID_NEIGHBOR_DATA (0xFF, definitions.h:334) cells map to 0.
typedef struct EcPartState {
    AomWriter* w;
    AomCdfProb (*cdf)[CDF_SIZE(EXT_PARTITION_TYPES)];
    uint8_t* above;  // per mi column
    uint8_t* left;   // per mi row, (miRow & 15)
    int frame_mi;    // frame extent in mi units
    int aligned_px;  // aligned frame extent in px
    int nctx;        // coded partition symbol count
} EcPartState;

static int ecpart_bsl(BlockSize bsize) {
    return svt_log2f(block_size_wide[bsize] >> 2) - 1;
}

static int ecpart_derive_ctx(const uint8_t* above, const uint8_t* left, int miRow, int miCol, BlockSize bsize) {
    const uint8_t ab = above[miCol];
    const uint8_t lf = left[miRow & 15];
    const int a = ((ab == (uint8_t)INVALID_NEIGHBOR_DATA ? 0 : ab) >> ecpart_bsl(bsize)) & 1;
    const int l = ((lf == (uint8_t)INVALID_NEIGHBOR_DATA ? 0 : lf) >> ecpart_bsl(bsize)) & 1;
    return (l * 2 + a) + ecpart_bsl(bsize) * PARTITION_PLOFFSET;
}

// coding_loop.c:1700-1713: each CODED block writes
// partition_context_lookup[bsize] over its mi extent (above bytes at
// mi_col.., left bytes at (mi_row & 15)..).
static void ecpart_update_ctx(uint8_t* above, uint8_t* left, int miRow, int miCol, BlockSize bsize) {
    const int mi_w = block_size_wide[bsize] >> 2;
    const int mi_h = block_size_high[bsize] >> 2;
    for (int j = 0; j < mi_w; ++j) above[miCol + j] = (uint8_t)partition_context_lookup[bsize].above;
    for (int i = 0; i < mi_h; ++i) left[(miRow + i) & 15] = (uint8_t)partition_context_lookup[bsize].left;
}

// Ratified structural tree: 32x32 frame inside sb_size 64 - SPLIT at 64x64
// (forced, no symbol) and 32x32 (coded), NONE at the four 16x16 leaves.
static int ecpart_decide(int miRow, int miCol, BlockSize bsize) {
    (void)miRow;
    (void)miCol;
    return (bsize == BLOCK_64X64 || bsize == BLOCK_32X32) ? PARTITION_SPLIT : PARTITION_NONE;
}

static BlockSize ecpart_child(BlockSize bsize) {
    switch (bsize) {
        case BLOCK_128X128: return BLOCK_64X64;
        case BLOCK_64X64: return BLOCK_32X32;
        case BLOCK_32X32: return BLOCK_16X16;
        case BLOCK_16X16: return BLOCK_8X8;
        default: return BLOCK_4X4;
    }
}

// Writer walk (encode_partition_av1, entropy_coding.c:932-981): has_rows/
// has_cols from the px rule (:941-943), forced split with NO symbol
// (:962-965), full symbol when both edges (:967-969, alphabet per
// svt_aom_partition_cdf_length :922-930), gathered 2-symbol on XOR edges
// (:970-977, unreachable in the structural tree, exercised by ecpart_gather).
static void ecpart_write(EcPartState* s, int miRow, int miCol, BlockSize bsize) {
    if (miRow >= s->frame_mi || miCol >= s->frame_mi) return;
    const int hbs = block_size_wide[bsize] >> 1;
    const int has_rows = (miRow * 4 + hbs) < s->aligned_px;
    const int has_cols = (miCol * 4 + hbs) < s->aligned_px;
    const int decided = ecpart_decide(miRow, miCol, bsize);
    if (!has_rows && !has_cols) {
        if (decided != PARTITION_SPLIT) { fprintf(stderr, "ECP1 forced-split mismatch\n"); exit(1); }
    } else {
        const int ctx = ecpart_derive_ctx(s->above, s->left, miRow, miCol, bsize);
        printf(" %d", ctx);
        if (has_rows && has_cols) {
            aom_write_symbol(s->w, decided, s->cdf[ctx], svt_aom_partition_cdf_length(bsize));
        } else if (!has_rows && has_cols) {
            AomCdfProb g[CDF_SIZE(2)];
            partition_gather_vert_alike(g, s->cdf[ctx], bsize);
            aom_write_symbol(s->w, decided == PARTITION_SPLIT, g, 2);
        } else {
            AomCdfProb g[CDF_SIZE(2)];
            partition_gather_horz_alike(g, s->cdf[ctx], bsize);
            aom_write_symbol(s->w, decided == PARTITION_SPLIT, g, 2);
        }
        s->nctx++;
        if (decided != PARTITION_SPLIT) {
            ecpart_update_ctx(s->above, s->left, miRow, miCol, bsize);
            return;
        }
    }
    const BlockSize sub = ecpart_child(bsize);
    const int stepMi = block_size_wide[bsize] >> 3;
    ecpart_write(s, miRow, miCol, sub);
    ecpart_write(s, miRow, miCol + stepMi, sub);
    ecpart_write(s, miRow + stepMi, miCol, sub);
    ecpart_write(s, miRow + stepMi, miCol + stepMi, sub);
}

// Reader twin (aom read_partition decodeframe.c:1266-1293 semantics, the
// out-of-tree BSF4 arbiter; persistent-cdf branch adapts via
// aom_read_symbol_, gathered branch reads the temporary via aom_read_cdf_
// exactly like the aom decoder - the writer's gathered adaptation is
// discarded with the temporary, entropy_coding.c:971-977).
typedef struct EcPartRState {
    aom_reader* r;
    AomCdfProb (*cdf)[CDF_SIZE(EXT_PARTITION_TYPES)];
    uint8_t* above;
    uint8_t* left;
    int frame_mi;
    int aligned_px;
    int* rt;   // decoded partition values in coded order
    int nrt;
    int bad;
} EcPartRState;

static void ecpart_read(EcPartRState* s, int miRow, int miCol, BlockSize bsize) {
    if (miRow >= s->frame_mi || miCol >= s->frame_mi) return;
    const int hbs = block_size_wide[bsize] >> 1;
    const int has_rows = (miRow * 4 + hbs) < s->aligned_px;
    const int has_cols = (miCol * 4 + hbs) < s->aligned_px;
    if (!has_rows && !has_cols) {
        // forced SPLIT, no symbol
    } else {
        const int ctx = ecpart_derive_ctx(s->above, s->left, miRow, miCol, bsize);
        int p;
        if (has_rows && has_cols) {
            p = aom_read_symbol_(s->r, s->cdf[ctx], svt_aom_partition_cdf_length(bsize));
        } else if (!has_rows && has_cols) {
            AomCdfProb g[CDF_SIZE(2)];
            partition_gather_vert_alike(g, s->cdf[ctx], bsize);
            p = aom_read_cdf_(s->r, g, 2) ? PARTITION_SPLIT : PARTITION_HORZ;
        } else {
            AomCdfProb g[CDF_SIZE(2)];
            partition_gather_horz_alike(g, s->cdf[ctx], bsize);
            p = aom_read_cdf_(s->r, g, 2) ? PARTITION_SPLIT : PARTITION_VERT;
        }
        printf(" %d", p);
        if (p != ecpart_decide(miRow, miCol, bsize)) s->bad = 1;
        s->rt[s->nrt++] = p;
        if (p != PARTITION_SPLIT) {
            ecpart_update_ctx(s->above, s->left, miRow, miCol, bsize);
            return;
        }
    }
    const BlockSize sub = ecpart_child(bsize);
    const int stepMi = block_size_wide[bsize] >> 3;
    ecpart_read(s, miRow, miCol, sub);
    ecpart_read(s, miRow, miCol + stepMi, sub);
    ecpart_read(s, miRow + stepMi, miCol, sub);
    ecpart_read(s, miRow + stepMi, miCol + stepMi, sub);
}

// ---- BSF3: structural keyframe assembly -----------------------------------
// SVT packer structure + court-ratified D1 mono patch. Every field value is
// the ratified BSF0(g) config: profile 0, still_picture=1,
// reduced_still_picture_header=0, monochrome=1 (D1), use_128x128=0 (sb 64),
// enable_filter_intra=1, enable_intra_edge_filter=1, enable_order_hint=0
// (D3), seq_force_screen_content_tools=2 / seq_force_integer_mv=2 (choose
// bits written), seq_level_idx=0 (level 2.0), 32x32 frame == max dims,
// single tile, base_q_idx 0 -> all_lossless = coded_lossless = 1.
//
// THE D1 MONO PATCH (court-ratified; exact spans in the pinned
// write_color_config / encode_quantization):
//   span 1 - entropy_coding.c:2689  const int is_monochrome = 0 -> 1;
//   span 2 - entropy_coding.c:2706-2710  the commented-out spec mono branch
//            becomes live (color_range bit, then return - skipping the
//            4:2:0 subsampling writes :2720-2745 and separate_uv_delta_q
//            :2747-2751, which the spec derives to 0 for mono);
//   span 3 - entropy_coding.c:2385-2386  encode_quantization writes the U
//            delta_q pair UNCONDITIONALLY; the spec's num_planes guard
//            (aom setup_quantization is num_planes-aware,
//            decodeframe.c:5121-5122) skips them for mono - the pinned
//            writer lacks the guard because mono is unreachable there.
//            Required by the ratified 21-bit frame-header walk. NOT a
//            commented branch - named explicitly for the court audit.
// No other writer behavior changes.

// write_sequence_header (entropy_coding.c:2754-2839), ratified values.
static void svtd_bsf3_sequence_header(AomWriteBitBuffer* wb, int max_dim) {
    // max_dim is a power of two: frame_width_bits = svt_log2f(max_dim), no
    // bump (:2757-2764); the >= 1 guard (:2766-2771) no-op. 32 -> bits 5
    // (verbatim 32x32 walk); 16 -> bits 4 (TD0 16x16-frame rungs).
    const int bits = svt_log2f(max_dim);
    svt_aom_wb_write_literal(wb, bits - 1, 4);        // frame_width_bits - 1 (:2775)
    svt_aom_wb_write_literal(wb, bits - 1, 4);        // frame_height_bits - 1 (:2776)
    svt_aom_wb_write_literal(wb, max_dim - 1, bits);  // max_frame_width - 1 (:2777)
    svt_aom_wb_write_literal(wb, max_dim - 1, bits);  // max_frame_height - 1 (:2778)
    if (1) {  // !reduced_still_picture_header (:2780)
        svt_aom_wb_write_bit(wb, 0);  // frame_id_numbers_present_flag (:2784; sequence_control_set.c:85)
    }
    svt_aom_wb_write_bit(wb, 0);  // sb_size == BLOCK_128X128 ? 1 : 0 (:2795; enc_handle.c:4072-4090)
    svt_aom_wb_write_bit(wb, 1);  // filter_intra_level (:2797; ratified BSF0(g))
    svt_aom_wb_write_bit(wb, 1);  // enable_intra_edge_filter (:2798; enc_mode_config.c:2877)
    if (1) {  // !reduced (:2800)
        svt_aom_wb_write_bit(wb, 0);  // enable_interintra_compound (:2801)
        svt_aom_wb_write_bit(wb, 0);  // enable_masked_compound (:2802)
        svt_aom_wb_write_bit(wb, 0);  // enable_warped_motion (:2804)
        svt_aom_wb_write_bit(wb, 0);  // enable_dual_filter (:2805; sequence_control_set.c:91)
        svt_aom_wb_write_bit(wb, 0);  // enable_order_hint = 0 (D3; SVT default 1, sequence_control_set.c:104; :2807)
        // :2809-2812 skipped (order hint off); :2831-2833 skipped (order_hint_bits)
        svt_aom_wb_write_bit(wb, 1);  // seq_force_screen_content_tools == 2 -> choose bit 1 (:2814-2815)
        svt_aom_wb_write_bit(wb, 1);  // seq_force_integer_mv == 2 -> choose bit 1 (:2821-2823)
    }
    svt_aom_wb_write_bit(wb, 0);  // enable_superres (:2836; enc_mode_config.c:2824)
    svt_aom_wb_write_bit(wb, 0);  // cdef_level (:2837)
    svt_aom_wb_write_bit(wb, 0);  // enable_restoration (:2838)
}

// write_color_config (entropy_coding.c:2687-2752) + D1 spans 1 and 2.
static void svtd_bsf3_color_config(AomWriteBitBuffer* wb) {
    svt_aom_wb_write_bit(wb, 0);  // high_bitdepth: 8-bit (:2676-2679)
    // monochrome bit: profile != HIGH_PROFILE -> bit written (:2691-2692).
    // D1 span 1: :2689 const is_monochrome = 0 -> ratified 1.
    svt_aom_wb_write_bit(wb, 1);  // is_monochrome = 1 (D1)
    svt_aom_wb_write_bit(wb, 0);  // color_description_present (:2696-2699; CP/TC/MC unspecified)
    // D1 span 2: the commented-out mono branch (:2706-2710) live:
    svt_aom_wb_write_bit(wb, 1);  // color_range = 1 (court-ratified full range; :2708)
    return;                       // mono return (:2709): skips subsampling
                                  // (:2720-2745) and separate_uv_delta_q
                                  // (:2747-2751; spec derives 0 for mono)
}

// write_sequence_header_obu (:3699-3763), ratified reduced=0 path; max_dim
// parameterizes the frame-size literals (32 verbatim; 16 for TD0 rungs).
static uint32_t svtd_bsf3_sps_payload(AomWriteBitBuffer* wb, int max_dim) {
    svt_aom_wb_write_literal(wb, 0, 3);  // profile = MAIN_PROFILE (:3705; enc_settings.c:989)
    svt_aom_wb_write_bit(wb, 1);         // still_picture (:3708)
    svt_aom_wb_write_bit(wb, 0);         // reduced_still_picture_header (:3712; ratified D2)
    if (1) {  // !reduced (:3716)
        svt_aom_wb_write_bit(wb, 0);          // timing_info_present (:3717; never set in the pinned tree)
        svt_aom_wb_write_bit(wb, 0);          // initial_display_delay_present_flag (:3726; ratified BSF0(g))
        svt_aom_wb_write_literal(wb, 0, 5);   // operating_points_cnt_minus_1 (:3728-3729)
        // op loop i = 0 (:3731-3751):
        svt_aom_wb_write_literal(wb, 0, 12);  // operating_point[0].op_idc (:3732)
        svt_aom_wb_write_literal(wb, 0, 5);   // seq_level_idx = 0 (level 2.0: 32x32@30 matches the 512x288@30 slot :121-129; major_minor_to_seq_level_idx entropy_coding.h:81-84; :3733)
        // tier skipped: level major 2 <= 3 (:3734-3736); decoder model skipped
        // (:3737-3743); initial_display_delay skipped (:3744-3750)
    }
    svtd_bsf3_sequence_header(wb, max_dim);
    svtd_bsf3_color_config(wb);
    svt_aom_wb_write_bit(wb, 0);  // film_grain_params_present (:3757; enc_handle.c:4449)
    add_trailing_bits(wb);        // (:3759)
    return svt_aom_wb_bytes_written(wb);
}

// write_uncompressed_header_obu (:3294-3637), ratified structural KF walk
// (BSF0(b): 21 bits).
static void svtd_bsf3_frame_header(AomWriteBitBuffer* wb) {
    svt_aom_wb_write_bit(wb, 0);         // show_existing_frame (:3333)
    svt_aom_wb_write_literal(wb, 0, 2);  // frame_type = KEY_FRAME (:3336)
    svt_aom_wb_write_bit(wb, 1);         // show_frame (:3338)
    // showable_frame skipped (show_frame = 1, :3340-3342); error_resilient
    // skipped (KEY_FRAME && show_frame, :3343-3347)
    svt_aom_wb_write_bit(wb, 0);  // disable_cdf_update (:3350; BSF4-fix: SVT keyframe default 0, resource_coordination_process.c:360 - the ec coupling ec_process.c:101 allow_update_cdf = !disable_cdf_update requires 0 for the adapted emission)
    svt_aom_wb_write_bit(wb, 0);  // allow_screen_content_tools - bit IS written (force == 2, :3352-3353)
    // force_integer_mv skipped (asc = 0, :3358-3366)
    svt_aom_wb_write_bit(wb, 0);  // frame_size_override_flag (:3386; frame == max dims, :3368-3371)
    // order hint skipped (enable_order_hint = 0, :3389-3391); primary_ref
    // skipped (intra-only, :3393-3395); refresh mask skipped (KF && show, :3399-3402)
    // write_frame_size (:3470 -> :2652-2669): w/h literals skipped (override
    // = 0); superres skipped ENTIRELY (enable_superres = 0 -> no bit,
    // :2636-2639); render size:
    svt_aom_wb_write_bit(wb, 0);  // render_and_frame_size_different (:2616-2624; frame_resize_enabled = 0)
    // allow_intrabc skipped (asc = 0, :3472-3474)
    // might_bwd_adapt = !reduced && !disable_cdf_update = 1 (:3548) -> ONE
    // bit (BSF4-fix: the region is now LIVE): refresh_frame_context ==
    // REFRESH_FRAME_CONTEXT_DISABLED = 1 (default resource_coordination_
    // process.c:381; no other writer assignment - :3550 is the
    // large_scale_tile path, grep-verified)
    svt_aom_wb_write_bit(wb, 1);  // refresh_frame_context == DISABLED (:3553)
    // write_tile_info (:3556 -> :2581-2614): single tile, sb 64 vs 32x32
    // frame -> sbCols = sbRows = 1 -> log2_tile_cols = log2_tile_rows = 0 =
    // min = max -> increment/terminator bits = 0 (:2410-2425);
    // context_update_tile_id + tile_size_bytes skipped (tiles == 1, :2588-2613)
    svt_aom_wb_write_bit(wb, 1);           // uniform_tile_spacing_flag (:2405; set :2556)
    svt_aom_wb_write_literal(wb, 0, 8);    // base_q_idx (encode_quantization :2376)
    svt_aom_wb_write_bit(wb, 0);           // delta_q Y dc (write_delta_q :2365-2372)
    // D1 span 3: U/V delta_q writes (:2385-2386) SKIPPED for mono (see the
    // patch note above).
    svt_aom_wb_write_bit(wb, 0);  // using_qmatrix (:2391)
    // diff_uv_delta skipped (deltas all 0)
    svt_aom_wb_write_bit(wb, 0);  // segmentation_enabled (encode_segmentation :2255)
    // delta_q block skipped (base_q_idx == 0, :3565-3587)
    // loopfilter/cdef/restoration skipped (all_lossless, :3589-3602)
    // tx_mode skipped (coded_lossless -> ONLY_4X4, :3603-3604)
    // comp_inter_inter / skip_mode / warped skipped (intra-only, :3610-3624)
    svt_aom_wb_write_bit(wb, 1);  // reduced_tx_set (:3626; ratified)
    // global motion skipped (intra-only, :3628-3631); film grain skipped
    // (params_present = 0, :3632-3636)
}

// write_frame_header_obu (:3784-3802) with appendTrailingBits = show_existing
// = 0 (:3858): NO trailing-bits marker inside OBU_FRAME.
static uint32_t svtd_bsf3_frame_header_obu(uint8_t* dst) {
    AomWriteBitBuffer wb = {dst, 0};
    svtd_bsf3_frame_header(&wb);
    return svt_aom_wb_bytes_written(&wb);
}

// Tile data: decode-order symbols through the od_ec encoder - partition
// plane (encode_partition_av1 :932-981) interleaved with per-leaf block
// symbols in write_modes_b I_SLICE order (:4977-5113): skip
// (encode_skip_coeff_av1 :995-1000, context :983-989), kf y mode
// (encode_intra_luma_mode_kf_av1 :1026-1040), angle delta when directional,
// filter-intra where allowed (none here: modes {1,7,2,2} are not DC_PRED).
static uint32_t svtd_bsf3_tile_data(uint8_t* dst) {
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));
    static AomCdfProb kf_y_cdf[KF_MODE_CONTEXTS][KF_MODE_CONTEXTS][CDF_SIZE(INTRA_MODES)];
    memcpy(kf_y_cdf, svt_aom_default_kf_y_mode_cdf, sizeof(kf_y_cdf));
    static AomCdfProb angle_cdf[DIRECTIONAL_MODES][CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
    memcpy(angle_cdf, default_angle_delta_cdf, sizeof(angle_cdf));

    AomWriter w;
    w.ec.buf = dst;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos              = 0;

    uint8_t above_pctx[8];
    uint8_t left_pctx[16];
    memset(above_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(above_pctx));
    memset(left_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(left_pctx));

    // structural keyframe: modes {1,7,2,2} (f16 fixture), all skip = 1
    static const int modes[4] = {1, 7, 2, 2};
    // leaf positions in mi units: (0,0),(0,4),(4,0),(4,4); decided
    // neighbor modes for the kf contexts (unavailable -> DC_PRED).
    static const int above_mode[4] = {-1, -1, 1, 7};
    static const int left_mode[4]  = {-1, 1, -1, 2};
    // skip contexts: above/left neighbor skip flags (all coded blocks skip)
    static const int skip_ctx[4] = {0, 1, 1, 2};

    EcPartState st = {&w, part_cdf, above_pctx, left_pctx, 8, 32, 0};
    // 64x64 @(0,0): forced SPLIT, no symbol; 32x32 @(0,0): coded SPLIT.
    // (walk structure identical to the ECP1 gate; the leaves here also emit
    // their block symbols, so the recursion is unrolled.)
    const int ctx32 = ecpart_derive_ctx(st.above, st.left, 0, 0, BLOCK_32X32);
    aom_write_symbol(&w, PARTITION_SPLIT, part_cdf[ctx32], svt_aom_partition_cdf_length(BLOCK_32X32));
    for (int b = 0; b < 4; ++b) {
        static const int lr[4] = {0, 0, 4, 4};
        static const int lc[4] = {0, 4, 0, 4};
        // partition NONE at the 16x16 leaf (ECP1-measured ctx 4)
        const int pctx = ecpart_derive_ctx(st.above, st.left, lr[b], lc[b], BLOCK_16X16);
        aom_write_symbol(&w, PARTITION_NONE, part_cdf[pctx], svt_aom_partition_cdf_length(BLOCK_16X16));
        ecpart_update_ctx(st.above, st.left, lr[b], lc[b], BLOCK_16X16);
        // skip symbol (first arithmetic-coded symbol of the block)
        aom_write_symbol(&w, 1, skip_cdf[skip_ctx[b]], 2);
        // kf y mode + angle delta
        const int top_ctx = intra_mode_context[above_mode[b] < 0 ? DC_PRED : (PredictionMode)above_mode[b]];
        const int left_ctx = intra_mode_context[left_mode[b] < 0 ? DC_PRED : (PredictionMode)left_mode[b]];
        aom_write_symbol(&w, modes[b], kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
        if (BLOCK_16X16 >= BLOCK_8X8 && av1_is_directional_mode((PredictionMode)modes[b])) {
            aom_write_symbol(&w, MAX_ANGLE_DELTA, angle_cdf[modes[b] - V_PRED],
                             2 * MAX_ANGLE_DELTA + 1);
        }
        // filter-intra: svt_aom_filter_intra_allowed(1, 16x16, 0, mode) is 0
        // for every decided mode here (none is DC_PRED) -> no symbols.
    }
    aom_stop_encode(&w);
    return w.pos;
}

// svt_aom_encode_sps_av1 (:3925-3948) structure: phase 1 measure, phase 2
// rewrite (the payload size depends on its own content; the content is
// stable across the two writes).
static uint32_t svtd_bsf3_encode_sps_dims(uint8_t* dst, int max_dim) {
    const uint32_t obu_header_size  = write_obu_header(OBU_SEQUENCE_HEADER, 0, dst);
    AomWriteBitBuffer wb            = {dst + obu_header_size, 0};
    const uint32_t obu_payload_size = svtd_bsf3_sps_payload(&wb, max_dim);
    const size_t length_field_size  = svt_aom_uleb_size_in_bytes(obu_payload_size);
    size_t coded_size;
    svt_aom_uleb_encode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    AomWriteBitBuffer wb2 = {dst + obu_header_size + length_field_size, 0};
    svtd_bsf3_sps_payload(&wb2, max_dim);  // phase 2 rewrite at the correct offset
    return obu_header_size + (uint32_t)length_field_size + obu_payload_size;
}

static uint32_t svtd_bsf3_encode_sps(uint8_t* dst) {
    return svtd_bsf3_encode_sps_dims(dst, 32);
}

// svt_aom_write_frame_header_av1 (:3843-3920) structure for the single-tile
// OBU_FRAME: obu_type = OBU_FRAME (:3852), uncompressed header with NO
// trailing bits (:3858), tile-group header = 0 bytes (:3770-3772), uleb
// payload size (:3876/:3892), tile data copy with no per-tile prefix at
// tile_cnt == 1 (:3902-3915).
static uint32_t svtd_bsf3_frame_obu(uint8_t* dst, const uint8_t* tile_data, uint32_t tile_size) {
    const uint32_t obu_header_size = write_obu_header(OBU_FRAME, 0, dst);
    const uint32_t frame_hdr_size  = svtd_bsf3_frame_header_obu(dst + obu_header_size);
    const uint32_t tg_hdr_size     = 0;  // single tile: write_tile_group_header writes 0 bytes
    const uint32_t obu_payload_size = frame_hdr_size + tg_hdr_size + tile_size;
    const size_t length_field_size  = svt_aom_uleb_size_in_bytes(obu_payload_size);
    size_t coded_size;
    svt_aom_uleb_encode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    const uint32_t write_offset = obu_header_size + (uint32_t)length_field_size;
    svtd_bsf3_frame_header_obu(dst + write_offset);  // phase 2 rewrite
    // tile data copy (:3902-3915); the caller zeroes dst so the 3 pad bits
    // after the 21-bit uncompressed header are the spec's byte_alignment
    // zero bits.
    memcpy(dst + write_offset + frame_hdr_size + tg_hdr_size, tile_data, tile_size);
    return write_offset + obu_payload_size;
}

// ---- TS4: lossy header v2 (the ratified additions) -------------------------
// write_uncompressed_header_obu (:3294-3637) lossy walk: the 22 structural
// bits with base_q_idx = 100 (VALUE change, still 8 bits), then the
// delta_q block LIVE (base_q_idx > 0, :3565-3587): delta_q_present 1 bit = 0
// (delta_lf is nested INSIDE delta_q_present - not written at 0, court-
// verified nesting), then all_lossless = 0 -> encode_loopfilter (:2290-2299):
// loop_filter_level[0] 6 bits = 0, loop_filter_level[1] 6 bits = 0 (the
// level[2]/[3] U/V pair skipped at zero AND for mono, :2296-2299),
// sharpness 3 bits = 0, mode_ref_delta_enabled 1 bit = 0 (deltas skipped),
// CDEF/restoration still skipped (seq cdef_level = 0 / enable_restoration
// = 0), tx_mode_select 1 bit = 0 = TX_MODE_LARGEST (:3603-3607),
// reduced_tx_set 1 bit = 1. Total 22 + 18 = 40 bits = exactly 5 bytes, NO
// byte_alignment padding.
static void svtd_bsf3_frame_header_v2(AomWriteBitBuffer* wb) {
    svt_aom_wb_write_bit(wb, 0);           // show_existing_frame (:3333)
    svt_aom_wb_write_literal(wb, 0, 2);    // frame_type = KEY_FRAME (:3336)
    svt_aom_wb_write_bit(wb, 1);           // show_frame (:3338)
    svt_aom_wb_write_bit(wb, 0);           // disable_cdf_update (:3350; BSF4-fix)
    svt_aom_wb_write_bit(wb, 0);           // allow_screen_content_tools (:3352-3353)
    svt_aom_wb_write_bit(wb, 0);           // frame_size_override_flag (:3386)
    svt_aom_wb_write_bit(wb, 0);           // render_and_frame_size_different (:2616-2624)
    svt_aom_wb_write_bit(wb, 1);           // refresh_frame_context == DISABLED (:3553)
    svt_aom_wb_write_bit(wb, 1);           // uniform_tile_spacing_flag (:2405)
    svt_aom_wb_write_literal(wb, 100, 8);  // base_q_idx = 100 (encode_quantization :2376)
    svt_aom_wb_write_bit(wb, 0);           // delta_q Y dc (write_delta_q :2365-2372)
    // D1 span 3: U/V delta_q writes (:2385-2386) SKIPPED for mono.
    svt_aom_wb_write_bit(wb, 0);           // using_qmatrix (:2391)
    svt_aom_wb_write_bit(wb, 0);           // segmentation_enabled (:2255)
    svt_aom_wb_write_bit(wb, 0);           // delta_q_present (:3565-3587; delta_lf nested)
    svt_aom_wb_write_literal(wb, 0, 6);    // loop_filter_level[0] (:2290-2299)
    svt_aom_wb_write_literal(wb, 0, 6);    // loop_filter_level[1] (U/V pair [2]/[3] skipped)
    svt_aom_wb_write_literal(wb, 0, 3);    // loop_filter_sharpness
    svt_aom_wb_write_bit(wb, 0);           // loop_filter_delta_enabled (deltas skipped)
    // CDEF/restoration skipped (seq cdef_level = 0 / enable_restoration = 0)
    svt_aom_wb_write_bit(wb, 0);           // tx_mode_select = 0 -> TX_MODE_LARGEST (:3603-3607)
    svt_aom_wb_write_bit(wb, 1);           // reduced_tx_set (:3626; ratified)
}

static uint32_t svtd_bsf3_frame_header_obu_v2(uint8_t* dst) {
    AomWriteBitBuffer wb = {dst, 0};
    svtd_bsf3_frame_header_v2(&wb);
    return svt_aom_wb_bytes_written(&wb);
}

static uint32_t svtd_bsf3_frame_obu_v2(uint8_t* dst, const uint8_t* tile_data, uint32_t tile_size) {
    const uint32_t obu_header_size = write_obu_header(OBU_FRAME, 0, dst);
    const uint32_t frame_hdr_size  = svtd_bsf3_frame_header_obu_v2(dst + obu_header_size);
    const uint32_t tg_hdr_size     = 0;
    const uint32_t obu_payload_size = frame_hdr_size + tg_hdr_size + tile_size;
    const size_t length_field_size  = svt_aom_uleb_size_in_bytes(obu_payload_size);
    size_t coded_size;
    svt_aom_uleb_encode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    const uint32_t write_offset = obu_header_size + (uint32_t)length_field_size;
    svtd_bsf3_frame_header_obu_v2(dst + write_offset);  // phase 2 rewrite
    memcpy(dst + write_offset + frame_hdr_size + tg_hdr_size, tile_data, tile_size);
    return write_offset + obu_payload_size;
}



// ---- TS1: per-TU coefficient chain (entropy_coding.c:355-544 LUMA DCT_DCT
// path) + the decoder-order read twin (aom decodetxb.c read_coeffs_txb) ----
// DCT_DCT only: tx_class = TX_CLASS_2D (tx_type_to_class[0]), no tx-type
// symbol (the :321-322 gate fails for DCT_DCT-only ports that never emit
// non-zero tx types - and at q0 it is never emitted at all).

// The TS1 slice of FRAME_CONTEXT (cabac_context_model.h:279-291): only the
// token tables the chain consumes. LUMA component (index 0) exercised; the
// arrays are ported whole (PLANE_TYPES wide) per the range rule.
typedef struct Ts1FrameContext {
    AomCdfProb txb_skip_cdf[TX_SIZES][TXB_SKIP_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb dc_sign_cdf[PLANE_TYPES][DC_SIGN_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb coeff_base_eob_cdf[TX_SIZES][PLANE_TYPES][SIG_COEF_CONTEXTS_EOB][CDF_SIZE(3)];
    AomCdfProb coeff_base_cdf[TX_SIZES][PLANE_TYPES][SIG_COEF_CONTEXTS][CDF_SIZE(4)];
    AomCdfProb coeff_br_cdf[TX_32X32 + 1][PLANE_TYPES][LEVEL_CONTEXTS][CDF_SIZE(BR_CDF_SIZE)];
    AomCdfProb eob_extra_cdf[TX_SIZES][PLANE_TYPES][EOB_COEF_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb eob_flag_cdf16[PLANE_TYPES][2][CDF_SIZE(5)];
    AomCdfProb eob_flag_cdf32[PLANE_TYPES][2][CDF_SIZE(6)];
    AomCdfProb eob_flag_cdf64[PLANE_TYPES][2][CDF_SIZE(7)];
    AomCdfProb eob_flag_cdf128[PLANE_TYPES][2][CDF_SIZE(8)];
    AomCdfProb eob_flag_cdf256[PLANE_TYPES][2][CDF_SIZE(9)];
    AomCdfProb eob_flag_cdf512[PLANE_TYPES][2][CDF_SIZE(10)];
    AomCdfProb eob_flag_cdf1024[PLANE_TYPES][2][CDF_SIZE(11)];
    AomCdfProb intra_ext_tx_cdf[EXT_TX_SETS_INTRA][EXT_TX_SIZES][INTRA_MODES][CDF_SIZE(16)];
    // M1-a4c: the inter tx-type CDFs (cabac_context_model.h inter_ext_tx_cdf;
    // default table cabac_context_model.c:316-333). Kept inside
    // Ts1FrameContext so the a4b-style memcmp(&fc,&fc_r,sizeof(Ts1FrameContext))
    // covers it (a4c4 R4).
    AomCdfProb inter_ext_tx_cdf[EXT_TX_SETS_INTER][EXT_TX_SIZES][CDF_SIZE(16)];
    AomCdfProb kf_y_cdf[KF_MODE_CONTEXTS][KF_MODE_CONTEXTS][CDF_SIZE(INTRA_MODES)];
    AomCdfProb angle_delta_cdf[DIRECTIONAL_MODES][CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
    // RE5: the FI cdf (cabac_context_model.c:618-623) - the ADAPTING
    // frame-context cdf. The real decoder adapts filter_intra_cdfs after
    // every read; a local default-memcpy row diverges on the SECOND FI
    // symbol of a frame (the d4/d32 decode-gate failure root cause).
    AomCdfProb filter_intra_cdfs[BLOCK_SIZES_ALL][CDF_SIZE(2)];
    // CS1: the uv_mode CDF (cabac_context_model.c:105 verbatim extract).
    // Disallowed rows: 13-symbol (counter at cdf[13]); allowed rows:
    // 14-symbol (counter at cdf[14]).
    AomCdfProb uv_mode_cdf[CFL_ALLOWED_TYPES][INTRA_MODES][CDF_SIZE(UV_INTRA_MODES)];
} Ts1FrameContext;

// TD5a: the token-chain CDF tables are QINDEX-BUCKET-SELECTED per the spec's
// init_coeff_cdfs (07.bitstream.semantics.md:1800-1820) and the vendored
// svt_av1_default_coef_probs (cabac_context_model.c:1919-1938, via the
// verbatim get_q_ctx :1907-1918 extract in svt_gen.c). Previously this init
// copied the idx-0 bucket for every frame - the TS1 deviation named in the
// register; resolution: it WAS the q100 tile-divergence bug.
static void ts1_init(Ts1FrameContext* fc, int base_qindex) {
    const int idx = get_q_ctx(base_qindex);
    memcpy(fc->txb_skip_cdf, av1_default_txb_skip_cdfs[idx], sizeof(fc->txb_skip_cdf));
    memcpy(fc->dc_sign_cdf, av1_default_dc_sign_cdfs[idx], sizeof(fc->dc_sign_cdf));
    memcpy(fc->coeff_base_eob_cdf, av1_default_coeff_base_eob_multi_cdfs[idx], sizeof(fc->coeff_base_eob_cdf));
    memcpy(fc->coeff_base_cdf, av1_default_coeff_base_multi_cdfs[idx], sizeof(fc->coeff_base_cdf));
    memcpy(fc->coeff_br_cdf, av1_default_coeff_lps_multi_cdfs[idx], sizeof(fc->coeff_br_cdf));
    memcpy(fc->eob_extra_cdf, av1_default_eob_extra_cdfs[idx], sizeof(fc->eob_extra_cdf));
    memcpy(fc->eob_flag_cdf16, av1_default_eob_multi16_cdfs[idx], sizeof(fc->eob_flag_cdf16));
    memcpy(fc->eob_flag_cdf32, av1_default_eob_multi32_cdfs[idx], sizeof(fc->eob_flag_cdf32));
    memcpy(fc->eob_flag_cdf64, av1_default_eob_multi64_cdfs[idx], sizeof(fc->eob_flag_cdf64));
    memcpy(fc->eob_flag_cdf128, av1_default_eob_multi128_cdfs[idx], sizeof(fc->eob_flag_cdf128));
    memcpy(fc->eob_flag_cdf256, av1_default_eob_multi256_cdfs[idx], sizeof(fc->eob_flag_cdf256));
    memcpy(fc->eob_flag_cdf512, av1_default_eob_multi512_cdfs[idx], sizeof(fc->eob_flag_cdf512));
    memcpy(fc->eob_flag_cdf1024, av1_default_eob_multi1024_cdfs[idx], sizeof(fc->eob_flag_cdf1024));
    memcpy(fc->intra_ext_tx_cdf, default_intra_ext_tx_cdf, sizeof(fc->intra_ext_tx_cdf));
    memcpy(fc->inter_ext_tx_cdf, default_inter_ext_tx_cdf, sizeof(fc->inter_ext_tx_cdf));
memcpy(fc->kf_y_cdf, svt_aom_default_kf_y_mode_cdf, sizeof(fc->kf_y_cdf));
memcpy(fc->angle_delta_cdf, default_angle_delta_cdf, sizeof(fc->angle_delta_cdf));
memcpy(fc->filter_intra_cdfs, default_filter_intra_cdfs, sizeof(fc->filter_intra_cdfs));
memcpy(fc->uv_mode_cdf, default_uv_mode_cdf, sizeof(fc->uv_mode_cdf));
}

static int svtd_trace = 0;
static const char* svtd_trace_tag = "";
// TD3a adaptation-invariance probe: 1 = the production writer state
// (allow_update_cdf, adaptation live); overridable to 0 to write the rung
// tiles with static default rows and diff the bytes.
static int svtd_td0_adapt_probe = 1;
// TD3 cross-decoder script: 1 = emit S lines (tag nsymbs row-as-written
// intended-val) + T lines (tile bytes) for the out-of-tree replay harness
// (aom entdec vs dav1d msac, state-for-state).
static int svtd_script = 0;
static void svtd_script_row(const char* tag, int val, const AomCdfProb* cdf, int ns) {
    if (!svtd_script) return;
    fprintf(stderr, "S %s%s %d %d", svtd_trace_tag, tag, ns, val);
    for (int i = 0; i <= ns; ++i) fprintf(stderr, " %u", cdf[i]);
    fprintf(stderr, "\n");
}
static void svtd_script_bool(const char* tag, int val) {
    if (!svtd_script) return;
    static const AomCdfProb eqrow[3] = { AOM_CDF2(16384) };
    fprintf(stderr, "S %s%s 2 %d 16384 0 0\n", svtd_trace_tag, tag, val);
}

// FS2 (the FS3-prep gate, generator side): the verbatim av1_write_tx_type
// gate (entropy_coding.c:321-322) folded for the DCT_DCT-only port's call
// sites - intra (is_inter=0), use_reduced_set=1 (the ratified config:
// reduced_tx_set = 1 in the v2 header), q > 0 implied by the callers (the
// lossless paths never enter the chain). get_ext_tx_set_type folds from
// common_utils.h:59-77: at TX_32X32/64X64 intra the eset is DCTONLY
// (1 type) -> NO tx-type symbol; at 4x4/8x8/16x16 reduced intra -> DTT4_IDTX
// (5 types) -> the symbol (byte-identical to the previous ungated emission).
static int svtd_get_ext_tx_types(TxSize tx_size) {
    const TxSize sqr_up = txsize_sqr_up_map[tx_size];
    if (sqr_up >= TX_32X32) return av1_num_ext_tx_set[EXT_TX_SET_DCTONLY];
    return av1_num_ext_tx_set[EXT_TX_SET_DTT4_IDTX];
}
static void svtd_tr(const char* tag, int val, const OdEcEnc* enc) {
    if (!svtd_trace) return;
    if (enc) {
        fprintf(stderr, "W %s%s val=%d rng=%u low=%llu cnt=%d\n", svtd_trace_tag, tag, val,
                enc->rng, (unsigned long long)enc->low, (int)enc->cnt);
    } else {
        fprintf(stderr, "W %s%s val=%d\n", svtd_trace_tag, tag, val);
    }
}

// M1-a4c: the is_inter tail parameterizes the tx-type symbol (a4c1/a4c2
// parity): inter luma TUs <= TX_32X32 under reduced_tx_set=1 use
// inter_ext_tx_cdf[3][square_tx_size] = {AOM_CDF2(16384/4167/1998/748)} and
// symbol av1_ext_tx_ind[EXT_TX_SET_DCT_IDTX][tx_type] (DCT_DCT = 1); TX_64X64
// folds to DCTONLY. is_inter=0 is the unchanged intra path.
static void svtd_write_coeffs_txb_ex(AomWriter* w, Ts1FrameContext* fc, const TranLow* coeff,
                                     const int16_t* scan, TxSize tx_size, int eob,
                                     int txb_skip_ctx, int dc_sign_ctx, PredictionMode intra_dir,
                                     int component_type, int tx_type, int base_q_idx,
                                     int is_inter) {
    const TxSize txs_ctx        = get_txsize_entropy_ctx(tx_size);
    const int    eob_multi_size = txsize_log2_minus4[tx_size];
    const int    eob_multi_ctx  = 0;  // TX_CLASS_2D

    svtd_script_row("skip", eob == 0, fc->txb_skip_cdf[txs_ctx][txb_skip_ctx], 2);
    aom_write_symbol(w, eob == 0, fc->txb_skip_cdf[txs_ctx][txb_skip_ctx], 2);
    svtd_tr("skip", eob == 0, &w->ec);
    if (svtd_trace) {
        fprintf(stderr, "W skipcdf f=%u (txs=%d ctx=%d)\n",
                fc->txb_skip_cdf[txs_ctx][txb_skip_ctx][0], (int)txs_ctx, txb_skip_ctx);
    }
    if (eob == 0) return;

    // TS3: tx-type emission (entropy_coding.c:374-376), gated by the
    // verbatim av1_write_tx_type gate (entropy_coding.c:321-322) via
    // svtd_get_ext_tx_types (common_utils.h:59-77 fold) AND base_q_idx > 0:
    // at TX_32X32/64X64 intra the eset is DCTONLY (1 type) -> the symbol is
    // NOT written; at q0 the decoder reads no symbol either
    // (aom decodemv.c av1_read_tx_type:638-640). CS1: the tx-type symbol is
    // LUMA-ONLY (entropy_coding.c:374-376:
    // `if (component_type == COMPONENT_LUMA) av1_write_tx_type(...)`) -
    // chroma TUs emit NO tx-type symbol.
    // RE7: the symbol value is av1_ext_tx_ind[DTT4_IDTX][tx_type] with the
    // caller's DERIVED type (the svtd_intra_luma_tx_type output) - no longer
    // the hard-coded DCT_DCT. The derived set {DCT_DCT, ADST_DCT, DCT_ADST,
    // ADST_ADST} is all TX_CLASS_2D (tx_type_to_class cabac_context_model.c:
    // 15-35), so the token chain below is unchanged.
    // The intra_dir is the caller's luma mode (av1_write_tx_type :339-342
    // folds filter-intra via fimode_to_intradir; our walks never pick FI).
    if (component_type == COMPONENT_LUMA && base_q_idx > 0) {
        if (is_inter) {
            // a4c: inter set under reduced_tx_set=1: DCT_IDTX for sqr_up <=
            // TX_32X32 (2 symbols, eset 3); TX_64X64 -> DCTONLY (no symbol).
            if (txsize_sqr_up_map[tx_size] <= TX_32X32) {
                const TxSize sq = txsize_sqr_map[tx_size];
                svtd_script_row("tx", av1_ext_tx_ind[EXT_TX_SET_DCT_IDTX][tx_type],
                                fc->inter_ext_tx_cdf[3][sq], 2);
                aom_write_symbol(w, av1_ext_tx_ind[EXT_TX_SET_DCT_IDTX][tx_type],
                                 fc->inter_ext_tx_cdf[3][sq], 2);
                svtd_tr("tx", av1_ext_tx_ind[EXT_TX_SET_DCT_IDTX][tx_type], &w->ec);
            }
        } else if (svtd_get_ext_tx_types(tx_size) > 1) {
            const TxSize sq = txsize_sqr_map[tx_size];
            svtd_script_row("tx", av1_ext_tx_ind[EXT_TX_SET_DTT4_IDTX][tx_type],
                            fc->intra_ext_tx_cdf[2][sq][intra_dir], 5);
            aom_write_symbol(w, av1_ext_tx_ind[EXT_TX_SET_DTT4_IDTX][tx_type],
                             fc->intra_ext_tx_cdf[2][sq][intra_dir], 5);
            svtd_tr("tx", av1_ext_tx_ind[EXT_TX_SET_DTT4_IDTX][tx_type], &w->ec);
        }
    }

    int eob_extra;
    const int eob_pt = get_eob_pos_token(eob, &eob_extra);
    AomCdfProb* eob_cdf;
    int nsyms;
    switch (eob_multi_size) {
    case 0: eob_cdf = fc->eob_flag_cdf16[component_type][eob_multi_ctx]; nsyms = 5; break;
    case 1: eob_cdf = fc->eob_flag_cdf32[component_type][eob_multi_ctx]; nsyms = 6; break;
    case 2: eob_cdf = fc->eob_flag_cdf64[component_type][eob_multi_ctx]; nsyms = 7; break;
    case 3: eob_cdf = fc->eob_flag_cdf128[component_type][eob_multi_ctx]; nsyms = 8; break;
    case 4: eob_cdf = fc->eob_flag_cdf256[component_type][eob_multi_ctx]; nsyms = 9; break;
    case 5: eob_cdf = fc->eob_flag_cdf512[component_type][eob_multi_ctx]; nsyms = 10; break;
    default: eob_cdf = fc->eob_flag_cdf1024[component_type][eob_multi_ctx]; nsyms = 11; break;
    }
    svtd_script_row("eobpt", eob_pt - 1, eob_cdf, nsyms);
    aom_write_symbol(w, eob_pt - 1, eob_cdf, nsyms);
    svtd_tr("eobpt", eob_pt - 1, &w->ec);
    if (svtd_trace) {
        fprintf(stderr, "W eobcdf:");
        for (int i2 = 0; i2 < nsyms + 1; ++i2) fprintf(stderr, " %u", eob_cdf[i2]);
        fprintf(stderr, " (s=%d)\n", eob_pt - 1);
    }
    if (eob_pt > 2) {
        const int cnt = eob_pt - 3;
        const int bit = (eob_extra >> cnt) & 1;
        svtd_script_row("eobx", bit, fc->eob_extra_cdf[txs_ctx][component_type][cnt], 2);
        aom_write_symbol(w, bit, fc->eob_extra_cdf[txs_ctx][component_type][cnt], 2);
        svtd_tr("eobx", bit, &w->ec);
        aom_write_literal(w, eob_extra, cnt);
        for (int li = 0; li < cnt; ++li) {
            const int lbit = (eob_extra >> (cnt - 1 - li)) & 1;
            svtd_script_bool("eobxlit", lbit);
            svtd_tr("eobxlit", lbit, &w->ec);
        }
    }

    const int bwl    = get_txb_bwl(tx_size);
    const int width  = get_txb_wide(tx_size);
    const int height = get_txb_high(tx_size);

    uint8_t levels[TX_PAD_2D];
    memset(levels, 0, sizeof(levels));
    svt_av1_txb_init_levels_c(coeff, width, height, levels);
    int8_t coeff_contexts[TX_PAD_2D];
    svt_av1_get_nz_map_contexts_c(levels, scan, eob, tx_size, TX_CLASS_2D, coeff_contexts);

    const int32_t br_txs_ctx = AOMMIN(txs_ctx, TX_32X32);

    // backward pass
    {
        const int c   = eob - 1;
        const int pos = scan[c];
        const int coeff_ctx =
            (eob == 1) ? 0 : coeff_contexts[pos];  // get_lower_levels_ctx_eob -> 0 at scan_idx 0
        const TranLow v     = coeff[pos];
        const int32_t level = ABS(v);
        const int32_t lctx  = (eob == 1) ? get_lower_levels_ctx_eob(bwl, height, c) : coeff_ctx;
        svtd_script_row("beob", AOMMIN(level, 3) - 1, fc->coeff_base_eob_cdf[txs_ctx][component_type][lctx], 3);
        aom_write_symbol(w, AOMMIN(level, 3) - 1, fc->coeff_base_eob_cdf[txs_ctx][component_type][lctx], 3);
        svtd_tr("beob", AOMMIN(level, 3) - 1, &w->ec);
        if (level > NUM_BASE_LEVELS) {
            const int32_t base_range = level - 1 - NUM_BASE_LEVELS;
            const int16_t br_ctx     = get_br_ctx_eob(pos, bwl, TX_CLASS_2D);
            for (int32_t idx = 0; idx < COEFF_BASE_RANGE; idx += BR_CDF_SIZE - 1) {
                const int32_t k = AOMMIN(base_range - idx, BR_CDF_SIZE - 1);
                svtd_script_row("br", k, fc->coeff_br_cdf[br_txs_ctx][component_type][br_ctx], BR_CDF_SIZE);
                aom_write_symbol(w, k, fc->coeff_br_cdf[br_txs_ctx][component_type][br_ctx], BR_CDF_SIZE);
                svtd_tr("br", k, &w->ec);
                if (k < BR_CDF_SIZE - 1) break;
            }
        }
    }
    for (int c = eob - 2; c >= 0; --c) {
        const int pos       = scan[c];
        const int coeff_ctx = coeff_contexts[pos];
        const TranLow v     = coeff[pos];
        const int32_t level = ABS(v);
        if (svtd_script) fprintf(stderr, "C %sbase c=%d pos=%d ctx=%d\n", svtd_trace_tag, c, pos,
                                 coeff_ctx);
        svtd_script_row("base", AOMMIN(level, 3), fc->coeff_base_cdf[txs_ctx][component_type][coeff_ctx], 4);
        aom_write_symbol(w, AOMMIN(level, 3), fc->coeff_base_cdf[txs_ctx][component_type][coeff_ctx], 4);
        svtd_tr("base", AOMMIN(level, 3), &w->ec);
        if (level > NUM_BASE_LEVELS) {
            const int32_t base_range = level - 1 - NUM_BASE_LEVELS;
            const int16_t br_ctx     = get_br_ctx(levels, pos, bwl, TX_CLASS_2D);
            if (svtd_script)
                fprintf(stderr, "C %sbrs c=%d pos=%d brctx=%d lv=%d\n", svtd_trace_tag, c, pos,
                        br_ctx, (int)levels[get_padded_idx(pos, bwl)]);
            for (int32_t idx = 0; idx < COEFF_BASE_RANGE; idx += BR_CDF_SIZE - 1) {
                const int32_t k = AOMMIN(base_range - idx, BR_CDF_SIZE - 1);
                svtd_script_row("brs", k, fc->coeff_br_cdf[br_txs_ctx][component_type][br_ctx], BR_CDF_SIZE);
                aom_write_symbol(w, k, fc->coeff_br_cdf[br_txs_ctx][component_type][br_ctx], BR_CDF_SIZE);
                svtd_tr("brs", k, &w->ec);
                if (k < BR_CDF_SIZE - 1) break;
            }
        }
    }

    // forward pass: signs + golomb
    for (int c = 0; c < eob; ++c) {
        const int pos       = scan[c];
        const TranLow v     = coeff[pos];
        const int32_t level = ABS(v);
        if (!level) continue;
        if (c == 0) {
            svtd_script_row("sign0", (v < 0) ? 1 : 0, fc->dc_sign_cdf[component_type][dc_sign_ctx], 2);
            aom_write_symbol(w, (v < 0) ? 1 : 0, fc->dc_sign_cdf[component_type][dc_sign_ctx], 2);
            svtd_tr("sign0", (v < 0) ? 1 : 0, &w->ec);
        } else {
            aom_write_bit(w, (v < 0) ? 1 : 0);
            svtd_script_bool("sign", (v < 0) ? 1 : 0);
            svtd_tr("sign", (v < 0) ? 1 : 0, &w->ec);
        }
        if (level > COEFF_BASE_RANGE + NUM_BASE_LEVELS) {
            const int gval = level - COEFF_BASE_RANGE - 1 - NUM_BASE_LEVELS;
            write_golomb(w, gval);
            {
                const int32_t gx = gval + 1;
                const uint32_t glen = svt_log2f(gx) + 1;
                for (uint32_t zi = 0; zi < glen - 1; ++zi) {
                    svtd_script_bool("golz", 0);
                    svtd_tr("golz", 0, &w->ec);
                }
                for (int bi = glen - 1; bi >= 0; --bi) {
                    const int gbit = (gx >> bi) & 1;
                    svtd_script_bool("gol", gbit);
                    svtd_tr("gol", gbit, &w->ec);
                }
            }
            svtd_tr("golomb", gval, &w->ec);
        }
    }
}

// M1-a4c: the 12-arg intra wrapper (is_inter = 0) - existing call sites stay
// source-identical and byte-identical (a4c R2).
static void svtd_write_coeffs_txb(AomWriter* w, Ts1FrameContext* fc, const TranLow* coeff,
                                  const int16_t* scan, TxSize tx_size, int eob, int txb_skip_ctx,
                                  int dc_sign_ctx, PredictionMode intra_dir, int component_type,
                                  int tx_type, int base_q_idx) {
    svtd_write_coeffs_txb_ex(w, fc, coeff, scan, tx_size, eob, txb_skip_ctx, dc_sign_ctx,
                             intra_dir, component_type, tx_type, base_q_idx, 0);
}
// read twin: mirrors aom read_coeffs_txb (decodetxb.c) symbol-for-symbol.
// Returns the decoded coefficient count; coeff[] receives levels in raster
// order (signed). RE7: base_q_idx gates the tx-type read (aom decodemv.c
// av1_read_tx_type:626-640); tx_type_out receives the READ type inverted via
// av1_ext_tx_inv[DTT4_IDTX] = {9, 0, 3, 1, 2} (the l7 readTxType twin's
// row; sym 0->IDTX, 1->DCT_DCT, 2->ADST_ADST, 3->ADST_DCT, 4->DCT_ADST),
// DCT_DCT when the gate folds.
// M1-a4c: the is_inter tail mirrors svtd_write_coeffs_txb_ex (inter invert
// table av1_ext_tx_inv[EXT_TX_SET_DCT_IDTX] = {9, 0}: sym 0 -> IDTX, sym 1 ->
// DCT_DCT).
static int svtd_read_coeffs_txb_ex(aom_reader* r, Ts1FrameContext* fc, TranLow* coeff,
                                   const int16_t* scan, TxSize tx_size, int txb_skip_ctx,
                                   int dc_sign_ctx, PredictionMode intra_dir, int component_type,
                                   int base_q_idx, int* tx_type_out, int is_inter) {
    const TxSize txs_ctx        = get_txsize_entropy_ctx(tx_size);
    const int    eob_multi_size = txsize_log2_minus4[tx_size];
    const int    eob_multi_ctx  = 0;
    memset(coeff, 0, sizeof(TranLow) * (get_txb_wide(tx_size) * get_txb_high(tx_size)));
    if (tx_type_out) *tx_type_out = DCT_DCT;

    const int all_zero = aom_read_symbol_(r, fc->txb_skip_cdf[txs_ctx][txb_skip_ctx], 2);
    if (svtd_script) fprintf(stderr, "R %sskip %d\n", svtd_trace_tag, all_zero);
    if (all_zero) return 0;

    // TS3: tx-type read (between txb_skip and eob_pt, entropy_coding.c:374-376),
    // the same verbatim gate as the writer side (av1_read_tx_type folds it:
    // <= 1 types -> DCT_DCT implicit, no symbol; q0 -> DCT_DCT implicit,
    // aom decodemv.c:638-640). CS1: LUMA-ONLY - chroma reads no tx-type
    // symbol (the writer's :374-376 gate mirror).
    if (component_type == COMPONENT_LUMA) {
        if (is_inter) {
            if (txsize_sqr_up_map[tx_size] <= TX_32X32 && base_q_idx > 0) {
                static const int inter_inv[2] = {9, 0};  // av1_ext_tx_inv[DCT_IDTX]
                const TxSize sq = txsize_sqr_map[tx_size];
                const int sym = aom_read_symbol_(r, fc->inter_ext_tx_cdf[3][sq], 2);
                if (svtd_script) fprintf(stderr, "R %stx %d\n", svtd_trace_tag, sym);
                if (tx_type_out) *tx_type_out = inter_inv[sym];
            }
        } else if (svtd_get_ext_tx_types(tx_size) > 1 && base_q_idx > 0) {
            static const int tx_inv[5] = {9, 0, 3, 1, 2};
            const TxSize sq = txsize_sqr_map[tx_size];
            const int sym = aom_read_symbol_(r, fc->intra_ext_tx_cdf[2][sq][intra_dir], 5);
            if (svtd_script) fprintf(stderr, "R %stx %d\n", svtd_trace_tag, sym);
            if (tx_type_out) *tx_type_out = tx_inv[sym];
        }
    }

    int eob_pt;
    int nsyms;
    switch (eob_multi_size) {
    case 0: eob_pt = aom_read_symbol_(r, fc->eob_flag_cdf16[component_type][eob_multi_ctx], 5) + 1; break;
    case 1: eob_pt = aom_read_symbol_(r, fc->eob_flag_cdf32[component_type][eob_multi_ctx], 6) + 1; break;
    case 2: eob_pt = aom_read_symbol_(r, fc->eob_flag_cdf64[component_type][eob_multi_ctx], 7) + 1; break;
    case 3: eob_pt = aom_read_symbol_(r, fc->eob_flag_cdf128[component_type][eob_multi_ctx], 8) + 1; break;
    case 4: eob_pt = aom_read_symbol_(r, fc->eob_flag_cdf256[component_type][eob_multi_ctx], 9) + 1; break;
    case 5: eob_pt = aom_read_symbol_(r, fc->eob_flag_cdf512[component_type][eob_multi_ctx], 10) + 1; break;
    default: eob_pt = aom_read_symbol_(r, fc->eob_flag_cdf1024[component_type][eob_multi_ctx], 11) + 1; break;
    }
    if (svtd_script) fprintf(stderr, "R %seobpt %d\n", svtd_trace_tag, eob_pt - 1);
    int eob_extra = 0;
    {
        const int eob_offset_bits = (eob_pt > 2) ? (eob_pt - 2) : 0;
        if (eob_offset_bits > 0) {
            const int eob_ctx = eob_pt - 3;
            const int bit = aom_read_symbol_(r, fc->eob_extra_cdf[txs_ctx][component_type][eob_ctx], 2);
            if (bit) eob_extra += (1 << (eob_offset_bits - 1));
            for (int i = 1; i < eob_offset_bits; i++) {
                if (aom_read_bit(r, NULL)) eob_extra += (1 << (eob_offset_bits - 1 - i));
            }
        }
        if (svtd_script) fprintf(stderr, "R %seobx %d\n", svtd_trace_tag, eob_extra);
    }
    // rec_eob_pos (aom decodetxb.c): group_start[token] + extra, where
    // group_start[1]=1, group_start[2]=2, group_start[t>2]=(1<<(t-2))+1
    int eob;
    if (eob_pt <= 2) {
        eob = eob_pt;
    } else {
        eob = (1 << (eob_pt - 2)) + 1 + eob_extra;
    }

    const int bwl    = get_txb_bwl(tx_size);
    const int width  = get_txb_wide(tx_size);
    const int height = get_txb_high(tx_size);
    uint8_t levels[TX_PAD_2D];
    memset(levels, 0, sizeof(levels));
    const int32_t br_txs_ctx = AOMMIN(txs_ctx, TX_32X32);

    // last coefficient (scan[eob-1]): base_eob (value = sym + 1) + br
    {
        const int c   = eob - 1;
        const int pos = scan[c];
        const int lctx = get_lower_levels_ctx_eob(bwl, height, c);
        int level = aom_read_symbol_(r, fc->coeff_base_eob_cdf[txs_ctx][component_type][lctx], 3) + 1;
        if (svtd_script) fprintf(stderr, "R %sbeob c=%d pos=%d lctx=%d %d\n", svtd_trace_tag, c, pos,
                                 lctx, level - 1);
        if (level > NUM_BASE_LEVELS) {
            const int br_ctx = get_br_ctx_eob(pos, bwl, TX_CLASS_2D);
            for (int idx = 0; idx < COEFF_BASE_RANGE; idx += BR_CDF_SIZE - 1) {
                const int k = aom_read_symbol_(r, fc->coeff_br_cdf[br_txs_ctx][component_type][br_ctx], BR_CDF_SIZE);
                level += k;
                if (svtd_script) fprintf(stderr, "R %sbr c=%d pos=%d brctx=%d k=%d\n", svtd_trace_tag, c,
                                         pos, br_ctx, k);
                if (k < BR_CDF_SIZE - 1) break;
            }
        }
        levels[get_padded_idx(pos, bwl)] = level;
    }
    // reverse pass c = eob-2 .. 0
    for (int c = eob - 2; c >= 0; --c) {
        const int pos = scan[c];
        const int coeff_ctx =
            (eob == 1) ? 0 : get_lower_levels_ctx(levels, pos, bwl, tx_size, TX_CLASS_2D);
        int level = aom_read_symbol_(r, fc->coeff_base_cdf[txs_ctx][component_type][coeff_ctx], 4);
        if (svtd_script) {
        AomCdfProb* dbgRow = fc->coeff_base_cdf[txs_ctx][component_type][coeff_ctx];
        fprintf(stderr,
                "R %sbase c=%d pos=%d ctx=%d %d row=%u,%u,%u cnt=%u rng=%u dif=%llu cnt2=%d\n",
                svtd_trace_tag, c, pos, coeff_ctx, level, dbgRow[0], dbgRow[1], dbgRow[2],
                dbgRow[4], r->ec.rng, (unsigned long long)r->ec.dif, (int)r->ec.cnt);
    }
        if (level > NUM_BASE_LEVELS) {
            const int br_ctx = get_br_ctx(levels, pos, bwl, TX_CLASS_2D);
            for (int idx = 0; idx < COEFF_BASE_RANGE; idx += BR_CDF_SIZE - 1) {
                const int k = aom_read_symbol_(r, fc->coeff_br_cdf[br_txs_ctx][component_type][br_ctx], BR_CDF_SIZE);
                level += k;
                if (svtd_script) fprintf(stderr, "R %sbrs c=%d pos=%d brctx=%d k=%d\n", svtd_trace_tag, c,
                                         pos, br_ctx, k);
                if (k < BR_CDF_SIZE - 1) break;
            }
        }
        levels[get_padded_idx(pos, bwl)] = level;
    }
    // forward pass: signs + golomb
    for (int c = 0; c < eob; ++c) {
        const int pos = scan[c];
        const int level = levels[get_padded_idx(pos, bwl)];
        if (!level) continue;
        int sign;
        if (c == 0) {
            sign = aom_read_symbol_(r, fc->dc_sign_cdf[component_type][dc_sign_ctx], 2);
            if (svtd_script) fprintf(stderr, "R %ssign0 %d\n", svtd_trace_tag, sign);
        } else {
            sign = aom_read_bit(r, NULL);
            if (svtd_script)
                fprintf(stderr, "R %ssign %d rng=%u dif=%llu cnt=%d bptr=%d\n", svtd_trace_tag, sign,
                         r->ec.rng, (unsigned long long)r->ec.dif, (int)r->ec.cnt,
                         (int)(r->ec.bptr - r->ec.buf));
        }
        int lv = level;
        if (lv >= MAX_BASE_BR_RANGE) {
            // read_golomb (aom decodetxb.c): count-1 ones-prefixed bits
            int x = 1, length = 0, i = 0;
            while (!i) {
                i = aom_read_bit(r, NULL);
                ++length;
                if (svtd_script) fprintf(stderr, "R %sgolz %d\n", svtd_trace_tag, i ? 0 : 1);
            }
            for (i = 0; i < length - 1; ++i) {
                x <<= 1;
                x += aom_read_bit(r, NULL);
            }
            {
                const int gx = x;
                for (int bi = length - 1; bi >= 0; --bi) {
                    if (svtd_script) fprintf(stderr, "R %sgol %d\n", svtd_trace_tag, (gx >> bi) & 1);
                }
            }
            lv += x - 1;
        }
        if (svtd_script) fprintf(stderr, "R %ssigned c=%d pos=%d lv=%d sign=%d\n", svtd_trace_tag, c,
                                 pos, lv, sign);
        coeff[pos] = sign ? -lv : lv;
    }
    return eob;
}

// M1-a4c: the 11-arg intra wrapper (is_inter = 0).
static int svtd_read_coeffs_txb(aom_reader* r, Ts1FrameContext* fc, TranLow* coeff,
                                const int16_t* scan, TxSize tx_size, int txb_skip_ctx,
                                int dc_sign_ctx, PredictionMode intra_dir, int component_type,
                                int base_q_idx, int* tx_type_out) {
    return svtd_read_coeffs_txb_ex(r, fc, coeff, scan, tx_size, txb_skip_ctx, dc_sign_ctx,
                                   intra_dir, component_type, base_q_idx, tx_type_out, 0);
}
// ---- FS2: per-size Q emission drives ---------------------------------------
// One single-TU SxS frame per geometry (4/8/32/64; 16x16 is the committed
// ecfrm/td0 set). Per drive: the D2 SAD policy decides the mode over the
// fresh-edge fixture (the 13-mode sweep; policy ours, primitives 1:1), then
// the full per-block symbol walk in the wire order:
//   [partition iff the walk reads one] [skip=0] [kf mode] [FI iff
//   mode==DC_PRED && block_size <= 32x32 (mode_decision.c:108-120)]
//   [tx-type iff svtd_get_ext_tx_types > 1] [token chain].
// Partition reads per frame size: a 4x4 frame reads NONE (at the 8x8 level
// both splits are unavailable in a 1x1-mi frame -> forced split, the 4x4
// quadrant coded directly); 8x8 reads a 4-symbol row at BLOCK_8X8
// (svt_aom_partition_cdf_length, entropy_coding.c:922-930); 16/32/64 read
// 10-symbol rows at their level. The fresh partition context comes from
// ecpart_derive_ctx on INVALID-filled arrays (the TD0 walk shape); the
// fresh kf ctx pair = intra_mode_context[DC_PRED] (the TD0 walk shape).
// All four drives run the read twin with the SAME bucket + scan and assert
// the roundtrip; the fs2S_* gate lines pin every surface for the l6 mirror
// (FS3/FS4). The TX_64X64 drive runs the scan-contract settle documented at
// svtd_default_scan_64x64_token above.
static uint8_t svtd_fs2_tile[1024];  // FS5b: the last drive's tile capture
static uint32_t svtd_fs2_pos;
static void svtd_fs2_drive(int S, int emit_lines) {
    static char tagbuf[8];
    tagbuf[0] = (S == 4) ? 'p' : (S == 8) ? 'q' : (S == 16) ? 'u' : (S == 32) ? 'r' : 's';
    tagbuf[1] = ':';
    tagbuf[2] = 0;
    svtd_trace_tag = tagbuf;
    // FS5b: the emit_lines=0 pass is the silent re-run for the per-geometry
    // TU assembly (the fs2S_* lines and the TD3 script rows suppressed; the
    // tile captured to the svtd_fs2_* globals).
    const int saved_script = svtd_script;
    if (!emit_lines) svtd_script = 0;
    const TxSize ts = (S == 4)    ? TX_4X4
                      : (S == 8)  ? TX_8X8
                      : (S == 16) ? TX_16X16
                      : (S == 32) ? TX_32X32
                                  : TX_64X64;
    const BlockSize bs = (S == 4)    ? BLOCK_4X4
                         : (S == 8)  ? BLOCK_8X8
                         : (S == 16) ? BLOCK_16X16
                         : (S == 32) ? BLOCK_32X32
                                     : BLOCK_64X64;
    static uint8_t src[4096];
    for (int y = 0; y < S; ++y)
        for (int x = 0; x < S; ++x)
            src[y * S + x] = (uint8_t)((y < S / 2) ? (4 * (x + y + 1)) : 0);

    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    static int16_t scan[4096];
    if (S == 4) {
        svtd_default_scan_4x4(scan);
    } else if (S == 8) {
        svtd_default_scan_8x8(scan);
    } else if (S == 16) {
        svtd_default_scan_16x16(scan);
    } else if (S == 32) {
        svtd_default_scan_32x32(scan);
    } else {
        svtd_default_scan_64x64_token(scan);  // the normative 1024-position scan
    }
    const int n = S * S;

    // D2 policy: 13 candidates, SAD scored, lowest wins, tie = lowest idx
    static uint8_t srcblk[4096];
    memcpy(srcblk, src, (size_t)n);
    static uint8_t pred[4096];
    // RE5: the RD-lite ranking (the l6 mirror); single block, no edges,
    // q100 (the drive's quantizer).
    uint32_t best_sad = 0;
    int bdelta = 0;
    const int mode = svtd_rdlite_decide(S, 100, srcblk, NULL, 0, 0, NULL, 0,
                                        0, 0, DC_PRED, DC_PRED, &best_sad, &bdelta);
    svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, NULL, 0, 0, NULL, 0, 0, 0, ts);
    static int16_t res[4096];
    for (int i = 0; i < n; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);

    // forward + quantize (the emission domain)
    static int32_t cb[4096];
    static TranLow qc[4096], dq[4096];
    memset(qc, 0, sizeof(qc));
    memset(dq, 0, sizeof(dq));
    uint16_t eob = 0;
    // RE7: the composition runs at the DERIVED type (the decoder contract,
    // the svtd_intra_luma_tx_type output; the mirror of the l6 d.txType).
    // The 32x32/64x64 shapes fold to DCT_DCT in the helper, so the fdct32/
    // fdct64 branches are unchanged. Per-pass selection: ADST_DCT = column
    // pass ADST + row pass DCT, DCT_ADST = the mirror, ADST_ADST = both
    // (the svtd_is_adst_col/row pair the chroma walk established,
    // inv_transforms.h:45-80 per-pass tabs).
    const int ltx = svtd_intra_luma_tx_type(mode, ts);
    const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
    const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
    if (S == 64) {
        // THE TX_64X64 SCAN-CONTRACT (the settle documented at
        // svtd_default_scan_64x64_token): fwd64 (the l3 64-wide facade) ->
        // compact the top-left 32x32 of the INT32 coeff output into a
        // 32-WIDE buffer (the vendored fwd wrapper does exactly this,
        // svt_handle_transform64x64_N2_N4_c, transforms.c:2700-2707) ->
        // quantize n_coeffs = 1024 over the compacted buffer with the
        // normative 32x32-grid scan (full_loop.c:1262 + the scan).
        svtd_fwd2d64x64(res, S, cb, svt_av1_fdct64_new);
        for (int r = 1; r < 32; ++r)
            memcpy(cb + r * 32, cb + r * 64, 32 * sizeof(*cb));
        svtd_quantize_fp_64x64_token(cb, &t, scan, qc, dq, &eob);
    } else if (S == 32) {
        svtd_fwd2d32x32(res, S, cb, svt_av1_fdct32_new);
        svtd_quantize_fp_32x32(cb, &t, scan, qc, dq, &eob);
    } else if (S == 16) {
        svtd_fwd2d16x16_t(res, S, cb, adstCol ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                          adstRow ? svt_av1_fadst16_new : svt_av1_fdct16_new);
        svtd_quantize_fp_16x16(cb, &t, scan, qc, dq, &eob);
    } else if (S == 8) {
        svtd_fwd2d8x8_t(res, S, cb, adstCol ? svt_av1_fadst8_new : svt_av1_fdct8_new,
                        adstRow ? svt_av1_fadst8_new : svt_av1_fdct8_new);
        svtd_quantize_fp_8x8(cb, &t, scan, qc, dq, &eob);
    } else {
        svtd_fwd2d4x4_t(res, S, cb, adstCol ? svt_av1_fadst4_new : svt_av1_fdct4_new,
                        adstRow ? svt_av1_fadst4_new : svt_av1_fdct4_new);
        svtd_quantize_fp_4x4(cb, &t, scan, qc, dq, &eob);
    }

    // emission context (q100 -> the idx-2 bucket, TD5a)
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));
    static AomCdfProb kf_y_cdf[KF_MODE_CONTEXTS][KF_MODE_CONTEXTS][CDF_SIZE(INTRA_MODES)];
    memcpy(kf_y_cdf, svt_aom_default_kf_y_mode_cdf, sizeof(kf_y_cdf));
    static AomCdfProb fi_cdf[CDF_SIZE(2)];
    memcpy(fi_cdf, default_filter_intra_cdfs[bs], sizeof(fi_cdf));
    Ts1FrameContext fc;
    ts1_init(&fc, 100);
    Ts1FrameContext fc2;
    ts1_init(&fc2, 100);

    static uint8_t tile_buf[1024];  // the fs264 tile is 420 bytes: [256] overflowed (the rt root cause)
    memset(tile_buf, 0, sizeof(tile_buf));
    AomWriter w;
    w.ec.buf = tile_buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = svtd_td0_adapt_probe;
    w.pos = 0;

    // [partition iff the walk reads one]
    if (S >= 8) {
        static uint8_t above_pctx[8];
        static uint8_t left_pctx[16];
        memset(above_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(above_pctx));
        memset(left_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(left_pctx));
        const int pctx = ecpart_derive_ctx(above_pctx, left_pctx, 0, 0, bs);
svtd_script_row("part", PARTITION_NONE, part_cdf[pctx],
                        svt_aom_partition_cdf_length(bs));
        aom_write_symbol(&w, PARTITION_NONE, part_cdf[pctx], svt_aom_partition_cdf_length(bs));
        if (emit_lines) printf("fs2%d_part %d\n", S, pctx);
    } else {
        // 4x4 frame: no partition symbol (the forced-split quadrant is
        // coded directly).
        if (emit_lines) printf("fs24_part -1\n");
    }
// skip = 0, ctx 0 (fresh)
    svtd_script_row("skip", 0, skip_cdf[0], 2);
    aom_write_symbol(&w, 0, skip_cdf[0], 2);
    // kf mode, fresh ctx pair
    const int kctx = intra_mode_context[DC_PRED];
    svtd_script_row("mode", mode, kf_y_cdf[kctx][kctx], INTRA_MODES);
    aom_write_symbol(&w, mode, kf_y_cdf[kctx][kctx], INTRA_MODES);
    // FS3 fix (the drive deviation, named): the angle-delta symbol after a
    // directional kf mode at bsize >= 8x8 (encode_intra_luma_mode_kf_av1,
    // entropy_coding.c:1030-1037; the svtd_td0_tile walk precedent). The
    // previous drive omitted it - the fs2 8/32/64 bytes changed and the
    // gate lines regenerated; 4x4 unchanged (bsize < 8X8, no delta).
    static AomCdfProb angle_cdf[DIRECTIONAL_MODES][CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
    memcpy(angle_cdf, default_angle_delta_cdf, sizeof(angle_cdf));
    if (S >= 8 && av1_is_directional_mode((PredictionMode)mode)) {
        svtd_script_row("delta", MAX_ANGLE_DELTA + bdelta, angle_cdf[mode - V_PRED],
                        2 * MAX_ANGLE_DELTA + 1);
        aom_write_symbol(&w, MAX_ANGLE_DELTA + bdelta, angle_cdf[mode - V_PRED],
                         2 * MAX_ANGLE_DELTA + 1);
    }
    // FI iff allowed (mode_decision.c:108-120; 64x64 dead by bsize)
    if (mode == DC_PRED && block_size_wide[bs] <= 32 && block_size_high[bs] <= 32) {
        svtd_script_row("fi", 0, fi_cdf, 2);
        aom_write_symbol(&w, 0, fi_cdf, 2);
    }
    // the token chain (the tx-type gate inside is the verbatim FS3-prep fix)
    svtd_write_coeffs_txb(&w, &fc, qc, scan, ts, eob, 0, 0, (PredictionMode)mode, COMPONENT_LUMA,
                            svtd_intra_luma_tx_type(mode, ts), 100);
    aom_stop_encode(&w);
    // FS5b: the tile capture for the per-geometry TU assembly
    memcpy(svtd_fs2_tile, tile_buf, w.pos);
    svtd_fs2_pos = w.pos;

    if (emit_lines) {
    printf("fs2%d_modes %d\n", S, mode);
    printf("fs2%d_eobs %d\n", S, (int)eob);
    printf("fs2%d_bytes %u", S, w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", tile_buf[i]);
    printf("\n");
    printf("fs2%d_coeffs", S);
    for (int i = 0; i < n; ++i) printf(" %d", (int)qc[i]);
    printf("\n");
    }

    // recon (the decoder contract): the emission-domain dqcoeff placed back
    static uint8_t rec[4096];
    if (S == 64) {
        // expand the compacted dqcoeff into the 64-wide zeroed array (the
        // svt_av1_inv_txfm2d_add_64x64_c internal remap,
        // inv_transforms.c:2615-2628) then the l3 inv64 facade
        static TranLow dq64[4096];
        memset(dq64, 0, sizeof(dq64));
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) dq64[r * 64 + c] = dq[r * 32 + c];
        svtd_inv2dadd64x64(dq64, pred, S, svt_av1_idct64_new);
    } else if (S == 32) {
        svtd_inv2dadd32x32(dq, pred, S, svt_av1_idct32_new);
    } else if (S == 16) {
        svtd_inv2dadd16x16_t(dq, pred, S, adstRow ? svt_av1_iadst16_new : svt_av1_idct16_new,
                             adstCol ? svt_av1_iadst16_new : svt_av1_idct16_new);
    } else if (S == 8) {
        svtd_inv2dadd8x8_t(dq, pred, S, adstRow ? svt_av1_iadst8_new : svt_av1_idct8_new,
                           adstCol ? svt_av1_iadst8_new : svt_av1_idct8_new);
    } else {
        svtd_inv2dadd4x4_t(dq, pred, S, adstRow ? svt_av1_iadst4_new : svt_av1_idct4_new,
                           adstCol ? svt_av1_iadst4_new : svt_av1_idct4_new);
    }
    memcpy(rec, pred, (size_t)n);
    if (emit_lines) {
    printf("fs2%d_recon", S);
    for (int i = 0; i < n; ++i) printf(" %d", (int)rec[i]);
    printf("\n");
    }

    // read twin with the SAME bucket + scan
    static uint8_t above_na[16];
    static uint8_t left_na[8];
    memset(above_na, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na));
    memset(left_na, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na));
    aom_reader r;
    if (svtd_script) { fprintf(stderr, "FS2 tail S=%d:", S); for (int ti = 410; ti < 424; ++ti) fprintf(stderr, " %02x", tile_buf[ti]); fprintf(stderr, " (pos=%u)\n", w.pos); }
    if (aom_reader_init(&r, tile_buf, w.pos)) { fprintf(stderr, "FS2 reader init\n"); return; }
    r.allow_update_cdf = 1;
    static AomCdfProb rs[CDF_SIZE(2)];
    memcpy(rs, default_skip_cdfs[0], sizeof(rs));
    if (S >= 8) {
        static AomCdfProb rp[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
        memcpy(rp, default_partition_cdf, sizeof(rp));
        const int pctx2 = ecpart_derive_ctx(above_na, left_na, 0, 0, bs);
        const int pv = aom_read_symbol_(&r, rp[pctx2], svt_aom_partition_cdf_length(bs));
        if (pv != PARTITION_NONE) { fprintf(stderr, "FS2 rt part %d\n", pv); return; }
    }
    aom_read_symbol_(&r, rs, 2);
    {
        static AomCdfProb rk[KF_MODE_CONTEXTS][KF_MODE_CONTEXTS][CDF_SIZE(INTRA_MODES)];
        memcpy(rk, svt_aom_default_kf_y_mode_cdf, sizeof(rk));
        const int kctx2 = intra_mode_context[DC_PRED];
        const int m2 = aom_read_symbol_(&r, rk[kctx2][kctx2], INTRA_MODES);
        if (m2 != mode) { fprintf(stderr, "FS2 rt mode %d\n", m2); return; }
        // FS3 fix: the angle-delta read after a directional mode at 8x8+
        if (S >= 8 && av1_is_directional_mode((PredictionMode)m2)) {
            static AomCdfProb ra[CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
            memcpy(ra, default_angle_delta_cdf[mode - V_PRED], sizeof(ra));
            aom_read_symbol_(&r, ra, 2 * MAX_ANGLE_DELTA + 1);
        }
        if (mode == DC_PRED && block_size_wide[bs] <= 32 && block_size_high[bs] <= 32) {
            static AomCdfProb rfi[CDF_SIZE(2)];
            memcpy(rfi, default_filter_intra_cdfs[bs], sizeof(rfi));
            aom_read_symbol_(&r, rfi, 2);
        }
    }
static TranLow rc[4096];
    memset(rc, 0, sizeof(rc));
    int rt_tx = 0;
    const int reob = svtd_read_coeffs_txb(&r, &fc2, rc, scan, ts, 0, 0, (PredictionMode)mode, COMPONENT_LUMA, 100, &rt_tx);
    int coeff_eq = (reob == (int)eob) ? 1 : 0;
    // RE7: the read-back type must equal the DERIVED type (the writer's own
    // derivation input) - a drive-fatal check, not just a gate line.
    if (rt_tx != svtd_intra_luma_tx_type(mode, ts)) {
        fprintf(stderr, "FS2 rt tx mismatch S=%d got=%d want=%d\n", S, rt_tx,
                svtd_intra_luma_tx_type(mode, ts));
        exit(1);
    }
    int first_mm = -1;
    int mm_count = 0;
    for (int i = 0; i < n; ++i) {
        if (rc[i] != qc[i]) {
            coeff_eq = 0;
            ++mm_count;
            if (first_mm < 0) first_mm = i;
            if (svtd_script) fprintf(stderr, "FS2 rt mm S=%d i=%d qc=%d rc=%d\n", S, i, (int)qc[i],
                                     (int)rc[i]);
        }
    }
    if (first_mm >= 0) {
        fprintf(stderr, "FS2 rt mismatch S=%d first=%d qc=%d rc=%d total=%d\n", S, first_mm,
                (int)qc[first_mm], (int)rc[first_mm], mm_count);
    }
    if (emit_lines) printf("fs2%d_rt %d %d\n", S, reob, coeff_eq);
    svtd_script = saved_script;
}
// ---- FS5: the grid drive (the running partition-context proof) -------------
// A 64x64 frame of the fs2 fixture coded as the 2x2 grid of 32x32 blocks at
// q100. Per block the walk is the l6 32x32Q shape with the RUNNING states:
//   [partition (10-symbol BLOCK_32X32 row, ctx from the running pctx arrays
//    via ecpart_derive_ctx; ecpart_update_ctx after - coding_loop.c:1700-1713)]
//   [skip=0, ctx 0 (all skips 0)][kf mode, ctx from the neighbor modes]
//   [delta iff directional][FI iff DC_PRED && bsize <= 32x32]
//   [token chain, the dc_sign ctx from the RUNNING coefficient NA].
// The FS3/FS4 single-TU drives see only the fresh INVALID pair; this drive
// pins the grid wiring (updatePartitionContext) the FS5 court slice mandates.
// The read twin re-walks with the same running states and asserts per-block
// roundtrips.
static void svtd_fs5_grid_drive(void) {
    svtd_trace_tag = "t:";
    static uint8_t src[4096];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) src[y * 64 + x] = (y < 32) ? (uint8_t)(4 * (x + y + 1)) : 0;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    int16_t scan32[1024];
    svtd_default_scan_32x32(scan32);
    Ts1FrameContext fc, fc_r;
    ts1_init(&fc, 100);
    ts1_init(&fc_r, 100);
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));
    static AomCdfProb angle_cdf[DIRECTIONAL_MODES][CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
    memcpy(angle_cdf, default_angle_delta_cdf, sizeof(angle_cdf));

    static uint8_t recon[4096];
    memset(recon, 0, sizeof(recon));
    int modes[4] = {0};
    static uint8_t tile[4096];
    memset(tile, 0, sizeof(tile));
    AomWriter w;
    w.ec.buf = tile;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;

    uint8_t above_pctx[16], left_pctx[16];
    memset(above_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(above_pctx));
    memset(left_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(left_pctx));
    uint8_t above_na[16], left_na[16];
    memset(above_na, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na));
    memset(left_na, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na));

    static const int px[4][2] = {{0, 0}, {32, 0}, {0, 32}, {32, 32}};
    uint16_t eobs[4] = {0};
    const int fs5g_q = 100;  // the drive's qindex (q100, the l6 32x32Q shape)
    static TranLow all_qc[4][1024];
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        const int r = px[b][1], c = px[b][0];
        const int miRow = by * 8, miCol = bx * 8;
        const int hasTop = by > 0, hasLeft = bx > 0;
        const int nTop = hasTop ? 32 : 0, nLeft = hasLeft ? 32 : 0;
        const int nTr = (hasTop && bx + 1 < 2) ? 32 : 0;
        uint8_t above[65] = {0}, left_edge[65] = {0};
        uint8_t al = 0;
        if (hasTop) {
            for (int i = 0; i < 32 + nTr; ++i) above[i] = recon[(r - 1) * 64 + c + i];
        }
        if (hasLeft) {
            for (int i = 0; i < 32; ++i) left_edge[i] = recon[(r + i) * 64 + c - 1];
        }
        if (hasTop && hasLeft) al = recon[(r - 1) * 64 + c - 1];
        const int aboveMode = hasTop ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode = hasLeft ? modes[by * 2 + bx - 1] : DC_PRED;
        svtd_filt_type =
            ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED || aboveMode == SMOOTH_H_PRED) ||
             (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED || leftMode == SMOOTH_H_PRED))
                ? 1
                : 0;
        uint8_t srcblk[1024];
        for (int i = 0; i < 32; ++i)
            for (int j = 0; j < 32; ++j) srcblk[i * 32 + j] = src[(r + i) * 64 + c + j];
        // RE5: the RD-lite ranking (the l6 mirror); q per the drive (below).
        uint32_t best_sad = 0;
        int bdelta = 0;
        const int mode = svtd_rdlite_decide(32, fs5g_q, srcblk, above, nTop, nTr, left_edge,
                                            nLeft, 0, al, aboveMode, leftMode, &best_sad, &bdelta);
        modes[b] = mode;
        modes[b] = mode;
        uint8_t pred[1024];
        svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left_edge,
                             nLeft, 0, al, TX_32X32);
        int16_t res[1024];
        for (int i = 0; i < 1024; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
        int32_t cb[1024];
        svtd_fwd2d32x32(res, 32, cb, svt_av1_fdct32_new);
        TranLow qc[1024], dq[1024];
        uint16_t eob = 0;
        svtd_quantize_fp_32x32(cb, &t, scan32, qc, dq, &eob);
        eobs[b] = eob;
        memcpy(all_qc[b], qc, sizeof(qc));

        // ---- the walk (running partition ctxs, skip ctx 0, kf ctx from the
        // neighbor modes, delta, FI iff DC, tokens with the running NA) ----
        const int pctx = ecpart_derive_ctx(above_pctx, left_pctx, miRow, miCol, BLOCK_32X32);
        svtd_script_row("part", PARTITION_NONE, part_cdf[pctx],
                        svt_aom_partition_cdf_length(BLOCK_32X32));
        aom_write_symbol(&w, PARTITION_NONE, part_cdf[pctx],
                         svt_aom_partition_cdf_length(BLOCK_32X32));
        ecpart_update_ctx(above_pctx, left_pctx, miRow, miCol, BLOCK_32X32);
        svtd_script_row("skip", 0, skip_cdf[0], 2);
        aom_write_symbol(&w, 0, skip_cdf[0], 2);
        const int top_ctx = intra_mode_context[aboveMode < 0 ? DC_PRED : (PredictionMode)aboveMode];
        const int left_ctx = intra_mode_context[leftMode < 0 ? DC_PRED : (PredictionMode)leftMode];
        svtd_script_row("mode", mode, fc.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
        aom_write_symbol(&w, mode, fc.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
        if (av1_is_directional_mode((PredictionMode)mode)) {
            svtd_script_row("delta", MAX_ANGLE_DELTA + bdelta, angle_cdf[mode - V_PRED],
                            2 * MAX_ANGLE_DELTA + 1);
            aom_write_symbol(&w, MAX_ANGLE_DELTA + bdelta, angle_cdf[mode - V_PRED],
                             2 * MAX_ANGLE_DELTA + 1);
        }
        if (mode == DC_PRED) {
            // the ADAPTING frame-context cdf (the decoder adapts
            // filter_intra_cdfs after each read; the per-block re-init from
            // default lost the adaptation and desynced the second FI symbol
            // in the d4/d32 artifacts)
            svtd_script_row("fi", 0, fc.filter_intra_cdfs[BLOCK_32X32], 2);
            aom_write_symbol(&w, 0, fc.filter_intra_cdfs[BLOCK_32X32], 2);
        }
        // the token chain: the dc_sign ctx from the RUNNING NA (the ecfrm
        // pattern; tx units 8 for the 32-wide TU)
        uint8_t* above_ptr = &above_na[miCol];
        uint8_t* left_ptr = &left_na[miRow];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < 8; ++k)
                dc_sign += ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 1)
                               ? -1
                               : ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < 8; ++k)
                dc_sign += ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 1)
                               ? -1
                               : ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
        svtd_write_coeffs_txb(&w, &fc, qc, scan32, TX_32X32, eob, 0, dc_sign_ctx,
                              (PredictionMode)mode, COMPONENT_LUMA,
                              svtd_intra_luma_tx_type(mode, TX_32X32), 100);
        // NA update (the ecfrm pattern: cul_level + set_dc_sign, the TU extent)
        int32_t cul = 0;
        for (int q = 0; q < eob; ++q) cul += abs((int)qc[scan32[q]]);
        cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
        if (eob > 0) {
            if (qc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
            else if (qc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
        }
        for (int k = 0; k < 8; ++k) above_ptr[k] = (uint8_t)cul;
        for (int k = 0; k < 8; ++k) left_ptr[k] = (uint8_t)cul;
        // recon update (lossy: dequantized inverse over the predicted block)
        svtd_inv2dadd32x32(dq, pred, 32, svt_av1_idct32_new);
        for (int i = 0; i < 32; ++i)
            for (int j = 0; j < 32; ++j) recon[(r + i) * 64 + c + j] = pred[i * 32 + j];
    }
    aom_stop_encode(&w);

    printf("fs5g32_modes");
    for (int b = 0; b < 4; ++b) printf(" %d", modes[b]);
    printf("\n");
    printf("fs5g32_eobs");
    for (int b = 0; b < 4; ++b) printf(" %d", (int)eobs[b]);
    printf("\n");
    printf("fs5g32_bytes %u", w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", tile[i]);
    printf("\n");
    printf("fs5g32_coeffs");
    for (int b = 0; b < 4; ++b)
        for (int i = 0; i < 1024; ++i) printf(" %d", (int)all_qc[b][i]);
    printf("\n");
    printf("fs5g32_recon");
    for (int i = 0; i < 4096; ++i) printf(" %d", (int)recon[i]);
    printf("\n");

    // read twin with the SAME running states
    uint8_t above_pctx_r[16], left_pctx_r[16];
    memset(above_pctx_r, (int)INVALID_NEIGHBOR_DATA, sizeof(above_pctx_r));
    memset(left_pctx_r, (int)INVALID_NEIGHBOR_DATA, sizeof(left_pctx_r));
    uint8_t above_na_r[16], left_na_r[16];
    memset(above_na_r, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na_r));
    memset(left_na_r, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na_r));
    static AomCdfProb rpart[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(rpart, default_partition_cdf, sizeof(rpart));
    static AomCdfProb rskip[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(rskip, default_skip_cdfs, sizeof(rskip));
    static AomCdfProb rangle[DIRECTIONAL_MODES][CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
    memcpy(rangle, default_angle_delta_cdf, sizeof(rangle));
    aom_reader rr;
    if (aom_reader_init(&rr, tile, w.pos)) { fprintf(stderr, "FS5 reader init\n"); return; }
    rr.allow_update_cdf = 1;
    printf("fs5g32_rt");
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        const int miRow = by * 8, miCol = bx * 8;
        const int pctx2 = ecpart_derive_ctx(above_pctx_r, left_pctx_r, miRow, miCol, BLOCK_32X32);
        const int pv = aom_read_symbol_(&rr, rpart[pctx2],
                                        svt_aom_partition_cdf_length(BLOCK_32X32));
        if (pv != PARTITION_NONE) { fprintf(stderr, "FS5 rt part %d\n", pv); break; }
        ecpart_update_ctx(above_pctx_r, left_pctx_r, miRow, miCol, BLOCK_32X32);
        aom_read_symbol_(&rr, rskip[0], 2);
        const int aboveMode2 = by > 0 ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode2 = bx > 0 ? modes[by * 2 + bx - 1] : DC_PRED;
        const int top_ctx2 =
            intra_mode_context[aboveMode2 < 0 ? DC_PRED : (PredictionMode)aboveMode2];
        const int left_ctx2 =
            intra_mode_context[leftMode2 < 0 ? DC_PRED : (PredictionMode)leftMode2];
        const int rmode = aom_read_symbol_(&rr, fc_r.kf_y_cdf[top_ctx2][left_ctx2], INTRA_MODES);
        if (rmode != modes[b]) { fprintf(stderr, "FS5 rt mode %d\n", rmode); break; }
        if (av1_is_directional_mode((PredictionMode)rmode)) {
            static AomCdfProb ra[CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
            memcpy(ra, default_angle_delta_cdf[rmode - V_PRED], sizeof(ra));
            aom_read_symbol_(&rr, ra, 2 * MAX_ANGLE_DELTA + 1);
        }
        if (rmode == DC_PRED) {
            aom_read_symbol_(&rr, fc_r.filter_intra_cdfs[BLOCK_32X32], 2);
        }
        // dc_sign ctx from the running NA (mirror of the writer)
        uint8_t* above_ptr = &above_na_r[miCol];
        uint8_t* left_ptr = &left_na_r[miRow];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < 8; ++k)
                dc_sign += ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 1)
                               ? -1
                               : ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < 8; ++k)
                dc_sign += ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 1)
                               ? -1
                               : ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx2 = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
        static TranLow rc[1024];
        memset(rc, 0, sizeof(rc));
        const int reob = svtd_read_coeffs_txb(&rr, &fc_r, rc, scan32, TX_32X32, 0, dc_sign_ctx2,
                                              (PredictionMode)modes[b], COMPONENT_LUMA, 100, NULL);
        int ok = (reob == (int)eobs[b]);
        for (int q = 0; q < (int)eobs[b]; ++q) {
            if (rc[scan32[q]] != all_qc[b][scan32[q]]) { ok = 0; break; }
        }
        printf(" %d", ok);
        // NA update (the reader side)
        int32_t cul2 = 0;
        for (int q = 0; q < reob; ++q) cul2 += abs((int)rc[scan32[q]]);
        cul2 = AOMMIN(cul2, COEFF_CONTEXT_MASK);
        if (reob > 0) {
            if (rc[0] < 0) cul2 |= 1 << COEFF_CONTEXT_BITS;
            else if (rc[0] > 0) cul2 += 2 << COEFF_CONTEXT_BITS;
        }
        for (int k = 0; k < 8; ++k) above_na_r[miCol + k] = (uint8_t)cul2;
        for (int k = 0; k < 8; ++k) left_na_r[miRow + k] = (uint8_t)cul2;
    }
    printf("\n");
}
// ---- FS5c: the 4x4-geometry artifact drive ---------------------------------
// The 4x4 TU exists only as a partition leaf: the decoder aligns frame dims
// to 8 pixels (aligned_width = ALIGN_POWER_OF_TWO(w, 3)), so a 4x4 frame has
// a 2x2 mi grid and the 8x8 node READS a 4-symbol partition symbol
// (partition_plane_context bsl=0, the fresh ctx-0 row
// {19132, 25510, 30392}) and PARTITION_SPLITs to four 4x4 leaves, each
// coded WITHOUT a partition symbol (bsize < 8 -> forced NONE). The d4
// artifact's tile is therefore an 8x8 frame coded as
//   [part@8 SPLIT][4x [skip][kf, no delta: bsize < 8X8][FI iff DC][tx][tokens]]
// with the running coefficient NA. Measured against the real decoder
// (dav1d 1.5.4 TD4 trace): the previous single-4x4-TU tile desynced at the
// first symbol (the decoder read the 4-symbol partition row where the tile
// began with the 2-symbol skip).
static uint8_t svtd_fs5g4_tile[256];
static uint32_t svtd_fs5g4_pos;
static void svtd_fs5_grid4_drive(void) {
    svtd_trace_tag = "v:";
    static uint8_t src[64];
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) src[y * 8 + x] = (y < 4) ? (uint8_t)(4 * (x + y + 1)) : 0;
    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    int16_t scan4[16];
    svtd_default_scan_4x4(scan4);
    Ts1FrameContext fc, fc_r;
    ts1_init(&fc, 100);
    ts1_init(&fc_r, 100);
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));

    static uint8_t recon[64];
    memset(recon, 0, sizeof(recon));
    int modes[4] = {0};
    static uint8_t tile[256];
    memset(tile, 0, sizeof(tile));
    AomWriter w;
    w.ec.buf = tile;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;

    uint8_t above_pctx[16], left_pctx[16];
    memset(above_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(above_pctx));
    memset(left_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(left_pctx));
    uint8_t above_na[16], left_na[16];
    memset(above_na, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na));
    memset(left_na, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na));

    static const int px[4][2] = {{0, 0}, {4, 0}, {0, 4}, {4, 4}};
    uint16_t eobs[4] = {0};
    static TranLow all_qc[4][16];
    // the 8x8-level SPLIT symbol (ctx 0, fresh; the frame root)
    const int pctx0 = ecpart_derive_ctx(above_pctx, left_pctx, 0, 0, BLOCK_8X8);
    svtd_script_row("part", PARTITION_SPLIT, part_cdf[pctx0],
                    svt_aom_partition_cdf_length(BLOCK_8X8));
    aom_write_symbol(&w, PARTITION_SPLIT, part_cdf[pctx0],
                     svt_aom_partition_cdf_length(BLOCK_8X8));
    ecpart_update_ctx(above_pctx, left_pctx, 0, 0, BLOCK_8X8);
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        const int r = px[b][1], c = px[b][0];
        const int miRow = by, miCol = bx;
        const int hasTop = by > 0, hasLeft = bx > 0;
        const int nTop = hasTop ? 4 : 0, nLeft = hasLeft ? 4 : 0;
        const int nTr = (hasTop && bx + 1 < 2) ? 4 : 0;
        uint8_t above[9] = {0}, left_edge[9] = {0};
        uint8_t al = 0;
        if (hasTop) {
            for (int i = 0; i < 4 + nTr; ++i) above[i] = recon[(r - 1) * 8 + c + i];
        }
        if (hasLeft) {
            for (int i = 0; i < 4; ++i) left_edge[i] = recon[(r + i) * 8 + c - 1];
        }
        if (hasTop && hasLeft) al = recon[(r - 1) * 8 + c - 1];
        const int aboveMode = hasTop ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode = hasLeft ? modes[by * 2 + bx - 1] : DC_PRED;
        svtd_filt_type =
            ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED || aboveMode == SMOOTH_H_PRED) ||
             (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED || leftMode == SMOOTH_H_PRED))
                ? 1
                : 0;
        uint8_t srcblk[16];
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) srcblk[i * 4 + j] = src[(r + i) * 8 + c + j];
        // RE5: the RD-lite ranking (the l6 mirror); q100 (the drive's quantizer).
        uint32_t best_sad = 0;
        int bdelta = 0;
        const int mode = svtd_rdlite_decide(4, 100, srcblk, above, hasTop ? 4 : 0, nTr, left_edge,
                                            hasLeft ? 4 : 0, 0, al, aboveMode, leftMode, &best_sad, &bdelta);
        modes[b] = mode;
        modes[b] = mode;
        // RE7: the composition runs at the DERIVED type (the fs2 note)
        const int ltx = svtd_intra_luma_tx_type(mode, TX_4X4);
        const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
        const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
        uint8_t pred[16];
        svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, hasTop ? 4 : 0,
                             nTr, left_edge, hasLeft ? 4 : 0, 0, al, TX_4X4);
        int16_t res[16];
        for (int i = 0; i < 16; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
        int32_t cb[16];
        svtd_fwd2d4x4_t(res, 4, cb, adstCol ? svt_av1_fadst4_new : svt_av1_fdct4_new,
                        adstRow ? svt_av1_fadst4_new : svt_av1_fdct4_new);
        TranLow qc[16], dq[16];
        uint16_t eob = 0;
        svtd_quantize_fp_4x4(cb, &t, scan4, qc, dq, &eob);
        eobs[b] = eob;
        memcpy(all_qc[b], qc, sizeof(qc));
        // the leaf walk: [skip ctx 0][kf, NO delta (bsize < 8X8)][FI iff DC]
        // [tx + tokens with the dc_sign ctx from the running NA]
        svtd_script_row("skip", 0, skip_cdf[0], 2);
        aom_write_symbol(&w, 0, skip_cdf[0], 2);
        const int top_ctx = intra_mode_context[aboveMode < 0 ? DC_PRED : (PredictionMode)aboveMode];
        const int left_ctx = intra_mode_context[leftMode < 0 ? DC_PRED : (PredictionMode)leftMode];
        svtd_script_row("mode", mode, fc.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
        aom_write_symbol(&w, mode, fc.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
        if (mode == DC_PRED) {
            // the ADAPTING frame-context cdf (the decoder adapts
            // filter_intra_cdfs after each read; the per-block re-init from
            // default lost the adaptation and desynced the second FI symbol
            // in the d4/d32 artifacts)
            svtd_script_row("fi", 0, fc.filter_intra_cdfs[BLOCK_4X4], 2);
            aom_write_symbol(&w, 0, fc.filter_intra_cdfs[BLOCK_4X4], 2);
        }
        uint8_t* above_ptr = &above_na[miCol];
        uint8_t* left_ptr = &left_na[miRow];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            dc_sign += ((above_ptr[0] >> COEFF_CONTEXT_BITS) == 1)
                           ? -1
                           : ((above_ptr[0] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            dc_sign += ((left_ptr[0] >> COEFF_CONTEXT_BITS) == 1)
                           ? -1
                           : ((left_ptr[0] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
        svtd_write_coeffs_txb(&w, &fc, qc, scan4, TX_4X4, eob, 0, dc_sign_ctx,
                              (PredictionMode)mode, COMPONENT_LUMA,
                              svtd_intra_luma_tx_type(mode, TX_4X4), 100);
        int32_t cul = 0;
        for (int q = 0; q < eob; ++q) cul += abs((int)qc[scan4[q]]);
        cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
        if (eob > 0) {
            if (qc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
            else if (qc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
        }
        above_ptr[0] = (uint8_t)cul;
        left_ptr[0] = (uint8_t)cul;
        ecpart_update_ctx(above_pctx, left_pctx, miRow, miCol, BLOCK_4X4);
        svtd_inv2dadd4x4_t(dq, pred, 4, adstRow ? svt_av1_iadst4_new : svt_av1_idct4_new,
                           adstCol ? svt_av1_iadst4_new : svt_av1_idct4_new);
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) recon[(r + i) * 8 + c + j] = pred[i * 4 + j];
    }
    aom_stop_encode(&w);
    memcpy(svtd_fs5g4_tile, tile, w.pos);
    svtd_fs5g4_pos = w.pos;

    printf("fs5g4_modes");
    for (int b = 0; b < 4; ++b) printf(" %d", modes[b]);
    printf("\n");
    printf("fs5g4_eobs");
    for (int b = 0; b < 4; ++b) printf(" %d", (int)eobs[b]);
    printf("\n");
    printf("fs5g4_bytes %u", w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", tile[i]);
    printf("\n");
    printf("fs5g4_coeffs");
    for (int b = 0; b < 4; ++b)
        for (int i = 0; i < 16; ++i) printf(" %d", (int)all_qc[b][i]);
    printf("\n");
    printf("fs5g4_recon");
    for (int i = 0; i < 64; ++i) printf(" %d", (int)recon[i]);
    printf("\n");

    // read twin with the same running states
    uint8_t above_pctx_r[16], left_pctx_r[16];
    memset(above_pctx_r, (int)INVALID_NEIGHBOR_DATA, sizeof(above_pctx_r));
    memset(left_pctx_r, (int)INVALID_NEIGHBOR_DATA, sizeof(left_pctx_r));
    uint8_t above_na_r[16], left_na_r[16];
    memset(above_na_r, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na_r));
    memset(left_na_r, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na_r));
    aom_reader rr;
    if (aom_reader_init(&rr, tile, w.pos)) { fprintf(stderr, "FS5c reader init\n"); return; }
    rr.allow_update_cdf = 1;
    static AomCdfProb rpart[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(rpart, default_partition_cdf, sizeof(rpart));
    static AomCdfProb rskip[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(rskip, default_skip_cdfs, sizeof(rskip));
    printf("fs5g4_rt");
    {
        const int pctx2 = ecpart_derive_ctx(above_pctx_r, left_pctx_r, 0, 0, BLOCK_8X8);
        const int pv =
            aom_read_symbol_(&rr, rpart[pctx2], svt_aom_partition_cdf_length(BLOCK_8X8));
        if (pv != PARTITION_SPLIT) { fprintf(stderr, "FS5c rt part %d\n", pv); }
    }
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        const int miRow = by, miCol = bx;
        aom_read_symbol_(&rr, rskip[0], 2);
        const int aboveMode2 = by > 0 ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode2 = bx > 0 ? modes[by * 2 + bx - 1] : DC_PRED;
        const int top_ctx2 =
            intra_mode_context[aboveMode2 < 0 ? DC_PRED : (PredictionMode)aboveMode2];
        const int left_ctx2 =
            intra_mode_context[leftMode2 < 0 ? DC_PRED : (PredictionMode)leftMode2];
        const int rmode = aom_read_symbol_(&rr, fc_r.kf_y_cdf[top_ctx2][left_ctx2], INTRA_MODES);
        if (rmode != modes[b]) { fprintf(stderr, "FS5c rt mode %d\n", rmode); break; }
        if (rmode == DC_PRED) {
            aom_read_symbol_(&rr, fc_r.filter_intra_cdfs[BLOCK_4X4], 2);
        }
        uint8_t* above_ptr = &above_na_r[miCol];
        uint8_t* left_ptr = &left_na_r[miRow];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            dc_sign += ((above_ptr[0] >> COEFF_CONTEXT_BITS) == 1)
                           ? -1
                           : ((above_ptr[0] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            dc_sign += ((left_ptr[0] >> COEFF_CONTEXT_BITS) == 1)
                           ? -1
                           : ((left_ptr[0] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx2 = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
        static TranLow rc[16];
        memset(rc, 0, sizeof(rc));
        const int reob = svtd_read_coeffs_txb(&rr, &fc_r, rc, scan4, TX_4X4, 0, dc_sign_ctx2,
                                              (PredictionMode)modes[b], COMPONENT_LUMA, 100, NULL);
        int ok = (reob == (int)eobs[b]);
        for (int q = 0; q < (int)eobs[b]; ++q) {
            if (rc[scan4[q]] != all_qc[b][scan4[q]]) { ok = 0; break; }
        }
        printf(" %d", ok);
        int32_t cul2 = 0;
        for (int q = 0; q < reob; ++q) cul2 += abs((int)rc[scan4[q]]);
        cul2 = AOMMIN(cul2, COEFF_CONTEXT_MASK);
        if (reob > 0) {
            if (rc[0] < 0) cul2 |= 1 << COEFF_CONTEXT_BITS;
            else if (rc[0] > 0) cul2 += 2 << COEFF_CONTEXT_BITS;
        }
        above_na_r[miCol] = (uint8_t)cul2;
        left_na_r[miRow] = (uint8_t)cul2;
        ecpart_update_ctx(above_pctx_r, left_pctx_r, miRow, miCol, BLOCK_4X4);
    }
    printf("\n");
}
// TS1 driver: one 16x16 TU (f16 block 0, q100) + 4x4/8x8 TUs (multi-size
// eob selection coverage). Writes, reads back, compares.
static int svtd_ts1_drive(uint8_t* buf, int verbose) {
    // f16 fixture (same as f16_modes): top half ramp, bottom zero
    uint8_t src[1024];
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) src[y * 32 + x] = (y < 16) ? (uint8_t)(4 * (x + y + 1)) : 0;

    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    int16_t scan16[256], scan8[64], scan4[16];
    svtd_default_scan_16x16(scan16);
    svtd_default_scan_8x8(scan8);
    svtd_default_scan_4x4(scan4);

    // 16x16 TU: block (bx=0, by=0)
    uint8_t srcblk[256];
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 16; ++j) srcblk[i * 16 + j] = src[i * 32 + j];
    int16_t res16[256];
    for (int i = 0; i < 256; ++i) res16[i] = (int16_t)srcblk[i];  // DC_PRED with no neighbors -> predictor 0
    int32_t cb16[256];
    svtd_fwd2d16x16(res16, 16, cb16, svt_av1_fdct16_new);
    TranLow qc16[256], dq16[256];
    uint16_t eob16 = 0;
    svtd_quantize_fp_16x16(cb16, &t, scan16, qc16, dq16, &eob16);

    // 8x8 TU: block (bx=1, by=0)
    int16_t res8[64];
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j) res8[i * 8 + j] = (int16_t)src[i * 32 + 16 + j];
    int32_t cb8[64];
    svtd_fwd2d8x8(res8, 8, cb8, svt_av1_fdct8_new);
    TranLow qc8[64], dq8[64];
    uint16_t eob8 = 0;
    svtd_quantize_fp_8x8(cb8, &t, scan8, qc8, dq8, &eob8);

    // 4x4 TU: block (bx=0, by=1) top-left
    int16_t res4[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) res4[i * 4 + j] = (int16_t)src[(16 + i) * 32 + j];
    int32_t cb4[16];
    svtd_fwd2d4x4(res4, 4, cb4, svt_av1_fdct4_new);
    TranLow qc4[16], dq4[16];
    uint16_t eob4 = 0;
    svtd_quantize_fp_4x4(cb4, &t, scan4, qc4, dq4, &eob4);

    Ts1FrameContext fc;
    ts1_init(&fc, 100);
    Ts1FrameContext fc_r;
    ts1_init(&fc_r, 100);

    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;

    // contexts: our whole-block TUs always have plane_bsize == tx_bsize
    // (svt_aom_get_txb_ctx :298-299) -> txb_skip_ctx = 0; dc_sign_ctx = 0
    // (no coded neighbors yet). TS2 ports the general ctx derivation.
    svtd_write_coeffs_txb(&w, &fc, qc16, scan16, TX_16X16, eob16, 0, 0, DC_PRED, COMPONENT_LUMA, DCT_DCT, 100);
    svtd_write_coeffs_txb(&w, &fc, qc8, scan8, TX_8X8, eob8, 0, 0, DC_PRED, COMPONENT_LUMA, DCT_DCT, 100);
    svtd_write_coeffs_txb(&w, &fc, qc4, scan4, TX_4X4, eob4, 0, 0, DC_PRED, COMPONENT_LUMA, DCT_DCT, 100);
    aom_stop_encode(&w);

    if (verbose) {
        printf("ectok_eob %u %u %u\n", eob16, eob8, eob4);

        printf("ectok_bytes %u", w.pos);
        for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
        printf("\n");
    }

    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    TranLow rc16[256], rc8[64], rc4[16];
    int reob16 = svtd_read_coeffs_txb(&r, &fc_r, rc16, scan16, TX_16X16, 0, 0, DC_PRED, COMPONENT_LUMA, 100, NULL);
    int reob8 = svtd_read_coeffs_txb(&r, &fc_r, rc8, scan8, TX_8X8, 0, 0, DC_PRED, COMPONENT_LUMA, 100, NULL);
    int reob4 = svtd_read_coeffs_txb(&r, &fc_r, rc4, scan4, TX_4X4, 0, 0, DC_PRED, COMPONENT_LUMA, 100, NULL);
    if (verbose) printf("ectok_rt %d %d %d\n", reob16, reob8, reob4);

    if (reob16 != (int)eob16 || reob8 != (int)eob8 || reob4 != (int)eob4) {
        return 3;
    }
    for (int i = 0; i < 256; ++i)
        if (rc16[i] != qc16[i]) return 4;
    for (int i = 0; i < 64; ++i)
        if (rc8[i] != qc8[i]) return 5;
    for (int i = 0; i < 16; ++i)
        if (rc4[i] != qc4[i]) return 6;

    if (memcmp(fc.txb_skip_cdf, fc_r.txb_skip_cdf, sizeof(fc.txb_skip_cdf))) return 7;
    if (memcmp(fc.dc_sign_cdf, fc_r.dc_sign_cdf, sizeof(fc.dc_sign_cdf))) return 7;
    if (memcmp(fc.coeff_base_eob_cdf, fc_r.coeff_base_eob_cdf, sizeof(fc.coeff_base_eob_cdf))) return 7;
    if (memcmp(fc.coeff_base_cdf, fc_r.coeff_base_cdf, sizeof(fc.coeff_base_cdf))) return 7;
    if (memcmp(fc.coeff_br_cdf, fc_r.coeff_br_cdf, sizeof(fc.coeff_br_cdf))) return 7;
    if (memcmp(fc.eob_extra_cdf, fc_r.eob_extra_cdf, sizeof(fc.eob_extra_cdf))) return 7;
    if (memcmp(fc.eob_flag_cdf16, fc_r.eob_flag_cdf16, sizeof(fc.eob_flag_cdf16))) return 7;
    if (memcmp(fc.eob_flag_cdf32, fc_r.eob_flag_cdf32, sizeof(fc.eob_flag_cdf32))) return 7;
    if (memcmp(fc.eob_flag_cdf64, fc_r.eob_flag_cdf64, sizeof(fc.eob_flag_cdf64))) return 7;
    if (memcmp(fc.eob_flag_cdf128, fc_r.eob_flag_cdf128, sizeof(fc.eob_flag_cdf128))) return 7;
    if (memcmp(fc.eob_flag_cdf256, fc_r.eob_flag_cdf256, sizeof(fc.eob_flag_cdf256))) return 7;
    if (memcmp(fc.eob_flag_cdf512, fc_r.eob_flag_cdf512, sizeof(fc.eob_flag_cdf512))) return 7;
    if (memcmp(fc.eob_flag_cdf1024, fc_r.eob_flag_cdf1024, sizeof(fc.eob_flag_cdf1024))) return 7;
    return 0;
}
// ---- TS3: full-frame 4x 16x16 token stream (skip=0, q100) ------------------
// 4 f16 blocks, decided modes {1,7,2,2} via the D2 policy loop (same as
// svtd_frame_auto_16x16_blocks), skip=0 for all four (no skip decision
// logic). Per block: kf_y_mode + angle_delta + filter_intra skip + tx_type
// + txb_skip + eob_pt + eob_extra + base_eob/br + base/br + signs/golomb.
// The predictor is the DECIDED mode's build_intra_predictors output (M1
// availability), NOT DC=0 - matching the l6 pipeline's residual computation.
static int svtd_ts3_drive(uint8_t* buf) {
    uint8_t src[1024];
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) src[y * 32 + x] = (y < 16) ? (uint8_t)(4 * (x + y + 1)) : 0;

    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    int16_t scan16[256];
    svtd_default_scan_16x16(scan16);

    Ts1FrameContext fc;
    ts1_init(&fc, 100);
    Ts1FrameContext fc_r;
    ts1_init(&fc_r, 100);

    uint8_t recon[1024];
    memset(recon, 0, sizeof(recon));
    int modes[4] = {0};
    int bdeltas[4] = {0};  // RE6: the chosen angle delta per block (the second pass reads it)

    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;

    uint8_t above_na[16], left_na[8];
    memset(above_na, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na));
    memset(left_na, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na));

    static const int px[4][2] = {{0, 0}, {16, 0}, {0, 16}, {16, 16}};
    static const int mi[4][2] = {{0, 0}, {0, 4}, {4, 0}, {4, 4}};
    uint16_t eobs[4] = {0};
    static TranLow all_qc[4][256];
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        const int r = px[b][1], c = px[b][0];
        const int hasTop = by > 0, hasLeft = bx > 0;
        const int hasAL = hasTop && hasLeft;
        const int nTop = hasTop ? 16 : 0, nLeft = hasLeft ? 16 : 0;
        const int nTr = (hasTop && bx + 1 < 2) ? 16 : 0;
        uint8_t above[33] = {0}, left_edge[33] = {0};
        uint8_t al = 0;
        if (hasTop) svtd_gather_above(above, recon, 32, c, r, 16, nTr);
        if (hasLeft) for (int i = 0; i < 16; ++i) left_edge[i] = recon[(r + i) * 32 + c - 1];
        if (hasTop && hasLeft) al = recon[(r - 1) * 32 + c - 1];
        const int aboveMode = hasTop ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode = hasLeft ? modes[by * 2 + bx - 1] : DC_PRED;
        svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED || aboveMode == SMOOTH_H_PRED) ||
                          (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED || leftMode == SMOOTH_H_PRED)) ? 1 : 0;
        uint8_t srcblk[256];
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) srcblk[i * 16 + j] = src[(r + i) * 32 + c + j];
        // RE5: the RD-lite ranking (the l6 mirror); q100 (the drive's quantizer).
        uint32_t best_sad = 0;
        int bdelta = 0;
        const int mode = svtd_rdlite_decide(16, 100, srcblk, above, nTop, nTr, left_edge,
                                            nLeft, 0, al, aboveMode, leftMode, &best_sad, &bdelta);
        modes[b] = mode;
        bdeltas[b] = bdelta;
        // RE7: the composition runs at the DERIVED type (the fs2 note)
        const int ltx = svtd_intra_luma_tx_type(mode, TX_16X16);
        const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
        const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
        // decided-mode predictor (NOT DC=0)
        uint8_t pred[256];
        svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left_edge, nLeft, 0, al, TX_16X16);
        int16_t res[256];
        for (int i = 0; i < 256; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
        int32_t cb[256];
        svtd_fwd2d16x16_t(res, 16, cb, adstCol ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                          adstRow ? svt_av1_fadst16_new : svt_av1_fdct16_new);
        TranLow qc[256], dq[256];
        uint16_t eob = 0;
        svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob);
        eobs[b] = eob;
        memcpy(all_qc[b], qc, sizeof(all_qc[b]));
        // recon (LOSSY at q100: quantize -> dequantize -> inverse)
        svtd_inv2dadd16x16_t(dq, pred, 16, adstRow ? svt_av1_iadst16_new : svt_av1_idct16_new,
                             adstCol ? svt_av1_iadst16_new : svt_av1_idct16_new);
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) recon[(r + i) * 32 + c + j] = pred[i * 16 + j];
    }
    printf("ecfrm_modes");
    for (int b = 0; b < 4; ++b) printf(" %d", modes[b]);
    printf("\n");
    printf("ecfrm_eobs");
    for (int b = 0; b < 4; ++b) printf(" %d", (int)eobs[b]);
    printf("\n");

    // token emission loop (raster order, using the recon from the decision pass)
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        const int r = px[b][1], c = px[b][0];
        const int hasTop = by > 0, hasLeft = bx > 0;
        const int hasAL = hasTop && hasLeft;
        const int nTop = hasTop ? 16 : 0, nLeft = hasLeft ? 16 : 0;
        const int nTr = (hasTop && bx + 1 < 2) ? 16 : 0;
        uint8_t above[33] = {0}, left_edge[33] = {0};
        uint8_t al = 0;
        if (hasTop) svtd_gather_above(above, recon, 32, c, r, 16, nTr);
        if (hasLeft) for (int i = 0; i < 16; ++i) left_edge[i] = recon[(r + i) * 32 + c - 1];
        if (hasTop && hasLeft) al = recon[(r - 1) * 32 + c - 1];
        const int aboveMode = hasTop ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode = hasLeft ? modes[by * 2 + bx - 1] : DC_PRED;
        svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED || aboveMode == SMOOTH_H_PRED) ||
                          (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED || leftMode == SMOOTH_H_PRED)) ? 1 : 0;

        // recompute the residual using the same recon edges
        uint8_t srcblk[256];
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) srcblk[i * 16 + j] = src[(r + i) * 32 + c + j];
        uint8_t pred[256];
        svtd_call_builder_tx(pred, modes[b], bdeltas[b], FILTER_INTRA_MODES, 0, above, nTop, nTr, left_edge, nLeft, 0, al, TX_16X16);
        int16_t res[256];
        for (int i = 0; i < 256; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
        int32_t cb[256];
        // RE7: the SAME derived type as the decision pass
        const int ltx2 = svtd_intra_luma_tx_type(modes[b], TX_16X16);
        svtd_fwd2d16x16_t(res, 16, cb, (ltx2 == ADST_DCT || ltx2 == ADST_ADST) ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                          (ltx2 == DCT_ADST || ltx2 == ADST_ADST) ? svt_av1_fadst16_new : svt_av1_fdct16_new);
        TranLow qc[256], dq[256];
        uint16_t eob = 0;
        svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob);

        // 1. kf_y_mode (BSF1)
        const int top_ctx = intra_mode_context[aboveMode < 0 ? DC_PRED : (PredictionMode)aboveMode];
        const int left_ctx = intra_mode_context[leftMode < 0 ? DC_PRED : (PredictionMode)leftMode];
        aom_write_symbol(&w, modes[b], fc.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);

        // 2. angle delta for directional modes (the chosen delta, RE6)
        if (av1_is_directional_mode((PredictionMode)modes[b])) {
            aom_write_symbol(&w, MAX_ANGLE_DELTA + bdeltas[b], fc.angle_delta_cdf[modes[b] - V_PRED], 2 * MAX_ANGLE_DELTA + 1);
        }
        if (modes[b] == DC_PRED) {
            aom_write_symbol(&w, 0, fc.filter_intra_cdfs[BLOCK_16X16], 2);
        }

        // 4. tx-type: emitted INSIDE svtd_write_coeffs_txb (one symbol, after
        // txb_skip, before eob_pt) - mirroring the l7 writeTxbCoeffs structure

        // 5. token chain (TS1+TS2)
        const int eob_tok = svtd_eob_from_coeffs(qc, scan16, TX_16X16);
        const int tx_w = eb_tx_size_wide_unit[TX_16X16];
        const int tx_h = eb_tx_size_high_unit[TX_16X16];
        uint8_t* above_ptr = &above_na[px[b][0] / 4];
        uint8_t* left_ptr = &left_na[px[b][1] / 4];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_w; ++k) dc_sign += ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_h; ++k) dc_sign += ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
        svtd_write_coeffs_txb(&w, &fc, qc, scan16, TX_16X16, eob_tok, 0, dc_sign_ctx,
                              (PredictionMode)modes[b], COMPONENT_LUMA,
                              svtd_intra_luma_tx_type(modes[b], TX_16X16), 100);

        // NA update
        int32_t cul = 0;
        for (int q = 0; q < eob_tok; ++q) cul += abs((int)qc[scan16[q]]);
        cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
        if (eob_tok > 0) {
            if (qc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
            else if (qc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
        }
        for (int k = 0; k < tx_w; ++k) above_ptr[k] = (uint8_t)cul;
        for (int k = 0; k < tx_h; ++k) left_ptr[k] = (uint8_t)cul;
    }
    aom_stop_encode(&w);
    printf("ecfrm_bytes %u", w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
    printf("\n");

    // read twin
    uint8_t above_r[16], left_r[8];
    memset(above_r, (int)INVALID_NEIGHBOR_DATA, sizeof(above_r));
    memset(left_r, (int)INVALID_NEIGHBOR_DATA, sizeof(left_r));
    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    int rt_bad = 0;
    printf("ecfrm_rt");
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        // NOTE: `row`/`col`, NOT `r` - `r` here would shadow the aom_reader
        // above, and every &r read would decode from the row int as garbage.
        const int row = px[b][1], col = px[b][0];
        const int hasTop = by > 0, hasLeft = bx > 0;
        const int hasAL = hasTop && hasLeft;
        const int nTop = hasTop ? 16 : 0, nLeft = hasLeft ? 16 : 0;
        const int nTr = (hasTop && bx + 1 < 2) ? 16 : 0;
        uint8_t above[33] = {0}, left_edge[33] = {0};
        uint8_t al = 0;
        if (hasTop) svtd_gather_above(above, recon, 32, col, row, 16, nTr);
        if (hasLeft) for (int i = 0; i < 16; ++i) left_edge[i] = recon[(row + i) * 32 + col - 1];
        if (hasTop && hasLeft) al = recon[(row - 1) * 32 + col - 1];
        const int aboveMode = hasTop ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode = hasLeft ? modes[by * 2 + bx - 1] : DC_PRED;
        svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED || aboveMode == SMOOTH_H_PRED) ||
                          (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED || leftMode == SMOOTH_H_PRED)) ? 1 : 0;

        // 1. kf_y_mode read
        const int top_ctx = intra_mode_context[aboveMode < 0 ? DC_PRED : (PredictionMode)aboveMode];
        const int left_ctx = intra_mode_context[leftMode < 0 ? DC_PRED : (PredictionMode)leftMode];
        const int m = aom_read_symbol_(&r, fc_r.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
        printf(" %d", m);
        if (m != modes[b]) rt_bad = 1;

        // 2. angle delta read
        if (av1_is_directional_mode((PredictionMode)modes[b])) {
            aom_read_symbol_(&r, fc_r.angle_delta_cdf[modes[b] - V_PRED], 2 * MAX_ANGLE_DELTA + 1);
        }

        // 3. filter-intra read: the decoder reads the FI symbol exactly when
        // the writer wrote it (DC_PRED blocks at bsize <= 32x32), through the
        // ADAPTING frame-context cdf.
        if (modes[b] == DC_PRED) {
            const int rfi = aom_read_symbol_(&r, fc_r.filter_intra_cdfs[BLOCK_16X16], 2);
            printf(" %d", rfi);
            if (rfi != 0) rt_bad = 1;
        }

        // 4. tx-type: read INSIDE svtd_read_coeffs_txb (mirrors the write side)

        // 5. token chain read
        const int tx_w = eb_tx_size_wide_unit[TX_16X16];
        const int tx_h = eb_tx_size_high_unit[TX_16X16];
        uint8_t* above_ptr = &above_r[px[b][0] / 4];
        uint8_t* left_ptr = &left_r[px[b][1] / 4];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_w; ++k) dc_sign += ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_h; ++k) dc_sign += ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
        // recompute the quantized coefficients from the same predictor
        uint8_t srcblk[256];
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) srcblk[i * 16 + j] = src[(row + i) * 32 + col + j];
        uint8_t pred[256];
        svtd_call_builder_tx(pred, modes[b], bdeltas[b], FILTER_INTRA_MODES, 0, above, nTop, nTr, left_edge, nLeft, 0, al, TX_16X16);
        int16_t res[256];
        for (int i = 0; i < 256; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
        int32_t cb[256];
        // RE7: the SAME derived type as the decision pass (the read twin's
        // recomputed chain must equal the written one, symbols included)
        const int ltxR = svtd_intra_luma_tx_type(modes[b], TX_16X16);
        svtd_fwd2d16x16_t(res, 16, cb, (ltxR == ADST_DCT || ltxR == ADST_ADST) ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                          (ltxR == DCT_ADST || ltxR == ADST_ADST) ? svt_av1_fadst16_new : svt_av1_fdct16_new);
        TranLow qc[256], dq[256];
        uint16_t eob_q = 0;
        svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob_q);

        TranLow rc[256];
        memset(rc, 0, sizeof(rc));
        int rt_tx = 0;
        const int reob = svtd_read_coeffs_txb(&r, &fc_r, rc, scan16, TX_16X16, 0, dc_sign_ctx,
                                              (PredictionMode)m, COMPONENT_LUMA, 100, &rt_tx);
        printf(" %d", reob);
        if (reob != (int)eob_q) rt_bad = 1;
        if (rt_tx != svtd_intra_luma_tx_type(m, TX_16X16)) rt_bad = 1;
        for (int i = 0; i < 256; ++i) if (rc[i] != qc[i]) rt_bad = 1;

        // NA update
        int32_t cul = 0;
        for (int q = 0; q < reob; ++q) cul += abs((int)rc[scan16[q]]);
        cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
        if (reob > 0) {
            if (rc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
            else if (rc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
        }
        for (int k = 0; k < tx_w; ++k) above_ptr[k] = (uint8_t)cul;
        for (int k = 0; k < tx_h; ++k) left_ptr[k] = (uint8_t)cul;
    }
    printf("\n");
    if (rt_bad) { fprintf(stderr, "TS3 roundtrip FAILED\n"); return 3; }

    int cdf_eq = 1;
    if (memcmp(fc.txb_skip_cdf, fc_r.txb_skip_cdf, sizeof(fc.txb_skip_cdf))) cdf_eq = 0;
    if (memcmp(fc.dc_sign_cdf, fc_r.dc_sign_cdf, sizeof(fc.dc_sign_cdf))) cdf_eq = 0;
    if (memcmp(fc.coeff_base_eob_cdf, fc_r.coeff_base_eob_cdf, sizeof(fc.coeff_base_eob_cdf))) cdf_eq = 0;
    if (memcmp(fc.coeff_base_cdf, fc_r.coeff_base_cdf, sizeof(fc.coeff_base_cdf))) cdf_eq = 0;
    if (memcmp(fc.coeff_br_cdf, fc_r.coeff_br_cdf, sizeof(fc.coeff_br_cdf))) cdf_eq = 0;
    if (memcmp(fc.eob_extra_cdf, fc_r.eob_extra_cdf, sizeof(fc.eob_extra_cdf))) cdf_eq = 0;
    if (memcmp(fc.eob_flag_cdf64, fc_r.eob_flag_cdf64, sizeof(fc.eob_flag_cdf64))) cdf_eq = 0;
    if (memcmp(fc.intra_ext_tx_cdf, fc_r.intra_ext_tx_cdf, sizeof(fc.intra_ext_tx_cdf))) cdf_eq = 0;
    if (memcmp(fc.kf_y_cdf, fc_r.kf_y_cdf, sizeof(fc.kf_y_cdf))) cdf_eq = 0;
    if (memcmp(fc.angle_delta_cdf, fc_r.angle_delta_cdf, sizeof(fc.angle_delta_cdf))) cdf_eq = 0;
    printf("ecfrm_cdf_eq %d\n", cdf_eq);
    // TS3c: the l6 acceptance compares its modes, eobs, coeffs and recon
    // against the generator's, bit-exact - publish coeffs and recon too
    // (raster order, 4x256 + 32x32).
    printf("ecfrm_coeffs");
    for (int b2 = 0; b2 < 4; ++b2)
        for (int i = 0; i < 256; ++i) printf(" %d", (int)all_qc[b2][i]);
    printf("\n");
    printf("ecfrm_recon");
    for (int i = 0; i < 1024; ++i) printf(" %d", (int)recon[i]);
    printf("\n");
    return 0;
}// ---- TS2: per-block txb-ctx + NA gate lines --------------------------------
// The 4-block 64x32 fixture with q100 quantized residuals, NA accumulation
// across blocks. Reuses the TS1 writer/reader + frame context.

// helper: compute eob from quantized coefficients (last nonzero scan idx + 1)
static int svtd_eob_from_coeffs(const TranLow* coeff, const int16_t* scan, TxSize tx_size) {
    const int width = get_txb_wide(tx_size);
    const int height = get_txb_high(tx_size);
    int last = 0;
    for (int i = 0; i < width * height; ++i) {
        if (coeff[i] != 0) last = i + 1;
    }
    // find the scan position of the last nonzero raster coefficient
    int eob = 0;
    for (int c = 0; c < width * height; ++c) {
        if (coeff[scan[c]] != 0) eob = c + 1;
    }
    return eob;
}

// Lossy tile v2: the v1 partition/kf-mode walk with skip = 0 (context 0 for
// every block: all neighbors coded skip = 0, unavailable -> 0 per
// av1_get_skip_context) and the TS3-proven token chain appended per leaf
// (txb_skip = 0 inside the chain + tx-type + eob + coefficients). The
// coefficients are the REAL encode: the same deterministic loop as
// svtd_ts3_drive (f16 fixture, D2 decision against the recon feedback,
// quantize_fp at q100, NA-driven dc_sign_ctx) - TS3c proved this path
// bit-exact vs the l6 pipeline.
static uint32_t svtd_bsf3_tile_data_v2(uint8_t* dst) {
    uint8_t src[1024];
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) src[y * 32 + x] = (y < 16) ? (uint8_t)(4 * (x + y + 1)) : 0;

    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    int16_t scan16[256];
    svtd_default_scan_16x16(scan16);

    Ts1FrameContext fc;
    ts1_init(&fc, 100);

    uint8_t recon[1024];
    memset(recon, 0, sizeof(recon));
    int modes[4] = {0};
    int bdeltas[4] = {0};  // RE6: the chosen angle delta per block (the emission pass reads it)
    uint16_t eobs[4] = {0};
    static TranLow all_qc[4][256];

    AomWriter w;
    w.ec.buf = dst;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos              = 0;

    // partition + skip cdfs (fresh defaults, same as the v1 walk)
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));

    uint8_t above_pctx[8];
    uint8_t left_pctx[16];
    memset(above_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(above_pctx));
    memset(left_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(left_pctx));

    uint8_t above_na[16], left_na[8];
    memset(above_na, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na));
    memset(left_na, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na));

    static const int px[4][2] = {{0, 0}, {16, 0}, {0, 16}, {16, 16}};
    static const int lr[4] = {0, 0, 4, 4};
    static const int lc[4] = {0, 4, 0, 4};

    // encode loop (identical to svtd_ts3_drive): decision pass fills recon,
    // modes, eobs, coefficients
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        const int r = px[b][1], c = px[b][0];
        const int hasTop = by > 0, hasLeft = bx > 0;
        const int nTop = hasTop ? 16 : 0, nLeft = hasLeft ? 16 : 0;
        const int nTr = (hasTop && bx + 1 < 2) ? 16 : 0;
        uint8_t above[33] = {0}, left_edge[33] = {0};
        uint8_t al = 0;
        if (hasTop) svtd_gather_above(above, recon, 32, c, r, 16, nTr);
        if (hasLeft) for (int i = 0; i < 16; ++i) left_edge[i] = recon[(r + i) * 32 + c - 1];
        if (hasTop && hasLeft) al = recon[(r - 1) * 32 + c - 1];
        const int aboveMode = hasTop ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode = hasLeft ? modes[by * 2 + bx - 1] : DC_PRED;
        svtd_filt_type = ((aboveMode == SMOOTH_PRED || aboveMode == SMOOTH_V_PRED || aboveMode == SMOOTH_H_PRED) ||
                          (leftMode == SMOOTH_PRED || leftMode == SMOOTH_V_PRED || leftMode == SMOOTH_H_PRED)) ? 1 : 0;
        uint8_t srcblk[256];
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) srcblk[i * 16 + j] = src[(r + i) * 32 + c + j];
        // RE5: the RD-lite ranking (the l6 mirror); q100 (the drive's quantizer).
        uint32_t best_sad = 0;
        int bdelta = 0;
        const int mode = svtd_rdlite_decide(16, 100, srcblk, above, nTop, nTr, left_edge,
                                            nLeft, 0, al, aboveMode, leftMode, &best_sad, &bdelta);
            modes[b] = mode;
        bdeltas[b] = bdelta;
        // RE7: the composition runs at the DERIVED type (the fs2 note)
        const int ltx = svtd_intra_luma_tx_type(mode, TX_16X16);
        const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
        const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
        uint8_t pred[256];
        svtd_call_builder_tx(pred, mode, bdelta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left_edge, nLeft, 0, al, TX_16X16);
        int16_t res[256];
        for (int i = 0; i < 256; ++i) res[i] = (int16_t)(srcblk[i] - pred[i]);
        int32_t cb[256];
        svtd_fwd2d16x16_t(res, 16, cb, adstCol ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                          adstRow ? svt_av1_fadst16_new : svt_av1_fdct16_new);
        TranLow qc[256], dq[256];
        uint16_t eob = 0;
        svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob);
        eobs[b] = eob;
        memcpy(all_qc[b], qc, sizeof(all_qc[b]));
        svtd_inv2dadd16x16_t(dq, pred, 16, adstRow ? svt_av1_iadst16_new : svt_av1_idct16_new,
                             adstCol ? svt_av1_iadst16_new : svt_av1_idct16_new);
        for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 16; ++j) recon[(r + i) * 32 + c + j] = pred[i * 16 + j];
    }
    // RE6: the decided deltas (the l8 TU pin test's emission consumes them)
    printf("bsf3v2_deltas:");
    for (int b = 0; b < 4; ++b) printf(" %d", bdeltas[b]);
    printf("\n");

// tile symbol emission: partition plane + per-leaf skip(0) + kf mode +
// angle delta + token chain (the TS3-proven per-block symbol sequence)
    EcPartState st = {&w, part_cdf, above_pctx, left_pctx, 8, 32, 0};
    const int ctx32 = ecpart_derive_ctx(st.above, st.left, 0, 0, BLOCK_32X32);
    aom_write_symbol(&w, PARTITION_SPLIT, part_cdf[ctx32], svt_aom_partition_cdf_length(BLOCK_32X32));
    for (int b = 0; b < 4; ++b) {
        const int bx = b % 2, by = b / 2;
        const int r = px[b][1], c = px[b][0];
        const int pctx = ecpart_derive_ctx(st.above, st.left, lr[b], lc[b], BLOCK_16X16);
        aom_write_symbol(&w, PARTITION_NONE, part_cdf[pctx], svt_aom_partition_cdf_length(BLOCK_16X16));
        ecpart_update_ctx(st.above, st.left, lr[b], lc[b], BLOCK_16X16);
        // skip = 0: every block codes its residual; the context is
        // above_skip + left_skip = 0 for all four (all neighbors coded
        // skip = 0, unavailable -> 0)
        aom_write_symbol(&w, 0, skip_cdf[0], 2);
        const int aboveMode = by > 0 ? modes[(by - 1) * 2 + bx] : DC_PRED;
        const int leftMode = bx > 0 ? modes[by * 2 + bx - 1] : DC_PRED;
        const int top_ctx = intra_mode_context[aboveMode < 0 ? DC_PRED : (PredictionMode)aboveMode];
        const int left_ctx = intra_mode_context[leftMode < 0 ? DC_PRED : (PredictionMode)leftMode];
        aom_write_symbol(&w, modes[b], fc.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
        if (av1_is_directional_mode((PredictionMode)modes[b])) {
            aom_write_symbol(&w, MAX_ANGLE_DELTA + bdeltas[b], fc.angle_delta_cdf[modes[b] - V_PRED],
                             2 * MAX_ANGLE_DELTA + 1);
        }
        // filter-intra flag: read for DC_PRED blocks at bsize <= 32x32 (aom
        // reconintra.h:68-80; the TD0a probe proved the decoder reads it).
        // RE5 exposed the omission: the RD-lite ranking made blocks 2-3
        // DC_PRED where the SAD ranking had none, so the previously latent
        // missing symbol desynced the decoder. The write goes through the
        // ADAPTING frame-context cdf (the d4 fix pattern, SVT
        // entropy_coding.c:5052): ts1_init seeds fc from the defaults and
        // aom_write_symbol adapts in place, so consecutive FI symbols stay
        // decoder-synchronized.
        if (modes[b] == DC_PRED) {
            aom_write_symbol(&w, 0, fc.filter_intra_cdfs[BLOCK_16X16], 2);
        }
        // token chain (TS1+TS2+TS3): txb_skip_ctx = 0 (whole-block TU),
        // dc_sign_ctx from the NA sweep, intra_dir = the decided mode
        const int tx_w = eb_tx_size_wide_unit[TX_16X16];
        const int tx_h = eb_tx_size_high_unit[TX_16X16];
        uint8_t* above_ptr = &above_na[px[b][0] / 4];
        uint8_t* left_ptr = &left_na[px[b][1] / 4];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_w; ++k) dc_sign += ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_h; ++k) dc_sign += ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
        const int eob_tok = svtd_eob_from_coeffs(all_qc[b], scan16, TX_16X16);
        svtd_write_coeffs_txb(&w, &fc, all_qc[b], scan16, TX_16X16, eob_tok, 0, dc_sign_ctx,
                              (PredictionMode)modes[b], COMPONENT_LUMA,
                              svtd_intra_luma_tx_type(modes[b], TX_16X16), 100);
        if (eob_tok != (int)eobs[b]) { fprintf(stderr, "TS4 tile v2 eob mismatch\n"); return 0; }
        // NA update (packed cul_level + dc sign, over the TU MI extent)
        int32_t cul = 0;
        for (int q = 0; q < eob_tok; ++q) cul += abs((int)all_qc[b][scan16[q]]);
        cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
        if (eob_tok > 0) {
            if (all_qc[b][0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
            else if (all_qc[b][0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
        }
        for (int k = 0; k < tx_w; ++k) above_ptr[k] = (uint8_t)cul;
        for (int k = 0; k < tx_h; ++k) left_ptr[k] = (uint8_t)cul;
        (void)r; (void)c;
    }
    aom_stop_encode(&w);
    return w.pos;
}

// ---- TD0: decoder-conformance bisect ladder --------------------------------
// One 16x16 frame, ONE 16x16 block at (0,0) (fresh contexts everywhere):
// 64x64 SB forced SPLIT (no symbol), 32x32(0,0) forced SPLIT (no symbol:
// has_rows/has_cols false at mi 4x4), 16x16(0,0) coded partition NONE
// (fresh ctx = the ECP1-measured 4), then per rung the block symbols.
// Each rung isolates one wire surface; the decode oracle (ffmpeg's
// libdav1d/libaom - the only conformant decoders available locally) is the
// arbiter. Rungs: (a) q0 header, skip=1, DC_PRED, NO chain - partition/
// skip/kf-mode/mode-ctx plus the FI flag (aom's av1_filter_intra_allowed =
// DC_PRED && bsize <= 32x32, reconintra.h:68-80 - the flag IS read for
// DC_PRED blocks; our writer writes it, value 0); (b) q100 header, skip=0,
// eob=0 TU (the txb_skip symbol only, no tx-type via the eob==0 early
// return); (c) + real tokens eob=5, levels <= 8 (the base/br/sign/
// eob_extra/tx-type surface, no golomb); (d) + a golomb-class level (DC 20
// >= MAX_BASE_BR_RANGE 15; 20*dc_q(100) = 18840 stays under the +/-32767
// dqcoeff clamp) + the angle-delta symbol (mode D203, delta 0).
#define TD0_RUNG_A 0
#define TD0_RUNG_B 1
#define TD0_RUNG_C 2
#define TD0_RUNG_D 3
#define TD0_RUNG_E 4
#define TD0_RUNG_F 5
#define TD0_RUNG_G 6

// TD1: writer-arm state trace. Set before a rung tile write; prints one line
// per symbol with the od_ec encoder state AFTER the encode. The decoder-arm
// harness (out-of-tree, aom entdec verbatim) prints the same tags so the two
// arms align state-for-state.
// rung block parameters: mode, skip flag, chain coefficients (raster)
static void svtd_td0_block_params(int rung, int* mode, int* skip, TranLow qc[256]) {
    memset(qc, 0, sizeof(TranLow) * 256);
    switch (rung) {
    case TD0_RUNG_E: *mode = V_PRED; break;
    case TD0_RUNG_D: *mode = D203_PRED; break;
    default: *mode = DC_PRED; break;
    }
    *skip = (rung == TD0_RUNG_A || rung == TD0_RUNG_E) ? 1 : 0;
    if (rung == TD0_RUNG_F || rung == TD0_RUNG_G) {
        int16_t scan[256];
        svtd_default_scan_16x16(scan);
        // DC level 3: dqcoeff 3*dc_q(100)=279 -> +1 pixel shift (VISIBLE);
        // the tile keeps every dqcoeff under the +/-32767 clamp.
        qc[scan[0]] = 3;
        if (rung == TD0_RUNG_G) qc[scan[1]] = 3;  // +1 br symbol + the raw sign bit
    }
    if (rung == TD0_RUNG_C || rung == TD0_RUNG_D) {
        int16_t scan[256];
        svtd_default_scan_16x16(scan);
        const int lev[5] = { 3, 8, 5, 3, 2 };
        const int sgn[5] = { 1, 0, 0, 1, 0 };
        for (int c = 0; c < 5; ++c) qc[scan[c]] = sgn[c] ? -lev[c] : lev[c];
        if (rung == TD0_RUNG_D) qc[0] = -20;  // golomb-class level (20 >= 15)
    }
}

static uint32_t svtd_td0_tile(int rung, uint8_t* dst) {
    static char tagbuf[8];
    tagbuf[0] = "abcdefg"[rung];
    tagbuf[1] = ':';
    tagbuf[2] = '\0';
    svtd_trace_tag = tagbuf;
    svtd_trace = 1;
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));
    static AomCdfProb kf_y_cdf[KF_MODE_CONTEXTS][KF_MODE_CONTEXTS][CDF_SIZE(INTRA_MODES)];
    memcpy(kf_y_cdf, svt_aom_default_kf_y_mode_cdf, sizeof(kf_y_cdf));
    static AomCdfProb angle_cdf[DIRECTIONAL_MODES][CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
    memcpy(angle_cdf, default_angle_delta_cdf, sizeof(angle_cdf));
    static AomCdfProb fi_cdf[CDF_SIZE(2)];
    memcpy(fi_cdf, default_filter_intra_cdfs[BLOCK_16X16], sizeof(fi_cdf));
    Ts1FrameContext fc;
    // TD5a: the rung's own qindex - a/e carry the lossless q0 header, b..g
    // the lossy q100 header; the coefficient CDF bucket follows (spec
    // init_coeff_cdfs).
    const int td0_qidx = (rung == TD0_RUNG_A || rung == TD0_RUNG_E) ? 0 : 100;
    ts1_init(&fc, td0_qidx);

    AomWriter w;
    w.ec.buf = dst;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = svtd_td0_adapt_probe;  // TD3a probe: 1 normally
    w.pos              = 0;

    uint8_t above_pctx[8];
    uint8_t left_pctx[16];
    memset(above_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(above_pctx));
    memset(left_pctx, (int)INVALID_NEIGHBOR_DATA, sizeof(left_pctx));

    // partition walk (fresh contexts): 64x64 forced SPLIT, 32x32(0,0) forced
    // SPLIT, 16x16(0,0) coded NONE
    EcPartState st = {&w, part_cdf, above_pctx, left_pctx, 4, 16, 0};
    const int pctx = ecpart_derive_ctx(st.above, st.left, 0, 0, BLOCK_16X16);
    svtd_script_row("part", PARTITION_NONE, part_cdf[pctx],
                    svt_aom_partition_cdf_length(BLOCK_16X16));
    aom_write_symbol(&w, PARTITION_NONE, part_cdf[pctx], svt_aom_partition_cdf_length(BLOCK_16X16));
    svtd_tr("part", PARTITION_NONE, &w.ec);

    int mode, skip;
    TranLow qc[256];
    svtd_td0_block_params(rung, &mode, &skip, qc);
    // skip flag, ctx 0 (fresh: unavailable neighbors -> 0)
    svtd_script_row("skip", skip, skip_cdf[0], 2);
    aom_write_symbol(&w, skip, skip_cdf[0], 2);
    svtd_tr("skip", skip, &w.ec);

    // kf mode (both contexts = intra_mode_context[DC_PRED], fresh)
    const int top_ctx = intra_mode_context[DC_PRED];
    const int left_ctx = intra_mode_context[DC_PRED];
    svtd_script_row("mode", mode, kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
    aom_write_symbol(&w, mode, kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
    svtd_tr("mode", mode, &w.ec);
    if (av1_is_directional_mode((PredictionMode)mode)) {
        svtd_script_row("delta", MAX_ANGLE_DELTA, angle_cdf[mode - V_PRED],
                        2 * MAX_ANGLE_DELTA + 1);
        aom_write_symbol(&w, MAX_ANGLE_DELTA, angle_cdf[mode - V_PRED],
                         2 * MAX_ANGLE_DELTA + 1);
        svtd_tr("delta", MAX_ANGLE_DELTA, &w.ec);
    }
    // filter-intra flag: read for DC_PRED blocks (aom reconintra.h:68-80);
    // the symbol is written exactly when the decoder reads it (mode DC).
    if (mode == DC_PRED) {
        svtd_script_row("fi", 0, fi_cdf, 2);
        aom_write_symbol(&w, 0, fi_cdf, 2);
        svtd_tr("fi", 0, &w.ec);
    }
    // token chain: the svtd twin - [txb_skip][tx-type for q>0 eob>0][eob_pt]
    // [eob_extra][base_eob+br][reverse][signs+golomb]
    if (skip == 0) {
        int16_t scan[256];
        svtd_default_scan_16x16(scan);
        const int eob_tok = svtd_eob_from_coeffs(qc, scan, TX_16X16);
        const int wantEob[7] = { 0, 0, 5, 5, 0, 1, 2 };
        if (eob_tok != wantEob[rung]) { fprintf(stderr, "TD0 rung %d eob %d\n", rung, eob_tok); return 0; }
        svtd_write_coeffs_txb(&w, &fc, qc, scan, TX_16X16, eob_tok, 0, 0, (PredictionMode)mode, COMPONENT_LUMA,
                              svtd_intra_luma_tx_type(mode, TX_16X16), td0_qidx);
    }
    svtd_trace = 0;
    aom_stop_encode(&w);

    // TD0 probe: read the tile back with the aom-entdec reader (the decoder
    // oracle's own primitives) and print the decoded symbol sequence -
    // whatever THIS reads is what a conformant decoder reads.
    {
        aom_reader r;
        if (aom_reader_init(&r, dst, w.pos)) { fprintf(stderr, "TD0 reader init\n"); return 0; }
        r.allow_update_cdf = 1;  // the writer adapted; the decoder must too
        static AomCdfProb rp[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
        memcpy(rp, default_partition_cdf, sizeof(rp));
        static AomCdfProb rs[SKIP_CONTEXTS][CDF_SIZE(2)];
        memcpy(rs, default_skip_cdfs, sizeof(rs));
        static AomCdfProb rk[KF_MODE_CONTEXTS][KF_MODE_CONTEXTS][CDF_SIZE(INTRA_MODES)];
        memcpy(rk, svt_aom_default_kf_y_mode_cdf, sizeof(rk));
        static AomCdfProb ra[DIRECTIONAL_MODES][CDF_SIZE(2 * MAX_ANGLE_DELTA + 1)];
        memcpy(ra, default_angle_delta_cdf, sizeof(ra));
        static AomCdfProb rfi[CDF_SIZE(2)];
        memcpy(rfi, default_filter_intra_cdfs[BLOCK_16X16], sizeof(rfi));
        Ts1FrameContext fc2;
        ts1_init(&fc2, td0_qidx);
        fprintf(stderr, "TD0 rung %d rt:", rung);
        const int pctx2 = ecpart_derive_ctx(above_pctx, left_pctx, 0, 0, BLOCK_16X16);
        fprintf(stderr, " part=%d", aom_read_symbol_(&r, rp[pctx2], svt_aom_partition_cdf_length(BLOCK_16X16)));
        fprintf(stderr, " skip=%d", aom_read_symbol_(&r, rs[0], 2));
        const int rmode = aom_read_symbol_(&r, rk[top_ctx][left_ctx], INTRA_MODES);
        fprintf(stderr, " mode=%d", rmode);
        if (av1_is_directional_mode((PredictionMode)rmode)) {
            fprintf(stderr, " delta=%d", aom_read_symbol_(&r, ra[rmode - V_PRED], 2 * MAX_ANGLE_DELTA + 1));
        }
        if (rmode == DC_PRED) fprintf(stderr, " fi=%d", aom_read_symbol_(&r, rfi, 2));
        if (skip == 0) {
            int16_t scan2[256];
            svtd_default_scan_16x16(scan2);
            uint8_t above_na2[16], left_na2[8];
            memset(above_na2, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na2));
            memset(left_na2, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na2));
            TranLow rc[256];
            memset(rc, 0, sizeof(rc));
            int rt_tx = 0;
            const int reob = svtd_read_coeffs_txb(&r, &fc2, rc, scan2, TX_16X16, 0, 0,
                                                  (PredictionMode)rmode, COMPONENT_LUMA, td0_qidx, &rt_tx);
            fprintf(stderr, " reob=%d", reob);
            for (int c2 = 0; c2 < 5; ++c2) fprintf(stderr, " c%d=%d", c2, (int)rc[scan2[c2]]);
        }
        fprintf(stderr, " (pos %u/%u)\n", (uint32_t)od_ec_dec_tell(&r.ec), w.pos);
    }
    return w.pos;
}

// expected decoded picture: the decoder reconstructs pred + inv(dqcoeff)
// with its normative integer inverse transform and clamps to [0,255]; all
// rung dqcoeffs stay under the +/-32767 clamp so the IDCT inputs match.
// RE7: the inverse runs at the DERIVED type of the rung's fixed mode at the
// lossy header rungs (b..g, q100); rung a/e are q0/skip so dq == 0 and the
// type is unobservable there.
static void svtd_td0_expected(int rung, uint8_t* pic) {
    int mode, skip;
    TranLow qc[256];
    svtd_td0_block_params(rung, &mode, &skip, qc);
    uint8_t pred[256];
    memset(pred, 0, sizeof(pred));
    svtd_call_builder_tx(pred, mode, 0, FILTER_INTRA_MODES, 0, NULL, 0, 0, NULL, 0, 0, 0, TX_16X16);
    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    TranLow dq[256];
    for (int i = 0; i < 256; ++i) dq[i] = qc[i] * t.dequant[i != 0];
    const int ltx = svtd_intra_luma_tx_type(mode, TX_16X16);
    const int adstCol = (ltx == ADST_DCT || ltx == ADST_ADST);
    const int adstRow = (ltx == DCT_ADST || ltx == ADST_ADST);
    svtd_inv2dadd16x16_t(dq, pred, 16, adstRow ? svt_av1_iadst16_new : svt_av1_idct16_new,
                         adstCol ? svt_av1_iadst16_new : svt_av1_idct16_new);
    memcpy(pic, pred, 256);
}

static uint32_t svtd_td0_tu(int rung, uint8_t* tu, uint8_t* pic) {
    static uint8_t tile_buf[512];
    static uint8_t sps_buf[64];
    static uint8_t obu_buf[256];
    memset(tile_buf, 0, sizeof(tile_buf));
    memset(sps_buf, 0, sizeof(sps_buf));
    memset(obu_buf, 0, sizeof(obu_buf));
    const uint32_t tile_size = svtd_td0_tile(rung, tile_buf);
    if (tile_size == 0) return 0;
    const uint32_t sps_size = svtd_bsf3_encode_sps_dims(sps_buf, 16);
    svtd_td0_expected(rung, pic);
    memset(tu, 0, 128);
    svt_aom_encode_td_av1(tu);
    memcpy(tu + 2, sps_buf, sps_size);
    uint32_t offset = 2 + sps_size;
    // rung a/e keep the lossless q0 header (skip=1, no TUs read); rungs
    // b/c/d/f/g carry the lossy q100 header (40 bits, LARGEST, tx-type gate
    // live, q100 dequant).
    uint32_t obu_size;
    if (rung == TD0_RUNG_A || rung == TD0_RUNG_E) {
        obu_size = svtd_bsf3_frame_obu(tu + offset, tile_buf, tile_size);
    } else {
        obu_size = svtd_bsf3_frame_obu_v2(tu + offset, tile_buf, tile_size);
    }
    if (svtd_script) {
        fprintf(stderr, "T %c %u", "abcdefg"[rung], tile_size);
        for (uint32_t i = 0; i < tile_size; ++i) fprintf(stderr, " %02x", tile_buf[i]);
        fprintf(stderr, "\n");
    }
    return offset + obu_size;
}

// ---- TD2: context-equality gate (exhaustive) -------------------------------
// For TX_CLASS_2D at TX_4X4 / TX_8X8 / TX_16X16 (range rule: every size in
// our TxType scope), enumerate the REACHABLE (pos, stats) state space and
// assert bit-exact equality between the extracted SVT C context functions
// and the l7 ported twins (linked in-process via l7_ctx_shim.cpp).
// Reachability arguments: get_nz_mag CLIP_MAX3-clips every read cell to 3,
// so the 2D mag domain is exactly [0, 15] (5 cells x {0..3}); every value in
// [0, 15] is reachable. get_br_ctx reads 3 cells RAW (no pre-clip) with the
// post-sum (mag+1)>>1 AOMMIN 6 - the sum saturates at 12, so the {0..4}^3
// sweep covers sums 0..12 fully and the belt patterns pin the saturation.
// The level buffers are poisoned before each call so unwritten regions
// (stride/padding/END) participate in the comparison.

// l7 twin wrappers (l7_ctx_shim.cpp, extern "C"): the ported twins the gate
// asserts against.
int l7_getBrCtxEob(int c, int bwl, int tx_class);
int l7_getBrCtx(const uint8_t* levels, int c, int bwl, int tx_class);
void l7_txbInitLevels(const int32_t* coeff, int width, int height, uint8_t* levels);
// TD2c: the golomb + raw-sign surface (void* = the l7 struct pointers; the
// l7 layouts mirror the vendored bitstream_unit.h structs)
void l7_writeGolomb(void* w, int level);
int l7_readGolombFromBytes(const unsigned char* buffer, unsigned size, int* out);



int l7_signtrace(const unsigned char* buffer, unsigned size, int dcsign0, int* out);

static uint64_t svtd_ctx_fnv;
static int svtd_ctx_count;
static int svtd_ctx_bad;

static void svtd_ctx_ck(const char* tag, int svt, int l7v, int tx, int pos, int stats) {
    svtd_ctx_count++;
    svtd_ctx_fnv ^= (uint64_t)(uint32_t)svt;
    svtd_ctx_fnv *= 1099511628211ULL;
    if (svt != l7v) {
        svtd_ctx_bad = 1;
        fprintf(stderr, "CTXGATE MISMATCH tx=%d tag=%s pos=%d stats=%d svt=%d l7=%d\n", tx, tag,
                pos, stats, svt, l7v);
    }
}

static void svtd_ctxgate_init(void) {
    svtd_ctx_fnv = 1469598103934665603ULL;
    svtd_ctx_count = 0;
    svtd_ctx_bad = 0;
}

static int svtd_ctxgate_size(int tx) {
    const int bwl    = get_txb_bwl(tx);
    const int w      = get_txb_wide(tx);
    const int h      = get_txb_high(tx);
    const int n      = w * h;
    const int stride = (1 << bwl) + TX_PAD_HOR;
    static uint8_t buf[TX_PAD_2D];

    // A. get_lower_levels_ctx_eob over scan_idx [0, n)
    for (int s = 0; s < n; ++s) {
        const int a = get_lower_levels_ctx_eob(bwl, h, s);
        const int b = l7_getLowerLevelsCtxEob(bwl, h, s);
        svtd_ctx_ck("eob_ll", a, b, tx, s, 0);
    }
    // B. get_br_ctx_eob over pos [0, n)
    for (int p = 0; p < n; ++p) {
        const int a = get_br_ctx_eob(p, bwl, TX_CLASS_2D);
        const int b = l7_getBrCtxEob(p, bwl, TX_CLASS_2D);
        svtd_ctx_ck("eob_br", a, b, tx, p, 0);
    }
    // C. get_nz_map_ctx_from_stats over (pos, stats), stats [0, 31]
    // (reachable clipped domain [0, 15]; [16, 31] = defined-but-unreachable belt)
    for (int p = 0; p < n; ++p) {
        for (int st = 0; st <= 31; ++st) {
            const int a = get_nz_map_ctx_from_stats(st, p, bwl, tx, TX_CLASS_2D);
            const int b = l7_getNzMapCtxFromStats(st, p, bwl, tx, TX_CLASS_2D);
            svtd_ctx_ck("fromstats", a, b, tx, p, st);
        }
    }
    // D. get_nz_mag + get_lower_levels_ctx over the clipped-reachable cell
    // space. The 2D reader reads 5 cells relative to the padded index:
    //   o0 = 1; o1 = stride; o2 = stride + 1; o3 = 2;
    //   o4 = (2 << bwl) + (2 << TX_PAD_HOR_LOG2)
    // Each cell clips to 3, so {0,1,2,3}^5 sweeps every reachable (pos,
    // stats) state; the belt combos pin the clip3 at 4/127/255.
    for (int p = 0; p < n; ++p) {
        const int base = get_padded_idx(p, bwl);
        for (int combo = 0; combo < 1024 + 3; ++combo) {
            memset(buf, 0, sizeof(buf));
            if (combo < 1024) {
                int d[5];
                int cc = combo;
                for (int di = 0; di < 5; ++di) { d[di] = cc & 3; cc >>= 2; }
                buf[base + 1] = (uint8_t)d[0];
                buf[base + stride] = (uint8_t)d[1];
                buf[base + stride + 1] = (uint8_t)d[2];
                buf[base + 2] = (uint8_t)d[3];
                buf[base + (2 << bwl) + (2 << TX_PAD_HOR_LOG2)] = (uint8_t)d[4];
            } else {
                const int v = (combo == 1024) ? 4 : (combo == 1025) ? 127 : 255;
                buf[base + 1] = (uint8_t)v;
                buf[base + stride] = (uint8_t)v;
                buf[base + stride + 1] = (uint8_t)v;
                buf[base + 2] = (uint8_t)v;
                buf[base + (2 << bwl) + (2 << TX_PAD_HOR_LOG2)] = (uint8_t)v;
            }
            const int mag_s = get_nz_mag(buf + base, bwl, TX_CLASS_2D);
            const int mag_l = l7_getNzMag(buf + base, bwl, TX_CLASS_2D);
            svtd_ctx_ck("mag", mag_s, mag_l, tx, p, combo);
            const int ctx_s = get_lower_levels_ctx(buf, p, bwl, tx, TX_CLASS_2D);
            const int ctx_l = l7_getLowerLevelsCtx(buf, p, bwl, tx, TX_CLASS_2D);
            svtd_ctx_ck("ll", ctx_s, ctx_l, tx, p, combo);
        }
    }
    // F. get_br_ctx over the raw-sum sweep: 3 cells read RAW at
    //   base + 1, base + stride, base + stride + 1
    // {0..4}^3 covers sums 0..12 (the (mag+1)>>1 min-6 saturation point);
    // belt patterns pin the saturation and the 127/255 raw-byte behavior.
    for (int p = 0; p < n; ++p) {
        const int base = get_padded_idx(p, bwl);
        for (int combo = 0; combo < 125 + 5; ++combo) {
            memset(buf, 0, sizeof(buf));
            if (combo < 125) {
                int d[3];
                int cc = combo;
                for (int di = 0; di < 3; ++di) { d[di] = cc % 5; cc /= 5; }
                buf[base + 1] = (uint8_t)d[0];
                buf[base + stride] = (uint8_t)d[1];
                buf[base + stride + 1] = (uint8_t)d[2];
            } else {
                static const int belts[5][3] = { {0, 0, 5}, {0, 0, 15}, {0, 0, 127},
                                                 {0, 0, 255}, {127, 127, 127} };
                const int bi = combo - 125;
                buf[base + 1] = (uint8_t)belts[bi][0];
                buf[base + stride] = (uint8_t)belts[bi][1];
                buf[base + stride + 1] = (uint8_t)belts[bi][2];
            }
            const int a = get_br_ctx(buf, p, bwl, TX_CLASS_2D);
            const int b = l7_getBrCtx(buf, p, bwl, TX_CLASS_2D);
            svtd_ctx_ck("br", a, b, tx, p, combo);
        }
    }
    // G. txb_init_levels: full-buffer state equality over the value sweep
    // (per-cell clamp map: identical buffers prove stride/padding/offsets for
    // the geometry; the sweep covers the reachable coefficient domain edges).
    {
        static TranLow coeff[1024];
        static uint8_t lvs[2][TX_PAD_2D];
        static const int sweep[] = { 0, 1, 2, 3, 4, 15, 16, 127, 128, 255, 1000,
                                     -1, -3, -127, -128, -1000 };
        const int nvals = (int)(sizeof(sweep) / sizeof(sweep[0]));
        for (int vi = 0; vi < nvals; ++vi) {
            for (int i = 0; i < n; ++i) coeff[i] = sweep[vi];
            memset(lvs[0], 0xA5, TX_PAD_2D);
            memset(lvs[1], 0xA5, TX_PAD_2D);
            svt_av1_txb_init_levels_c(coeff, w, h, lvs[0]);
            l7_txbInitLevels(coeff, w, h, lvs[1]);
            svtd_ctx_count++;
            svtd_ctx_fnv ^= 0x1F2E3D4C5B6A7988ULL;
            svtd_ctx_fnv *= 1099511628211ULL;
            if (memcmp(lvs[0], lvs[1], TX_PAD_2D) != 0) {
                svtd_ctx_bad = 1;
                int first = -1;
                for (int k = 0; k < TX_PAD_2D; ++k) {
                    if (lvs[0][k] != lvs[1][k]) { first = k; break; }
                }
                fprintf(stderr, "CTXGATE MISMATCH tx=%d tag=init val=%d first-byte=%d svt=%d l7=%d\n",
                        tx, sweep[vi], first,
                        first >= 0 ? (int)lvs[0][first] : -1,
                        first >= 0 ? (int)lvs[1][first] : -1);
            }
        }
    }
    return svtd_ctx_bad;
}

// TD2c: the golomb + raw-sign exhaustive gate. Golomb: enumerate the reachable
// level range g in [0, 65535] (the wire value = abs(level) - 14, reachable up
// to the u16 wire clamp and beyond the 8-bit transform domain; read_golomb's
// 20-bit length cap admits x up to ~2M so 65535 is well inside). Asserts:
// (a) our writeGolomb emits BYTES identical to the SVT write_golomb extract,
// (b) our readGolomb decodes the SVT-written stream back to g. The l7 side
// runs in its own structs (the layouts differ structurally from the vendored
// reader - named in the report); the exchange is bytes/values only.
static int svtd_golombgate(void) {
    static uint8_t b1[64], b2[64];
    int rc = 0;
    for (int g = 0; g <= 65535; ++g) {
        AomWriter w1;
        w1.ec.buf = b1;
        svt_od_ec_enc_reset(&w1.ec);
        w1.allow_update_cdf = 1;
        w1.pos = 0;
        write_golomb(&w1, g);
        aom_stop_encode(&w1);

        unsigned w2pos = 0;
        const int wrc = l7_writeGolombToBuf(g, b2, sizeof(b2), &w2pos);
        if (wrc) {
            svtd_ctx_bad = 1;
            fprintf(stderr, "GOLGATE L7-WRITE rc=%d g=%d\n", wrc, g);
            rc = 2;
            break;
        }

        svtd_ctx_count++;
        if (w1.pos != w2pos || memcmp(b1, b2, w1.pos) != 0) {
            svtd_ctx_bad = 1;
            if (!rc) {
                fprintf(stderr, "GOLGATE WRITE MISMATCH g=%d svt=%u l7=%u b0=%02x/%02x\n", g,
                        (unsigned)w1.pos, (unsigned)w2pos,
                        w1.pos ? (unsigned)b1[0] : 0, w2pos ? (unsigned)b2[0] : 0);
                rc = 1;
            }
        }
        svtd_ctx_fnv ^= (uint64_t)(uint32_t)w1.pos;
        svtd_ctx_fnv *= 1099511628211ULL;
        svtd_ctx_fnv ^= (uint64_t)(uint32_t)g;
        svtd_ctx_fnv *= 1099511628211ULL;

        // read side: our readGolomb over the SVT-written bytes
        int v = -1;
        if (l7_readGolombFromBytes(b1, w1.pos, &v)) {
            svtd_ctx_bad = 1;
            fprintf(stderr, "GOLGATE READ-INIT FAIL g=%d\n", g);
            rc = 4;
            break;
        }
        svtd_ctx_count++;
        svtd_ctx_fnv ^= (uint64_t)(uint32_t)v;
        svtd_ctx_fnv *= 1099511628211ULL;
        if (v != g) {
            svtd_ctx_bad = 1;
            if (rc == 0 || rc == 1) {
                fprintf(stderr, "GOLGATE READ MISMATCH g=%d read=%d\n", g, v);
                rc = 3;
            }
        }
    }
    return rc;
}

// raw-sign positions: (dc-sign cdf symbol, raw bool-eq bit) pairs written by
// the SVT extracts, read back through OUR l7 reader (bytes-exchanged only -
// the shim runs the l7 codec locally). The two sign surfaces in the token
// chain: the c==0 dc-sign symbol and the c>0 raw aom_read_bit.
static int svtd_signgate(void) {
    static uint8_t b1[64];
    int rc = 0;
    static const AomCdfProb dcsign_row[CDF_SIZE(2)] = { AOM_CDF2(16384) };
    for (int pat = 0; pat < 4; ++pat) {
        AomWriter w;
        w.ec.buf = b1;
        svt_od_ec_enc_reset(&w.ec);
        w.allow_update_cdf = 0;
        w.pos = 0;
        aom_write_bit(&w, pat & 1);
        aom_write_symbol(&w, (pat >> 1) & 1, (AomCdfProb*)dcsign_row, 2);
        aom_write_bit(&w, (pat >> 1) & 1);
        aom_stop_encode(&w);

        int out[4] = { -1, -1, -1, -1 };
        if (l7_signtrace(b1, w.pos, dcsign_row[0], out)) return 2;
        svtd_ctx_count++;
        svtd_ctx_fnv ^= (uint64_t)(uint32_t)((out[0] << 8) | (out[1] << 4) | (out[2] << 2) | out[3]);
        svtd_ctx_fnv *= 1099511628211ULL;
        if (out[0] != (pat & 1) || out[1] != ((pat >> 1) & 1) || out[2] != ((pat >> 1) & 1) ||
            out[3] != (pat & 1)) {
            svtd_ctx_bad = 1;
            fprintf(stderr, "SIGN GATE MISMATCH pat=%d got b0=%d sym=%d b1=%d b2=%d\n", pat, out[0],
                    out[1], out[2], out[3]);
            rc = 1;
        }
    }
    return rc;
}

static int svtd_ts2_drive(uint8_t* buf) {
    // 64x32 frame from the f16 fixture pattern
    uint8_t src[2048];
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 64; ++x) src[y * 64 + x] = (y < 16) ? (uint8_t)(4 * (x % 32 + y + 1)) : 0;

    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    int16_t scan16[256];
    svtd_default_scan_16x16(scan16);

    Ts1FrameContext fc;
    ts1_init(&fc, 100);
    Ts1FrameContext fc_r;
    ts1_init(&fc_r, 100);

    // dc-sign-level NA: above[16] (64px / 4), left[8] (32px / 4)
    uint8_t above_na[16];
    uint8_t left_na[8];
    memset(above_na, (int)INVALID_NEIGHBOR_DATA, sizeof(above_na));
    memset(left_na, (int)INVALID_NEIGHBOR_DATA, sizeof(left_na));

    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;

    // 2x2 grid of 16x16 blocks, raster order
    static const int mi_pos[4][2] = {{0, 0}, {0, 4}, {4, 0}, {4, 4}};
    static const int px_pos[4][2] = {{0, 0}, {16, 0}, {0, 16}, {16, 16}};
    printf("ecblk_ctx");
    for (int b = 0; b < 4; ++b) {
        const int r = px_pos[b][1], c = px_pos[b][0];
        uint8_t srcblk[256];
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) srcblk[i * 16 + j] = src[(r + i) * 64 + c + j];
        int16_t res[256];
        for (int i = 0; i < 256; ++i) res[i] = (int16_t)srcblk[i];  // DC pred = 0
        int32_t cb[256];
        svtd_fwd2d16x16(res, 16, cb, svt_av1_fdct16_new);
        TranLow qc[256], dq[256];
        uint16_t eob = 0;
        svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob);

        // derive txb ctx (simplified get_txb_ctx, whole-block 16x16 in 64x32)
        const int tx_w = eb_tx_size_wide_unit[TX_16X16];
        const int tx_h = eb_tx_size_high_unit[TX_16X16];
        uint8_t* above_ptr = &above_na[px_pos[b][0] / 4];
        uint8_t* left_ptr = &left_na[px_pos[b][1] / 4];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_w; ++k) dc_sign += ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_h; ++k) dc_sign += ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
        printf(" %d", dc_sign_ctx);

        const int eob_tok = svtd_eob_from_coeffs(qc, scan16, TX_16X16);
        svtd_write_coeffs_txb(&w, &fc, qc, scan16, TX_16X16, eob_tok, 0, dc_sign_ctx, DC_PRED, COMPONENT_LUMA, DCT_DCT, 100);

        // NA update
        int32_t cul = 0;
        for (int q = 0; q < eob_tok; ++q) cul += abs((int)qc[scan16[q]]);
        cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
        if (eob_tok > 0) {
            if (qc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
            else if (qc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
        }
        for (int k = 0; k < tx_w; ++k) above_ptr[k] = (uint8_t)cul;
        for (int k = 0; k < tx_h; ++k) left_ptr[k] = (uint8_t)cul;
    }
    printf("\n");
    aom_stop_encode(&w);
    printf("ecblk_bytes %u", w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
    printf("\n");

    // read twin
    uint8_t above_r[16];
    uint8_t left_r[8];
    memset(above_r, (int)INVALID_NEIGHBOR_DATA, sizeof(above_r));
    memset(left_r, (int)INVALID_NEIGHBOR_DATA, sizeof(left_r));
    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    printf("ecblk_rt");
    int rt_bad = 0;
    for (int b = 0; b < 4; ++b) {
        uint8_t srcblk[256];
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) srcblk[i * 16 + j] = src[(px_pos[b][1] + i) * 64 + px_pos[b][0] + j];
        int16_t res[256];
        for (int i = 0; i < 256; ++i) res[i] = (int16_t)srcblk[i];
        int32_t cb[256];
        svtd_fwd2d16x16(res, 16, cb, svt_av1_fdct16_new);
        TranLow qc[256], dq[256];
        uint16_t eob_q = 0;
        svtd_quantize_fp_16x16(cb, &t, scan16, qc, dq, &eob_q);

        const int tx_w = eb_tx_size_wide_unit[TX_16X16];
        const int tx_h = eb_tx_size_high_unit[TX_16X16];
        uint8_t* above_ptr = &above_r[px_pos[b][0] / 4];
        uint8_t* left_ptr = &left_r[px_pos[b][1] / 4];
        int16_t dc_sign = 0;
        if (above_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_w; ++k) dc_sign += ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((above_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        if (left_ptr[0] != (uint8_t)INVALID_NEIGHBOR_DATA) {
            for (int k = 0; k < tx_h; ++k) dc_sign += ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 1) ? -1 : ((left_ptr[k] >> COEFF_CONTEXT_BITS) == 2) ? 1 : 0;
        }
        const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;

        TranLow rc[256];
        memset(rc, 0, sizeof(rc));
        const int reob = svtd_read_coeffs_txb(&r, &fc_r, rc, scan16, TX_16X16, 0, dc_sign_ctx, DC_PRED, COMPONENT_LUMA, 100, NULL);
        printf(" %d", reob);
        if (reob != (int)eob_q) rt_bad = 1;
        for (int i = 0; i < 256; ++i) if (rc[i] != qc[i]) rt_bad = 1;

        // NA update (read side)
        int32_t cul = 0;
        for (int q = 0; q < reob; ++q) cul += abs((int)rc[scan16[q]]);
        cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
        if (reob > 0) {
            if (rc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
            else if (rc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
        }
        for (int k = 0; k < tx_w; ++k) above_ptr[k] = (uint8_t)cul;
        for (int k = 0; k < tx_h; ++k) left_ptr[k] = (uint8_t)cul;
    }
    printf("\n");
    if (rt_bad) { fprintf(stderr, "TS2 roundtrip FAILED\n"); return 3; }

    int cdf_eq = 1;
    if (memcmp(fc.txb_skip_cdf, fc_r.txb_skip_cdf, sizeof(fc.txb_skip_cdf))) cdf_eq = 0;
    if (memcmp(fc.dc_sign_cdf, fc_r.dc_sign_cdf, sizeof(fc.dc_sign_cdf))) cdf_eq = 0;
    if (memcmp(fc.coeff_base_eob_cdf, fc_r.coeff_base_eob_cdf, sizeof(fc.coeff_base_eob_cdf))) cdf_eq = 0;
    if (memcmp(fc.coeff_base_cdf, fc_r.coeff_base_cdf, sizeof(fc.coeff_base_cdf))) cdf_eq = 0;
    if (memcmp(fc.coeff_br_cdf, fc_r.coeff_br_cdf, sizeof(fc.coeff_br_cdf))) cdf_eq = 0;
    if (memcmp(fc.eob_extra_cdf, fc_r.eob_extra_cdf, sizeof(fc.eob_extra_cdf))) cdf_eq = 0;
    if (memcmp(fc.eob_flag_cdf64, fc_r.eob_flag_cdf64, sizeof(fc.eob_flag_cdf64))) cdf_eq = 0;
    printf("ecblk_cdf_eq %d\n", cdf_eq);
    return 0;
}

// ---- CS1: chroma entropy gate drives ---------------------------------------
// (a) uv_mode roundtrip: the [cflAllowed][luma_mode] ctx grid over the
// verbatim default_uv_mode_cdf (cabac_context_model.c:105); the write
// alphabet UV_INTRA_MODES - !cflAllowed (entropy_coding.c:1080-1081,
// encode_intra_chroma_mode_av1's uv_mode symbol; NO cfl_alphas - the named
// CS1 deferral); the read twin decodemv.c:140-148 (read_intra_mode_uv).
// The cfl=0 rows cover uv 0..12, the cfl=1 rows spread (luma+5) mod 14 so
// the full 14-symbol alphabet incl. UV_CFL_PRED is exercised as SYMBOLS
// (the decision never picks it - the deferral is about emission, and the
// read twin must still decode every alphabet value).
static int svtd_cs1_uv_mode_drive(void) {
    Ts1FrameContext fc, fc_r;
    ts1_init(&fc, 100);
    ts1_init(&fc_r, 100);
    static uint8_t buf[64];
    memset(buf, 0, sizeof(buf));
    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    int syms[CFL_ALLOWED_TYPES * INTRA_MODES];
    int n = 0;
    for (int cfl = 0; cfl < CFL_ALLOWED_TYPES; ++cfl) {
        const int nsymbs = UV_INTRA_MODES - !cfl;
        for (int luma = 0; luma < INTRA_MODES; ++luma) {
            const int uv = (cfl ? (luma + 5) % UV_INTRA_MODES : luma);
            if (w.ec.error) return 10;
            aom_write_symbol(&w, uv, fc.uv_mode_cdf[cfl][luma], nsymbs);
            syms[n++] = uv;
        }
    }
    aom_stop_encode(&w);
    printf("ecuv_mode_bytes %u", w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
    printf("\n");
    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    printf("ecuv_mode_rt");
    int rt_bad = 0;
    n = 0;
    for (int cfl = 0; cfl < CFL_ALLOWED_TYPES; ++cfl) {
        const int nsymbs = UV_INTRA_MODES - !cfl;
        for (int luma = 0; luma < INTRA_MODES; ++luma) {
            const int s = aom_read_symbol_(&r, fc_r.uv_mode_cdf[cfl][luma], nsymbs);
            if (s != syms[n]) rt_bad = 1;
            printf(" %d", s);
            ++n;
        }
    }
    printf("\n");
    if (rt_bad) { fprintf(stderr, "CS1 uv_mode roundtrip FAILED\n"); return 3; }
    printf("ecuv_mode_cdf_eq %d\n",
           memcmp(fc.uv_mode_cdf, fc_r.uv_mode_cdf, sizeof(fc.uv_mode_cdf)) ? 0 : 1);
    return 0;
}

// (b) uv angle-delta roundtrip: entropy_coding.c:1087-1092 (the
// encode_intra_chroma_mode_av1 angle-delta symbol: delta + MAX_ANGLE_DELTA
// through angle_delta_cdf[chroma_mode - V_PRED], gated by
// bsize >= BLOCK_8X8 and the FOLDED mode being directional - the caller
// owns the bsize gate, the drive covers every directional uv mode 1..8);
// the read twin decodemv.c:830-833 + read_angle_delta :603-606 (the symbol
// through angle_delta_cdf[intra_mode - V_PRED], intra_mode = the folded
// uv mode - numerically the same row for the directional UV modes since
// g_uv2y[uv] == uv for uv 1..8, common_utils.c:14-31).
static int svtd_cs1_uv_delta_drive(void) {
    Ts1FrameContext fc, fc_r;
    ts1_init(&fc, 100);
    ts1_init(&fc_r, 100);
    static uint8_t buf[64];
    memset(buf, 0, sizeof(buf));
    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    int syms[DIRECTIONAL_MODES * (2 * MAX_ANGLE_DELTA + 1)];
    int n = 0;
    for (int uv = V_PRED; uv <= D67_PRED; ++uv) {
        for (int d = -MAX_ANGLE_DELTA; d <= MAX_ANGLE_DELTA; ++d) {
            const int sym = d + MAX_ANGLE_DELTA;
            if (w.ec.error) return 10;
            aom_write_symbol(&w, sym, fc.angle_delta_cdf[uv - V_PRED],
                             2 * MAX_ANGLE_DELTA + 1);
            syms[n++] = sym;
        }
    }
    aom_stop_encode(&w);
    printf("ecuv_delta_bytes %u", w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
    printf("\n");
    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    printf("ecuv_delta_rt");
    int rt_bad = 0;
    n = 0;
    for (int uv = V_PRED; uv <= D67_PRED; ++uv) {
        for (int d = -MAX_ANGLE_DELTA; d <= MAX_ANGLE_DELTA; ++d) {
            const int s = aom_read_symbol_(&r, fc_r.angle_delta_cdf[uv - V_PRED],
                                           2 * MAX_ANGLE_DELTA + 1);
            if (s != syms[n]) rt_bad = 1;
            printf(" %d", s);
            ++n;
        }
    }
    printf("\n");
    if (rt_bad) { fprintf(stderr, "CS1 uv angle-delta roundtrip FAILED\n"); return 3; }
    printf("ecuv_delta_cdf_eq %d\n",
           memcmp(fc.angle_delta_cdf, fc_r.angle_delta_cdf, sizeof(fc.angle_delta_cdf)) ? 0 : 1);
    return 0;
}

// (c) chroma token streams (the CS1 core): the [PLANE_TYPES=1] rows of the
// six component-dim table families (dc_sign, coeff_base_eob, coeff_base,
// coeff_br, eob_extra, eob_flag16..1024) + the LUMA-ONLY tx-type symbol
// (entropy_coding.c:374-376) + the chroma txb_skip_ctx {7,8,9} from the
// :310-314 branch (ctx_base = (left!=0)+(top!=0), offset 7; the 10-branch
// is dead for our UV whole-block TUs - plane_bsize == tx_bsize).
// Per component (U, V) x per reachable UV txs_ctx (the CS4 map:
// 8x8->TX_4X4, 16x16->TX_8X8, 32x32->TX_16X16, 64x64->TX_32X32): one
// writer stream, one TU, eob > 0, txb_skip_ctx rotating {7,8,9,7} across
// the four sizes. The coefficient fixtures are deterministic (documented
// below), V = the negation of U so the dc_sign symbol differs per
// component. Plus the eob==0 (txb_skip-only) case per component at
// TX_4X4 txb_skip_ctx 8. The read twins use per-(comp,t) fresh contexts;
// the final ecuv_cdf_eq line compares every write context against its
// read twin (the adapted [1] rows must match).
// Fixture derivation: levels at scan positions c = 0..eob-1: c==0 -> 3
// (the dc_sign symbol), c==1 -> 12 (golomb: 12 > 4+2 -> gval 5),
// c in 2..eob-2 -> (c%3)+1, c==eob-1 -> 2; all other positions 0. U signs
// alternate starting +, V negated. eob = N/2 (N = S*S).
static int svtd_cs1_uv_txb_drive(void) {
    const TxSize txs[4] = { TX_4X4, TX_8X8, TX_16X16, TX_32X32 };
    const char* tnames[4] = { "4", "8", "16", "32" };
    const int txb_skip_ctxs[4] = { 7, 8, 9, 7 };
    Ts1FrameContext fc_w[2][4];
    Ts1FrameContext fc_r[2][4];
    int16_t scans[4][1024];
    svtd_default_scan_4x4(scans[0]);
    svtd_default_scan_8x8(scans[1]);
    svtd_default_scan_16x16(scans[2]);
    svtd_default_scan_32x32(scans[3]);
    for (int comp = 0; comp < 2; ++comp) {
        for (int t = 0; t < 4; ++t) {
            ts1_init(&fc_w[comp][t], 100);
            ts1_init(&fc_r[comp][t], 100);
            const int N = tx_size_wide[txs[t]] * tx_size_high[txs[t]];
            const int eob = N / 2;
            TranLow qc[1024];
            memset(qc, 0, sizeof(qc));
            for (int cpos = 0; cpos < eob; ++cpos) {
                const int pos = scans[t][cpos];
                int level;
                if (cpos == 0) level = 3;
                else if (cpos == 1) level = 12;
                else if (cpos == eob - 1) level = 2;
                else level = (cpos % 3) + 1;
                int sign = (cpos % 2) == 0 ? 1 : -1;
                if (comp == 1) sign = -sign;
                qc[pos] = level * sign;
            }
            static uint8_t buf[1024];
            memset(buf, 0, sizeof(buf));
            AomWriter w;
            w.ec.buf = buf;
            svt_od_ec_enc_reset(&w.ec);
            w.allow_update_cdf = 1;
            w.pos = 0;
            svtd_write_coeffs_txb(&w, &fc_w[comp][t], qc, scans[t], txs[t], eob,
                                  txb_skip_ctxs[t], 0, DC_PRED,
                                  comp ? COMPONENT_CHROMA : COMPONENT_LUMA, DCT_DCT, 100);
            aom_stop_encode(&w);
            printf("ecuv%s%s_bytes %u", tnames[t], comp ? "V" : "U", w.pos);
            for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
            printf("\n");
            aom_reader r;
            if (aom_reader_init(&r, buf, w.pos)) return 2;
            r.allow_update_cdf = 1;
            TranLow rc[1024];
            memset(rc, 0, sizeof(rc));
            const int reob = svtd_read_coeffs_txb(&r, &fc_r[comp][t], rc, scans[t], txs[t],
                                                  txb_skip_ctxs[t], 0, DC_PRED,
                                                  comp ? COMPONENT_CHROMA : COMPONENT_LUMA, 100, NULL);
            int rt_bad = (reob != eob);
            for (int i = 0; i < N; ++i) if (rc[i] != qc[i]) rt_bad = 1;
            printf("ecuv%s%s_rt %d\n", tnames[t], comp ? "V" : "U", reob);
            if (rt_bad) {
                fprintf(stderr, "CS1 chroma txb %s%s roundtrip FAILED\n", tnames[t],
                        comp ? "V" : "U");
                return 3;
            }
        }
        // eob==0 (txb_skip-only) case: TX_4X4, txb_skip_ctx 8
        static const TranLow zero_qc[16] = {0};
        static uint8_t buf0[64];
        memset(buf0, 0, sizeof(buf0));
        AomWriter w0;
        w0.ec.buf = buf0;
        svt_od_ec_enc_reset(&w0.ec);
        w0.allow_update_cdf = 1;
        w0.pos = 0;
        svtd_write_coeffs_txb(&w0, &fc_w[comp][0], zero_qc, scans[0], TX_4X4, 0, 8, 0,
                              DC_PRED, comp ? COMPONENT_CHROMA : COMPONENT_LUMA, DCT_DCT, 100);
        aom_stop_encode(&w0);
        printf("ecuv0%s_bytes %u", comp ? "V" : "U", w0.pos);
        for (uint32_t i = 0; i < w0.pos; ++i) printf(" %02x", buf0[i]);
        printf("\n");
        aom_reader r0;
        if (aom_reader_init(&r0, buf0, w0.pos)) return 2;
        r0.allow_update_cdf = 1;
        TranLow rc0[16];
        memset(rc0, 0, sizeof(rc0));
        const int reob0 = svtd_read_coeffs_txb(&r0, &fc_r[comp][0], rc0, scans[0], TX_4X4, 8,
                                               0, DC_PRED, comp ? COMPONENT_CHROMA : COMPONENT_LUMA, 100, NULL);
        printf("ecuv%s%s_rt %d\n", comp ? "0V" : "0U", "", reob0);
        if (reob0 != 0) {
            fprintf(stderr, "CS1 chroma eob0 roundtrip FAILED\n");
            return 3;
        }
    }
    int cdf_bad = 0;
    for (int comp = 0; comp < 2; ++comp) {
        for (int t = 0; t < 4; ++t) {
            if (memcmp(&fc_w[comp][t], &fc_r[comp][t], sizeof(Ts1FrameContext))) cdf_bad = 1;
        }
    }
    printf("ecuv_cdf_eq %d\n", cdf_bad ? 0 : 1);
    return 0;
}

static int svtd_cs1_drive(void) {
    const int a = svtd_cs1_uv_mode_drive();
    if (a) return a;
    const int b = svtd_cs1_uv_delta_drive();
    if (b) return b;
    const int c = svtd_cs1_uv_txb_drive();
    if (c) return c;
    return 0;
}

// ---- CS2: chroma Q drives (uv dequant + the per-plane Q composition) -------
// CS3: the captured S=16 stream (the CH3-template shape) for the v3 color
// TU composition (svtd_bsf3_tile_data_v3).
static uint8_t svtd_cs2_tile16[4096];
static uint32_t svtd_cs2_tile16_pos;
// CS5: the captured CS4 walk tiles per size (the color TU payloads).
static uint8_t svtd_cs4_tile[4][32768];
static uint32_t svtd_cs4_tile_pos[4];
// M1-a4b: the CS4 S=32 (c32) frame-0 recon - the reference the forced-inter
// drive predicts from (captured beside the c32 tile; populated by the CS4
// drive which main_primitives.c runs first).
static uint8_t svtd_cs4_recon_y[4096], svtd_cs4_recon_u[1024], svtd_cs4_recon_v[1024];
// M1-a4c: the CS4 S=16 (c16) frame-0 recon - the reference the 2x2 32x32
// forced-inter drive predicts from (the ecs416 keyframe recon; captured beside
// the c16 tile).
static uint8_t svtd_cs4_recon16_y[4096], svtd_cs4_recon16_u[1024], svtd_cs4_recon16_v[1024];
// M1-a4b: the captured forced-inter walk tile (the real inter64_tile; the a4a
// 2-frame TU drive consumes it in place of the a4a placeholder).
static uint8_t svtd_inter64_tile[32768];
static uint32_t svtd_inter64_tile_pos;
// M1-a4c: the captured 2x2-32x32 forced-inter walk tile (the a4c frame-1 tile;
// the a4c 2-frame TU drive consumes it).
static uint8_t svtd_inter2x2_tile[32768];
static uint32_t svtd_inter2x2_tile_pos;
// The CH3 32x32 UV plane template generalized (svtd_frame_chroma_auto_16x16_q
// is the S==16 shape). U plane = the CH3 template source (the CS2 fixture).
// 64x64 luma ramp: rows 0-15 = 2*(i+j+2), rows 16-31 = 0); V plane = 255 - U
// (the documented complement fixture - distinct texture so the V chains,
// signs and recon differ from U's). Per reachable UV size S in {4,8,16,32}
// (the chroma_tx_size map: luma 8x8->4, 16x16->8, 32x32->16, 64x64->32):
// one interleaved drive, per UV block in raster order:
//   [U: D2 mode over uv 0..12 via the g_uv2y fold (CFL excluded, the CH3
//   policy), predict through svtd_call_builder_tx at the UV tx size, int16
//   residual, fwd at the UV tx size, FP quantize at q100, the CS1 chroma
//   token chain (svtd_write_coeffs_txb at COMPONENT_CHROMA; txb_skip_ctx =
//   (left!=0)+(top!=0) + 7 from the per-plane packed NA, the :310-314 branch;
//   dc_sign_ctx from the same NA), NA update (the ecfrm pattern), dequant
//   feeds inv onto the predictor, recon writeback] then [V: the same through
//   the V plane arrays] - U BEFORE V (the CS4 walk order).
// The quantizer tables are the LUMA rows (svtd_build_quantizer_luma) reused
// for U/V: at the runtime all-zero delta call (initial_rc_process.c:805-807
// "assuming the qindex offset(s) are 0") svt_av1_build_quantizer
// (md_config_process.c:101-152) computes u_/v_ rows from the SAME
// dc/ac_quant_qtx(q, 0) lookups as the y_ rows -> U == V == Y verbatim.
// Gate lines per size: ecs2S_modes (per block u v), ecs2S_eobs (u v),
// ecs2S_bytes (the shared interleaved stream), ecs2S_coeffs (per block: U's
// S*S then V's S*S), ecs2S_recon_u / ecs2S_recon_v (the 1024-value planes).
// Internal asserts: a read twin over the same stream (fresh reader + fresh
// CDFs, per-plane read NAs deriving the same ctxs) must round-trip every
// chain (reob + coefficients) and end cdf-equal; any mismatch returns
// nonzero (the gate fails loudly, no silent golden).
static int svtd_cs2_uv_q_drive(int S) {
    static uint8_t u_src[1024], v_src[1024];
    for (int i = 0; i < 32; ++i)
        for (int j = 0; j < 32; ++j) {
            const uint8_t u = (uint8_t)((i < 16) ? 2 * (i + j + 2) : 0);
            u_src[i * 32 + j] = u;
            v_src[i * 32 + j] = (uint8_t)(255 - u);
        }
    uint8_t recon_u[1024], recon_v[1024];
    memset(recon_u, 0, 1024);
    memset(recon_v, 0, 1024);
    const TxSize txs = (S == 4) ? TX_4X4 : (S == 8) ? TX_8X8 : (S == 16) ? TX_16X16 : TX_32X32;
    const int grid = 32 / S;
    const int nb = grid * grid;
    const int tx_w_unit = (S == 4) ? 1 : (S == 8) ? 2 : (S == 16) ? 4 : 8;
    int16_t scan[1024];
    if (S == 4) svtd_default_scan_4x4(scan);
    else if (S == 8) svtd_default_scan_8x8(scan);
    else if (S == 16) svtd_default_scan_16x16(scan);
    else svtd_default_scan_32x32(scan);
    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    Ts1FrameContext fc, fc_r;
    ts1_init(&fc, 100);
    ts1_init(&fc_r, 100);
    static uint8_t buf[16384];
    memset(buf, 0, sizeof(buf));
    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    static int u_modes[64], v_modes[64];
    static uint8_t na_above_u[8], na_left_u[8], na_above_v[8], na_left_v[8];
    static uint8_t na_above_ur[8], na_left_ur[8], na_above_vr[8], na_left_vr[8];
    memset(na_above_u, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_left_u, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_above_v, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_left_v, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_above_ur, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_left_ur, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_above_vr, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_left_vr, (int)INVALID_NEIGHBOR_DATA, 8);
    static const int8_t signs[3] = {0, -1, 1};
    uint16_t eobs_u[64], eobs_v[64];
    static TranLow coeffs_u[64][1024], coeffs_v[64][1024];
    for (int by = 0; by < grid; ++by) {
        for (int bx = 0; bx < grid; ++bx) {
            const int px = bx * S, py = by * S;
            const int mi_col = px / 4, mi_row = py / 4;
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? S : 0;
            const int nLeft = hasLeft ? S : 0;
            const int nTr = (hasTop && bx + 1 < grid) ? S : 0;
            const int bidx = by * grid + bx;
            // ---- U chain ----
            {
                uint8_t above[33] = {0};
                uint8_t left[33] = {0};
                uint8_t al = 0;
                if (hasTop) svtd_gather_above(above, recon_u, 32, px, py, S, nTr);
                if (hasLeft)
                    for (int i = 0; i < S; ++i) left[i] = recon_u[(py + i) * 32 + px - 1];
                if (hasTop && hasLeft) al = recon_u[(py - 1) * 32 + px - 1];
                const int aboveMode = hasTop ? u_modes[(by - 1) * grid + bx] : UV_DC_PRED;
                const int leftMode = hasLeft ? u_modes[by * grid + bx - 1] : UV_DC_PRED;
                svtd_filt_type =
                    ((aboveMode == UV_SMOOTH_PRED || aboveMode == UV_SMOOTH_V_PRED ||
                      aboveMode == UV_SMOOTH_H_PRED) ||
                     (leftMode == UV_SMOOTH_PRED || leftMode == UV_SMOOTH_V_PRED ||
                      leftMode == UV_SMOOTH_H_PRED))
                        ? 1
                        : 0;
                uint8_t srcblk[1024];
                for (int i = 0; i < S; ++i)
                    for (int j = 0; j < S; ++j) srcblk[i * S + j] = u_src[(py + i) * 32 + px + j];
                uint32_t best_sad = 0;
                int mode = -1;
                for (int m = 0; m < UV_CFL_PRED; ++m) {
                    uint8_t pred[1024];
                    svtd_call_builder_tx(pred, g_uv2y[m], 0, FILTER_INTRA_MODES, 0, above, nTop,
                                         nTr, left, nLeft, 0, al, txs);
                    const uint32_t sad =
                        svt_nxm_sad_kernel_helper_c(srcblk, S, pred, S, S, S);
                    if (mode < 0 || sad < best_sad) { best_sad = sad; mode = m; }
                }
                u_modes[bidx] = mode;
                uint8_t pred[1024];
                svtd_call_builder_tx(pred, g_uv2y[mode], 0, FILTER_INTRA_MODES, 0, above, nTop, nTr,
                                     left, nLeft, 0, al, txs);
                int16_t res[1024];
                for (int i = 0; i < S * S; ++i)
                    res[i] = (int16_t)(srcblk[i] - pred[i]);
                int32_t cb[1024];
                // RT9c: the chroma tx type is DERIVED from this plane's own
                // decided mode, never transmitted (decodetxb.c:156-159 reads
                // the tx_type for AOM_PLANE_Y only). `mode` here is already
                // luma-space (0..12) - the CS2 drive stores the folded mode -
                // so no g_uv2y fold is needed. The U and V chains are decided
                // INDEPENDENTLY in CS2 (unlike the CS4 walk's shared-mode
                // policy), so each plane's type comes from its own mode.
                const int ctxt = svtd_intra_uv_tx_type(mode, S);
                if (S == 4)
                    svtd_fwd2d4x4_t(res, S, cb, svtd_is_adst_col(ctxt) ? svt_av1_fadst4_new : svt_av1_fdct4_new,
                                    svtd_is_adst_row(ctxt) ? svt_av1_fadst4_new : svt_av1_fdct4_new);
                else if (S == 8)
                    svtd_fwd2d8x8_t(res, S, cb, svtd_is_adst_col(ctxt) ? svt_av1_fadst8_new : svt_av1_fdct8_new,
                                    svtd_is_adst_row(ctxt) ? svt_av1_fadst8_new : svt_av1_fdct8_new);
                else if (S == 16)
                    svtd_fwd2d16x16_t(res, S, cb, svtd_is_adst_col(ctxt) ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                                      svtd_is_adst_row(ctxt) ? svt_av1_fadst16_new : svt_av1_fdct16_new);
                else svtd_fwd2d32x32(res, S, cb, svt_av1_fdct32_new);  // DCTONLY at 32x32
                TranLow qc[1024], dq[1024];
                memset(qc, 0, sizeof(qc));
                memset(dq, 0, sizeof(dq));
                uint16_t eob = 0;
                if (S == 4) svtd_quantize_fp_4x4(cb, &t, scan, qc, dq, &eob);
                else if (S == 8) svtd_quantize_fp_8x8(cb, &t, scan, qc, dq, &eob);
                else if (S == 16) svtd_quantize_fp_16x16(cb, &t, scan, qc, dq, &eob);
                else svtd_quantize_fp_32x32(cb, &t, scan, qc, dq, &eob);
                eobs_u[bidx] = eob;
                memcpy(coeffs_u[bidx], qc, sizeof(TranLow) * S * S);
                // per-plane NA ctx (the l7 getTxbCtx chroma branch, :310-314)
                int16_t dc_sign = 0;
                int32_t top = 0, leftacc = 0;
                for (int k = 0; k < tx_w_unit; ++k) {
                    const uint8_t v = na_above_u[mi_col + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        top |= v;
                    }
                }
                for (int k = 0; k < tx_w_unit; ++k) {
                    const uint8_t v = na_left_u[mi_row + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        leftacc |= v;
                    }
                }
                const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
                const int txb_skip_ctx = ((leftacc != 0) + (top != 0)) + 7;
                svtd_write_coeffs_txb(&w, &fc, qc, scan, txs, eob, txb_skip_ctx, dc_sign_ctx,
                                      DC_PRED, COMPONENT_CHROMA, ctxt, 100);
                // NA update (the ecfrm pattern)
                int32_t cul = 0;
                for (int q = 0; q < eob; ++q) cul += abs((int)qc[scan[q]]);
                cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
                if (eob > 0) {
                    if (qc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                    else if (qc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
                }
                for (int k = 0; k < tx_w_unit; ++k) na_above_u[mi_col + k] = (uint8_t)cul;
                for (int k = 0; k < tx_w_unit; ++k) na_left_u[mi_row + k] = (uint8_t)cul;
                // dequant feeds the inverse onto the predictor; recon writeback.
                // The inverse runs ROWS first (inv_transforms.c:2532
                // txfm_func_row, :2541 txfm_func_col) - the row kernel goes in
                // the first pass, the mirror of the forward's column-first.
                if (S == 4)
                    svtd_inv2dadd4x4_t(dq, pred, S,
                                       svtd_is_adst_row(ctxt) ? svt_av1_iadst4_new : svt_av1_idct4_new,
                                       svtd_is_adst_col(ctxt) ? svt_av1_iadst4_new : svt_av1_idct4_new);
                else if (S == 8)
                    svtd_inv2dadd8x8_t(dq, pred, S,
                                       svtd_is_adst_row(ctxt) ? svt_av1_iadst8_new : svt_av1_idct8_new,
                                       svtd_is_adst_col(ctxt) ? svt_av1_iadst8_new : svt_av1_idct8_new);
                else if (S == 16)
                    svtd_inv2dadd16x16_t(dq, pred, S,
                                         svtd_is_adst_row(ctxt) ? svt_av1_iadst16_new : svt_av1_idct16_new,
                                         svtd_is_adst_col(ctxt) ? svt_av1_iadst16_new : svt_av1_idct16_new);
                else svtd_inv2dadd32x32(dq, pred, S, svt_av1_idct32_new);  // DCTONLY at 32x32
                for (int i = 0; i < S; ++i)
                    for (int j = 0; j < S; ++j)
                        recon_u[(py + i) * 32 + px + j] = pred[i * S + j];
            }
            // ---- V chain (U BEFORE V: the CS4 walk order) ----
            {
                uint8_t above[33] = {0};
                uint8_t left[33] = {0};
                uint8_t al = 0;
                if (hasTop) svtd_gather_above(above, recon_v, 32, px, py, S, nTr);
                if (hasLeft)
                    for (int i = 0; i < S; ++i) left[i] = recon_v[(py + i) * 32 + px - 1];
                if (hasTop && hasLeft) al = recon_v[(py - 1) * 32 + px - 1];
                const int aboveMode = hasTop ? v_modes[(by - 1) * grid + bx] : UV_DC_PRED;
                const int leftMode = hasLeft ? v_modes[by * grid + bx - 1] : UV_DC_PRED;
                svtd_filt_type =
                    ((aboveMode == UV_SMOOTH_PRED || aboveMode == UV_SMOOTH_V_PRED ||
                      aboveMode == UV_SMOOTH_H_PRED) ||
                     (leftMode == UV_SMOOTH_PRED || leftMode == UV_SMOOTH_V_PRED ||
                      leftMode == UV_SMOOTH_H_PRED))
                        ? 1
                        : 0;
                uint8_t srcblk[1024];
                for (int i = 0; i < S; ++i)
                    for (int j = 0; j < S; ++j) srcblk[i * S + j] = v_src[(py + i) * 32 + px + j];
                uint32_t best_sad = 0;
                int mode = -1;
                for (int m = 0; m < UV_CFL_PRED; ++m) {
                    uint8_t pred[1024];
                    svtd_call_builder_tx(pred, g_uv2y[m], 0, FILTER_INTRA_MODES, 0, above, nTop,
                                         nTr, left, nLeft, 0, al, txs);
                    const uint32_t sad =
                        svt_nxm_sad_kernel_helper_c(srcblk, S, pred, S, S, S);
                    if (mode < 0 || sad < best_sad) { best_sad = sad; mode = m; }
                }
                v_modes[bidx] = mode;
                uint8_t pred[1024];
                svtd_call_builder_tx(pred, g_uv2y[mode], 0, FILTER_INTRA_MODES, 0, above, nTop, nTr,
                                     left, nLeft, 0, al, txs);
                int16_t res[1024];
                for (int i = 0; i < S * S; ++i)
                    res[i] = (int16_t)(srcblk[i] - pred[i]);
                int32_t cb[1024];
                // the V plane's own decided mode - CS2 decides U and V
                // independently, so this is NOT the U plane's type
                const int ctxt = svtd_intra_uv_tx_type(mode, S);
                if (S == 4)
                    svtd_fwd2d4x4_t(res, S, cb, svtd_is_adst_col(ctxt) ? svt_av1_fadst4_new : svt_av1_fdct4_new,
                                    svtd_is_adst_row(ctxt) ? svt_av1_fadst4_new : svt_av1_fdct4_new);
                else if (S == 8)
                    svtd_fwd2d8x8_t(res, S, cb, svtd_is_adst_col(ctxt) ? svt_av1_fadst8_new : svt_av1_fdct8_new,
                                    svtd_is_adst_row(ctxt) ? svt_av1_fadst8_new : svt_av1_fdct8_new);
                else if (S == 16)
                    svtd_fwd2d16x16_t(res, S, cb, svtd_is_adst_col(ctxt) ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                                      svtd_is_adst_row(ctxt) ? svt_av1_fadst16_new : svt_av1_fdct16_new);
                else svtd_fwd2d32x32(res, S, cb, svt_av1_fdct32_new);  // DCTONLY at 32x32
                TranLow qc[1024], dq[1024];
                memset(qc, 0, sizeof(qc));
                memset(dq, 0, sizeof(dq));
                uint16_t eob = 0;
                if (S == 4) svtd_quantize_fp_4x4(cb, &t, scan, qc, dq, &eob);
                else if (S == 8) svtd_quantize_fp_8x8(cb, &t, scan, qc, dq, &eob);
                else if (S == 16) svtd_quantize_fp_16x16(cb, &t, scan, qc, dq, &eob);
                else svtd_quantize_fp_32x32(cb, &t, scan, qc, dq, &eob);
                eobs_v[bidx] = eob;
                memcpy(coeffs_v[bidx], qc, sizeof(TranLow) * S * S);
                int16_t dc_sign = 0;
                int32_t top = 0, leftacc = 0;
                for (int k = 0; k < tx_w_unit; ++k) {
                    const uint8_t v = na_above_v[mi_col + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        top |= v;
                    }
                }
                for (int k = 0; k < tx_w_unit; ++k) {
                    const uint8_t v = na_left_v[mi_row + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        leftacc |= v;
                    }
                }
                const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
                const int txb_skip_ctx = ((leftacc != 0) + (top != 0)) + 7;
                svtd_write_coeffs_txb(&w, &fc, qc, scan, txs, eob, txb_skip_ctx, dc_sign_ctx,
                                      DC_PRED, COMPONENT_CHROMA, ctxt, 100);
                int32_t cul = 0;
                for (int q = 0; q < eob; ++q) cul += abs((int)qc[scan[q]]);
                cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
                if (eob > 0) {
                    if (qc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                    else if (qc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
                }
                for (int k = 0; k < tx_w_unit; ++k) na_above_v[mi_col + k] = (uint8_t)cul;
                for (int k = 0; k < tx_w_unit; ++k) na_left_v[mi_row + k] = (uint8_t)cul;
                if (S == 4)
                    svtd_inv2dadd4x4_t(dq, pred, S,
                                       svtd_is_adst_row(ctxt) ? svt_av1_iadst4_new : svt_av1_idct4_new,
                                       svtd_is_adst_col(ctxt) ? svt_av1_iadst4_new : svt_av1_idct4_new);
                else if (S == 8)
                    svtd_inv2dadd8x8_t(dq, pred, S,
                                       svtd_is_adst_row(ctxt) ? svt_av1_iadst8_new : svt_av1_idct8_new,
                                       svtd_is_adst_col(ctxt) ? svt_av1_iadst8_new : svt_av1_idct8_new);
                else if (S == 16)
                    svtd_inv2dadd16x16_t(dq, pred, S,
                                         svtd_is_adst_row(ctxt) ? svt_av1_iadst16_new : svt_av1_idct16_new,
                                         svtd_is_adst_col(ctxt) ? svt_av1_iadst16_new : svt_av1_idct16_new);
                else svtd_inv2dadd32x32(dq, pred, S, svt_av1_idct32_new);  // DCTONLY at 32x32
                for (int i = 0; i < S; ++i)
                    for (int j = 0; j < S; ++j)
                        recon_v[(py + i) * 32 + px + j] = pred[i * S + j];
            }
        }
    }
    aom_stop_encode(&w);
    // CS3: capture the S=16 stream (the CH3-template shape) for the v3 color
    // TU composition (svtd_bsf3_tile_data_v3); the statics are file-scope.
    if (S == 16) {
        memcpy(svtd_cs2_tile16, buf, w.pos);
        svtd_cs2_tile16_pos = w.pos;
    }

    // read twin: fresh reader + fresh CDFs, per-plane read NAs deriving the
    // same ctxs; every chain must round-trip and the CDFs must end equal.
    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    for (int by = 0; by < grid; ++by) {
        for (int bx = 0; bx < grid; ++bx) {
            const int mi_col = (bx * S) / 4, mi_row = (by * S) / 4;
            const int bidx = by * grid + bx;
            for (int comp = 0; comp < 2; ++comp) {
                uint8_t* aA = comp ? na_above_vr : na_above_ur;
                uint8_t* aL = comp ? na_left_vr : na_left_ur;
                int16_t dc_sign = 0;
                int32_t top = 0, leftacc = 0;
                for (int k = 0; k < tx_w_unit; ++k) {
                    const uint8_t v = aA[mi_col + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        top |= v;
                    }
                }
                for (int k = 0; k < tx_w_unit; ++k) {
                    const uint8_t v = aL[mi_row + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        leftacc |= v;
                    }
                }
                const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
                const int txb_skip_ctx = ((leftacc != 0) + (top != 0)) + 7;
                TranLow rc[1024];
                memset(rc, 0, sizeof(rc));
                const int reob = svtd_read_coeffs_txb(&r, &fc_r, rc, scan, txs, txb_skip_ctx,
                                                      dc_sign_ctx, DC_PRED, COMPONENT_CHROMA, 100, NULL);
                const uint16_t want = comp ? eobs_v[bidx] : eobs_u[bidx];
                const TranLow* wantc = comp ? coeffs_v[bidx] : coeffs_u[bidx];
                if (reob != (int)want) { fprintf(stderr, "CS2 rt eob %u %d\n", S, reob); return 3; }
                for (int i = 0; i < S * S; ++i) {
                    if (rc[i] != wantc[i]) {
                        fprintf(stderr, "CS2 rt coeff %u c%d\n", S, i);
                        return 3;
                    }
                }
                int32_t cul = 0;
                for (int q = 0; q < reob; ++q) cul += abs((int)rc[scan[q]]);
                cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
                if (reob > 0) {
                    if (rc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                    else if (rc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
                }
                for (int k = 0; k < tx_w_unit; ++k) aA[mi_col + k] = (uint8_t)cul;
                for (int k = 0; k < tx_w_unit; ++k) aL[mi_row + k] = (uint8_t)cul;
            }
        }
    }
    if (memcmp(&fc, &fc_r, sizeof(Ts1FrameContext))) {
        fprintf(stderr, "CS2 cdf mismatch %u\n", S);
        return 4;
    }

    // gate lines
    printf("ecs2%u_modes", S);
    for (int b = 0; b < nb; ++b) printf(" %d %d", u_modes[b], v_modes[b]);
    printf("\n");
    printf("ecs2%u_eobs", S);
    for (int b = 0; b < nb; ++b) printf(" %u %u", eobs_u[b], eobs_v[b]);
    printf("\n");
    printf("ecs2%u_bytes %u", S, w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
    printf("\n");
    printf("ecs2%u_coeffs", S);
    for (int b = 0; b < nb; ++b) {
        for (int i = 0; i < S * S; ++i) printf(" %d", (int)coeffs_u[b][i]);
        for (int i = 0; i < S * S; ++i) printf(" %d", (int)coeffs_v[b][i]);
    }
    printf("\n");
    printf("ecs2%u_recon_u", S);
    for (int i = 0; i < 1024; ++i) printf(" %u", recon_u[i]);
    printf("\n");
    printf("ecs2%u_recon_v", S);
    for (int i = 0; i < 1024; ++i) printf(" %u", recon_v[i]);
    printf("\n");
    return 0;
}

static int svtd_cs2_drive(void) {
    static const int sizes[4] = {4, 8, 16, 32};
    for (int i = 0; i < 4; ++i) {
        const int rc = svtd_cs2_uv_q_drive(sizes[i]);
        if (rc) return rc;
    }
    return 0;
}

// ---- CS3: the D1 un-patch, the color header (expected-diff slice) ----------
// The spec-faithful v3 surfaces. The D1 mono producers (svtd_bsf3_color_
// config / svtd_bsf3_sps_payload / svtd_bsf3_frame_header_v2 / _frame_obu_v2)
// stay PINNED - the committed mono artifact set's format (their gate lines
// must remain diff-0); the un-patch lands on the v3 walks:
//   span 1 (entropy_coding.c:2689 is_monochrome const 0 -> 1) INVERTED: the
//   vendored const 0 is correct as-is, the mono bit writes 0;
//   span 2 (:2706-2710 the commented mono branch made live) DIES: the
//   subsampling region :2720-2745 and separate_uv_delta_q :2747-2751 flow
//   through;
//   span 3 (:2385-2386 the U/V delta_q skips) REVERTED: the writes are
//   unconditional per the vendored encode_quantization.
static void svtd_bsf3_color_config_v3(AomWriteBitBuffer* wb) {
    // write_color_config (entropy_coding.c:2687-2752), profile 0 MAIN,
    // 8-bit, CP/TC/MC unspecified, color_range 1 (the ratified full-range
    // value): high_bitdepth 0 (:2676-2679); monochrome 0 - the bit IS
    // written (profile != HIGH_PROFILE, :2691-2692); color_description_
    // present 0 (:2696-2699; CP/TC/MC unspecified); NOT the sRGB/IDENTITY
    // branch (the :2705 condition fails on unspecified TC/MC) -> the else
    // region: color_range (:2718); profile MAIN -> NO subsampling bits (the
    // :2721-2723 assert only); matrix != IDENTITY -> the :2744-2746 guard
    // no-op; subsampling 1x1 -> chroma_sample_position 2 bits = EB_CSP_
    // UNKNOWN = 0 (the SVT default, enc_settings.c:1028;
    // EbSvtAv1Formats.h:114); separate_uv_delta_q 0 (:2747-2751; all four
    // chroma qindex offsets 0). Total 7 bits (mono wrote 4: +3).
    svt_aom_wb_write_bit(wb, 0);         // high_bitdepth: 8-bit (:2676-2679)
    svt_aom_wb_write_bit(wb, 0);         // monochrome = 0 (D1 span 1 inverted)
    svt_aom_wb_write_bit(wb, 0);         // color_description_present (:2696-2699)
    svt_aom_wb_write_bit(wb, 1);         // color_range = 1 (:2718)
    svt_aom_wb_write_literal(wb, 0, 2);  // chroma_sample_position = UNKNOWN (:2744-2745)
    svt_aom_wb_write_bit(wb, 0);         // separate_uv_delta_q (:2747-2751)
}

// write_sequence_header_obu (:3699-3763) v3: the pinned walk with the
// spec-faithful color config (max_dim = the fixture's parent frame; the UV
// plane is the 32x32 CH3 template). still_picture = 1 for the single-frame
// keyframe TUs (CS3/CS5); 0 for the M1-a4a multi-frame SPS (:3708).
static uint32_t svtd_bsf3_sps_payload_v3(AomWriteBitBuffer* wb, int max_dim, int still_picture) {
    svt_aom_wb_write_literal(wb, 0, 3);  // profile = MAIN_PROFILE (:3705)
    svt_aom_wb_write_bit(wb, still_picture);  // still_picture (:3708)
    svt_aom_wb_write_bit(wb, 0);         // reduced_still_picture_header (:3712; D2)
    if (1) {  // !reduced (:3716)
        svt_aom_wb_write_bit(wb, 0);          // timing_info_present (:3717)
        svt_aom_wb_write_bit(wb, 0);          // initial_display_delay_present (:3726)
        svt_aom_wb_write_literal(wb, 0, 5);   // operating_points_cnt_minus_1 (:3728-3729)
        svt_aom_wb_write_literal(wb, 0, 12);  // operating_point[0].op_idc (:3732)
        svt_aom_wb_write_literal(wb, 0, 5);   // seq_level_idx = 0 (:3733)
    }
    svtd_bsf3_sequence_header(wb, max_dim);
    svtd_bsf3_color_config_v3(wb);
    svt_aom_wb_write_bit(wb, 0);  // film_grain_params_present (:3757)
    add_trailing_bits(wb);        // (:3759)
    return svt_aom_wb_bytes_written(wb);
}

static uint32_t svtd_bsf3_encode_sps_v3_with_still(uint8_t* dst, int still_picture) {
    const uint32_t obu_header_size  = write_obu_header(OBU_SEQUENCE_HEADER, 0, dst);
    AomWriteBitBuffer wb            = {dst + obu_header_size, 0};
    const uint32_t obu_payload_size = svtd_bsf3_sps_payload_v3(&wb, 64, still_picture);
    const size_t length_field_size  = svt_aom_uleb_size_in_bytes(obu_payload_size);
    size_t coded_size;
    svt_aom_uleb_encode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    AomWriteBitBuffer wb2 = {dst + obu_header_size + length_field_size, 0};
    svtd_bsf3_sps_payload_v3(&wb2, 64, still_picture);  // phase 2 rewrite
    return obu_header_size + (uint32_t)length_field_size + obu_payload_size;
}

static uint32_t svtd_bsf3_encode_sps_v3(uint8_t* dst) {
    return svtd_bsf3_encode_sps_v3_with_still(dst, 1);
}

// M1-a4a: the multi-frame SPS (still_picture = 0) - one bit apart from the
// keyframe v3 SPS; the single-frame CS3/CS5 TUs stay byte-identical.
static uint32_t svtd_bsf3_encode_sps_v3_multi(uint8_t* dst) {
    return svtd_bsf3_encode_sps_v3_with_still(dst, 0);
}

// write_uncompressed_header_obu (:3294-3637) v3: the v2 walk + the U/V
// delta_q writes (:2385-2386) unconditional per the vendored
// encode_quantization (D1 span 3 reverted). write_delta_q (:2365-2372) = 1
// bit each at delta 0 -> the 40-bit v2 walk grows to 42 bits. NO
// diff_uv_delta bit: the deltas are equal (0) - the vendored writer emits
// the diff bit only at 1 (:2379-2381) and the aom reader reads it only when
// separate_uv_delta_q (aom decodeframe.c:1823-1825; our SPS carries
// separate_uv_delta_q = 0). 42 bits -> 6 bytes at byte_alignment (6 zero
// pad bits, the assembler's zeroing guarantees them, named as in v1/v2).
static void svtd_bsf3_frame_header_v3(AomWriteBitBuffer* wb) {
    svt_aom_wb_write_bit(wb, 0);           // show_existing_frame (:3333)
    svt_aom_wb_write_literal(wb, 0, 2);    // frame_type = KEY_FRAME (:3336)
    svt_aom_wb_write_bit(wb, 1);           // show_frame (:3338)
    svt_aom_wb_write_bit(wb, 0);           // disable_cdf_update (:3350; BSF4-fix)
    svt_aom_wb_write_bit(wb, 0);           // allow_screen_content_tools (:3352-3353)
    svt_aom_wb_write_bit(wb, 0);           // frame_size_override_flag (:3386)
    svt_aom_wb_write_bit(wb, 0);           // render_and_frame_size_different (:2616-2624)
    svt_aom_wb_write_bit(wb, 1);           // refresh_frame_context == DISABLED (:3553)
    svt_aom_wb_write_bit(wb, 1);           // uniform_tile_spacing_flag (:2405)
    svt_aom_wb_write_literal(wb, 100, 8);  // base_q_idx = 100 (encode_quantization :2376)
    svt_aom_wb_write_bit(wb, 0);           // delta_q Y dc (write_delta_q :2365-2372)
    svt_aom_wb_write_bit(wb, 0);           // delta_q U dc (:2385; D1 span 3 reverted)
    svt_aom_wb_write_bit(wb, 0);           // delta_q U ac (:2386)
    // diff_uv_delta: no bit (equal deltas, :2379-2381; the reader's
    // separate_uv_delta_q guard, aom decodeframe.c:1823-1825)
    svt_aom_wb_write_bit(wb, 0);           // using_qmatrix (:2391)
    svt_aom_wb_write_bit(wb, 0);           // segmentation_enabled (:2255)
    svt_aom_wb_write_bit(wb, 0);           // delta_q_present (:3565-3587; delta_lf nested)
    svt_aom_wb_write_literal(wb, 0, 6);    // loop_filter_level[0] (:2290-2299)
    svt_aom_wb_write_literal(wb, 0, 6);    // loop_filter_level[1] (U/V pair [2]/[3] skipped)
    svt_aom_wb_write_literal(wb, 0, 3);    // loop_filter_sharpness
    svt_aom_wb_write_bit(wb, 0);           // loop_filter_delta_enabled (deltas skipped)
    // CDEF/restoration skipped (seq cdef_level = 0 / enable_restoration = 0)
    svt_aom_wb_write_bit(wb, 0);           // tx_mode_select = 0 -> TX_MODE_LARGEST (:3603-3607)
    svt_aom_wb_write_bit(wb, 1);           // reduced_tx_set (:3626; ratified)
}

static uint32_t svtd_bsf3_frame_header_obu_v3(uint8_t* dst) {
    AomWriteBitBuffer wb = {dst, 0};
    svtd_bsf3_frame_header_v3(&wb);
    return svt_aom_wb_bytes_written(&wb);
}

static uint32_t svtd_bsf3_frame_obu_v3(uint8_t* dst, const uint8_t* tile_data, uint32_t tile_size) {
    const uint32_t obu_header_size = write_obu_header(OBU_FRAME, 0, dst);
    const uint32_t frame_hdr_size  = svtd_bsf3_frame_header_obu_v3(dst + obu_header_size);
    const uint32_t tg_hdr_size     = 0;  // single tile: 0 bytes (:3770-3772)
    const uint32_t obu_payload_size = frame_hdr_size + tg_hdr_size + tile_size;
    const size_t length_field_size  = svt_aom_uleb_size_in_bytes(obu_payload_size);
    size_t coded_size;
    svt_aom_uleb_encode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    const uint32_t write_offset = obu_header_size + (uint32_t)length_field_size;
    svtd_bsf3_frame_header_obu_v3(dst + write_offset);  // phase 2 rewrite
    // the caller zeroes dst: the 42-bit header's 6 byte_alignment pad bits
    // (bits 42..47) are the spec's zero bits (named, as in the v1 packer).
    memcpy(dst + write_offset + frame_hdr_size + tg_hdr_size, tile_data, tile_size);
    return write_offset + obu_payload_size;
}

static int svtd_cs3_drive(void) {
    static uint8_t sps_buf[64];
    static uint8_t obu_buf[256];
    static uint8_t tu_buf[256];
    memset(sps_buf, 0, sizeof(sps_buf));
    memset(obu_buf, 0, sizeof(obu_buf));
    memset(tu_buf, 0, sizeof(tu_buf));

    const uint32_t sps_size = svtd_bsf3_encode_sps_v3(sps_buf);
    printf("sps_obu_v3 %u", sps_size);
    for (uint32_t i = 0; i < sps_size; ++i) printf(" %02x", sps_buf[i]);
    printf("\n");

    const uint32_t tile_size = svtd_cs2_tile16_pos;
    const uint8_t* tile_data = svtd_cs2_tile16;
    const uint32_t frame_size = svtd_bsf3_frame_obu_v3(obu_buf, tile_data, tile_size);
    printf("frame_obu_v3 %u", frame_size);
    for (uint32_t i = 0; i < frame_size; ++i) printf(" %02x", obu_buf[i]);
    printf("\n");

    // the full color TU = TD + SPS_v3 + OBU_FRAME with the CS2 tile
    svt_aom_encode_td_av1(tu_buf);
    memcpy(tu_buf + 2, sps_buf, sps_size);
    memcpy(tu_buf + 2 + sps_size, obu_buf, frame_size);
    const uint32_t tu_size = 2 + sps_size + frame_size;
    printf("tu_bytes_v3 %u", tu_size);
    for (uint32_t i = 0; i < tu_size; ++i) printf(" %02x", tu_buf[i]);
    printf("\n");
    return 0;
}

// ---- CS4: the chroma-emitting Q walk (the l6 mirror gate) ------------------
// Fixture: the CS2 fixture (the 64x64 luma ramp rows 0-31 = x+y+1, rows
// 32-63 = 0; U = the CH3 template 32x32 (rows 0-15 = 2*(i+j+2)), V = 255 - U).
// B in {8, 16, 32, 64} (the UV tx S = B/2 per the av1_get_max_uv_txsize
// map, common_utils.h:142-149): one walk-faithful drive, per luma block in
// raster order:
//   [luma kf mode symbol (ctx = intra_mode_context of the neighbor luma
//   modes, unavailable -> DC_PRED; the angle-delta symbol when B >= 8X8 and
//   the mode directional, delta 0) -> uv_mode symbol (the DECIDED chroma
//   mode through uv_mode_cdf[cfl][luma_mode], cfl = is_cfl_allowed =
//   (B <= 32) at q100 lossy - aom cfl.h:19-33, the SVT rate-est predicate
//   rd_cost.c:483; alphabet UV_INTRA_MODES - !cfl) -> the uv angle-delta
//   symbol when B >= 8X8 AND the folded mode directional
//   (entropy_coding.c:1087-1092)] then the LUMA chain -> the U chain -> the
//   V chain (U BEFORE V, three separate per-plane NAs, the CS1 wrapper ctx
//   plumbing: luma whole-block txb_skip_ctx 0; chroma ctx_base + 7, the
//   :310-314 branch; the UV chains' intra_dir is DC_PRED - unused, the
//   tx-type symbol is LUMA-only).
// CHROMA OWNERSHIP (is_chroma_reference, common_utils.h:315-320): 4:2:0,
// TRUE only at odd mi_row AND odd mi_col for 4x4 luma blocks - a single-
// 4x4-TU frame codes NO chroma; the (1,1) owner carries the quad's UV TU at
// UV ((px & ~7) >> 1, (py & ~7) >> 1) (ROUND_UV, definitions.h:327). At
// B >= 8 every block references chroma (bw/bh even).
// The D2 decisions (luma 13 modes; UV 0..12 via the g_uv2y fold, CFL
// excluded) are the CH3 policy (ours, documented). The S=32 luma chain runs
// the TX_64X64 scan contract (svtd_default_scan_64x64_token: fwd64 -> the
// top-left 32x32 compaction -> quantize n_coeffs = 1024 -> the dq expansion
// before inv64 - the FS2/FS5d emission domain).
// Internal read twin: the full decoder walk (kf/uv_mode/delta reads + the
// three chains with read NAs) must round-trip and end cdf-equal; any
// mismatch returns nonzero (loud gate).
// Gate lines per size: ecs4S_bytes (the full walk stream), ecs4S_modes
// (per block: luma u v; u = v = -1 when not chroma-referenced), ecs4S_eobs
// (same convention), ecs4S_coeffs (per block: luma B*B then, if referenced,
// U S*S + V S*S), ecs4S_recon_y / ecs4S_recon_u / ecs4S_recon_v.
// The decode_partition leaf order (aom decodeframe.c:1392-1397): the DFS
// visits the four quadrants TL, TR, BL, BR at every level, so the leaf
// sequence of a single-64x64-SB walk = the Z-order curve of the leaf grid.
// The SPLIT nodes themselves emit their partition symbol at the FIRST leaf
// visited inside them (the TL leaf), which is where the origin guards
// (mi_row % 8 == 0 / mi_row % 4 == 0) fire in this order.
static void svtd_zorder(int size, int x0, int y0, int grid, int* out, int* n) {
    if (size == 1) {
        out[(*n)++] = y0 * grid + x0;
        return;
    }
    const int h = size / 2;
    svtd_zorder(h, x0, y0, grid, out, n);
    svtd_zorder(h, x0 + h, y0, grid, out, n);
    svtd_zorder(h, x0, y0 + h, grid, out, n);
    svtd_zorder(h, x0 + h, y0 + h, grid, out, n);
}

static int svtd_cs4_uv_q_drive(int S) {
    const int B = 2 * S;  // the luma block size
    static uint8_t y_src[4096], u_src[1024], v_src[1024];
    for (int i = 0; i < 64; ++i)
        for (int j = 0; j < 64; ++j) y_src[i * 64 + j] = (uint8_t)((i < 32) ? (i + j + 1) : 0);
    // the UV planes = the CH3 template values (the CS2 fixture: rows 0-15 =
    // 2*(i+j+2), rows 16-31 = 0; V = 255 - U) - the cross-slice check
    // compares against the CS2 drives, so the fixture is theirs, not a
    // re-derived box average
    for (int i = 0; i < 32; ++i)
        for (int j = 0; j < 32; ++j) {
            const uint8_t u = (uint8_t)((i < 16) ? 2 * (i + j + 2) : 0);
            u_src[i * 32 + j] = u;
            v_src[i * 32 + j] = (uint8_t)(255 - u);
        }
    static uint8_t recon_y[4096], recon_u[1024], recon_v[1024];
    memset(recon_y, 0, 4096);
    memset(recon_u, 0, 1024);
    memset(recon_v, 0, 1024);
    const int grid = 64 / B;
    const int nb = grid * grid;
    const TxSize ltxs = (B == 8) ? TX_8X8 : (B == 16) ? TX_16X16 : (B == 32) ? TX_32X32 : TX_64X64;
    const TxSize utxs = (S == 4) ? TX_4X4 : (S == 8) ? TX_8X8 : (S == 16) ? TX_16X16 : TX_32X32;
    const BlockSize lbs = (B == 8) ? BLOCK_8X8 : (B == 16) ? BLOCK_16X16 : (B == 32) ? BLOCK_32X32 : BLOCK_64X64;
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));
    static AomCdfProb part_cdf_r[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    memcpy(part_cdf_r, default_partition_cdf, sizeof(part_cdf_r));
    static AomCdfProb skip_cdf_r[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(skip_cdf_r, default_skip_cdfs, sizeof(skip_cdf_r));
    // the filter-intra flag cdf (the RT7-b surface; declared once per drive
    // so the adaptation evolves across blocks - the FS-era pattern at :3284)
    static AomCdfProb fi_cdf[CDF_SIZE(2)];
    memcpy(fi_cdf, default_filter_intra_cdfs[lbs], sizeof(fi_cdf));
    static AomCdfProb fi_cdf_r[CDF_SIZE(2)];
    memcpy(fi_cdf_r, default_filter_intra_cdfs[lbs], sizeof(fi_cdf_r));
    const int ltx_w_unit = B / 4, utx_w_unit = S / 4;
    const int cfl = (B <= 32) ? 1 : 0;
    const int uv_abc = UV_INTRA_MODES - !cfl;
    int16_t lscan[1024], uscan[1024];
    if (B == 8) svtd_default_scan_8x8(lscan);
    else if (B == 16) svtd_default_scan_16x16(lscan);
    else if (B == 32) svtd_default_scan_32x32(lscan);
    else svtd_default_scan_64x64_token(lscan);  // the TX_64X64 scan contract
    if (S == 4) svtd_default_scan_4x4(uscan);
    else if (S == 8) svtd_default_scan_8x8(uscan);
    else if (S == 16) svtd_default_scan_16x16(uscan);
    else svtd_default_scan_32x32(uscan);
    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    Ts1FrameContext fc, fc_r;
    ts1_init(&fc, 100);
    ts1_init(&fc_r, 100);
    static uint8_t buf[32768];
    memset(buf, 0, sizeof(buf));
    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    // the partition + skip surfaces (the aom decode order): the running
    // partition contexts (the FS5a machinery) + the SB root symbol + the
    // per-block leaf symbol + the skip flag (decodemv.c:787)
    static uint8_t pAboveRun[64], pLeftRun[16];
    memset(pAboveRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    {
        const int rootCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, 0, 0, BLOCK_64X64);
        aom_write_symbol(&w, (grid > 1) ? PARTITION_SPLIT : PARTITION_NONE,
                         part_cdf[rootCtx], svt_aom_partition_cdf_length(BLOCK_64X64));
    }
    static const int8_t signs[3] = {0, -1, 1};
    static int lmodes[64], umodes[64], vmodes[64];
    static int ldeltas[64];  // RE6: the chosen luma angle delta per leaf (the read twin checks it)
    static int leobs[64], ueobs[64], veobs[64];
    static TranLow lcoeffs[64][4096], ucoeffs[64][1024], vcoeffs[64][1024];
    static uint8_t na_l_above[16], na_l_left[16];
    static uint8_t na_u_above[8], na_u_left[8], na_v_above[8], na_v_left[8];
    static uint8_t na_l_above_r[16], na_l_left_r[16];
    static uint8_t na_u_above_r[8], na_u_left_r[8], na_v_above_r[8], na_v_left_r[8];
    memset(na_l_above, (int)INVALID_NEIGHBOR_DATA, 16);
    memset(na_l_left, (int)INVALID_NEIGHBOR_DATA, 16);
    memset(na_u_above, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_u_left, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_v_above, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_v_left, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_l_above_r, (int)INVALID_NEIGHBOR_DATA, 16);
    memset(na_l_left_r, (int)INVALID_NEIGHBOR_DATA, 16);
    memset(na_u_above_r, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_u_left_r, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_v_above_r, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_v_left_r, (int)INVALID_NEIGHBOR_DATA, 8);
    // the tree-order leaf iteration (the RT6 fix): both the writer and the
    // read twin visit the leaves in the decode_partition DFS order - the
    // interior partition symbols then land at the node entries (the first
    // leaf of each node = the TL leaf in this order), matching the
    // decoder's recursive walk (the flat raster order interleaved the
    // interior symbols mid-quadrant and desynced ffmpeg on c4/c8)
    static int zord[64];
    int zn = 0;
    svtd_zorder(grid, 0, 0, grid, zord, &zn);
    // RT10b: the inverse map, leaf index -> Z-order visit position. The
    // bottom-left availability gate compares positions, because on this axis
    // (unlike the top-right) availability IS decode-order dependent.
    int zpos[64];
    for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;
    // the RT6 tree-order leaf iteration: the DFS/Z-order sequence (the
    // decode_partition recursion visits TL -> TR -> BL -> BR at every level,
    // so the leaf sequence = the Z-order curve of the leaf grid). The
    // interior partition symbols land at the subtree starts (the TL leaf
    // origin guards fire correctly in this order). The flat raster order
    // interleaved the interior symbols mid-quadrant and desynced ffmpeg on
    // c4/c8.
    for (int zi = 0; zi < nb; ++zi) {
        const int bidx = zord[zi];
        const int by = bidx / grid, bx = bidx % grid;
            const int px = bx * B, py = by * B;
            const int mi_row = py / 4, mi_col = px / 4;
            // is_chroma_reference (common_utils.h:315-320), 4:2:0, bw = bh = B/4
            const int bw_mi = B / 4;
            const int chroma_ref =
                ((mi_row & 0x01) || !(bw_mi & 0x01)) && ((mi_col & 0x01) || !(bw_mi & 0x01));
            const int uv_x = ((px >> 3) << 3) >> 1;  // ROUND_UV >> 1 (definitions.h:327)
            const int uv_y = ((py >> 3) << 3) >> 1;
            const int uvmi_col = uv_x / 4, uvmi_row = uv_y / 4;
            // ---- luma: edges (M1 + the REAL recon top-right gather) ----
            const int hasTop = by > 0, hasLeft = bx > 0;
            const int nTop = hasTop ? B : 0;
            const int nLeft = hasLeft ? B : 0;
            const int nTr = (hasTop && bx + 1 < grid) ? B : 0;
            // RT10b: the BOTTOM-LEFT extension, previously a literal 0. The
            // caller supplies AVAILABILITY (pixels); whether the extension is
            // USED is derived inside build_intra_predictors, which mutates ONE
            // variable in sequence (svt_gen.c:9216-9224) - it is not two
            // alternatives: :9217 seeds need_bottom from
            // extend_modes[mode] & NEED_BOTTOMLEFT, :9218-9220 forces it to 0
            // for filter-intra, and :9221-9222 OVERWRITES it with
            // is_dr_mode && p_angle > 180. So the effective predicate lives in
            // the builder and is not duplicated here.
            //
            // Availability IS decode-order dependent on this axis, unlike the
            // top-right (which is structural, per de5321a): the below-left
            // neighbour is the leaf at (by+1, bx-1), available exactly when its
            // Z-order position precedes this leaf's. dav1d decides it
            // structurally via sb_has_bl (recon_tmpl.c:1235-1236, :1254-1255),
            // which for a square block is the same condition - measured in
            // 7fb280d as LEFT_HAS_BOTTOM 0 at bidx 1 and 1 at bidx 2.
            //
            // The gather at :9230-9234 is gated on n_bottomleft_px > 0, so the
            // old literal 0 meant NO GATHER AT ALL and :9237's memset filled the
            // extension by repetition.
            const int bl_bidx = (by + 1) * grid + (bx - 1);
            const int nBl = (hasLeft && by + 1 < grid && zpos[bl_bidx] < zpos[bidx]) ? B : 0;
            uint8_t labove[129] = {0};
            uint8_t lleft[129] = {0};
            uint8_t lal = 0;
            if (hasTop)
                for (int i = 0; i < B + nTr; ++i) labove[i] = recon_y[(py - 1) * 64 + px + i];
            if (hasLeft)
                for (int i = 0; i < B; ++i) lleft[i] = recon_y[(py + i) * 64 + px - 1];
            // the extension continues the left column downward (:9230-9234)
            if (nBl)
                for (int j = 0; j < nBl; ++j) lleft[B + j] = recon_y[(py + B + j) * 64 + px - 1];
            if (hasTop && hasLeft) lal = recon_y[(py - 1) * 64 + px - 1];
            const int laboveMode = hasTop ? lmodes[(by - 1) * grid + bx] : DC_PRED;
            const int lleftMode = hasLeft ? lmodes[by * grid + bx - 1] : DC_PRED;
            svtd_filt_type =
                ((laboveMode >= SMOOTH_PRED && laboveMode <= SMOOTH_H_PRED) ||
                 (lleftMode >= SMOOTH_PRED && lleftMode <= SMOOTH_H_PRED))
                    ? 1
                    : 0;
            static uint8_t lsrc[4096];
            for (int i = 0; i < B; ++i)
                for (int j = 0; j < B; ++j) lsrc[i * B + j] = y_src[(py + i) * 64 + px + j];
            // RE5: the RD-lite ranking (the l6 mirror); q100 (the walk's quantizer).
            uint32_t best_sad = 0;
            int ldelta = 0;
            const int lmode = svtd_rdlite_decide(B, 100, lsrc, labove, nTop, nTr, lleft,
                                                 nLeft, nBl, lal, laboveMode, lleftMode, &best_sad,
                                                 &ldelta);
            lmodes[bidx] = lmode;
            ldeltas[bidx] = ldelta;
            static uint8_t lpred[4096];
            // RT10 step 2 (our side of the diff): dump the left-edge context the
            // builder is handed for the block under test, and derive the
            // bottom-left extension exactly as build_intra_predictors does
            // (svt_gen.c:9216-9245). left_col[0..n_left) is the gathered edge;
            // the gather at :9230 is gated on n_bottomleft_px > 0, so with the
            // literal 0 we pass here NO GATHER HAPPENS and :9237's memset fills
            // the rest by repeating left_col[i-1]. The self-check below confirms
            // left_col[0..n_left) == the gathered bytes before the derived
            // extension is trusted.
            {
                const char* rt10_want = getenv("RT10_BIDX");
                if (rt10_want && atoi(rt10_want) == bidx && S == 8) {
                    const int is_dr = av1_is_directional_mode((PredictionMode)lmode);
                    const int p_ang = mode_to_angle_map[lmode] + 0 * ANGLE_STEP;
                    // CORRECTED (was an OR of two "routes", which misstated the
                    // reference): need_bottom is ONE variable mutated in
                    // sequence - :9217 seeds it, :9218-9220 zeroes it for
                    // filter-intra, :9221-9222 OVERWRITES it for directional
                    // modes. The effective predicate is the last write.
                    int nb = (extend_modes[lmode] & NEED_BOTTOMLEFT) ? 1 : 0;
                    const int nb_after_fi = 0;  // use_filter_intra forces 0 (:9219)
                    nb = nb_after_fi;
                    if (is_dr) nb = p_ang > 180;
                    fprintf(stderr,
                            "RT10OURS S=%d bidx=%d by=%d bx=%d mode=%d "
                            "p_angle=%d is_dr_mode=%d n_top=%d n_topright=%d "
                            "n_left=%d n_bottomleft=%d corner=%d\n",
                            S, bidx, by, bx, lmode, p_ang, is_dr, nTop, nTr, nLeft, 0,
                            (int)lal);
                    fprintf(stderr,
                            "RT10OURS need_bottom=%d (seq: seed=%d -> after_fi=%d -> "
                            "is_dr=%d p_ang=%d -> final=%d)\n",
                            nb, (extend_modes[lmode] & NEED_BOTTOMLEFT) ? 1 : 0, nb_after_fi,
                            is_dr, p_ang, nb);
                    fprintf(stderr, "RT10OURS left_col[%d] :", nLeft);
                    for (int i = 0; i < nLeft; ++i) fprintf(stderr, " %d", lleft[i]);
                    fprintf(stderr, "\n");
                    // the derived extension, replicating :9237
                    const int num_needed = B + (nb ? B : 0);
                    fprintf(stderr,
                            "RT10OURS num_left_pixels_needed=%d n_bottomleft_px=%d "
                            "gather_happens=%s\n",
                            num_needed, nBl,
                            nBl ? "YES (:9230 gather runs)" : "NO (:9230 gather skipped)");
                    if (num_needed > nLeft) {
                        fprintf(stderr, "RT10OURS left_col[%d..%d] (memset :9237) :", nLeft,
                                num_needed - 1);
                        for (int i = nLeft; i < num_needed; ++i)
                            fprintf(stderr, " %d", lleft[nLeft - 1]);
                        fprintf(stderr, "\n");
                    }
                }
            }
            svtd_call_builder_tx(lpred, lmode, ldelta, FILTER_INTRA_MODES, 0, labove, nTop, nTr, lleft,
                                 nLeft, nBl, lal, ltxs);
            // symbols: the partition surfaces (the interior SPLITs gated by the node
            // boundaries + the leaf NONE) + the skip flag, THEN the luma kf
            // mode (+ the angle delta when gated) - the aom decode order
            // (decodemv.c:787)
            if (B < 32 && mi_row % 8 == 0 && mi_col % 8 == 0) {
                const int qctx = ecpart_derive_ctx(pAboveRun, pLeftRun, mi_row, mi_col,
                                                   BLOCK_32X32);
                aom_write_symbol(&w, PARTITION_SPLIT, part_cdf[qctx],
                                 svt_aom_partition_cdf_length(BLOCK_32X32));
            }
            if (B < 16 && mi_row % 4 == 0 && mi_col % 4 == 0) {
                const int q16ctx = ecpart_derive_ctx(pAboveRun, pLeftRun, mi_row, mi_col,
                                                     BLOCK_16X16);
                aom_write_symbol(&w, PARTITION_SPLIT, part_cdf[q16ctx],
                                 svt_aom_partition_cdf_length(BLOCK_16X16));
            }
            if (B < 64) {
                const int leafCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, mi_row, mi_col, lbs);
                aom_write_symbol(&w, PARTITION_NONE, part_cdf[leafCtx],
                                 svt_aom_partition_cdf_length(lbs));
            }
            aom_write_symbol(&w, 0, skip_cdf[0], 2);
            ecpart_update_ctx(pAboveRun, pLeftRun, mi_row, mi_col, lbs);
            const int top_ctx = intra_mode_context[hasTop ? laboveMode : DC_PRED];
            const int left_ctx = intra_mode_context[hasLeft ? lleftMode : DC_PRED];
            aom_write_symbol(&w, lmode, fc.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
            if (B >= 8 && av1_is_directional_mode((PredictionMode)lmode)) {
                // RE6: the CHOSEN delta (the l6 emission walk's d.angleDelta;
                // the read twin at the CS4 rt block checks it)
                aom_write_symbol(&w, MAX_ANGLE_DELTA + ldeltas[bidx],
                                 fc.angle_delta_cdf[lmode - V_PRED],
                                 2 * MAX_ANGLE_DELTA + 1);
            }
            // uv_mode + the uv angle-delta symbols (chroma-referenced only)
            int uvm = -1;
            if (chroma_ref) {
                const int uvHasTop = (uv_y > 0), uvHasLeft = (uv_x > 0);
                const int uRow = uv_y / S, uCol = uv_x / S;
                const int uvGrid = 32 / S;
                uint8_t uabove[65] = {0};
                uint8_t uleft[65] = {0};
                uint8_t ual = 0;
                if (uvHasTop)
                    for (int i = 0; i < S + ((uvHasTop && uCol + 1 < uvGrid) ? S : 0); ++i)
                        uabove[i] = recon_u[(uv_y - 1) * 32 + uv_x + i];
                if (uvHasLeft)
                    for (int i = 0; i < S; ++i) uleft[i] = recon_u[(uv_y + i) * 32 + uv_x - 1];
                if (uvHasTop && uvHasLeft) ual = recon_u[(uv_y - 1) * 32 + uv_x - 1];
                const int uAboveMode = uvHasTop ? umodes[(uRow - 1) * uvGrid + uCol] : UV_DC_PRED;
                const int uLeftMode = uvHasLeft ? umodes[uRow * uvGrid + uCol - 1] : UV_DC_PRED;
                svtd_filt_type = ((uAboveMode == UV_SMOOTH_PRED || uAboveMode == UV_SMOOTH_V_PRED ||
                                   uAboveMode == UV_SMOOTH_H_PRED) ||
                                  (uLeftMode == UV_SMOOTH_PRED || uLeftMode == UV_SMOOTH_V_PRED ||
                                   uLeftMode == UV_SMOOTH_H_PRED))
                                     ? 1
                                     : 0;
                static uint8_t usrc[1024];
                for (int i = 0; i < S; ++i)
                    for (int j = 0; j < S; ++j) usrc[i * S + j] = u_src[(uv_y + i) * 32 + uv_x + j];
                static uint8_t upred[1024];
                uint32_t ubest = 0;
                uvm = -1;
                for (int m = 0; m < UV_CFL_PRED; ++m) {
                    svtd_call_builder_tx(upred, g_uv2y[m], 0, FILTER_INTRA_MODES, 0, uabove,
                                         uvHasTop ? S : 0, (uvHasTop && uCol + 1 < uvGrid) ? S : 0,
                                         uleft, uvHasLeft ? S : 0, 0, ual, utxs);
                    const uint32_t sad = svt_nxm_sad_kernel_helper_c(usrc, S, upred, S, S, S);
                    if (uvm < 0 || sad < ubest) { ubest = sad; uvm = m; }
                }
                umodes[uRow * uvGrid + uCol] = uvm;
                svtd_call_builder_tx(upred, g_uv2y[uvm], 0, FILTER_INTRA_MODES, 0, uabove,
                                     uvHasTop ? S : 0, (uvHasTop && uCol + 1 < uvGrid) ? S : 0,
                                     uleft, uvHasLeft ? S : 0, 0, ual, utxs);
                aom_write_symbol(&w, uvm, fc.uv_mode_cdf[cfl][lmode], uv_abc);
                if (B >= 8 && av1_is_directional_mode((PredictionMode)g_uv2y[uvm])) {
                    aom_write_symbol(&w, MAX_ANGLE_DELTA, fc.angle_delta_cdf[uvm - V_PRED],
                                     2 * MAX_ANGLE_DELTA + 1);
                }
            }
            // the filter-intra flag surface (the RT7-b fix): the decoder reads
            // it after the uv surface for every DC-decided luma block at
            // bsize <= 32x32 (aom decodemv.c:843, dav1d decode.c:1144) - the
            // CS4 walk omitted it and c8/c4 desynced at the first DC-decided
            // leaf (c8 b12 = mi(12,0), c4 b5 = mi(0,10), the measured
            // divergence sites). The FS-series semantic: the D2 never picks
            // FI, the flag is 0 (writeFilterIntra's FILTER_INTRA_MODES
            // sentinel shape, composition.c:3338).
            if (lmode == DC_PRED && block_size_wide[lbs] <= 32 &&
                block_size_high[lbs] <= 32) {
                aom_write_symbol(&w, 0, fi_cdf, 2);
            }
            // ---- the LUMA chain ----
            static int32_t lcb[4096];
            static TranLow lqc[4096], ldq[4096], ldq64[4096];
            memset(lqc, 0, sizeof(lqc));
            memset(ldq, 0, sizeof(ldq));
            uint16_t leob = 0;
            static int16_t lres[4096];
            for (int i = 0; i < B * B; ++i) lres[i] = (int16_t)(lsrc[i] - lpred[i]);
            // RE7: the luma chain composes at the DERIVED type (the fs2
            // note); the 32x32/64x64 shapes fold to DCT_DCT in the helper so
            // the fdct32/fdct64 branches are unchanged.
            const int lltx = svtd_intra_luma_tx_type(lmode, ltxs);
            const int ladstCol = (lltx == ADST_DCT || lltx == ADST_ADST);
            const int ladstRow = (lltx == DCT_ADST || lltx == ADST_ADST);
            if (B == 8) {
                svtd_fwd2d8x8_t(lres, B, lcb, ladstCol ? svt_av1_fadst8_new : svt_av1_fdct8_new,
                                ladstRow ? svt_av1_fadst8_new : svt_av1_fdct8_new);
                svtd_quantize_fp_8x8(lcb, &t, lscan, lqc, ldq, &leob);
            } else if (B == 16) {
                svtd_fwd2d16x16_t(lres, B, lcb, ladstCol ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                                  ladstRow ? svt_av1_fadst16_new : svt_av1_fdct16_new);
                svtd_quantize_fp_16x16(lcb, &t, lscan, lqc, ldq, &leob);
            } else if (B == 32) {
                svtd_fwd2d32x32(lres, B, lcb, svt_av1_fdct32_new);
                svtd_quantize_fp_32x32(lcb, &t, lscan, lqc, ldq, &leob);
            } else {
                // the TX_64X64 scan contract (the FS2/FS5d emission domain):
                // fwd64 -> the top-left 32x32 compaction -> quantize
                // n_coeffs = 1024 with the 1024-position token scan
                svtd_fwd2d64x64(lres, B, lcb, svt_av1_fdct64_new);
                for (int r = 1; r < 32; ++r)
                    memcpy(lcb + r * 32, lcb + r * 64, 32 * sizeof(*lcb));
                svtd_quantize_fp_64x64_token(lcb, &t, lscan, lqc, ldq, &leob);
            }
            leobs[bidx] = leob;
            memcpy(lcoeffs[bidx], lqc, sizeof(TranLow) * B * B);
            {
                int16_t dc_sign = 0;
                int32_t top = 0, leftacc = 0;
                for (int k = 0; k < ltx_w_unit; ++k) {
                    const uint8_t v = na_l_above[mi_col + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        top |= v;
                    }
                }
                for (int k = 0; k < ltx_w_unit; ++k) {
                    const uint8_t v = na_l_left[mi_row + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        leftacc |= v;
                    }
                }
                const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
                // the LUMA chain's intra_dir = the DECIDED luma mode (the
                // tx-type symbol's cdf row folds it, entropy_coding.c:339-342;
                // at TX_32X32/64X64 the DCTONLY gate makes it moot)
                svtd_write_coeffs_txb(&w, &fc, lqc, lscan, ltxs, leob, 0, dc_sign_ctx,
                                      (PredictionMode)lmode,
                                      COMPONENT_LUMA,
                                      svtd_intra_luma_tx_type(lmode, ltxs), 100);
                int32_t cul = 0;
                for (int q = 0; q < leob; ++q) cul += abs((int)lqc[lscan[q]]);
                cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
                if (leob > 0) {
                    if (lqc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                    else if (lqc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
                }
                for (int k = 0; k < ltx_w_unit; ++k) na_l_above[mi_col + k] = (uint8_t)cul;
                for (int k = 0; k < ltx_w_unit; ++k) na_l_left[mi_row + k] = (uint8_t)cul;
            }
            // luma recon (the B=64 dq expansion before inv64)
            if (B == 64) {
                memset(ldq64, 0, sizeof(ldq64));
                for (int r = 0; r < 32; ++r)
                    for (int c = 0; c < 32; ++c) ldq64[r * 64 + c] = ldq[r * 32 + c];
                svtd_inv2dadd64x64(ldq64, lpred, B, svt_av1_idct64_new);
            } else if (B == 32) {
                svtd_inv2dadd32x32(ldq, lpred, B, svt_av1_idct32_new);
            } else if (B == 16) {
                svtd_inv2dadd16x16_t(ldq, lpred, B,
                                     ladstRow ? svt_av1_iadst16_new : svt_av1_idct16_new,
                                     ladstCol ? svt_av1_iadst16_new : svt_av1_idct16_new);
            } else {
                svtd_inv2dadd8x8_t(ldq, lpred, B,
                                   ladstRow ? svt_av1_iadst8_new : svt_av1_idct8_new,
                                   ladstCol ? svt_av1_iadst8_new : svt_av1_idct8_new);
            }
            for (int i = 0; i < B; ++i)
                for (int j = 0; j < B; ++j) recon_y[(py + i) * 64 + px + j] = lpred[i * B + j];
            // ---- the U chain then the V chain (U BEFORE V) ----
            if (chroma_ref) {
                const int uvHasTop = (uv_y > 0), uvHasLeft = (uv_x > 0);
                const int uRow = uv_y / S, uCol = uv_x / S;
                const int uvGrid = 32 / S;
                // CS7: the CHROMA bottom-left extension, previously a literal 0
                // at the builder call below. The mirror of the luma gather at
                // :6286-6287 with S in place of B, and the SAME conjunct rather
                // than a re-derivation: UV leaf indices ARE the luma leaf
                // indices. uv_x = ((px >> 3) << 3) >> 1 = bx*S for lumaB = 2*S
                // at 4:2:0, so uCol == bx and uRow == by, and uvGrid = 32/S =
                // 64/lumaB = grid. No second Z-order map is needed and none is
                // built here.
                //
                // As on the luma axis the caller supplies AVAILABILITY (pixels)
                // and the BUILDER derives USE: build_intra_predictors mutates
                // ONE variable in sequence (svt_gen.c:9217-9222 - seed from
                // extend_modes & NEED_BOTTOMLEFT, force 0 for filter-intra, then
                // OVERWRITE with is_dr_mode && p_angle > 180), so duplicating
                // that predicate here would be a second copy of reference logic
                // free to drift. The gather itself is gated on
                // n_bottomleft_px > 0 (svt_gen.c:9230), so the old literal 0
                // meant NO GATHER AT ALL and :9237's memset filled the extension
                // by repetition - the same failure RT10b measured on luma.
                //
                // NO y + th >= h TERM, and its absence is not an omission: for a
                // WHOLE-LEAF block in a LEAF-ALIGNED frame, "touches the plane
                // bottom" is exactly "is on the last row", which is exactly this
                // conjunct's by + 1 >= grid being false. The one assumption that
                // would make dav1d's term live is a frame whose dimensions are
                // not leaf-aligned, or a partial block; this walk produces
                // neither (every geometry is width / lumaB blocks exactly), so
                // the equivalence is structural here rather than fixture-lucky.
                // A hypothetical overrun would be a padded READ - the Plane
                // allocates height + 2*padding rows - never a safety issue.
                const int cbl_bidx = (by + 1) * grid + (bx - 1);
                const int cNBl =
                    (uvHasLeft && by + 1 < grid && zpos[cbl_bidx] < zpos[bidx]) ? S : 0;
                // RT21: the ABOVE-RIGHT count for the builder gather below and
                // for the builder argument that consumes it - the mirror of
                // cNBl with the diagonal on the other corner. The owner leaf is
                // (by-1, bx+1), available exactly when its Z-order position
                // precedes this leaf's own. The structural-only form previously
                // written twice inline ((uvHasTop && uCol + 1 < uvGrid) ? S : 0
                // at the gather bound and at the builder argument) read the
                // zero-initialised recon whenever the owner walked later - c4
                // leaf 41, where D45 then predicted 0 at every position reading
                // above[4..7] and the reference reconstructs 255
                // (enc_intra_prediction.c:146 declares above-right unavailable
                // at n_topright_px == 0; :151-152 fills by repetition, which
                // build_intra_predictors already implements keyed on the count
                // it is given). The gather bound and the builder argument are
                // ONE fact and must move together: correcting only the bound
                // would leave the builder reading the memset zeros with a
                // non-zero count, i.e. the same bug through the back door.
                const int ctr_bidx = (by - 1) * grid + (bx + 1);
                const int cNTr =
                    (uvHasTop && bx + 1 < grid && zpos[ctr_bidx] < zpos[bidx]) ? S : 0;
                for (int comp = 0; comp < 2; ++comp) {
                    const uint8_t* csrc = comp ? v_src : u_src;
                    uint8_t* crecon = comp ? recon_v : recon_u;
                    // the shared uv_mode history (ONE uv_mode symbol per
                    // block: the V TU shares the U decision, so the
                    // filt_type neighbor history is the U-plane mode
                    // history for both planes)
                    const int* cmodes = umodes;
                    uint8_t* naA = comp ? na_v_above : na_u_above;
                    uint8_t* naL = comp ? na_v_left : na_u_left;
                    TranLow* ccoeffs = comp ? vcoeffs[bidx] : ucoeffs[bidx];
                    int* ceob = comp ? &veobs[bidx] : &ueobs[bidx];
                    uint8_t cabove[65] = {0};
                    uint8_t cleft[65] = {0};
                    uint8_t cal = 0;
                    if (uvHasTop)
                        for (int i = 0; i < S + cNTr; ++i)
                            cabove[i] = crecon[(uv_y - 1) * 32 + uv_x + i];
                    if (uvHasLeft)
                        for (int i = 0; i < S; ++i) cleft[i] = crecon[(uv_y + i) * 32 + uv_x - 1];
                        // CS7 step 1: our side of the chroma bottom-left diff,
                        // for the block the map names. The gate is DERIVED from
                        // the target luma 4px coordinate rather than hardcoded:
                        // one luma 4px unit is 4 luma px, which is 2 chroma px
                        // at 4:2:0, so the leaf is (2*tby/S)*uvGrid + 2*tbx/S.
                        // For the target (8,0) that is leaf 1 at S=16 (the
                        // control), leaf 2 at S=8 and leaf 4 at S=4 - three
                        // DIFFERENT leaf indices for the same physical block,
                        // which is why a single hardcoded index read the wrong
                        // leaf at c4. A derived-but-unasserted gate is the same
                        // bug wearing a hat, so every leaf of the active
                        // geometry is checked against it and a mismatch is
                        // reported loudly instead of silently skipping.
                        {
                            const char* w = getenv("RT11_S");
                            if (w && atoi(w) == S) {
                                const char* ex = getenv("RT11_BX");
                                const char* ey = getenv("RT11_BY");
                                const int tbx = ex ? atoi(ex) : 8;
                                const int tby = ey ? atoi(ey) : 0;
                                // the plane is 32x32 chroma px, so uvGrid = 32/S
                                const int expLeaf = (2 * tby / S) * uvGrid + (2 * tbx / S);
                                const int actLeaf = uRow * uvGrid + uCol;
                                // ASSERT, not just print: the derived target leaf
                                // must be reached exactly once PER PLANE. Zero
                                // means the derivation has gone stale (the silent
                                // wrong answer); more than two means the leaf
                                // enumeration disagrees with it. A dump that
                                // merely printed expected_leaf would let both
                                // pass unnoticed, which is the whole difference
                                // between an instrument that reports and one that
                                // polices. The count is 2 because the leaf loop
                                // runs for U and for V - the first version of
                                // this assert wanted 1 and correctly failed,
                                // which is how the per-plane structure surfaced.
                                static int hits = 0;
                                if (actLeaf == expLeaf) {
                                    ++hits;
                                    fprintf(stderr,
                                            "RT11OURS S=%d plane=%c uvleaf=%d uRow=%d uCol=%d "
                                            "expected_leaf=%d uvm=%d uvHasTop=%d uvHasLeft=%d "
                                            "n_left_passed=%d n_bottomleft_passed=%d\n",
                                            S, comp ? 'V' : 'U', actLeaf, uRow, uCol, expLeaf, uvm,
                                            (int)uvHasTop, (int)uvHasLeft, S, cNBl);
                                    fprintf(stderr, "RT11OURS left_col[%d] :", S);
                                    for (int i = 0; i < S; ++i) fprintf(stderr, " %d", cleft[i]);
                                    fprintf(stderr, "\n");
                                    // The extension the builder will actually
                                    // use. The :9230 gather owns it when
                                    // n_bottomleft_px > 0, and the :9237 memset
                                    // repetition only fills the REMAINDER - so
                                    // the memset prediction below is labelled as
                                    // such and is not a claim about what the
                                    // builder does. Reporting only the memset
                                    // would state something false at the two
                                    // c4 leaves that now gather.
                                    fprintf(stderr, "RT11OURS left_col[%d..%d] (extension) :", S,
                                            2 * S - 1);
                                    for (int i = S; i < 2 * S; ++i)
                                        fprintf(stderr, " %d", cNBl ? cleft[i] : cleft[S - 1]);
                                    fprintf(stderr, "\n");
                                    if (!cNBl) {
                                        fprintf(stderr,
                                                "RT11OURS left_col[%d..%d] (memset :9237) :", S,
                                                2 * S - 1);
                                        for (int i = S; i < 2 * S; ++i)
                                            fprintf(stderr, " %d", cleft[S - 1]);
                                        fprintf(stderr, "\n");
                                    }
                                }
                                // the final leaf of the geometry closes the count
                                if (actLeaf == uvGrid * uvGrid - 1 && hits != 2)
                                    fprintf(stderr,
                                            "RT11OURS ASSERT FAILED S=%d target=(%d,%d) "
                                            "expected_leaf=%d reached %d times, want 2 "
                                            "(one per plane)\n",
                                            S, tbx, tby, expLeaf, hits);
                            }
                        }
                    if (uvHasTop && uvHasLeft) cal = crecon[(uv_y - 1) * 32 + uv_x - 1];
                    // CS7: the extension continues the left column downward
                    // (:9230-9234), per plane - U and V are separate recon
                    // buffers, so the gather is inside the comp loop and not
                    // hoisted with the other edge counts. This sits AFTER the
                    // RT11 instrument block on purpose: that block is the body
                    // of the brace-less `if (uvHasLeft)` above, and inserting
                    // here would widen the instrument's reach to leaves with no
                    // left neighbour. Semantically nothing changes - uvHasLeft
                    // is uCol > 0, which cNBl's own bx test already subsumes.
                    if (cNBl)
                        for (int j = 0; j < cNBl; ++j)
                            cleft[S + j] = crecon[(uv_y + S + j) * 32 + uv_x - 1];
                    const int cAboveMode =
                        uvHasTop ? cmodes[(uRow - 1) * uvGrid + uCol] : UV_DC_PRED;
                    const int cLeftMode = uvHasLeft ? cmodes[uRow * uvGrid + uCol - 1] : UV_DC_PRED;
                    svtd_filt_type =
                        ((cAboveMode == UV_SMOOTH_PRED || cAboveMode == UV_SMOOTH_V_PRED ||
                          cAboveMode == UV_SMOOTH_H_PRED) ||
                         (cLeftMode == UV_SMOOTH_PRED || cLeftMode == UV_SMOOTH_V_PRED ||
                          cLeftMode == UV_SMOOTH_H_PRED))
                            ? 1
                            : 0;
                    static uint8_t csrcblk[1024];
                    for (int i = 0; i < S; ++i)
                        for (int j = 0; j < S; ++j)
                            csrcblk[i * S + j] = csrc[(uv_y + i) * 32 + uv_x + j];
                    static uint8_t cpred[1024];
                    // the DECIDED mode's prediction (decided on the U plane;
                    // the V plane reuses the SAME mode per the walk - the
                    // CS2 drive decided U and V independently, but the
                    // emission walk codes ONE uv_mode symbol per block: the
                    // V TU shares the U decision, the CS0 CS4 map's
                    // "one UV TU per block (txb_count_uv = 1)" for the U/V
                    // PAIR; the CS2 fixture comparison re-derives V's own
                    // decision, see the V-mode note at the gate line below)
                    svtd_call_builder_tx(cpred, g_uv2y[uvm], 0, FILTER_INTRA_MODES, 0, cabove,
                                         uvHasTop ? S : 0, cNTr, cleft, uvHasLeft ? S : 0, cNBl,
                                         cal, utxs);
                    static int16_t cres[1024];
                    for (int i = 0; i < S * S; ++i) cres[i] = (int16_t)(csrcblk[i] - cpred[i]);
                    static int32_t ccb[1024];
                    static TranLow cqc[1024], cdq[1024];
                    memset(cqc, 0, sizeof(cqc));
                    memset(cdq, 0, sizeof(cdq));
                    uint16_t ceobv = 0;
                    // The intra-chroma tx type is DERIVED from the decided UV
                    // mode, never transmitted (decodetxb.c:156-159 reads the
                    // tx_type for AOM_PLANE_Y only; both decoders derive the
                    // chroma type from the mode - dav1d recon_tmpl.c:357-360,
                    // aom blockd.h:1303-1305). sq_up = S: the chroma plane is
                    // S x S, and its square-up size class is S.
                    const int ctxt = svtd_intra_uv_tx_type(g_uv2y[uvm], S);
                    if (S == 4) {
                        svtd_fwd2d4x4_t(cres, S, ccb, svtd_is_adst_col(ctxt) ? svt_av1_fadst4_new : svt_av1_fdct4_new,
                                        svtd_is_adst_row(ctxt) ? svt_av1_fadst4_new : svt_av1_fdct4_new);
                        svtd_quantize_fp_4x4(ccb, &t, uscan, cqc, cdq, &ceobv);
                    } else if (S == 8) {
                        svtd_fwd2d8x8_t(cres, S, ccb, svtd_is_adst_col(ctxt) ? svt_av1_fadst8_new : svt_av1_fdct8_new,
                                        svtd_is_adst_row(ctxt) ? svt_av1_fadst8_new : svt_av1_fdct8_new);
                        svtd_quantize_fp_8x8(ccb, &t, uscan, cqc, cdq, &ceobv);
                    } else if (S == 16) {
                        svtd_fwd2d16x16_t(cres, S, ccb, svtd_is_adst_col(ctxt) ? svt_av1_fadst16_new : svt_av1_fdct16_new,
                                          svtd_is_adst_row(ctxt) ? svt_av1_fadst16_new : svt_av1_fdct16_new);
                        svtd_quantize_fp_16x16(ccb, &t, uscan, cqc, cdq, &ceobv);
                    } else {
                        // TX_32X32: the tx-set rule forces DCT_DCT
                        // (get_ext_tx_set_type -> DCTONLY), so the single-kernel
                        // form is exact here - matching 99e8d2d's l3 scope.
                        svtd_fwd2d32x32(cres, S, ccb, svt_av1_fdct32_new);
                        svtd_quantize_fp_32x32(ccb, &t, uscan, cqc, cdq, &ceobv);
                    }
                    *ceob = ceobv;
                    memcpy(ccoeffs, cqc, sizeof(TranLow) * S * S);
                    int16_t dc_sign = 0;
                    int32_t top = 0, leftacc = 0;
                    for (int k = 0; k < utx_w_unit; ++k) {
                        const uint8_t v = naA[uvmi_col + k];
                        if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                            dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                            top |= v;
                        }
                    }
                    for (int k = 0; k < utx_w_unit; ++k) {
                        const uint8_t v = naL[uvmi_row + k];
                        if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                            dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                            leftacc |= v;
                        }
                    }
                    const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
                    const int txb_skip_ctx = ((leftacc != 0) + (top != 0)) + 7;
                    svtd_write_coeffs_txb(&w, &fc, cqc, uscan, utxs, ceobv, txb_skip_ctx,
                                          dc_sign_ctx, DC_PRED, COMPONENT_CHROMA, ctxt, 100);
                    int32_t cul = 0;
                    for (int q = 0; q < ceobv; ++q) cul += abs((int)cqc[uscan[q]]);
                    cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
                    if (ceobv > 0) {
                        if (cqc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                        else if (cqc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
                    }
                    for (int k = 0; k < utx_w_unit; ++k) naA[uvmi_col + k] = (uint8_t)cul;
                    for (int k = 0; k < utx_w_unit; ++k) naL[uvmi_row + k] = (uint8_t)cul;
                    if (S == 4)
                        svtd_inv2dadd4x4_t(cdq, cpred, S,
                                           svtd_is_adst_row(ctxt) ? svt_av1_iadst4_new : svt_av1_idct4_new,
                                           svtd_is_adst_col(ctxt) ? svt_av1_iadst4_new : svt_av1_idct4_new);
                    else if (S == 8)
                        svtd_inv2dadd8x8_t(cdq, cpred, S,
                                           svtd_is_adst_row(ctxt) ? svt_av1_iadst8_new : svt_av1_idct8_new,
                                           svtd_is_adst_col(ctxt) ? svt_av1_iadst8_new : svt_av1_idct8_new);
                    else if (S == 16)
                        // the inverse runs ROWS first (inv_transforms.c:2532
                        // txfm_func_row, :2541 txfm_func_col) - the row kernel
                        // goes in the first pass, the mirror of the forward
                        svtd_inv2dadd16x16_t(cdq, cpred, S,
                                             svtd_is_adst_row(ctxt) ? svt_av1_iadst16_new : svt_av1_idct16_new,
                                             svtd_is_adst_col(ctxt) ? svt_av1_iadst16_new : svt_av1_idct16_new);
                    else svtd_inv2dadd32x32(cdq, cpred, S, svt_av1_idct32_new);
                    for (int i = 0; i < S; ++i)
                        for (int j = 0; j < S; ++j)
                            crecon[(uv_y + i) * 32 + uv_x + j] = cpred[i * S + j];
                }
                vmodes[uRow * uvGrid + uCol] = uvm;  // one uv_mode symbol per block
            } else {
                ueobs[bidx] = -1;
                veobs[bidx] = -1;
                umodes[bidx] = -1;
                vmodes[bidx] = -1;
            }
    }
    aom_stop_encode(&w);
    // CS5: capture the walk tile (the CS4 stream) per size for the color TU
    // assembly (svtd_cs5_drive); the statics are file-scope.
    if (S == 4) { memcpy(svtd_cs4_tile[0], buf, w.pos); svtd_cs4_tile_pos[0] = w.pos; }
    else if (S == 8) { memcpy(svtd_cs4_tile[1], buf, w.pos); svtd_cs4_tile_pos[1] = w.pos; }
    else if (S == 16) {
        memcpy(svtd_cs4_tile[2], buf, w.pos); svtd_cs4_tile_pos[2] = w.pos;
        // M1-a4c: capture the c16 (lumaB=32) frame-0 recon
        memcpy(svtd_cs4_recon16_y, recon_y, sizeof(svtd_cs4_recon16_y));
        memcpy(svtd_cs4_recon16_u, recon_u, sizeof(svtd_cs4_recon16_u));
        memcpy(svtd_cs4_recon16_v, recon_v, sizeof(svtd_cs4_recon16_v));
    }
    else {
        memcpy(svtd_cs4_tile[3], buf, w.pos); svtd_cs4_tile_pos[3] = w.pos;
        // M1-a4b: capture the c32 frame-0 recon (the inter drive's reference)
        memcpy(svtd_cs4_recon_y, recon_y, sizeof(svtd_cs4_recon_y));
        memcpy(svtd_cs4_recon_u, recon_u, sizeof(svtd_cs4_recon_u));
        memcpy(svtd_cs4_recon_v, recon_v, sizeof(svtd_cs4_recon_v));
    }

    // read twin: the full decoder walk (fresh reader + fresh CDFs). The kf
    // ctx derives from the DECODED luma modes (= the decided modes, raster);
    // the uv_mode read consumes the DECODED luma mode row; the three chains
    // derive ctxs from the read NAs. Every symbol must match the writer and
    // the CDFs must end equal - any mismatch returns nonzero (loud gate).
    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    // the reader-side partition ctx reset (the writer evolved the shared
    // arrays; the reader needs a fresh start) + the root partition read
    memset(pAboveRun, (int)INVALID_NEIGHBOR_DATA, 64);
    memset(pLeftRun, (int)INVALID_NEIGHBOR_DATA, 16);
    {
        if (svtd_script) fprintf(stderr, "RT7-BEGIN S=%d\n", S);
        {
            const char* rt7s = getenv("RT7_S");
            svtd_rt7 = (rt7s && atoi(rt7s) == S);
            if (svtd_rt7) svtd_rt7seq = 0;
        }
        const int rootCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, 0, 0, BLOCK_64X64);
        const int rroot = aom_read_symbol_(&r, part_cdf_r[rootCtx],
                                           svt_aom_partition_cdf_length(BLOCK_64X64));
        if (svtd_script) fprintf(stderr, "R p64 mi=0,0 v=%d\n", rroot);
    }
    // the twin iterates the SAME zord order (the tree-order mirror)
    for (int zi = 0; zi < nb; ++zi) {
        const int bidx = zord[zi];
        const int by = bidx / grid, bx = bidx % grid;
        const int px = bx * B, py = by * B;
        const int mi_row = py / 4, mi_col = px / 4;
        const int bw_mi = B / 4;
            const int chroma_ref =
                ((mi_row & 0x01) || !(bw_mi & 0x01)) && ((mi_col & 0x01) || !(bw_mi & 0x01));
            const int uv_x = ((px >> 3) << 3) >> 1;
            const int uv_y = ((py >> 3) << 3) >> 1;
            const int uvmi_col = uv_x / 4, uvmi_row = uv_y / 4;
            const int laboveMode = by > 0 ? lmodes[(by - 1) * grid + bx] : DC_PRED;
            const int lleftMode = bx > 0 ? lmodes[by * grid + bx - 1] : DC_PRED;
            const int top_ctx = intra_mode_context[by > 0 ? laboveMode : DC_PRED];
            const int left_ctx = intra_mode_context[bx > 0 ? lleftMode : DC_PRED];
            // the partition + skip reads (the aom decode order mirror)
            if (B < 32 && mi_row % 8 == 0 && mi_col % 8 == 0) {
                const int qctx = ecpart_derive_ctx(pAboveRun, pLeftRun, mi_row, mi_col,
                                                   BLOCK_32X32);
                const int rv32 =
                    aom_read_symbol_(&r, part_cdf_r[qctx], svt_aom_partition_cdf_length(BLOCK_32X32));
                if (svtd_script)
                    fprintf(stderr, "R p32 mi=%d,%d v=%d\n", mi_row, mi_col, rv32);
            }
            if (B < 16 && mi_row % 4 == 0 && mi_col % 4 == 0) {
                const int q16ctx = ecpart_derive_ctx(pAboveRun, pLeftRun, mi_row, mi_col,
                                                     BLOCK_16X16);
                const int rv16 =
                    aom_read_symbol_(&r, part_cdf_r[q16ctx],
                                     svt_aom_partition_cdf_length(BLOCK_16X16));
                if (svtd_script)
                    fprintf(stderr, "R p16 mi=%d,%d v=%d\n", mi_row, mi_col, rv16);
            }
            if (svtd_rt7) { svtd_rt7_mi = mi_row * 100 + mi_col; svtd_rt7_plane = "blk"; }
            if (B < 64) {
                const int leafCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, mi_row, mi_col, lbs);
                const int rvn = aom_read_symbol_(&r, part_cdf_r[leafCtx],
                                                svt_aom_partition_cdf_length(lbs));
                if (svtd_script)
                    fprintf(stderr, "R pN mi=%d,%d v=%d\n", mi_row, mi_col, rvn);
            }
            const int rsk = aom_read_symbol_(&r, skip_cdf_r[0], 2);
            if (svtd_script) fprintf(stderr, "R skip mi=%d,%d v=%d\n", mi_row, mi_col, rsk);
            ecpart_update_ctx(pAboveRun, pLeftRun, mi_row, mi_col, lbs);
            const int rlm =
                aom_read_symbol_(&r, fc_r.kf_y_cdf[top_ctx][left_ctx], INTRA_MODES);
            if (svtd_script) fprintf(stderr, "R kf mi=%d,%d v=%d\n", mi_row, mi_col, rlm);
            if (rlm != lmodes[bidx]) { fprintf(stderr, "CS4 rt lmode %d\n", S); return 3; }
            if (B >= 8 && av1_is_directional_mode((PredictionMode)rlm)) {
                const int rd = aom_read_symbol_(&r, fc_r.angle_delta_cdf[rlm - V_PRED],
                                                2 * MAX_ANGLE_DELTA + 1);
                if (svtd_script)
                    fprintf(stderr, "R ang mi=%d,%d v=%d\n", mi_row, mi_col, rd);
                if (rd != MAX_ANGLE_DELTA + ldeltas[bidx]) { fprintf(stderr, "CS4 rt ldelta %d\n", S); return 3; }
            }
            if (chroma_ref) {
                const int ruv = aom_read_symbol_(&r, fc_r.uv_mode_cdf[cfl][rlm], uv_abc);
                if (ruv != umodes[bidx]) { fprintf(stderr, "CS4 rt uvmode %d\n", S); return 3; }
                if (B >= 8 && av1_is_directional_mode((PredictionMode)g_uv2y[ruv])) {
                    const int rd = aom_read_symbol_(&r, fc_r.angle_delta_cdf[ruv - V_PRED],
                                                    2 * MAX_ANGLE_DELTA + 1);
                    if (rd != MAX_ANGLE_DELTA) { fprintf(stderr, "CS4 rt udelta %d\n", S); return 3; }
                }
            }
            // the filter-intra flag read (the RT7-b mirror; the writer emits
            // 0 - the D2 never picks FI)
            if (rlm == DC_PRED && block_size_wide[lbs] <= 32 &&
                block_size_high[lbs] <= 32) {
                const int rfi = aom_read_symbol_(&r, fi_cdf_r, 2);
                if (rfi) { fprintf(stderr, "CS4 rt fi %d\n", S); return 3; }
            }
            // the LUMA chain
            {
                int16_t dc_sign = 0;
                int32_t top = 0, leftacc = 0;
                for (int k = 0; k < ltx_w_unit; ++k) {
                    const uint8_t v = na_l_above_r[mi_col + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        top |= v;
                    }
                }
                for (int k = 0; k < ltx_w_unit; ++k) {
                    const uint8_t v = na_l_left_r[mi_row + k];
                    if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                        dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                        leftacc |= v;
                    }
                }
                const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
                TranLow rc[4096];
                memset(rc, 0, sizeof(rc));
                if (svtd_rt7) svtd_rt7_plane = "Y";
                int lrt_tx = 0;
                const int reob = svtd_read_coeffs_txb(&r, &fc_r, rc, lscan, ltxs, 0, dc_sign_ctx,
                                                      (PredictionMode)lmodes[bidx], COMPONENT_LUMA, 100, &lrt_tx);
                if (lrt_tx != svtd_intra_luma_tx_type(lmodes[bidx], ltxs)) { fprintf(stderr, "CS4 rt ltx %d\n", S); return 3; }
                if (reob != leobs[bidx]) { fprintf(stderr, "CS4 rt leob %d\n", S); return 3; }
                for (int i = 0; i < B * B; ++i) {
                    if (rc[i] != lcoeffs[bidx][i]) { fprintf(stderr, "CS4 rt lcoeff %d\n", S); return 3; }
                }
                int32_t cul = 0;
                for (int q = 0; q < reob; ++q) cul += abs((int)rc[lscan[q]]);
                cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
                if (reob > 0) {
                    if (rc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                    else if (rc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
                }
                for (int k = 0; k < ltx_w_unit; ++k) na_l_above_r[mi_col + k] = (uint8_t)cul;
                for (int k = 0; k < ltx_w_unit; ++k) na_l_left_r[mi_row + k] = (uint8_t)cul;
            }
            // the U chain then the V chain
            if (chroma_ref) {
                for (int comp = 0; comp < 2; ++comp) {
                    uint8_t* aA = comp ? na_v_above_r : na_u_above_r;
                    uint8_t* aL = comp ? na_v_left_r : na_u_left_r;
                    const TranLow* wantc = comp ? vcoeffs[bidx] : ucoeffs[bidx];
                    const int wanteob = comp ? veobs[bidx] : ueobs[bidx];
                    int16_t dc_sign = 0;
                    int32_t top = 0, leftacc = 0;
                    for (int k = 0; k < utx_w_unit; ++k) {
                        const uint8_t v = aA[uvmi_col + k];
                        if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                            dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                            top |= v;
                        }
                    }
                    for (int k = 0; k < utx_w_unit; ++k) {
                        const uint8_t v = aL[uvmi_row + k];
                        if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                            dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                            leftacc |= v;
                        }
                    }
                    const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
                    const int txb_skip_ctx = ((leftacc != 0) + (top != 0)) + 7;
                    TranLow rc[1024];
                    memset(rc, 0, sizeof(rc));
                    if (svtd_rt7) svtd_rt7_plane = "U";
                    const int reob = svtd_read_coeffs_txb(&r, &fc_r, rc, uscan, utxs, txb_skip_ctx,
                                                          dc_sign_ctx, DC_PRED, COMPONENT_CHROMA, 100, NULL);
                    if (reob != wanteob) { fprintf(stderr, "CS4 rt ceob %d\n", S); return 3; }
                    for (int i = 0; i < S * S; ++i) {
                        if (rc[i] != wantc[i]) { fprintf(stderr, "CS4 rt ccoeff %d\n", S); return 3; }
                    }
                    int32_t cul = 0;
                    for (int q = 0; q < reob; ++q) cul += abs((int)rc[uscan[q]]);
                    cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
                    if (reob > 0) {
                        if (rc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                        else if (rc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
                    }
                    for (int k = 0; k < utx_w_unit; ++k) aA[uvmi_col + k] = (uint8_t)cul;
                    for (int k = 0; k < utx_w_unit; ++k) aL[uvmi_row + k] = (uint8_t)cul;
                }
            }
    }
    if (memcmp(&fc, &fc_r, sizeof(Ts1FrameContext))) {
        fprintf(stderr, "CS4 cdf mismatch %d\n", S);
        return 4;
    }
    if (svtd_script) fprintf(stderr, "RT7-END S=%d\n", S);
    // gate lines
    printf("ecs4%d_bytes %u", S, w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
    printf("\n");
    printf("ecs4%d_modes", S);
    for (int b = 0; b < nb; ++b) printf(" %d %d %d", lmodes[b], umodes[b], vmodes[b]);
    printf("\n");
    printf("ecs4%d_eobs", S);
    for (int b = 0; b < nb; ++b) printf(" %d %d %d", leobs[b], ueobs[b], veobs[b]);
    printf("\n");
    printf("ecs4%d_coeffs", S);
    for (int b = 0; b < nb; ++b) {
        for (int i = 0; i < B * B; ++i) printf(" %d", (int)lcoeffs[b][i]);
        if (ueobs[b] >= 0) {
            for (int i = 0; i < S * S; ++i) printf(" %d", (int)ucoeffs[b][i]);
            for (int i = 0; i < S * S; ++i) printf(" %d", (int)vcoeffs[b][i]);
        }
    }
    printf("\n");
    printf("ecs4%d_recon_y", S);
    for (int i = 0; i < 4096; ++i) printf(" %u", recon_y[i]);
    printf("\n");
    printf("ecs4%d_recon_u", S);
    for (int i = 0; i < 1024; ++i) printf(" %u", recon_u[i]);
    printf("\n");
    printf("ecs4%d_recon_v", S);
    for (int i = 0; i < 1024; ++i) printf(" %u", recon_v[i]);
    printf("\n");
    return 0;
}

static int svtd_cs4_drive(void) {
    static const int sizes[4] = {4, 8, 16, 32};
    for (int i = 0; i < 4; ++i) {
        const int rc = svtd_cs4_uv_q_drive(sizes[i]);
        if (rc) return rc;
    }
    return 0;
}

// ---- CS5: the color TU artifacts -------------------------------------------
// Per size S: the full color TU = TD + SPS_v3 (the CS3 writer, max_frame
// 64x64 = the fixture frame; the 4:2:0 chroma planes are 32x32) + OBU_FRAME
// (the 42-bit header v3 + the CS4 walk tile captured by svtd_cs4_uv_q_
// drive). The tile carries the FULL color walk: the kf mode + uv_mode +
// uv angle-delta symbols and the three per-plane chains (the ratified CS4
// order), so the artifact is the complete color keyframe TU. Gate lines:
// tu_colorS (the composed TU bytes; the three-way identity instrument =
// the l8 assembleStructuralKeyframeTUv3 output == the committed file ==
// these bytes).
static int svtd_cs5_drive(void) {
    static uint8_t sps_buf[64];
    static uint8_t obu_buf[256];
    static uint8_t tu_buf[2048];
    memset(sps_buf, 0, sizeof(sps_buf));
    memset(obu_buf, 0, sizeof(obu_buf));
    memset(tu_buf, 0, sizeof(tu_buf));

    const uint32_t sps_size = svtd_bsf3_encode_sps_v3(sps_buf);
    static const int sizes[4] = {4, 8, 16, 32};
    for (int i = 0; i < 4; ++i) {
        const int S = sizes[i];
        const uint8_t* tile_data = svtd_cs4_tile[i];
        const uint32_t tile_size = svtd_cs4_tile_pos[i];
        memset(obu_buf, 0, sizeof(obu_buf));
        memset(tu_buf, 0, sizeof(tu_buf));
        const uint32_t frame_size = svtd_bsf3_frame_obu_v3(obu_buf, tile_data, tile_size);
        svt_aom_encode_td_av1(tu_buf);
        memcpy(tu_buf + 2, sps_buf, sps_size);
        memcpy(tu_buf + 2 + sps_size, obu_buf, frame_size);
        const uint32_t tu_size = 2 + sps_size + frame_size;
        printf("tu_color%d %u", S, tu_size);
        for (uint32_t k = 0; k < tu_size; ++k) printf(" %02x", tu_buf[k]);
        printf("\n");
    }
    return 0;
}

// ---- M1-a4b: the forced-inter emission walk (single 64x64 leaf) ------------
// The independent second implementation of frame 1 (docs/m1_a4_design_
// 2026-12-17.md sections 0, 1.1, 1.2, 5-a4b): the CS4 S=32 fixture and the
// captured frame-0 recon (svtd_cs4_recon_y/u/v) are the reference; the forced
// MV=(0,0) EIGHTTAP_REGULAR prediction is the reference copy (the phase-0
// regular taps are {0,0,0,128,0,0,0,0}, the identity); residual = source -
// reference; the luma TX_64X64 chain runs the compacted emission domain
// (top-left 32x32 -> quantizeFp64x64Token -> expand for inv64), the U then V
// TX_32X32 chains follow. The symbol walk is hand-rolled in DECODER read
// order from the out-of-tree aom decoder (the emission-order authority; the
// SVT writer writes the same fields in the same order):
//   [partition NONE at the 64x64 root]       read_partition, decodeframe.c:1343
//   [skip = 0, ctx 0]                        read_skip_txfm, decodemv.c:446
//   [is_inter = 1, ctx 0]                    read_is_inter_block, :1223
//   [single ref LAST: p1/p3/p4 = 0,0,0]      read_ref_frames, :1006
//     (ctx 1 for all three: zero neighbor ref counts take the equality branch
//      of get_pred_context_single_ref_p1/p3/p4, entropy_coding.c:2032-2089)
//   [inter mode NEARESTMV: newmv=1, zeromv=1, refmv=0, mode_ctx 0]
//                                            read_inter_mode, :177
//     (aom read_inter_mode reads a 0 as NEWMV/GLOBALMV/NEARESTMV; the encoder
//      writes mode != NEWMV etc., entropy_coding.c:1386-1404)
//   [luma TX_64X64 chain][U TX_32X32 chain][V TX_32X32 chain]
// No per-block cdef/delta-q/segment bits (the frame config disables them); no
// tx-size bit (TX_MODE_LARGEST); no inter tx-type bit (luma TX_64X64 is the
// DCTONLY set; chroma never signals one); no drl/mv/motion-mode/interp/
// compound bits (NEARESTMV, non-switchable EIGHTTAP_REGULAR, single ref).
// The read twin below is the full decoder-order mirror; it must round-trip
// symbol-for-symbol and end CDF-equal (loud gate). Gate lines: inter64_tile,
// inter64_eobs (luma, U, V), inter64_recon_y/u/v.
typedef struct SvtdInterCdf {
    AomCdfProb intra_inter_cdf[INTRA_INTER_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb single_ref_cdf[REF_CONTEXTS][SINGLE_REFS - 1][CDF_SIZE(2)];
    AomCdfProb newmv_cdf[NEWMV_MODE_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb zeromv_cdf[GLOBALMV_MODE_CONTEXTS][CDF_SIZE(2)];
    AomCdfProb refmv_cdf[REFMV_MODE_CONTEXTS][CDF_SIZE(2)];
} SvtdInterCdf;

static void svtd_inter_cdf_init(SvtdInterCdf* fc) {
    memcpy(fc->intra_inter_cdf, default_intra_inter_cdf, sizeof(fc->intra_inter_cdf));
    memcpy(fc->single_ref_cdf, default_single_ref_cdf, sizeof(fc->single_ref_cdf));
    memcpy(fc->newmv_cdf, default_newmv_cdf, sizeof(fc->newmv_cdf));
    memcpy(fc->zeromv_cdf, default_zeromv_cdf, sizeof(fc->zeromv_cdf));
    memcpy(fc->refmv_cdf, default_refmv_cdf, sizeof(fc->refmv_cdf));
}

static int svtd_inter_drive(void) {
    static uint8_t y_src[4096], u_src[1024], v_src[1024];
    for (int i = 0; i < 64; ++i)
        for (int j = 0; j < 64; ++j) y_src[i * 64 + j] = (uint8_t)((i < 32) ? (i + j + 1) : 0);
    for (int i = 0; i < 32; ++i)
        for (int j = 0; j < 32; ++j) {
            const uint8_t u = (uint8_t)((i < 16) ? 2 * (i + j + 2) : 0);
            u_src[i * 32 + j] = u;
            v_src[i * 32 + j] = (uint8_t)(255 - u);
        }
    static uint8_t recon_y[4096], recon_u[1024], recon_v[1024];
    static int16_t lres[4096];
    // prediction = the frame-0 recon copy (MV=0 EIGHTTAP_REGULAR identity);
    // residual = source - reference
    for (int i = 0; i < 4096; ++i) lres[i] = (int16_t)(y_src[i] - svtd_cs4_recon_y[i]);
    // the luma TX_64X64 compacted emission domain: token scan = the 32x32 grid
    int16_t lscan[1024], uscan[1024];
    svtd_default_scan_64x64_token(lscan);
    svtd_default_scan_32x32(uscan);
    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    Ts1FrameContext fc, fc_r;
    ts1_init(&fc, 100);
    ts1_init(&fc_r, 100);
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    static AomCdfProb part_cdf_r[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    static AomCdfProb skip_cdf_r[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));
    memcpy(part_cdf_r, default_partition_cdf, sizeof(part_cdf_r));
    memcpy(skip_cdf_r, default_skip_cdfs, sizeof(skip_cdf_r));
    static SvtdInterCdf ifc, ifc_r;
    svtd_inter_cdf_init(&ifc);
    svtd_inter_cdf_init(&ifc_r);
    static uint8_t buf[32768];
    memset(buf, 0, sizeof(buf));
    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    static uint8_t pAboveRun[64], pLeftRun[16];
    memset(pAboveRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    // ---- the frame-1 symbol walk (decoder read order) ----
    // 1. partition NONE at the 64x64 root (the SB root; fresh partition ctx)
    {
        const int rootCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, 0, 0, BLOCK_64X64);
        aom_write_symbol(&w, PARTITION_NONE, part_cdf[rootCtx],
                         svt_aom_partition_cdf_length(BLOCK_64X64));
    }
    // 2. skip = 0, ctx 0 (no neighbors -> above_skip + left_skip = 0)
    aom_write_symbol(&w, 0, skip_cdf[0], 2);
    ecpart_update_ctx(pAboveRun, pLeftRun, 0, 0, BLOCK_64X64);
    // 3. is_inter = 1, ctx 0 (no above/left -> getIntraInterContext returns 0)
    aom_write_symbol(&w, 1, ifc.intra_inter_cdf[0], 2);
    // 4. single ref LAST: p1, p3, p4 each at ctx 1 (equality branch, zero
    // counts); bits 0, 0, 0 = "not p1", "not LAST3/GOLDEN", "LAST"
    aom_write_symbol(&w, 0, ifc.single_ref_cdf[1][0], 2);
    aom_write_symbol(&w, 0, ifc.single_ref_cdf[1][2], 2);
    aom_write_symbol(&w, 0, ifc.single_ref_cdf[1][3], 2);
    // 5. inter mode NEARESTMV at mode_ctx 0: write_inter_mode writes
    // (mode != NEWMV)=1, (mode != GLOBALMV)=1, (mode != NEARESTMV)=0
    aom_write_symbol(&w, 1, ifc.newmv_cdf[0], 2);
    aom_write_symbol(&w, 1, ifc.zeromv_cdf[0], 2);
    aom_write_symbol(&w, 0, ifc.refmv_cdf[0], 2);
    // 6. LUMA TX_64X64 chain: fwd64 -> compact top-left 32x32 -> token
    // quantize -> token walk (luma skip ctx 0, dc sign ctx 0; the inter
    // tx-type gate is off at TX_64X64: the DCTONLY set -> no symbol)
    static int32_t lcb[4096];
    static TranLow lqc[4096], ldq[4096];
    memset(lcb, 0, sizeof(lcb));
    svtd_fwd2d64x64(lres, 64, lcb, svt_av1_fdct64_new);
    for (int r = 1; r < 32; ++r)
        memcpy(lcb + r * 32, lcb + r * 64, 32 * sizeof(*lcb));
    memset(lqc, 0, sizeof(lqc));
    memset(ldq, 0, sizeof(ldq));
    uint16_t leob = 0;
    svtd_quantize_fp_64x64_token(lcb, &t, lscan, lqc, ldq, &leob);
    svtd_write_coeffs_txb(&w, &fc, lqc, lscan, TX_64X64, leob, 0, 0, DC_PRED,
                          COMPONENT_LUMA, DCT_DCT, 100);
    // luma recon: expand the compacted dq back into the 64-wide zeroed array
    // and inv64 onto the reference-copy prediction
    static int32_t ldq64[4096];
    memset(ldq64, 0, sizeof(ldq64));
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) ldq64[r * 64 + c] = ldq[r * 32 + c];
    static uint8_t lpred[4096];
    memcpy(lpred, svtd_cs4_recon_y, sizeof(lpred));
    svtd_inv2dadd64x64(ldq64, lpred, 64, svt_av1_idct64_new);
    memcpy(recon_y, lpred, sizeof(recon_y));
    // 7. U chain then V chain (U BEFORE V), TX_32X32 each: the chroma skip
    // ctx is 7 (whole-block chroma, zero neighbor NAs -> ctx_base 0 + 7), no
    // tx-type symbol (chroma never signals one)
    uint16_t ceobs[2] = {0, 0};
    static TranLow cqc_w[2][1024];
    for (int comp = 0; comp < 2; ++comp) {
        const uint8_t* csrc = comp ? v_src : u_src;
        const uint8_t* cpred = comp ? svtd_cs4_recon_v : svtd_cs4_recon_u;
        uint8_t* crecon = comp ? recon_v : recon_u;
        static int16_t cres[1024];
        for (int i = 0; i < 1024; ++i) cres[i] = (int16_t)(csrc[i] - cpred[i]);
        static int32_t ccb[1024];
        static TranLow cqc[1024], cdq[1024];
        memset(ccb, 0, sizeof(ccb));
        memset(cqc, 0, sizeof(cqc));
        memset(cdq, 0, sizeof(cdq));
        uint16_t ceob = 0;
        svtd_fwd2d32x32(cres, 32, ccb, svt_av1_fdct32_new);
        svtd_quantize_fp_32x32(ccb, &t, uscan, cqc, cdq, &ceob);
        ceobs[comp] = ceob;
        memcpy(cqc_w[comp], cqc, sizeof(cqc));
        svtd_write_coeffs_txb(&w, &fc, cqc, uscan, TX_32X32, ceob, 7, 0, DC_PRED,
                              COMPONENT_CHROMA, DCT_DCT, 100);
        static uint8_t cpredbuf[1024];
        memcpy(cpredbuf, cpred, sizeof(cpredbuf));
        svtd_inv2dadd32x32(cdq, cpredbuf, 32, svt_av1_idct32_new);
        memcpy(crecon, cpredbuf, sizeof(cpredbuf));
    }
    aom_stop_encode(&w);
    memcpy(svtd_inter64_tile, buf, w.pos);
    svtd_inter64_tile_pos = w.pos;

    // ---- the read twin: the decoder-order mirror + CDF-equality self-check ----
    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    memset(pAboveRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    {
        const int rootCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, 0, 0, BLOCK_64X64);
        const int rpart = aom_read_symbol_(&r, part_cdf_r[rootCtx],
                                           svt_aom_partition_cdf_length(BLOCK_64X64));
        if (rpart != PARTITION_NONE) { fprintf(stderr, "inter rt partition %d\n", rpart); return 3; }
    }
    {
        const int rskip = aom_read_symbol_(&r, skip_cdf_r[0], 2);
        if (rskip != 0) { fprintf(stderr, "inter rt skip %d\n", rskip); return 3; }
    }
    {
        const int ris = aom_read_symbol_(&r, ifc_r.intra_inter_cdf[0], 2);
        if (ris != 1) { fprintf(stderr, "inter rt is_inter %d\n", ris); return 3; }
    }
    // single ref LAST: p1 bit 0, then p3 bit 0, then p4 bit 0
    {
        const int rp1 = aom_read_symbol_(&r, ifc_r.single_ref_cdf[1][0], 2);
        if (rp1 != 0) { fprintf(stderr, "inter rt p1 %d\n", rp1); return 3; }
        const int rp3 = aom_read_symbol_(&r, ifc_r.single_ref_cdf[1][2], 2);
        if (rp3 != 0) { fprintf(stderr, "inter rt p3 %d\n", rp3); return 3; }
        const int rp4 = aom_read_symbol_(&r, ifc_r.single_ref_cdf[1][3], 2);
        if (rp4 != 0) { fprintf(stderr, "inter rt p4 %d\n", rp4); return 3; }
    }
    // inter mode: read_inter_mode reads 0 as NEWMV / GLOBALMV / NEARESTMV
    {
        const int rnew = aom_read_symbol_(&r, ifc_r.newmv_cdf[0], 2);
        if (rnew != 1) { fprintf(stderr, "inter rt newmv %d\n", rnew); return 3; }
        const int rzero = aom_read_symbol_(&r, ifc_r.zeromv_cdf[0], 2);
        if (rzero != 1) { fprintf(stderr, "inter rt zeromv %d\n", rzero); return 3; }
        const int rref = aom_read_symbol_(&r, ifc_r.refmv_cdf[0], 2);
        if (rref != 0) { fprintf(stderr, "inter rt refmv %d\n", rref); return 3; }
    }
    // luma chain
    {
        TranLow rc[4096];
        memset(rc, 0, sizeof(rc));
        int rt_tx = 0;
        const int reob = svtd_read_coeffs_txb(&r, &fc_r, rc, lscan, TX_64X64, 0, 0, DC_PRED,
                                              COMPONENT_LUMA, 100, &rt_tx);
        if (reob != (int)leob) { fprintf(stderr, "inter rt leob %d\n", reob); return 3; }
        if (rt_tx != DCT_DCT) { fprintf(stderr, "inter rt ltx %d\n", rt_tx); return 3; }
        for (int i = 0; i < 4096; ++i)
            if (rc[i] != lqc[i]) { fprintf(stderr, "inter rt lcoeff %d\n", i); return 3; }
    }
    // U chain then V chain
    for (int comp = 0; comp < 2; ++comp) {
        TranLow rcc[1024];
        memset(rcc, 0, sizeof(rcc));
        const int reob = svtd_read_coeffs_txb(&r, &fc_r, rcc, uscan, TX_32X32, 7, 0, DC_PRED,
                                              COMPONENT_CHROMA, 100, NULL);
        if (reob != (int)ceobs[comp]) { fprintf(stderr, "inter rt ceob %d\n", reob); return 3; }
        for (int i = 0; i < 1024; ++i)
            if (rcc[i] != cqc_w[comp][i]) { fprintf(stderr, "inter rt ccoeff %d\n", i); return 3; }
    }
    if (memcmp(&fc, &fc_r, sizeof(Ts1FrameContext))) { fprintf(stderr, "inter cdf mismatch (ec)\n"); return 4; }
    if (memcmp(&ifc, &ifc_r, sizeof(SvtdInterCdf))) { fprintf(stderr, "inter cdf mismatch (ifc)\n"); return 4; }
    if (memcmp(part_cdf, part_cdf_r, sizeof(part_cdf))) { fprintf(stderr, "inter cdf mismatch (part)\n"); return 4; }
    if (memcmp(skip_cdf, skip_cdf_r, sizeof(skip_cdf))) { fprintf(stderr, "inter cdf mismatch (skip)\n"); return 4; }

    // ---- gate lines ----
    printf("inter64_tile %u", w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
    printf("\n");
    printf("inter64_eobs %d %d %d\n", (int)leob, (int)ceobs[0], (int)ceobs[1]);
    printf("inter64_recon_y");
    for (int i = 0; i < 4096; ++i) printf(" %u", recon_y[i]);
    printf("\n");
    printf("inter64_recon_u");
    for (int i = 0; i < 1024; ++i) printf(" %u", recon_u[i]);
    printf("\n");
    printf("inter64_recon_v");
    for (int i = 0; i < 1024; ++i) printf(" %u", recon_v[i]);
    printf("\n");
    return 0;
}

// ---- M1-a4c: the 2x2-of-32x32 forced-inter emission walk --------------------
// Independent second implementation of the a4c frame 1 (docs/m1_a4c_design_
// 2026-12-17.md sec 0-3): the CS4 S=16 (c16) fixture and captured frame-0
// recon (svtd_cs4_recon16_y/u/v, the ecs416 keyframe) are the reference;
// frame 1 is a 2x2 grid of 32x32 leaves at luma origins (0,0),(32,0),(0,32),
// (32,32) in decode_partition Z-order TL,TR,BL,BR. Root partition = SPLIT at
// the 64x64 node (ctx 12; 10 symbols); each leaf partition = NONE at
// BLOCK_32X32 with context 8 for all four leaves (design sec 1.2: the
// extent-filled partition updates make the bit at the leaf's own bsl 0).
// Per leaf: [skip 0 ctx 0][is_inter 1 ctx 0][single ref LAST: p1/p3/p4 bits
// 0,0,0 at ctx 1 (TL) or 2 (TR/BL/BR)][inter mode NEARESTMV at mode_ctx
// 0/51/51/85: newmv=1, zeromv=1, refmv=0]. Residual = source - frame-0 recon
// (MV=0 EIGHTTAP_REGULAR identity copy); luma TX_32X32 DCT_DCT with the
// inter tx-type symbol (eset 3, square 3, AOM_CDF2(748), symbol 1); U then V
// TX_16X16 DCT_DCT, no tx-type symbol. Per-plane NA arrays supply the
// coefficient contexts (luma txb_skip_ctx 0, dc_sign_ctx from NA; chroma
// txb_skip_ctx = ((left != 0) + (top != 0)) + 7, dc_sign_ctx from NA).
// Gate lines: inter2x2_tile, inter2x2_eobs (luma,U,V per raster leaf, 12
// values), inter2x2_recon_y/u/v. Run AFTER the CS4 S=16 drive (its captured
// c16 recon is the reference) and BEFORE svtd_a4c_drive (which packs the tile
// into frame_obu_v3_inter_g32 / tu_inter64_g32).
static void svtd_a4c_ref_ctx(const int leafRef[2][2], int by, int bx, int* p1, int* p3, int* p4) {
    // Ref counts over above/left LAST leaves (single-ref LAST only in this
    // walk). P1: fwd_count == bwd_count ? 1 : (fwd < bwd ? 0 : 2); all-LAST:
    // fwd = cnt, bwd = 0 -> ctx 1 at cnt 0, 2 at cnt >= 1. P3:
    // (LAST+LAST2)==(LAST3+GOLDEN) ? 1 : ...; P4: (LAST==LAST2) ? 1 : ... -
    // the same zero/positive split.
    const int cnt = (by > 0 && leafRef[by - 1][bx] == LAST_FRAME) +
                    (bx > 0 && leafRef[by][bx - 1] == LAST_FRAME);
    *p1 = (cnt == 0) ? 1 : 2;
    *p3 = (cnt == 0) ? 1 : 2;
    *p4 = (cnt == 0) ? 1 : 2;
}

static int svtd_a4c_mode_ctx(const int leafRef[2][2], int by, int bx) {
    // Hand-rolled re-derivation of the light mode context for the 2x2 all-
    // LAST walk (design sec 1.2; adaptive_mv_pred.c:1128-1327 rules): one
    // candidate each for row -1 / col -1 (32x32 leaves are 8 mi wide/tall);
    // the top-right cell (by-1, bx+1) exists only at by>0 && bx+1<2 and has
    // has_top_right == 1 there (mask_row 8, mask_col 0 -> !((8&8)&&(0&8)));
    // for BR the mask (8,8) closes it. The top-left cell (1,1) only adds to
    // row_match AFTER nearest_match is computed. Every neighbor is
    // NEARESTMV (newmv_count 0).
    int row_match = (by > 0 && leafRef[by - 1][bx] == LAST_FRAME) ? 1 : 0;
    int col_match = (bx > 0 && leafRef[by][bx - 1] == LAST_FRAME) ? 1 : 0;
    if (by > 0 && bx + 1 < 2 && leafRef[by - 1][bx + 1] == LAST_FRAME) ++row_match;
    const int nearest = (row_match > 0) + (col_match > 0);
    const int ref_match = (row_match > 0) + (col_match > 0);
    const int newmv = 0;
    int ctx = 0;
    if (nearest == 0) {
        if (ref_match >= 1) ctx |= 1;
        if (ref_match == 1) ctx |= (1 << 4);
        else if (ref_match >= 2) ctx |= (2 << 4);
    } else if (nearest == 1) {
        ctx |= (newmv > 0) ? 2 : 3;
        if (ref_match == 1) ctx |= (3 << 4);
        else if (ref_match >= 2) ctx |= (4 << 4);
    } else {
        ctx |= (newmv >= 1) ? 4 : 5;
        ctx |= (5 << 4);
    }
    return ctx;
}

// The design sec 1.2 expected table, asserted leaf-by-leaf in the drive: an
// independent expectation, never the derivation's input.
static int svtd_a4c_expect(int by, int bx, int modeCtx, int p1, int p3, int p4) {
    static const int mctxT[2][2] = {{0, 51}, {51, 85}};
    static const int rctxT[2][2] = {{1, 2}, {2, 2}};
    if (modeCtx != mctxT[by][bx] || p1 != rctxT[by][bx] || p3 != rctxT[by][bx] ||
        p4 != rctxT[by][bx]) {
        fprintf(stderr, "a4c ctx mismatch leaf(%d,%d): derived mode_ctx=%d p1/p3/p4=%d/%d/%d want %d/%d\n",
                by, bx, modeCtx, p1, p3, p4, mctxT[by][bx], rctxT[by][bx]);
        return 1;
    }
    return 0;
}

static int svtd_inter2x2_drive(void) {
    static uint8_t y_src[4096], u_src[1024], v_src[1024];
    for (int i = 0; i < 64; ++i)
        for (int j = 0; j < 64; ++j) y_src[i * 64 + j] = (uint8_t)((i < 32) ? (i + j + 1) : 0);
    for (int i = 0; i < 32; ++i)
        for (int j = 0; j < 32; ++j) {
            const uint8_t u = (uint8_t)((i < 16) ? 2 * (i + j + 2) : 0);
            u_src[i * 32 + j] = u;
            v_src[i * 32 + j] = (uint8_t)(255 - u);
        }
    static uint8_t recon_y[4096], recon_u[1024], recon_v[1024];
    memset(recon_y, 0, sizeof(recon_y));
    memset(recon_u, 0, sizeof(recon_u));
    memset(recon_v, 0, sizeof(recon_v));
    int16_t lscan[1024], uscan[1024];
    svtd_default_scan_32x32(lscan);
    svtd_default_scan_16x16(uscan);
    SvtdQuantTables t;
    svtd_build_quantizer_luma(100, &t);
    Ts1FrameContext fc, fc_r;
    ts1_init(&fc, 100);
    ts1_init(&fc_r, 100);
    static AomCdfProb part_cdf[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    static AomCdfProb skip_cdf[SKIP_CONTEXTS][CDF_SIZE(2)];
    static AomCdfProb part_cdf_r[PARTITION_CONTEXTS][CDF_SIZE(EXT_PARTITION_TYPES)];
    static AomCdfProb skip_cdf_r[SKIP_CONTEXTS][CDF_SIZE(2)];
    memcpy(part_cdf, default_partition_cdf, sizeof(part_cdf));
    memcpy(skip_cdf, default_skip_cdfs, sizeof(skip_cdf));
    memcpy(part_cdf_r, default_partition_cdf, sizeof(part_cdf_r));
    memcpy(skip_cdf_r, default_skip_cdfs, sizeof(skip_cdf_r));
    static SvtdInterCdf ifc, ifc_r;
    svtd_inter_cdf_init(&ifc);
    svtd_inter_cdf_init(&ifc_r);
    static uint8_t buf[32768];
    memset(buf, 0, sizeof(buf));
    AomWriter w;
    w.ec.buf = buf;
    svt_od_ec_enc_reset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    static uint8_t pAboveRun[64], pLeftRun[16];
    memset(pAboveRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    static const int8_t signs[3] = {0, -1, 1};
    static int leobs[4], ueobs[4], veobs[4];
    static TranLow lcoeffs[4][1024], ucoeffs[4][256], vcoeffs[4][256];
    static uint8_t na_l_above[16], na_l_left[16];
    static uint8_t na_u_above[8], na_u_left[8], na_v_above[8], na_v_left[8];
    static uint8_t na_l_above_r[16], na_l_left_r[16];
    static uint8_t na_u_above_r[8], na_u_left_r[8], na_v_above_r[8], na_v_left_r[8];
    memset(na_l_above, (int)INVALID_NEIGHBOR_DATA, 16);
    memset(na_l_left, (int)INVALID_NEIGHBOR_DATA, 16);
    memset(na_u_above, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_u_left, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_v_above, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_v_left, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_l_above_r, (int)INVALID_NEIGHBOR_DATA, 16);
    memset(na_l_left_r, (int)INVALID_NEIGHBOR_DATA, 16);
    memset(na_u_above_r, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_u_left_r, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_v_above_r, (int)INVALID_NEIGHBOR_DATA, 8);
    memset(na_v_left_r, (int)INVALID_NEIGHBOR_DATA, 8);
    static int zord[4];
    int zn = 0;
    svtd_zorder(2, 0, 0, 2, zord, &zn);
    int zpos[4];
    for (int i = 0; i < zn; ++i) zpos[zord[i]] = i;
    (void)zpos;
    int leafRef[2][2] = {{0, 0}, {0, 0}};

    // ---- root partition: SPLIT at the 64x64 node (ctx 12, 10 symbols) ----
    {
        const int rootCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, 0, 0, BLOCK_64X64);
        if (rootCtx != 12) { fprintf(stderr, "a4c root ctx %d\n", rootCtx); return 5; }
        aom_write_symbol(&w, PARTITION_SPLIT, part_cdf[rootCtx],
                         svt_aom_partition_cdf_length(BLOCK_64X64));
    }
    for (int zi = 0; zi < zn; ++zi) {
        const int bidx = zord[zi];
        const int by = bidx / 2, bx = bidx % 2;
        const int px = bx * 32, py = by * 32;
        const int mi_row = py / 4, mi_col = px / 4;
        const int uv_x = ((px >> 3) << 3) >> 1, uv_y = ((py >> 3) << 3) >> 1;
        const int uvmi_col = uv_x / 4, uvmi_row = uv_y / 4;
        // leaf partition NONE at BLOCK_32X32: ctx 8 for every leaf (design sec 1.2)
        const int leafCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, mi_row, mi_col, BLOCK_32X32);
        if (leafCtx != 8) { fprintf(stderr, "a4c leaf ctx %d at (%d,%d)\n", leafCtx, by, bx); return 5; }
        aom_write_symbol(&w, PARTITION_NONE, part_cdf[leafCtx],
                         svt_aom_partition_cdf_length(BLOCK_32X32));
        // skip = 0, ctx 0
        aom_write_symbol(&w, 0, skip_cdf[0], 2);
        ecpart_update_ctx(pAboveRun, pLeftRun, mi_row, mi_col, BLOCK_32X32);
        // leaf contexts: hand-rolled derivation, asserted equal to the table
        int p1, p3, p4;
        svtd_a4c_ref_ctx(leafRef, by, bx, &p1, &p3, &p4);
        const int mctx = svtd_a4c_mode_ctx(leafRef, by, bx);
        if (svtd_a4c_expect(by, bx, mctx, p1, p3, p4)) return 1;
        // is_inter = 1, ctx 0 (no above/left -> 0; TR/BL/BR edges are inter -> 0)
        aom_write_symbol(&w, 1, ifc.intra_inter_cdf[0], 2);
        // single ref LAST: bit0 (BWD family)=0, bit2 (LAST3/GOLDEN)=0, bit3 (not LAST)=0
        aom_write_symbol(&w, 0, ifc.single_ref_cdf[p1][0], 2);
        aom_write_symbol(&w, 0, ifc.single_ref_cdf[p3][2], 2);
        aom_write_symbol(&w, 0, ifc.single_ref_cdf[p4][3], 2);
        // inter mode NEARESTMV: newmv=1, zeromv=1, refmv=0 on the derived rows
        aom_write_symbol(&w, 1, ifc.newmv_cdf[mctx & 7], 2);
        aom_write_symbol(&w, 1, ifc.zeromv_cdf[(mctx >> 3) & 1], 2);
        aom_write_symbol(&w, 0, ifc.refmv_cdf[(mctx >> 4) & 15], 2);
        leafRef[by][bx] = LAST_FRAME;

        // ---- luma TX_32X32: residual = source - frame-0 c16 recon ----
        static int16_t lres[1024];
        static int32_t lcb[1024];
        static TranLow lqc[1024], ldq[1024];
        for (int i = 0; i < 32; ++i)
            for (int j = 0; j < 32; ++j)
                lres[i * 32 + j] =
                    (int16_t)(y_src[(py + i) * 64 + px + j] - svtd_cs4_recon16_y[(py + i) * 64 + px + j]);
        memset(lcb, 0, sizeof(lcb));
        memset(lqc, 0, sizeof(lqc));
        memset(ldq, 0, sizeof(ldq));
        uint16_t leob = 0;
        svtd_fwd2d32x32(lres, 32, lcb, svt_av1_fdct32_new);
        svtd_quantize_fp_32x32(lcb, &t, lscan, lqc, ldq, &leob);
        leobs[bidx] = leob;
        memcpy(lcoeffs[bidx], lqc, sizeof(TranLow) * 1024);
        {
            int16_t dc_sign = 0;
            int32_t top = 0, leftacc = 0;
            for (int k = 0; k < 8; ++k) {
                const uint8_t v = na_l_above[mi_col + k];
                if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                    dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                    top |= v;
                }
            }
            for (int k = 0; k < 8; ++k) {
                const uint8_t v = na_l_left[mi_row + k];
                if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                    dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                    leftacc |= v;
                }
            }
            const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
            // luma whole-block TU -> txb_skip_ctx 0; inter tx-type symbol emitted
            svtd_write_coeffs_txb_ex(&w, &fc, lqc, lscan, TX_32X32, leob, 0, dc_sign_ctx,
                                     DC_PRED, COMPONENT_LUMA, DCT_DCT, 100, 1);
            int32_t cul = 0;
            for (int q = 0; q < leob; ++q) cul += abs((int)lqc[lscan[q]]);
            cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
            if (leob > 0) {
                if (lqc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                else if (lqc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
            }
            for (int k = 0; k < 8; ++k) na_l_above[mi_col + k] = (uint8_t)cul;
            for (int k = 0; k < 8; ++k) na_l_left[mi_row + k] = (uint8_t)cul;
            (void)top;
            (void)leftacc;
        }
        // luma recon: inv32 onto the reference copy at the leaf origin
        {
            static uint8_t lpred[1024];
            for (int i = 0; i < 32; ++i)
                memcpy(lpred + i * 32, svtd_cs4_recon16_y + (py + i) * 64 + px, 32);
            svtd_inv2dadd32x32(ldq, lpred, 32, svt_av1_idct32_new);
            for (int i = 0; i < 32; ++i)
                memcpy(recon_y + (py + i) * 64 + px, lpred + i * 32, 32);
        }
        // ---- U chain then V chain, TX_16X16 DCT_DCT (U BEFORE V) ----
        for (int comp = 0; comp < 2; ++comp) {
            const uint8_t* csrc = comp ? v_src : u_src;
            const uint8_t* cpred = comp ? svtd_cs4_recon16_v : svtd_cs4_recon16_u;
            uint8_t* crecon = comp ? recon_v : recon_u;
            uint8_t* naA = comp ? na_v_above : na_u_above;
            uint8_t* naL = comp ? na_v_left : na_u_left;
            TranLow* ccoeffs = comp ? vcoeffs[bidx] : ucoeffs[bidx];
            int16_t cres[256];
            int32_t ccb[256];
            TranLow cqc[256], cdq[256];
            for (int i = 0; i < 16; ++i)
                for (int j = 0; j < 16; ++j)
                    cres[i * 16 + j] =
                        (int16_t)(csrc[(uv_y + i) * 32 + uv_x + j] - cpred[(uv_y + i) * 32 + uv_x + j]);
            memset(ccb, 0, sizeof(ccb));
            memset(cqc, 0, sizeof(cqc));
            memset(cdq, 0, sizeof(cdq));
            uint16_t ceobv = 0;
            svtd_fwd2d16x16_t(cres, 16, ccb, svt_av1_fdct16_new, svt_av1_fdct16_new);
            svtd_quantize_fp_16x16(ccb, &t, uscan, cqc, cdq, &ceobv);
            if (comp) veobs[bidx] = ceobv; else ueobs[bidx] = ceobv;
            memcpy(ccoeffs, cqc, sizeof(TranLow) * 256);
            int16_t dc_sign = 0;
            int32_t top = 0, leftacc = 0;
            for (int k = 0; k < 4; ++k) {
                const uint8_t v = naA[uvmi_col + k];
                if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                    dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                    top |= v;
                }
            }
            for (int k = 0; k < 4; ++k) {
                const uint8_t v = naL[uvmi_row + k];
                if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                    dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                    leftacc |= v;
                }
            }
            const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
            const int txb_skip_ctx = ((leftacc != 0) + (top != 0)) + 7;
            // chroma: no tx-type symbol (is_inter=1 vs 0 byte-identical)
            svtd_write_coeffs_txb_ex(&w, &fc, cqc, uscan, TX_16X16, ceobv, txb_skip_ctx,
                                     dc_sign_ctx, DC_PRED, COMPONENT_CHROMA, DCT_DCT, 100, 1);
            int32_t cul = 0;
            for (int q = 0; q < ceobv; ++q) cul += abs((int)cqc[uscan[q]]);
            cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
            if (ceobv > 0) {
                if (cqc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                else if (cqc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
            }
            for (int k = 0; k < 4; ++k) naA[uvmi_col + k] = (uint8_t)cul;
            for (int k = 0; k < 4; ++k) naL[uvmi_row + k] = (uint8_t)cul;
            uint8_t cpredbuf[256];
            for (int i = 0; i < 16; ++i)
                memcpy(cpredbuf + i * 16, cpred + (uv_y + i) * 32 + uv_x, 16);
            svtd_inv2dadd16x16_t(cdq, cpredbuf, 16, svt_av1_idct16_new, svt_av1_idct16_new);
            for (int i = 0; i < 16; ++i)
                memcpy(crecon + (uv_y + i) * 32 + uv_x, cpredbuf + i * 16, 16);
        }
    }
    aom_stop_encode(&w);
    memcpy(svtd_inter2x2_tile, buf, w.pos);
    svtd_inter2x2_tile_pos = w.pos;

    // ---- the read twin: full decoder-order mirror + CDF-equality self-check ----
    aom_reader r;
    if (aom_reader_init(&r, buf, w.pos)) return 2;
    r.allow_update_cdf = 1;
    memset(pAboveRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pAboveRun));
    memset(pLeftRun, (int)INVALID_NEIGHBOR_DATA, sizeof(pLeftRun));
    {
        const int rootCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, 0, 0, BLOCK_64X64);
        if (rootCtx != 12) { fprintf(stderr, "a4c rt root ctx %d\n", rootCtx); return 5; }
        const int rpart = aom_read_symbol_(&r, part_cdf_r[rootCtx],
                                           svt_aom_partition_cdf_length(BLOCK_64X64));
        if (rpart != PARTITION_SPLIT) { fprintf(stderr, "a4c rt root part %d\n", rpart); return 3; }
    }
    int leafRefR[2][2] = {{0, 0}, {0, 0}};
    for (int zi = 0; zi < zn; ++zi) {
        const int bidx = zord[zi];
        const int by = bidx / 2, bx = bidx % 2;
        const int px = bx * 32, py = by * 32;
        const int mi_row = py / 4, mi_col = px / 4;
        const int uv_x = ((px >> 3) << 3) >> 1, uv_y = ((py >> 3) << 3) >> 1;
        const int uvmi_col = uv_x / 4, uvmi_row = uv_y / 4;
        const int leafCtx = ecpart_derive_ctx(pAboveRun, pLeftRun, mi_row, mi_col, BLOCK_32X32);
        if (leafCtx != 8) { fprintf(stderr, "a4c rt leaf ctx %d\n", leafCtx); return 5; }
        const int rpart = aom_read_symbol_(&r, part_cdf_r[leafCtx],
                                           svt_aom_partition_cdf_length(BLOCK_32X32));
        if (rpart != PARTITION_NONE) { fprintf(stderr, "a4c rt leaf part %d\n", rpart); return 3; }
        const int rskip = aom_read_symbol_(&r, skip_cdf_r[0], 2);
        if (rskip != 0) { fprintf(stderr, "a4c rt skip %d\n", rskip); return 3; }
        ecpart_update_ctx(pAboveRun, pLeftRun, mi_row, mi_col, BLOCK_32X32);
        // contexts from the DECODED neighbor state (leafRefR), asserted
        // equal to the design table
        int p1, p3, p4;
        svtd_a4c_ref_ctx(leafRefR, by, bx, &p1, &p3, &p4);
        const int mctx = svtd_a4c_mode_ctx(leafRefR, by, bx);
        if (svtd_a4c_expect(by, bx, mctx, p1, p3, p4)) return 1;
        {
            const int ris = aom_read_symbol_(&r, ifc_r.intra_inter_cdf[0], 2);
            if (ris != 1) { fprintf(stderr, "a4c rt is_inter %d\n", ris); return 3; }
        }
        // single ref LAST: p1 bit 0, p3 bit 0, p4 bit 0 -> infer LAST
        {
            const int b0 = aom_read_symbol_(&r, ifc_r.single_ref_cdf[p1][0], 2);
            if (b0 != 0) { fprintf(stderr, "a4c rt p1 %d\n", b0); return 3; }
            const int b2 = aom_read_symbol_(&r, ifc_r.single_ref_cdf[p3][2], 2);
            if (b2 != 0) { fprintf(stderr, "a4c rt p3 %d\n", b2); return 3; }
            const int b3 = aom_read_symbol_(&r, ifc_r.single_ref_cdf[p4][3], 2);
            if (b3 != 0) { fprintf(stderr, "a4c rt p4 %d\n", b3); return 3; }
            leafRefR[by][bx] = LAST_FRAME;
        }
        // inter mode: read newmv/zeromv/refmv = 1/1/0 -> NEARESTMV
        {
            const int rnew = aom_read_symbol_(&r, ifc_r.newmv_cdf[mctx & 7], 2);
            if (rnew != 1) { fprintf(stderr, "a4c rt newmv %d\n", rnew); return 3; }
            const int rzero = aom_read_symbol_(&r, ifc_r.zeromv_cdf[(mctx >> 3) & 1], 2);
            if (rzero != 1) { fprintf(stderr, "a4c rt zeromv %d\n", rzero); return 3; }
            const int rref = aom_read_symbol_(&r, ifc_r.refmv_cdf[(mctx >> 4) & 15], 2);
            if (rref != 0) { fprintf(stderr, "a4c rt refmv %d\n", rref); return 3; }
        }
        // ---- luma chain from the decoded NA state ----
        {
            int16_t dc_sign = 0;
            int32_t top = 0, leftacc = 0;
            for (int k = 0; k < 8; ++k) {
                const uint8_t v = na_l_above_r[mi_col + k];
                if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                    dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                    top |= v;
                }
            }
            for (int k = 0; k < 8; ++k) {
                const uint8_t v = na_l_left_r[mi_row + k];
                if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                    dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                    leftacc |= v;
                }
            }
            const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
            TranLow rc[1024];
            memset(rc, 0, sizeof(rc));
            int lrt_tx = 0;
            const int reob = svtd_read_coeffs_txb_ex(&r, &fc_r, rc, lscan, TX_32X32, 0, dc_sign_ctx,
                                                     DC_PRED, COMPONENT_LUMA, 100, &lrt_tx, 1);
            if (lrt_tx != DCT_DCT) { fprintf(stderr, "a4c rt ltx %d\n", lrt_tx); return 3; }
            if (reob != leobs[bidx]) { fprintf(stderr, "a4c rt leob %d at %d\n", reob, bidx); return 3; }
            for (int i = 0; i < 1024; ++i) {
                if (rc[i] != lcoeffs[bidx][i]) { fprintf(stderr, "a4c rt lcoeff %d at %d\n", i, bidx); return 3; }
            }
            int32_t cul = 0;
            for (int q = 0; q < reob; ++q) cul += abs((int)rc[lscan[q]]);
            cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
            if (reob > 0) {
                if (rc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                else if (rc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
            }
            for (int k = 0; k < 8; ++k) na_l_above_r[mi_col + k] = (uint8_t)cul;
            for (int k = 0; k < 8; ++k) na_l_left_r[mi_row + k] = (uint8_t)cul;
            (void)top;
            (void)leftacc;
        }
        // ---- U chain then V chain from the decoded NA state ----
        for (int comp = 0; comp < 2; ++comp) {
            uint8_t* aA = comp ? na_v_above_r : na_u_above_r;
            uint8_t* aL = comp ? na_v_left_r : na_u_left_r;
            const TranLow* wantc = comp ? vcoeffs[bidx] : ucoeffs[bidx];
            const int wanteob = comp ? veobs[bidx] : ueobs[bidx];
            int16_t dc_sign = 0;
            int32_t top = 0, leftacc = 0;
            for (int k = 0; k < 4; ++k) {
                const uint8_t v = aA[uvmi_col + k];
                if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                    dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                    top |= v;
                }
            }
            for (int k = 0; k < 4; ++k) {
                const uint8_t v = aL[uvmi_row + k];
                if (v != (uint8_t)INVALID_NEIGHBOR_DATA) {
                    dc_sign += signs[v >> COEFF_CONTEXT_BITS];
                    leftacc |= v;
                }
            }
            const int dc_sign_ctx = dc_sign > 0 ? 2 : dc_sign < 0 ? 1 : 0;
            const int txb_skip_ctx = ((leftacc != 0) + (top != 0)) + 7;
            TranLow rc[256];
            memset(rc, 0, sizeof(rc));
            const int reob = svtd_read_coeffs_txb_ex(&r, &fc_r, rc, uscan, TX_16X16, txb_skip_ctx,
                                                     dc_sign_ctx, DC_PRED, COMPONENT_CHROMA, 100,
                                                     NULL, 1);
            if (reob != wanteob) { fprintf(stderr, "a4c rt ceob %d at %d\n", reob, bidx); return 3; }
            for (int i = 0; i < 256; ++i) {
                if (rc[i] != wantc[i]) { fprintf(stderr, "a4c rt ccoeff %d at %d\n", i, bidx); return 3; }
            }
            int32_t cul = 0;
            for (int q = 0; q < reob; ++q) cul += abs((int)rc[uscan[q]]);
            cul = AOMMIN(cul, COEFF_CONTEXT_MASK);
            if (reob > 0) {
                if (rc[0] < 0) cul |= 1 << COEFF_CONTEXT_BITS;
                else if (rc[0] > 0) cul += 2 << COEFF_CONTEXT_BITS;
            }
            for (int k = 0; k < 4; ++k) aA[uvmi_col + k] = (uint8_t)cul;
            for (int k = 0; k < 4; ++k) aL[uvmi_row + k] = (uint8_t)cul;
        }
    }
    if (memcmp(&fc, &fc_r, sizeof(Ts1FrameContext))) { fprintf(stderr, "a4c cdf mismatch (ec)\n"); return 4; }
    if (memcmp(&ifc, &ifc_r, sizeof(SvtdInterCdf))) { fprintf(stderr, "a4c cdf mismatch (ifc)\n"); return 4; }
    if (memcmp(part_cdf, part_cdf_r, sizeof(part_cdf))) { fprintf(stderr, "a4c cdf mismatch (part)\n"); return 4; }
    if (memcmp(skip_cdf, skip_cdf_r, sizeof(skip_cdf))) { fprintf(stderr, "a4c cdf mismatch (skip)\n"); return 4; }

    // ---- gate lines ----
    printf("inter2x2_tile %u", w.pos);
    for (uint32_t i = 0; i < w.pos; ++i) printf(" %02x", buf[i]);
    printf("\n");
    printf("inter2x2_eobs");
    for (int b = 0; b < 4; ++b) printf(" %d %d %d", leobs[b], ueobs[b], veobs[b]);
    printf("\n");
    printf("inter2x2_recon_y");
    for (int i = 0; i < 4096; ++i) printf(" %u", recon_y[i]);
    printf("\n");
    printf("inter2x2_recon_u");
    for (int i = 0; i < 1024; ++i) printf(" %u", recon_u[i]);
    printf("\n");
    printf("inter2x2_recon_v");
    for (int i = 0; i < 1024; ++i) printf(" %u", recon_v[i]);
    printf("\n");
    return 0;
}

// M1-a4c: the 2-frame TU assembly over the ecs416 keyframe tile (CS4 S=16) and
// the 2x2 32x32 inter tile. Same assembly as svtd_a4a_drive (TD + SPS_multi +
// key OBU(v3) + TD + inter OBU(88-bit header)); Gate lines:
// frame_obu_v3_inter_g32 (0x32 + uleb(11+tile) + 11-byte header + tile) and
// tu_inter64_g32.
// (svtd_bsf3_frame_obu_v3_inter is defined in the a4a header section below;
// the a4c drive is emitted before it so the gate lines append in the design's
// order: inter2x2_* then frame_obu_v3_inter_g32 / tu_inter64_g32.)
static uint32_t svtd_bsf3_frame_obu_v3_inter(uint8_t* dst, const uint8_t* tile_data,
                                             uint32_t tile_size);
static int svtd_a4c_drive(void) {
    static uint8_t sps_multi[64];
    static uint8_t key_obu[512];
    static uint8_t inter_obu[512];
    static uint8_t tu_buf[2048];
    memset(sps_multi, 0, sizeof(sps_multi));
    memset(key_obu, 0, sizeof(key_obu));
    memset(inter_obu, 0, sizeof(inter_obu));
    memset(tu_buf, 0, sizeof(tu_buf));
    if (svtd_cs4_tile_pos[2] == 0 || svtd_inter2x2_tile_pos == 0) {
        fprintf(stderr, "A4C drive: missing CS4 c16 or inter2x2 tile (run order)\n");
        return 1;
    }
    const uint32_t sps_size = svtd_bsf3_encode_sps_v3_multi(sps_multi);
    const uint8_t* key_tile = svtd_cs4_tile[2];
    const uint32_t key_tile_size = svtd_cs4_tile_pos[2];
    const uint8_t* inter_tile = svtd_inter2x2_tile;
    const uint32_t inter_tile_size = svtd_inter2x2_tile_pos;

    const uint32_t inter_size = svtd_bsf3_frame_obu_v3_inter(inter_obu, inter_tile, inter_tile_size);
    printf("frame_obu_v3_inter_g32 %u", inter_size);
    for (uint32_t i = 0; i < inter_size; ++i) printf(" %02x", inter_obu[i]);
    printf("\n");

    const uint32_t key_size = svtd_bsf3_frame_obu_v3(key_obu, key_tile, key_tile_size);
    uint32_t offset = 0;
    svt_aom_encode_td_av1(tu_buf + offset);
    offset += 2;
    memcpy(tu_buf + offset, sps_multi, sps_size);
    offset += sps_size;
    memcpy(tu_buf + offset, key_obu, key_size);
    offset += key_size;
    svt_aom_encode_td_av1(tu_buf + offset);
    offset += 2;
    memcpy(tu_buf + offset, inter_obu, inter_size);
    offset += inter_size;
    printf("tu_inter64_g32 %u", offset);
    for (uint32_t i = 0; i < offset; ++i) printf(" %02x", tu_buf[i]);
    printf("\n");
    return 0;
}

// ---- M1-a4a: inter frame header + multi-frame SPS + 2-frame TU assembly ----
// The independent transcription of the 2-frame stream (docs/m1_a4_design_
// 2026-12-17.md section 2): TD + SPS(multi) + OBU_FRAME(key) + TD +
// OBU_FRAME(inter), 64x64 4:2:0 q100, one tile, two shown frames.
//
// The forced-inter frame config (section 0): ref LAST only, single reference,
// reference_mode = SINGLE_REFERENCE, skip_mode_allowed 0, enable_order_hint
// 0, is_motion_mode_switchable 0, interpolation_filter = EIGHTTAP_REGULAR,
// error_resilient_mode 0, primary_ref_frame = PRIMARY_REF_NONE (7),
// refresh_frame_context = DISABLED, refresh_frame_flags = 0x01,
// ref_frame_idx[0..6] = 0, tx_mode = TX_MODE_LARGEST, reduced_tx_set 1,
// allow_high_precision_mv 0, segmentation/delta_q/loop filter/CDEF/
// restoration off, 8-bit 4:2:0, max_frame 64x64, sb 64, one tile.
//
// The walk below is written bit-by-bit from the DECODER read order (aom
// decodeframe.c:4569-5230, the authority for the emission order); the SVT
// writer (entropy_coding.c:3294-3637) writes the same fields in the same
// order with the same values. No SVT extract is involved, so this is a
// second implementation independent of the l7 port. Bit count: 88 = 11
// bytes exactly, no byte_alignment padding.
static void svtd_bsf3_frame_header_inter(AomWriteBitBuffer* wb) {
    // decodeframe.c:4599 show_existing_frame = 0
    svt_aom_wb_write_bit(wb, 0);
    // :4673 frame_type = INTER_FRAME (1), 2 bits
    svt_aom_wb_write_literal(wb, 1, 2);
    // :4686 show_frame = 1 -> no showable_frame bit (:4700-4707)
    svt_aom_wb_write_bit(wb, 1);
    // :4709-4713 error_resilient_mode (skipped only for KEY_FRAME && show_frame)
    svt_aom_wb_write_bit(wb, 0);
    // :4722 disable_cdf_update
    svt_aom_wb_write_bit(wb, 0);
    // :4723-4728 force_screen_content_tools == 2 -> bit written = 0
    svt_aom_wb_write_bit(wb, 0);
    // :4730-4738 allow_screen_content_tools == 0 -> force_integer_mv = 0, no bit
    // :4745 frame_id_numbers_present_flag == 0 -> no current_frame_id bits
    // :4787 frame_size_override_flag: 64x64 == max 64x64 -> 0
    svt_aom_wb_write_bit(wb, 0);
    // :4789-4790 order_hint_bits_minus_1 + 1 == 0 bits (enable_order_hint == 0)
    // :4795-4797 primary_ref_frame = PRIMARY_REF_NONE (7), 3 bits
    svt_aom_wb_write_literal(wb, 7, 3);
    // :4850-4851 refresh_frame_flags (INTER branch), 8 bits = 0x01
    svt_aom_wb_write_literal(wb, 0x01, 8);
    // :4855-4858 error_resilient 0 -> no ref order hint map
    // :4948-4951 frame_refs_short_signaling: enable_order_hint 0 -> no bit
    // :4978-4995 ref_frame_idx[0..6] (LAST..ALTREF), 3 bits each = 0
    for (int ref_frame = 0; ref_frame < 7; ++ref_frame) {
        svt_aom_wb_write_literal(wb, 0, 3);
    }
    // :5019-5024 error_resilient 0 and frame_size_override 0 -> setup_frame_size:
    //   frame_size_override 0 -> max dims 64x64, no literals
    //   setup_superres (:1936): enable_superres 0 -> no bit
    //   setup_render_size (:1924): render_and_frame_size_different 0 -> 1 bit
    svt_aom_wb_write_bit(wb, 0);
    // :5026-5030 force_integer_mv 0 -> allow_high_precision_mv = 0
    svt_aom_wb_write_bit(wb, 0);
    // :5031 read_frame_interp_filter (:1909-1912): not SWITCHABLE bit 0, then
    //   LOG_SWITCHABLE_FILTERS = 2 bits = EIGHTTAP_REGULAR (0)
    svt_aom_wb_write_bit(wb, 0);
    svt_aom_wb_write_literal(wb, 0, 2);
    // :5032 switchable_motion_mode = is_motion_mode_switchable = 0
    svt_aom_wb_write_bit(wb, 0);
    // :5045-5048 frame_might_allow_ref_frame_mvs: enable_order_hint 0 -> no bit
    // :5072-5077 might_bwd_adapt = !reduced && !disable_cdf_update = 1 ->
    //   refresh_frame_context bit 1 = DISABLED
    svt_aom_wb_write_bit(wb, 1);
    // :5114 read_tile_info -> :2156 uniform_tile_spacing_flag = 1; one 64x64 SB:
    //   min/max log2 tile cols = rows = 0 -> no terminator bits; tile count 1
    //   (:2237) -> no context_update_tile_id / tile_size_bytes bits
    svt_aom_wb_write_bit(wb, 1);
    // :5121 setup_quantization (:1818-1854): base_q_idx 100 (8 bits);
    //   read_delta_q (:1814-1815): y_dc = 0 (1 bit); separate_uv_delta_q 0 ->
    //   no diff bit; u_dc = 0 (1 bit); u_ac = 0 (1 bit); v copied;
    //   using_qmatrix = 0 (1 bit)
    svt_aom_wb_write_literal(wb, 100, 8);
    svt_aom_wb_write_bit(wb, 0);
    svt_aom_wb_write_bit(wb, 0);
    svt_aom_wb_write_bit(wb, 0);
    svt_aom_wb_write_bit(wb, 0);
    // :5142 setup_segmentation (:1481): segmentation_enabled = 0 (1 bit)
    svt_aom_wb_write_bit(wb, 0);
    // :5144-5160 delta_q: base_q_idx > 0 -> delta_q_present bit 0
    svt_aom_wb_write_bit(wb, 0);
    // :5172-5176 coded_lossless 0 (base_q 100, zero deltas) -> loop filter live
    // :5189 setup_loopfilter (:1766-1780): level[0] 6 bits 0, level[1] 6 bits 0,
    //   levels 0 -> no U/V levels, sharpness 3 bits 0, mode_ref_delta_enabled
    //   1 bit 0
    svt_aom_wb_write_literal(wb, 0, 6);
    svt_aom_wb_write_literal(wb, 0, 6);
    svt_aom_wb_write_literal(wb, 0, 3);
    svt_aom_wb_write_bit(wb, 0);
    // :5191-5196 cdef / restoration: seq cdef_level 0 / enable_restoration 0
    //   -> no bits
    // :5198 read_tx_mode (:139-143) coded_lossless 0 -> bit 0 = TX_MODE_LARGEST
    svt_aom_wb_write_bit(wb, 0);
    // :5199 read_frame_reference_mode (:145-151) non-intra -> bit 0 =
    //   SINGLE_REFERENCE (allow_comp_inter_inter = 1 keeps this bit)
    svt_aom_wb_write_bit(wb, 0);
    // :5201-5203 skip_mode_allowed 0 (order hint off / single ref) -> no bit
    // :5205-5208 frame_might_allow_warped_motion: enable_warped_motion 0 -> no bit
    // :5210 reduced_tx_set_used = 1
    svt_aom_wb_write_bit(wb, 1);
    // :5217 read_global_motion (:4455-4461): 7 refs (LAST..ALTREF); each
    //   write_global_motion_params (:4387) with IDENTITY writes the single
    //   "type != IDENTITY" bit 0 (SVT twin entropy_coding.c:2999)
    for (int ref_frame = 0; ref_frame < 7; ++ref_frame) {
        svt_aom_wb_write_bit(wb, 0);
    }
    // :5219-5221 read_film_grain: film_grain_params_present 0 -> no bits
}

static uint32_t svtd_bsf3_frame_header_obu_inter(uint8_t* dst) {
    AomWriteBitBuffer wb = {dst, 0};
    svtd_bsf3_frame_header_inter(&wb);
    return svt_aom_wb_bytes_written(&wb);
}

// svt_aom_write_frame_header_av1 twin (entropy_coding.c:3843-3920) over the
// 88-bit inter header; 11 header bytes are byte-aligned (no pad bits).
static uint32_t svtd_bsf3_frame_obu_v3_inter(uint8_t* dst, const uint8_t* tile_data, uint32_t tile_size) {
    const uint32_t obu_header_size = write_obu_header(OBU_FRAME, 0, dst);
    const uint32_t frame_hdr_size  = svtd_bsf3_frame_header_obu_inter(dst + obu_header_size);
    const uint32_t tg_hdr_size     = 0;  // single tile: 0 bytes (:3770-3772)
    const uint32_t obu_payload_size = frame_hdr_size + tg_hdr_size + tile_size;
    const size_t length_field_size  = svt_aom_uleb_size_in_bytes(obu_payload_size);
    size_t coded_size;
    svt_aom_uleb_encode(obu_payload_size, sizeof(obu_payload_size), dst + obu_header_size, &coded_size);
    const uint32_t write_offset = obu_header_size + (uint32_t)length_field_size;
    svtd_bsf3_frame_header_obu_inter(dst + write_offset);  // phase 2 rewrite
    memcpy(dst + write_offset + frame_hdr_size + tg_hdr_size, tile_data, tile_size);
    return write_offset + obu_payload_size;
}

// Gate drive. Line order: sps_obu_v3_multi, frame_obu_v3_inter, tu_inter64
// (the inter64_* lines of the a4b inter drive are emitted by svtd_inter_drive,
// which main_primitives.c runs immediately before this drive). Frame 0's tile
// is the CS4 S=32 (c32) walk tile (the single 64x64 leaf keyframe walk: luma
// TX_64X64, chroma TX_32X32); frame 1's tile is the REAL forced-inter walk
// tile captured by svtd_inter_drive (inter64_tile) - the a4a placeholder that
// reused the c32 tile for both OBUs is retired.
// tu_inter64 = TD + SPS_multi + OBU_FRAME(key, v3 header) + TD +
//              OBU_FRAME(inter, 88-bit header).
static int svtd_a4a_drive(void) {
    static uint8_t sps_multi[64];
    static uint8_t key_obu[512];
    static uint8_t inter_obu[512];
    static uint8_t tu_buf[2048];
    memset(sps_multi, 0, sizeof(sps_multi));
    memset(key_obu, 0, sizeof(key_obu));
    memset(inter_obu, 0, sizeof(inter_obu));
    memset(tu_buf, 0, sizeof(tu_buf));

    if (svtd_cs4_tile_pos[3] == 0 || svtd_inter64_tile_pos == 0) {
        fprintf(stderr, "A4A drive: missing CS4 c32 or inter64 tile (run order)\n");
        return 1;
    }

    const uint32_t sps_size = svtd_bsf3_encode_sps_v3_multi(sps_multi);
    printf("sps_obu_v3_multi %u", sps_size);
    for (uint32_t i = 0; i < sps_size; ++i) printf(" %02x", sps_multi[i]);
    printf("\n");

    const uint8_t* key_tile = svtd_cs4_tile[3];
    const uint32_t key_tile_size = svtd_cs4_tile_pos[3];
    const uint8_t* inter_tile = svtd_inter64_tile;
    const uint32_t inter_tile_size = svtd_inter64_tile_pos;

    const uint32_t inter_size = svtd_bsf3_frame_obu_v3_inter(inter_obu, inter_tile, inter_tile_size);
    printf("frame_obu_v3_inter %u", inter_size);
    for (uint32_t i = 0; i < inter_size; ++i) printf(" %02x", inter_obu[i]);
    printf("\n");

    const uint32_t key_size = svtd_bsf3_frame_obu_v3(key_obu, key_tile, key_tile_size);
    uint32_t offset = 0;
    svt_aom_encode_td_av1(tu_buf + offset);
    offset += 2;
    memcpy(tu_buf + offset, sps_multi, sps_size);
    offset += sps_size;
    memcpy(tu_buf + offset, key_obu, key_size);
    offset += key_size;
    svt_aom_encode_td_av1(tu_buf + offset);
    offset += 2;
    memcpy(tu_buf + offset, inter_obu, inter_size);
    offset += inter_size;
    printf("tu_inter64 %u", offset);
    for (uint32_t i = 0; i < offset; ++i) printf(" %02x", tu_buf[i]);
    printf("\n");
    return 0;
}

typedef struct SvtdP4Cell {
    const char* id;
    int max_w, max_h;        // SPS max dims
    int frame_w, frame_h;    // frame (superres-upscaled) dims
    int render_w, render_h;  // render dims (frame dims when no resize)
    int enable_superres, superres_denom;
    int still_picture, mono;
    int qidx;
    int frame_count;
    const uint8_t* tile[2];
    int tile_size[2];
    // P4-2: seq_level_idx (5 bits) + seq_tier (written when major > 3).
    // 0 = level 2.0 (the P4-1 cells); 8 = level 4.0 (the 1280x720 SPS cell).
    int seq_level_idx;
    int seq_tier;
    // P4-10: encoder bit depth (0 = the pre-P4-10 8-bit cells; 10 = the HBD
    // cells: high_bitdepth = 1, MAIN profile so no twelve_bit bit).
    int bitdepth;
} SvtdP4Cell;

// ===========================================================================
// P4-1: independent generic header walk for the new cells.
// The generic StreamConfig/FrameConfig writer (src/l8_bitstream/
// stream_writer.*) is pinned against this walk: expected_p4hdr.txt holds the
// full stream bytes for 12 new cells that no committed artifact covers
// (128x64 / 192x128 / 176x144 geometry, render-size != frame, superres
// denominators 9..16 and 8-with-enable_superres, mono at a new geometry, q0
// color, 2-frame all-intra, non-pow2 mono). The walk writes the AV1 spec bit
// order directly (no l7/l8 code): SPS (write_sequence_header :2754-2839 +
// write_color_config :2687-2752 spec mono form), the uncompressed keyframe
// header (write_uncompressed_header_obu :3294-3637 with the lossy loopfilter
// and lossless gates), and the packetizer shells (TD + SPS OBU + OBU_FRAME
// per frame, entropy_coding.c:3843-3960).
// ===========================================================================
static uint32_t svtd_p4_sps_payload(AomWriteBitBuffer* wb, const SvtdP4Cell* c) {
    svt_aom_wb_write_literal(wb, 0, 3);  // profile MAIN_PROFILE
    svt_aom_wb_write_bit(wb, c->still_picture);
    svt_aom_wb_write_bit(wb, 0);  // reduced_still_picture_header
    svt_aom_wb_write_bit(wb, 0);  // timing_info_present
    svt_aom_wb_write_bit(wb, 0);  // initial_display_delay_present
    svt_aom_wb_write_literal(wb, 0, 5);   // operating_points_cnt_minus_1
    svt_aom_wb_write_literal(wb, 0, 12);  // op_idc
    svt_aom_wb_write_literal(wb, c->seq_level_idx, 5);  // seq_level_idx (0 = 2.0; 8 = 4.0)
    if (((c->seq_level_idx >> 2) + 2) > 3) {
        svt_aom_wb_write_bit(wb, c->seq_tier);  // seq_tier (level major > 3)
    }
    int fwb = svt_log2f(c->max_w);
    if (c->max_w > (1 << fwb)) ++fwb;
    if (fwb < 1) fwb = 1;
    int fhb = svt_log2f(c->max_h);
    if (c->max_h > (1 << fhb)) ++fhb;
    if (fhb < 1) fhb = 1;
    svt_aom_wb_write_literal(wb, fwb - 1, 4);  // frame_width_bits - 1
    svt_aom_wb_write_literal(wb, fhb - 1, 4);  // frame_height_bits - 1
    svt_aom_wb_write_literal(wb, c->max_w - 1, fwb);
    svt_aom_wb_write_literal(wb, c->max_h - 1, fhb);
    svt_aom_wb_write_bit(wb, 0);  // frame_id_numbers_present_flag
    svt_aom_wb_write_bit(wb, 0);  // sb_size_is_128
    svt_aom_wb_write_bit(wb, 1);  // filter_intra_level
    svt_aom_wb_write_bit(wb, 1);  // enable_intra_edge_filter
    svt_aom_wb_write_bit(wb, 0);  // enable_interintra_compound
    svt_aom_wb_write_bit(wb, 0);  // enable_masked_compound
    svt_aom_wb_write_bit(wb, 0);  // enable_warped_motion
    svt_aom_wb_write_bit(wb, 0);  // enable_dual_filter
    svt_aom_wb_write_bit(wb, 0);  // enable_order_hint
    svt_aom_wb_write_bit(wb, 1);  // seq_force_screen_content_tools == 2
    svt_aom_wb_write_bit(wb, 1);  // seq_force_integer_mv == 2
    svt_aom_wb_write_bit(wb, c->enable_superres);
    svt_aom_wb_write_bit(wb, 0);  // cdef_level
    svt_aom_wb_write_bit(wb, 0);  // enable_restoration
    // color_config (spec 5.5.2; the mono arm writes color_range then returns)
    // P4-10: high_bitdepth = 0 for 8-bit, 1 for 10-bit (MAIN profile has no
    // twelve_bit bit; write_bitdepth :2676-2685).
    svt_aom_wb_write_bit(wb, (c->bitdepth ? c->bitdepth : 8) == 8 ? 0 : 1);
    svt_aom_wb_write_bit(wb, c->mono);
    svt_aom_wb_write_bit(wb, 0);  // color_description_present
    svt_aom_wb_write_bit(wb, 1);  // color_range = full
    if (!c->mono) {
        svt_aom_wb_write_literal(wb, 0, 2);  // chroma_sample_position
        svt_aom_wb_write_bit(wb, 0);         // separate_uv_delta_q
    }
    svt_aom_wb_write_bit(wb, 0);  // film_grain_params_present
    add_trailing_bits(wb);
    return svt_aom_wb_bytes_written(wb);
}

static void svtd_p4_frame_header(AomWriteBitBuffer* wb, const SvtdP4Cell* c) {
    svt_aom_wb_write_bit(wb, 0);         // show_existing_frame
    svt_aom_wb_write_literal(wb, 0, 2);  // frame_type = KEY_FRAME
    svt_aom_wb_write_bit(wb, 1);         // show_frame
    svt_aom_wb_write_bit(wb, 0);         // disable_cdf_update
    svt_aom_wb_write_bit(wb, 0);         // allow_screen_content_tools
    const int resize = (c->render_w != c->frame_w || c->render_h != c->frame_h);
    const int fso = (c->frame_w != c->max_w || c->frame_h != c->max_h || resize);
    svt_aom_wb_write_bit(wb, fso);  // frame_size_override_flag
    if (fso) {
        int fwb = svt_log2f(c->max_w);
        if (c->max_w > (1 << fwb)) ++fwb;
        if (fwb < 1) fwb = 1;
        int fhb = svt_log2f(c->max_h);
        if (c->max_h > (1 << fhb)) ++fhb;
        if (fhb < 1) fhb = 1;
        svt_aom_wb_write_literal(wb, c->frame_w - 1, fwb);
        svt_aom_wb_write_literal(wb, c->frame_h - 1, fhb);
    }
    if (c->enable_superres) {
        if (c->superres_denom == 8) {
            svt_aom_wb_write_bit(wb, 0);  // use_superres = 0
        } else {
            svt_aom_wb_write_bit(wb, 1);  // use_superres = 1
            svt_aom_wb_write_literal(wb, c->superres_denom - 9, 3);
        }
    }
    svt_aom_wb_write_bit(wb, resize);  // render_and_frame_size_different
    if (resize) {
        svt_aom_wb_write_literal(wb, c->render_w - 1, 16);
        svt_aom_wb_write_literal(wb, c->render_h - 1, 16);
    }
    // might_bwd_adapt = !reduced && !disable_cdf_update = 1 ->
    // refresh_frame_context == DISABLED
    svt_aom_wb_write_bit(wb, 1);
    // write_tile_info (:2581-2614 -> write_tile_info_max_tile :2403-2448):
    // uniform flag, then a terminator 0 bit when max_log2_tile_cols > 0
    // (sb_cols > 1) and when max_log2_tile_rows > 0 (sb_rows > 1); the
    // increment "ones" are 0 at one tile. 64x64 / 32x32 have sb_cols =
    // sb_rows = 1 -> no terminator bits (the committed artifacts).
    {
        int cw = c->frame_w;
        if (c->enable_superres && c->superres_denom != 8) {
            const int min_dim = c->frame_w < 16 ? c->frame_w : 16;
            cw = (c->frame_w * 8 + c->superres_denom / 2) / c->superres_denom;
            if (cw < min_dim) cw = min_dim;
        }
        const int ch = c->frame_h;
        const int mi_cols = 2 * ((cw + 7) >> 3);
        const int mi_rows = 2 * ((ch + 7) >> 3);
        const int sb_cols = ((mi_cols + 15) & ~15) >> 4;
        const int sb_rows = ((mi_rows + 15) & ~15) >> 4;
        int max_log2_cols = 0, max_log2_rows = 0;
        while ((1 << max_log2_cols) < (sb_cols < 64 ? sb_cols : 64)) ++max_log2_cols;
        while ((1 << max_log2_rows) < (sb_rows < 64 ? sb_rows : 64)) ++max_log2_rows;
        svt_aom_wb_write_bit(wb, 1);  // uniform_tile_spacing_flag
        if (max_log2_cols > 0) svt_aom_wb_write_bit(wb, 0);
        if (max_log2_rows > 0) svt_aom_wb_write_bit(wb, 0);
    }
    // encode_quantization
    svt_aom_wb_write_literal(wb, c->qidx, 8);  // base_q_idx
    svt_aom_wb_write_bit(wb, 0);               // delta_q Y dc
    if (!c->mono) {
        svt_aom_wb_write_bit(wb, 0);  // delta_q U dc
        svt_aom_wb_write_bit(wb, 0);  // delta_q U ac
    }
    svt_aom_wb_write_bit(wb, 0);  // using_qmatrix
    svt_aom_wb_write_bit(wb, 0);  // segmentation_enabled
    const int coded_lossless = (c->qidx == 0);
    if (!coded_lossless) {
        svt_aom_wb_write_bit(wb, 0);         // delta_q_present
        svt_aom_wb_write_literal(wb, 0, 6);  // loop_filter_level[0]
        svt_aom_wb_write_literal(wb, 0, 6);  // loop_filter_level[1]
        svt_aom_wb_write_literal(wb, 0, 3);  // loop_filter_sharpness
        svt_aom_wb_write_bit(wb, 0);         // mode_ref_delta_enabled
        svt_aom_wb_write_bit(wb, 0);         // tx_mode_select = 0 (LARGEST)
    }
    svt_aom_wb_write_bit(wb, 1);  // reduced_tx_set
}

static uint32_t svtd_p4_write_sps(uint8_t* dst, const SvtdP4Cell* c) {
    const uint32_t obu_header_size = write_obu_header(OBU_SEQUENCE_HEADER, 0, dst);
    AomWriteBitBuffer wb = {dst + obu_header_size, 0};
    const uint32_t payload = svtd_p4_sps_payload(&wb, c);
    const size_t len = svt_aom_uleb_size_in_bytes(payload);
    size_t coded = 0;
    svt_aom_uleb_encode(payload, sizeof(payload), dst + obu_header_size, &coded);
    AomWriteBitBuffer wb2 = {dst + obu_header_size + len, 0};
    svtd_p4_sps_payload(&wb2, c);
    return obu_header_size + (uint32_t)len + payload;
}

static uint32_t svtd_p4_frame_obu(uint8_t* dst, const SvtdP4Cell* c, int fi) {
    uint8_t scratch[32];
    memset(scratch, 0, sizeof(scratch));
    AomWriteBitBuffer probe = {scratch, 0};
    svtd_p4_frame_header(&probe, c);
    const uint32_t hdr = svt_aom_wb_bytes_written(&probe);
    const uint32_t tile = (uint32_t)c->tile_size[fi];
    const uint32_t payload = hdr + tile;
    const uint32_t obu_header_size = write_obu_header(OBU_FRAME, 0, dst);
    const size_t len = svt_aom_uleb_size_in_bytes(payload);
    size_t coded = 0;
    svt_aom_uleb_encode(payload, sizeof(payload), dst + obu_header_size, &coded);
    const uint32_t write_offset = obu_header_size + (uint32_t)len;
    memset(dst + write_offset, 0, hdr);
    AomWriteBitBuffer wb = {dst + write_offset, 0};
    svtd_p4_frame_header(&wb, c);
    memcpy(dst + write_offset + hdr, c->tile[fi], tile);
    return write_offset + payload;
}

static int svtd_p4_drive(void) {
    static const uint8_t t_kf_128x64[] = {0x11, 0x22, 0x33};
    static const uint8_t t_kf_192x128[] = {0x44, 0x55};
    static const uint8_t t_kf_176x144[] = {0x66, 0x77, 0x88, 0x99};
    static const uint8_t t_render[] = {0xaa};
    static const uint8_t t_sr9[] = {0x0a, 0x0b};
    static const uint8_t t_sr12[] = {0x0c};
    static const uint8_t t_sr16[] = {0x10};
    static const uint8_t t_sr8on[] = {0x08};
    static const uint8_t t_mono128[] = {0x9a, 0x9b};
    static const uint8_t t_q0[] = {0x00, 0x01};
    static const uint8_t t_kf2_0[] = {0x21, 0x22};
    static const uint8_t t_kf2_1[] = {0x23};
    static const uint8_t t_mono176[] = {0x4d};
    static const uint8_t t_sps720p[] = {0xab, 0xcd};
    static const SvtdP4Cell cells[] = {
        {"kf_128x64_q100", 128, 64, 128, 64, 128, 64, 0, 8, 1, 0, 100, 1,
         {t_kf_128x64, 0}, {3, 0}},
        {"kf_192x128_q100", 192, 128, 192, 128, 192, 128, 0, 8, 1, 0, 100, 1,
         {t_kf_192x128, 0}, {2, 0}},
        {"kf_176x144_q100", 176, 144, 176, 144, 176, 144, 0, 8, 1, 0, 100, 1,
         {t_kf_176x144, 0}, {4, 0}},
        {"kf_128x64_render96x48_q100", 128, 64, 128, 64, 96, 48, 0, 8, 1, 0, 100, 1,
         {t_render, 0}, {1, 0}},
        {"kf_128x64_sr9_q100", 128, 64, 128, 64, 128, 64, 1, 9, 1, 0, 100, 1,
         {t_sr9, 0}, {2, 0}},
        {"kf_128x64_sr12_q100", 128, 64, 128, 64, 128, 64, 1, 12, 1, 0, 100, 1,
         {t_sr12, 0}, {1, 0}},
        {"kf_128x64_sr16_q100", 128, 64, 128, 64, 128, 64, 1, 16, 1, 0, 100, 1,
         {t_sr16, 0}, {1, 0}},
        {"kf_128x64_sr8_on_q100", 128, 64, 128, 64, 128, 64, 1, 8, 1, 0, 100, 1,
         {t_sr8on, 0}, {1, 0}},
        {"kf_128x64_mono_q100", 128, 64, 128, 64, 128, 64, 0, 8, 1, 1, 100, 1,
         {t_mono128, 0}, {2, 0}},
        {"kf_64x64_420_q0", 64, 64, 64, 64, 64, 64, 0, 8, 1, 0, 0, 1,
         {t_q0, 0}, {2, 0}},
        {"kf2_128x64_q100", 128, 64, 128, 64, 128, 64, 0, 8, 0, 0, 100, 2,
         {t_kf2_0, t_kf2_1}, {2, 1}},
        {"kf_176x144_mono_q100", 176, 144, 176, 144, 176, 144, 0, 8, 1, 1, 100, 1,
         {t_mono176, 0}, {1, 0}},
        // P4-2: SPS max dims 1280x720, level auto-derived 4.0 (seq_level_idx 8,
        // tier 0) with a 64x64 frame (frame_size_override_flag = 1).
        {"kf_sps720p_64x64_q100", 1280, 720, 64, 64, 64, 64, 0, 8, 1, 0, 100, 1,
         {t_sps720p, 0}, {2, 0}, 8, 0},
    };
    const int n = (int)(sizeof(cells) / sizeof(cells[0]));
    for (int ci = 0; ci < n; ++ci) {
        const SvtdP4Cell* c = &cells[ci];
        uint8_t tu[512];
        memset(tu, 0, sizeof(tu));
        uint32_t offset = 0;
        svt_aom_encode_td_av1(tu + offset);
        offset += 2;
        offset += svtd_p4_write_sps(tu + offset, c);
        for (int fi = 0; fi < c->frame_count; ++fi) {
            if (fi > 0) {
                svt_aom_encode_td_av1(tu + offset);
                offset += 2;
            }
            offset += svtd_p4_frame_obu(tu + offset, c, fi);
        }
        printf("%s %u", c->id, offset);
        for (uint32_t k = 0; k < offset; ++k) printf(" %02x", tu[k]);
        printf("\n");
    }
    return 0;
}

// ===========================================================================
// P4-4: independent multi-tile header + tile-group layout walk.
// expected_p4tile.txt holds complete TD + SPS OBU + OBU_FRAME streams for 8
// synthetic-tile cells, replaying src/l8_bitstream/stream_writer.*
// (assembleFrameTilesTu). Source: entropy_coding.c:2403-2614 (write_tile_info /
// write_tile_info_max_tile / tile limits), :3765-3782
// (write_tile_group_header), :3843-3918 (svt_aom_write_frame_header_av1: OBU
// header + uleb + frame header + [tile group header] + per-tile LE size-1
// prefixes + tile bytes), :32-53 (mem_put_varsize little-endian).
// No l6/l7/l8 code is used: the frame header bit order and the tile framing
// are written directly from the spec/reference shape.
// ===========================================================================
typedef struct SvtdP4TileCell {
    const char* id;
    int max_w, max_h;
    int frame_w, frame_h;
    int render_w, render_h;
    int enable_superres, superres_denom;
    int still_picture, mono;
    int qidx;
    int frame_count;
    int seq_level_idx, seq_tier;
    int tile_cols_log2, tile_rows_log2;
    int tile_count;
    int tile_size[4];
} SvtdP4TileCell;

static uint32_t svtd_p4tile_sps_payload(AomWriteBitBuffer* wb, const SvtdP4TileCell* c) {
    SvtdP4Cell tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.max_w = c->max_w;
    tmp.max_h = c->max_h;
    tmp.frame_w = c->frame_w;
    tmp.frame_h = c->frame_h;
    tmp.still_picture = c->still_picture;
    tmp.mono = c->mono;
    tmp.enable_superres = c->enable_superres;
    tmp.superres_denom = c->superres_denom;
    tmp.seq_level_idx = c->seq_level_idx;
    tmp.seq_tier = c->seq_tier;
    return svtd_p4_sps_payload(wb, &tmp);
}

static void svtd_p4tile_frame_header(AomWriteBitBuffer* wb, const SvtdP4TileCell* c) {
    svt_aom_wb_write_bit(wb, 0);         // show_existing_frame
    svt_aom_wb_write_literal(wb, 0, 2);  // frame_type = KEY_FRAME
    svt_aom_wb_write_bit(wb, 1);         // show_frame
    svt_aom_wb_write_bit(wb, 0);         // disable_cdf_update
    svt_aom_wb_write_bit(wb, 0);         // allow_screen_content_tools
    const int resize = (c->render_w != c->frame_w || c->render_h != c->frame_h);
    const int fso = (c->frame_w != c->max_w || c->frame_h != c->max_h || resize);
    svt_aom_wb_write_bit(wb, fso);  // frame_size_override_flag
    if (fso) {
        int fwb = svt_log2f(c->max_w);
        if (c->max_w > (1 << fwb)) ++fwb;
        if (fwb < 1) fwb = 1;
        int fhb = svt_log2f(c->max_h);
        if (c->max_h > (1 << fhb)) ++fhb;
        if (fhb < 1) fhb = 1;
        svt_aom_wb_write_literal(wb, c->frame_w - 1, fwb);
        svt_aom_wb_write_literal(wb, c->frame_h - 1, fhb);
    }
    if (c->enable_superres) {
        if (c->superres_denom == 8) {
            svt_aom_wb_write_bit(wb, 0);
        } else {
            svt_aom_wb_write_bit(wb, 1);
            svt_aom_wb_write_literal(wb, c->superres_denom - 9, 3);
        }
    }
    svt_aom_wb_write_bit(wb, resize);  // render_and_frame_size_different
    if (resize) {
        svt_aom_wb_write_literal(wb, c->render_w - 1, 16);
        svt_aom_wb_write_literal(wb, c->render_h - 1, 16);
    }
    // might_bwd_adapt = !reduced && !disable_cdf_update = 1 ->
    // refresh_frame_context == DISABLED (bit 1).
    svt_aom_wb_write_bit(wb, 1);
    // write_tile_info (:2581-2614 -> write_tile_info_max_tile :2403-2448):
    // uniform spacing; unary tile_cols_log2 / tile_rows_log2 "ones" then a
    // terminator 0 when below max_log2 (min_log2_* = 0 on this <= 64-SB /
    // <= 2304-SB surface); then for >1 tiles the tile id (tile_cnt-1 over
    // cols_log2+rows_log2 bits) and tile_size_bytes_minus_1 (2 bits, from the
    // max non-last tile size).
    int cw = c->frame_w;
    const int ch = c->frame_h;
    const int mi_cols = 2 * ((cw + 7) >> 3);
    const int mi_rows = 2 * ((ch + 7) >> 3);
    const int sb_cols = ((mi_cols + 15) & ~15) >> 4;
    const int sb_rows = ((mi_rows + 15) & ~15) >> 4;
    int max_log2_cols = 0, max_log2_rows = 0;
    while ((1 << max_log2_cols) < (sb_cols < 64 ? sb_cols : 64)) ++max_log2_cols;
    while ((1 << max_log2_rows) < (sb_rows < 64 ? sb_rows : 64)) ++max_log2_rows;
    svt_aom_wb_write_bit(wb, 1);  // uniform_tile_spacing_flag
    for (int i = 0; i < c->tile_cols_log2; ++i) svt_aom_wb_write_bit(wb, 1);
    if (c->tile_cols_log2 < max_log2_cols) svt_aom_wb_write_bit(wb, 0);
    for (int i = 0; i < c->tile_rows_log2; ++i) svt_aom_wb_write_bit(wb, 1);
    if (c->tile_rows_log2 < max_log2_rows) svt_aom_wb_write_bit(wb, 0);
    const int tile_cnt = (1 << c->tile_cols_log2) * (1 << c->tile_rows_log2);
    if (tile_cnt > 1) {
        svt_aom_wb_write_literal(wb, tile_cnt - 1, c->tile_cols_log2 + c->tile_rows_log2);
        uint32_t max_tile_size = 0;
        for (int i = 0; i < tile_cnt - 1; ++i) {
            if ((uint32_t)c->tile_size[i] > max_tile_size) max_tile_size = (uint32_t)c->tile_size[i];
        }
        int minus1 = 0;
        if (max_tile_size >> 24) minus1 = 3;
        else if (max_tile_size >> 16) minus1 = 2;
        else if (max_tile_size >> 8) minus1 = 1;
        svt_aom_wb_write_literal(wb, minus1, 2);
    }
    // encode_quantization
    svt_aom_wb_write_literal(wb, c->qidx, 8);  // base_q_idx
    svt_aom_wb_write_bit(wb, 0);               // delta_q Y dc
    if (!c->mono) {
        svt_aom_wb_write_bit(wb, 0);  // delta_q U dc
        svt_aom_wb_write_bit(wb, 0);  // delta_q U ac
    }
    svt_aom_wb_write_bit(wb, 0);  // using_qmatrix
    svt_aom_wb_write_bit(wb, 0);  // segmentation_enabled
    const int coded_lossless = (c->qidx == 0);
    if (!coded_lossless) {
        svt_aom_wb_write_bit(wb, 0);         // delta_q_present
        svt_aom_wb_write_literal(wb, 0, 6);  // loop_filter_level[0]
        svt_aom_wb_write_literal(wb, 0, 6);  // loop_filter_level[1]
        svt_aom_wb_write_literal(wb, 0, 3);  // loop_filter_sharpness
        svt_aom_wb_write_bit(wb, 0);         // mode_ref_delta_enabled
        svt_aom_wb_write_bit(wb, 0);         // tx_mode_select = 0
    }
    svt_aom_wb_write_bit(wb, 1);  // reduced_tx_set
}

static uint32_t svtd_p4tile_write_sps(uint8_t* dst, const SvtdP4TileCell* c) {
    const uint32_t obu_header_size = write_obu_header(OBU_SEQUENCE_HEADER, 0, dst);
    AomWriteBitBuffer wb = {dst + obu_header_size, 0};
    const uint32_t payload = svtd_p4tile_sps_payload(&wb, c);
    const size_t len = svt_aom_uleb_size_in_bytes(payload);
    size_t coded = 0;
    svt_aom_uleb_encode(payload, sizeof(payload), dst + obu_header_size, &coded);
    AomWriteBitBuffer wb2 = {dst + obu_header_size + len, 0};
    svtd_p4tile_sps_payload(&wb2, c);
    return obu_header_size + (uint32_t)len + payload;
}

static uint32_t svtd_p4tile_frame_obu(uint8_t* dst, const SvtdP4TileCell* c) {
    const int tile_cnt = c->tile_count;
    uint8_t scratch[64];
    memset(scratch, 0, sizeof(scratch));
    AomWriteBitBuffer probe = {scratch, 0};
    svtd_p4tile_frame_header(&probe, c);
    const uint32_t hdr = svt_aom_wb_bytes_written(&probe);
    const int tg = tile_cnt > 1 ? 1 : 0;
    uint32_t max_tile_size = 0;
    for (int i = 0; i < tile_cnt - 1; ++i) {
        if ((uint32_t)c->tile_size[i] > max_tile_size) max_tile_size = (uint32_t)c->tile_size[i];
    }
    int minus1 = 0;
    if (max_tile_size >> 24) minus1 = 3;
    else if (max_tile_size >> 16) minus1 = 2;
    else if (max_tile_size >> 8) minus1 = 1;
    const int size_bytes = minus1 + 1;
    uint32_t tile_data = 0;
    for (int i = 0; i < tile_cnt; ++i) {
        tile_data += (uint32_t)c->tile_size[i];
        if (tile_cnt > 1 && i < tile_cnt - 1) tile_data += (uint32_t)size_bytes;
    }
    const uint32_t payload = hdr + (uint32_t)tg + tile_data;
    const uint32_t obu_header_size = write_obu_header(OBU_FRAME, 0, dst);
    const size_t len = svt_aom_uleb_size_in_bytes(payload);
    size_t coded = 0;
    svt_aom_uleb_encode(payload, sizeof(payload), dst + obu_header_size, &coded);
    const uint32_t write_offset = obu_header_size + (uint32_t)len;
    memset(dst + write_offset, 0, (size_t)hdr + (size_t)tg);
    AomWriteBitBuffer wb = {dst + write_offset, 0};
    svtd_p4tile_frame_header(&wb, c);
    uint32_t off = write_offset + hdr;
    if (tg) dst[off++] = 0x00;  // tile group header: flag bit 0 + pad bits 0
    for (int i = 0; i < tile_cnt; ++i) {
        if (tile_cnt > 1 && i < tile_cnt - 1) {
            uint32_t v = (uint32_t)c->tile_size[i] - 1;  // mem_put_varsize LE
            for (int b = 0; b < size_bytes; ++b) {
                dst[off++] = (uint8_t)(v & 0xFF);
                v >>= 8;
            }
        }
        for (int k = 0; k < c->tile_size[i]; ++k) {
            dst[off++] = (uint8_t)((i * 53 + k * 7 + 1) & 0xFF);
        }
    }
    return off;
}

static int svtd_p4tile_drive(void) {
    static const SvtdP4TileCell cells[] = {
        {"tiles_128x128_2x1_q100", 128, 128, 128, 128, 128, 128, 0, 8, 1, 0, 100, 1, 0, 0, 1, 0, 2,
         {4, 3, 0, 0}},
        {"tiles_128x128_2x1_big_q100", 128, 128, 128, 128, 128, 128, 0, 8, 1, 0, 100, 1, 0, 0, 1,
         0, 2, {300, 3, 0, 0}},
        {"tiles_128x128_1x2_q100", 128, 128, 128, 128, 128, 128, 0, 8, 1, 0, 100, 1, 0, 0, 0, 1, 2,
         {4, 300, 0, 0}},
        {"tiles_192x128_2x1_q100", 192, 128, 192, 128, 192, 128, 0, 8, 1, 0, 100, 1, 0, 0, 1, 0, 2,
         {300, 6, 0, 0}},
        {"tiles_256x128_2x2_q100", 256, 128, 256, 128, 256, 128, 0, 8, 1, 0, 100, 1, 0, 0, 1, 1, 4,
         {300, 260, 400, 7}},
        {"tiles_256x128_2x2_small_q100", 256, 128, 256, 128, 256, 128, 0, 8, 1, 0, 100, 1, 0, 0, 1,
         1, 4, {5, 6, 7, 8}},
        {"tiles_256x128_2x1_q100", 256, 128, 256, 128, 256, 128, 0, 8, 1, 0, 100, 1, 0, 0, 1, 0, 2,
         {256, 300, 0, 0}},
        {"tiles_256x128_2x1_edge255_q100", 256, 128, 256, 128, 256, 128, 0, 8, 1, 0, 100, 1, 0, 0,
         1, 0, 2, {255, 300, 0, 0}},
    };
    const int n = (int)(sizeof(cells) / sizeof(cells[0]));
    for (int ci = 0; ci < n; ++ci) {
        const SvtdP4TileCell* c = &cells[ci];
        uint8_t tu[2048];
        memset(tu, 0, sizeof(tu));
        uint32_t offset = 0;
        svt_aom_encode_td_av1(tu + offset);
        offset += 2;
        offset += svtd_p4tile_write_sps(tu + offset, c);
        offset += svtd_p4tile_frame_obu(tu + offset, c);
        printf("%s %u", c->id, offset);
        for (uint32_t k = 0; k < offset; ++k) printf(" %02x", tu[k]);
        printf("\n");
    }
    return 0;
}

// ===========================================================================
// P4-9: independent lossless oracle (WHT/quant + lossless header cells).
// expected_p4lossless.txt holds:
//   - wht4x4_<k>: input/pred block, the lossless coefficient levels, eob and
//     reconstruction for 8 deterministic 4x4 blocks. The forward WHT, the
//     transpose into the coefficient buffer, the qindex-0 quantizer output
//     (levels = transposed fwdFwht4x4 / UNIT_QUANT_FACTOR, dequant = 4*levels)
//     and the inverse WHT pair are written directly from the reference shape
//     (transforms.c:3369-3421 fwht4x4, :3440-3451 estimate_transform lossless
//     branch, inv_transforms.c:2783-2842 iwht4x4_16, :2844-2873 iwht4x4_1,
//     :2884-2899 lossless dispatch eob > 1; full_loop.c:31-82 quantize_b at
//     qindex 0: dc/ac qtx 4 -> qcoeff = floor((4*H + 2) / 4) = H, dequant 4*H;
//     coefficients.c:345-363 default 4x4 scan). No l3/l6/l7 code is used:
//     the butterfly arithmetic and scan are transcribed from the reference.
//   - ll_hdr_<cell>: complete TD + SPS OBU + OBU_FRAME streams for lossless
//     header cells (q0 coded_lossless, 64x64 / 128x128 4:2:0 and mono,
//     176x144, superres 12 q0 all_lossless=0), written with the P4-1 walk
//     (svtd_p4_frame_obu) where coded_lossless = (qidx == 0) skips
//     delta_q_present, loop filter and the tx_mode bit, and writes no
//     tx_type at q0 (entropy_coding.c:3589-3606, :321-322).
// The WHT rows are replayed by src/l6_pipeline/tests/test_p4_9_lossless.cpp
// against pipeline::losslessTx4x4 / losslessRecon4x4; the header rows by
// src/l8_bitstream/tests/test_p4_9_lossless.cpp against assembleStream.
// ===========================================================================
static void ll_fwht4x4(const int16_t* input, int32_t* output, uint32_t stride) {
    const int32_t unitQuantFactor = 4;  // UNIT_QUANT_FACTOR = 1 << 2
    int            i;
    int64_t        a1, b1, c1, d1, e1;
    const int16_t* ip_pass0 = input;
    const int32_t* ip       = NULL;
    int32_t*       op       = output;

    for (i = 0; i < 4; i++) {
        a1 = ip_pass0[0 * stride];
        b1 = ip_pass0[1 * stride];
        c1 = ip_pass0[2 * stride];
        d1 = ip_pass0[3 * stride];
        a1 += b1;
        d1 = d1 - c1;
        e1 = (a1 - d1) >> 1;
        b1 = e1 - b1;
        c1 = e1 - c1;
        a1 -= c1;
        d1 += b1;
        op[0] = (int32_t)a1;
        op[1] = (int32_t)c1;
        op[2] = (int32_t)d1;
        op[3] = (int32_t)b1;
        ip_pass0++;
        op += 4;
    }
    ip = output;
    op = output;
    for (i = 0; i < 4; i++) {
        a1 = ip[4 * 0];
        b1 = ip[4 * 1];
        c1 = ip[4 * 2];
        d1 = ip[4 * 3];
        a1 += b1;
        d1 -= c1;
        e1 = (a1 - d1) >> 1;
        b1 = e1 - b1;
        c1 = e1 - c1;
        a1 -= c1;
        d1 += b1;
        op[4 * 0] = (int32_t)(a1 * unitQuantFactor);
        op[4 * 1] = (int32_t)(c1 * unitQuantFactor);
        op[4 * 2] = (int32_t)(d1 * unitQuantFactor);
        op[4 * 3] = (int32_t)(b1 * unitQuantFactor);
        ip++;
        op++;
    }
}

static int ll_clip8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

static void ll_iwht4x4_16(const int32_t* input, const uint16_t* dstR, uint16_t* dstW) {
    int32_t  output[16];
    int32_t  a1, b1, c1, d1, e1;
    const int32_t* ip = input;
    int32_t*       op = output;
    int            i;
    for (i = 0; i < 4; i++) {
        a1 = ip[0] >> 2;
        c1 = ip[1] >> 2;
        d1 = ip[2] >> 2;
        b1 = ip[3] >> 2;
        a1 += c1;
        d1 -= b1;
        e1 = (a1 - d1) >> 1;
        b1 = e1 - b1;
        c1 = e1 - c1;
        a1 -= b1;
        d1 += c1;
        op[0] = a1;
        op[1] = b1;
        op[2] = c1;
        op[3] = d1;
        ip += 4;
        op += 4;
    }
    ip = output;
    for (i = 0; i < 4; i++) {
        a1 = ip[4 * 0];
        c1 = ip[4 * 1];
        d1 = ip[4 * 2];
        b1 = ip[4 * 3];
        a1 += c1;
        d1 -= b1;
        e1 = (a1 - d1) >> 1;
        b1 = e1 - b1;
        c1 = e1 - c1;
        a1 -= b1;
        d1 += c1;
        dstW[4 * 0 + i] = (uint16_t)ll_clip8((int)dstR[4 * 0 + i] + a1);
        dstW[4 * 1 + i] = (uint16_t)ll_clip8((int)dstR[4 * 1 + i] + b1);
        dstW[4 * 2 + i] = (uint16_t)ll_clip8((int)dstR[4 * 2 + i] + c1);
        dstW[4 * 3 + i] = (uint16_t)ll_clip8((int)dstR[4 * 3 + i] + d1);
        ip++;
    }
}

static void ll_iwht4x4_1(const int32_t* in, const uint16_t* dstR, uint16_t* dstW) {
    int32_t tmp[4];
    int     i;
    int32_t a1 = in[0] >> 2;
    int32_t e1 = a1 >> 1;
    a1 -= e1;
    tmp[0] = a1;
    tmp[1] = tmp[2] = tmp[3] = e1;
    for (i = 0; i < 4; i++) {
        int32_t o0 = tmp[i] >> 1;
        int32_t o1 = tmp[i] - o0;
        dstW[4 * 0 + i] = (uint16_t)ll_clip8((int)dstR[4 * 0 + i] + o1);
        dstW[4 * 1 + i] = (uint16_t)ll_clip8((int)dstR[4 * 1 + i] + o0);
        dstW[4 * 2 + i] = (uint16_t)ll_clip8((int)dstR[4 * 2 + i] + o0);
        dstW[4 * 3 + i] = (uint16_t)ll_clip8((int)dstR[4 * 3 + i] + o0);
    }
}

static void ll_default_scan4x4(int16_t scan[16]) {
    const int W = 4, H = 4;
    int       idx = 0;
    for (int d = 0; d < W + H - 1; ++d) {
        int rlo = (d - (W - 1)) > 0 ? (d - (W - 1)) : 0;
        int rhi = d < (H - 1) ? d : (H - 1);
        int incr = (H > W) ? 1 : (W > H) ? 0 : (d & 1);
        if (incr) {
            for (int r = rlo; r <= rhi; ++r) scan[idx++] = (int16_t)(r * W + (d - r));
        } else {
            for (int r = rhi; r >= rlo; --r) scan[idx++] = (int16_t)(r * W + (d - r));
        }
    }
}

static uint32_t ll_rc(uint32_t* s) {
    *s = *s * 1664525u + 1013904223u;
    return *s;
}

static int svtd_p4lossless_drive(void) {
    // ---- lossless header cells: full TD + SPS + OBU_FRAME streams ----
    static const uint8_t t_h64[] = {0x00, 0x01};
    static const uint8_t t_h64m[] = {0x9a};
    static const uint8_t t_h128[] = {0x11, 0x22, 0x33};
    static const uint8_t t_h128m[] = {0x44, 0x55};
    static const uint8_t t_h176[] = {0x66, 0x77};
    static const uint8_t t_hsr[] = {0x0c};
    static const SvtdP4Cell cells[] = {
        {"ll_hdr_64x64_420_q0", 64, 64, 64, 64, 64, 64, 0, 8, 1, 0, 0, 1,
         {t_h64, 0}, {2, 0}},
        {"ll_hdr_64x64_mono_q0", 64, 64, 64, 64, 64, 64, 0, 8, 1, 1, 0, 1,
         {t_h64m, 0}, {1, 0}},
        {"ll_hdr_128x128_420_q0", 128, 128, 128, 128, 128, 128, 0, 8, 1, 0, 0, 1,
         {t_h128, 0}, {3, 0}},
        {"ll_hdr_128x128_mono_q0", 128, 128, 128, 128, 128, 128, 0, 8, 1, 1, 0, 1,
         {t_h128m, 0}, {2, 0}},
        {"ll_hdr_176x144_420_q0", 176, 144, 176, 144, 176, 144, 0, 8, 1, 0, 0, 1,
         {t_h176, 0}, {2, 0}},
        {"ll_hdr_128x128_sr12_q0", 128, 128, 128, 128, 128, 128, 1, 12, 1, 0, 0, 1,
         {t_hsr, 0}, {1, 0}},
    };
    const int ncells = (int)(sizeof(cells) / sizeof(cells[0]));
    for (int ci = 0; ci < ncells; ++ci) {
        const SvtdP4Cell* c = &cells[ci];
        uint8_t tu[512];
        memset(tu, 0, sizeof(tu));
        uint32_t offset = 0;
        svt_aom_encode_td_av1(tu + offset);
        offset += 2;
        offset += svtd_p4_write_sps(tu + offset, c);
        offset += svtd_p4_frame_obu(tu + offset, c, 0);
        printf("%s %u", c->id, offset);
        for (uint32_t k = 0; k < offset; ++k) printf(" %02x", tu[k]);
        printf("\n");
    }
    // ---- WHT / quant rows: independent lossless 4x4 reference walk ----
    // Cell 0: zero residual (eob 0, no inverse). Cell 1: a residual pattern
    // whose levels are nonzero only at scan[0] (eob 1, iwht4x4_1). Cells
    // 2..7: deterministic residual/prediction blocks incl. negative and
    // full-range amplitudes.
    int16_t scan[16];
    ll_default_scan4x4(scan);
    int foundEob1 = 0;
    for (int k = 0; k < 8; ++k) {
        int16_t  src[16], pred[16];
        uint32_t seed = 0x9e3779b9u + (uint32_t)k * 0x1020304u;
        for (int i = 0; i < 16; ++i) {
            src[i] = (int16_t)(ll_rc(&seed) % 256);
            pred[i] = (int16_t)(ll_rc(&seed) % 256);
        }
        if (k == 0) {
            for (int i = 0; i < 16; ++i) src[i] = pred[i];
        } else if (k == 1 && !foundEob1) {
            // deterministic search for a block with eob == 1 (only scan[0]
            // nonzero) so the iwht4x4_1 branch is pinned.
            int16_t cand[16];
            for (int a = 1; a <= 40 && !foundEob1; ++a) {
                for (int b = 0; b < 16; ++b) cand[b] = 0;
                cand[0] = (int16_t)a;
                int32_t fwd[16], buf[16], lv[16];
                ll_fwht4x4(cand, fwd, 4);
                for (int i = 0; i < 4; ++i)
                    for (int j = 0; j < 4; ++j) buf[(j << 2) + i] = fwd[(i << 2) + j];
                for (int q = 0; q < 16; ++q) lv[q] = buf[q] / 4;
                int eob = 0;
                for (int q = 0; q < 16; ++q)
                    if (lv[scan[q]] != 0) eob = q + 1;
                if (eob == 1) {
                    for (int i = 0; i < 16; ++i) {
                        pred[i] = 128;
                        src[i] = (int16_t)(128 + cand[i]);
                    }
                    foundEob1 = 1;
                }
            }
        }
        int16_t residual[16];
        for (int i = 0; i < 16; ++i) residual[i] = (int16_t)(src[i] - pred[i]);
        int32_t fwd[16], buf[16], lv[16], dq[16];
        ll_fwht4x4(residual, fwd, 4);
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) buf[(j << 2) + i] = fwd[(i << 2) + j];
        for (int q = 0; q < 16; ++q) lv[q] = buf[q] / 4;
        int eob = 0;
        for (int q = 0; q < 16; ++q) {
            if (lv[scan[q]] != 0) eob = q + 1;
            dq[q] = lv[q] * 4;  // dequant at qindex 0: dc/ac qtx 4
        }
        uint16_t r16[16], w16[16];
        for (int i = 0; i < 16; ++i) r16[i] = (uint16_t)pred[i];
        if (eob == 0) {
            for (int i = 0; i < 16; ++i) w16[i] = r16[i];
        } else if (eob > 1) {
            ll_iwht4x4_16(dq, r16, w16);
        } else {
            ll_iwht4x4_1(dq, r16, w16);
        }
        printf("wht4x4_%d", k);
        for (int i = 0; i < 16; ++i) printf(" %d", (int)src[i]);
        for (int i = 0; i < 16; ++i) printf(" %d", (int)pred[i]);
        for (int i = 0; i < 16; ++i) printf(" %d", (int)lv[i]);
        printf(" %d", eob);
        for (int i = 0; i < 16; ++i) printf(" %d", (int)w16[i]);
        printf("\n");
    }
    return 0;
}

static const int16_t dc_qlookup_10_QTX[256] = {
    4,    9,    10,   13,   15,   17,   20,   22,   25,   28,   31,   34,   37,   40,   43,   47,   50,   53,   57,
    60,   64,   68,   71,   75,   78,   82,   86,   90,   93,   97,   101,  105,  109,  113,  116,  120,  124,  128,
    132,  136,  140,  143,  147,  151,  155,  159,  163,  166,  170,  174,  178,  182,  185,  189,  193,  197,  200,
    204,  208,  212,  215,  219,  223,  226,  230,  233,  237,  241,  244,  248,  251,  255,  259,  262,  266,  269,
    273,  276,  280,  283,  287,  290,  293,  297,  300,  304,  307,  310,  314,  317,  321,  324,  327,  331,  334,
    337,  343,  350,  356,  362,  369,  375,  381,  387,  394,  400,  406,  412,  418,  424,  430,  436,  442,  448,
    454,  460,  466,  472,  478,  484,  490,  499,  507,  516,  525,  533,  542,  550,  559,  567,  576,  584,  592,
    601,  609,  617,  625,  634,  644,  655,  666,  676,  687,  698,  708,  718,  729,  739,  749,  759,  770,  782,
    795,  807,  819,  831,  844,  856,  868,  880,  891,  906,  920,  933,  947,  961,  975,  988,  1001, 1015, 1030,
    1045, 1061, 1076, 1090, 1105, 1120, 1137, 1153, 1170, 1186, 1202, 1218, 1236, 1253, 1271, 1288, 1306, 1323, 1342,
    1361, 1379, 1398, 1416, 1436, 1456, 1476, 1496, 1516, 1537, 1559, 1580, 1601, 1624, 1647, 1670, 1692, 1717, 1741,
    1766, 1791, 1817, 1844, 1871, 1900, 1929, 1958, 1990, 2021, 2054, 2088, 2123, 2159, 2197, 2236, 2276, 2319, 2363,
    2410, 2458, 2508, 2561, 2616, 2675, 2737, 2802, 2871, 2944, 3020, 3102, 3188, 3280, 3375, 3478, 3586, 3702, 3823,
    3953, 4089, 4236, 4394, 4559, 4737, 4929, 5130, 5347,
};

// inv_transforms.c:3446-3463, CONFIG=1 surface
static const int16_t dc_qlookup_12_QTX[256] = {
    4,     12,    18,    25,    33,    41,    50,    60,    70,    80,    91,    103,   115,   127,   140,   153,
    166,   180,   194,   208,   222,   237,   251,   266,   281,   296,   312,   327,   343,   358,   374,   390,
    405,   421,   437,   453,   469,   484,   500,   516,   532,   548,   564,   580,   596,   611,   627,   643,
    659,   674,   690,   706,   721,   737,   752,   768,   783,   798,   814,   829,   844,   859,   874,   889,
    904,   919,   934,   949,   964,   978,   993,   1008,  1022,  1037,  1051,  1065,  1080,  1094,  1108,  1122,
    1136,  1151,  1165,  1179,  1192,  1206,  1220,  1234,  1248,  1261,  1275,  1288,  1302,  1315,  1329,  1342,
    1368,  1393,  1419,  1444,  1469,  1494,  1519,  1544,  1569,  1594,  1618,  1643,  1668,  1692,  1717,  1741,
    1765,  1789,  1814,  1838,  1862,  1885,  1909,  1933,  1957,  1992,  2027,  2061,  2096,  2130,  2165,  2199,
    2233,  2267,  2300,  2334,  2367,  2400,  2434,  2467,  2499,  2532,  2575,  2618,  2661,  2704,  2746,  2788,
    2830,  2872,  2913,  2954,  2995,  3036,  3076,  3127,  3177,  3226,  3275,  3324,  3373,  3421,  3469,  3517,
    3565,  3621,  3677,  3733,  3788,  3843,  3897,  3951,  4005,  4058,  4119,  4181,  4241,  4301,  4361,  4420,
    4479,  4546,  4612,  4677,  4742,  4807,  4871,  4942,  5013,  5083,  5153,  5222,  5291,  5367,  5442,  5517,
    5591,  5665,  5745,  5825,  5905,  5984,  6063,  6149,  6234,  6319,  6404,  6495,  6587,  6678,  6769,  6867,
    6966,  7064,  7163,  7269,  7376,  7483,  7599,  7715,  7832,  7958,  8085,  8214,  8352,  8492,  8635,  8788,
    8945,  9104,  9275,  9450,  9639,  9832,  10031, 10245, 10465, 10702, 10946, 11210, 11482, 11776, 12081, 12409,
    12750, 13118, 13501, 13913, 14343, 14807, 15290, 15812, 16356, 16943, 17575, 18237, 18949, 19718, 20521, 21387,
};

// inv_transforms.c:3375-3390, CONFIG=1 surface
static const int16_t ac_qlookup_10_QTX[256] = {
    4,    9,    11,   13,   16,   18,   21,   24,   27,   30,   33,   37,   40,   44,   48,   51,   55,   59,   63,
    67,   71,   75,   79,   83,   88,   92,   96,   100,  105,  109,  114,  118,  122,  127,  131,  136,  140,  145,
    149,  154,  158,  163,  168,  172,  177,  181,  186,  190,  195,  199,  204,  208,  213,  217,  222,  226,  231,
    235,  240,  244,  249,  253,  258,  262,  267,  271,  275,  280,  284,  289,  293,  297,  302,  306,  311,  315,
    319,  324,  328,  332,  337,  341,  345,  349,  354,  358,  362,  367,  371,  375,  379,  384,  388,  392,  396,
    401,  409,  417,  425,  433,  441,  449,  458,  466,  474,  482,  490,  498,  506,  514,  523,  531,  539,  547,
    555,  563,  571,  579,  588,  596,  604,  616,  628,  640,  652,  664,  676,  688,  700,  713,  725,  737,  749,
    761,  773,  785,  797,  809,  825,  841,  857,  873,  889,  905,  922,  938,  954,  970,  986,  1002, 1018, 1038,
    1058, 1078, 1098, 1118, 1138, 1158, 1178, 1198, 1218, 1242, 1266, 1290, 1314, 1338, 1362, 1386, 1411, 1435, 1463,
    1491, 1519, 1547, 1575, 1603, 1631, 1663, 1695, 1727, 1759, 1791, 1823, 1859, 1895, 1931, 1967, 2003, 2039, 2079,
    2119, 2159, 2199, 2239, 2283, 2327, 2371, 2415, 2459, 2507, 2555, 2603, 2651, 2703, 2755, 2807, 2859, 2915, 2971,
    3027, 3083, 3143, 3203, 3263, 3327, 3391, 3455, 3523, 3591, 3659, 3731, 3803, 3876, 3952, 4028, 4104, 4184, 4264,
    4348, 4432, 4516, 4604, 4692, 4784, 4876, 4972, 5068, 5168, 5268, 5372, 5476, 5584, 5692, 5804, 5916, 6032, 6148,
    6268, 6388, 6512, 6640, 6768, 6900, 7036, 7172, 7312,
};

// inv_transforms.c:3392-3409, CONFIG=1 surface
static const int16_t ac_qlookup_12_QTX[256] = {
    4,     13,    19,    27,    35,    44,    54,    64,    75,    87,    99,    112,   126,   139,   154,   168,
    183,   199,   214,   230,   247,   263,   280,   297,   314,   331,   349,   366,   384,   402,   420,   438,
    456,   475,   493,   511,   530,   548,   567,   586,   604,   623,   642,   660,   679,   698,   716,   735,
    753,   772,   791,   809,   828,   846,   865,   884,   902,   920,   939,   957,   976,   994,   1012,  1030,
    1049,  1067,  1085,  1103,  1121,  1139,  1157,  1175,  1193,  1211,  1229,  1246,  1264,  1282,  1299,  1317,
    1335,  1352,  1370,  1387,  1405,  1422,  1440,  1457,  1474,  1491,  1509,  1526,  1543,  1560,  1577,  1595,
    1627,  1660,  1693,  1725,  1758,  1791,  1824,  1856,  1889,  1922,  1954,  1987,  2020,  2052,  2085,  2118,
    2150,  2183,  2216,  2248,  2281,  2313,  2346,  2378,  2411,  2459,  2508,  2556,  2605,  2653,  2701,  2750,
    2798,  2847,  2895,  2943,  2992,  3040,  3088,  3137,  3185,  3234,  3298,  3362,  3426,  3491,  3555,  3619,
    3684,  3748,  3812,  3876,  3941,  4005,  4069,  4149,  4230,  4310,  4390,  4470,  4550,  4631,  4711,  4791,
    4871,  4967,  5064,  5160,  5256,  5352,  5448,  5544,  5641,  5737,  5849,  5961,  6073,  6185,  6297,  6410,
    6522,  6650,  6778,  6906,  7034,  7162,  7290,  7435,  7579,  7723,  7867,  8011,  8155,  8315,  8475,  8635,
    8795,  8956,  9132,  9308,  9484,  9660,  9836,  10028, 10220, 10412, 10604, 10812, 11020, 11228, 11437, 11661,
    11885, 12109, 12333, 12573, 12813, 13053, 13309, 13565, 13821, 14093, 14365, 14637, 14925, 15213, 15502, 15806,
    16110, 16414, 16734, 17054, 17390, 17726, 18062, 18414, 18766, 19134, 19502, 19886, 20270, 20670, 21070, 21486,
    21902, 22334, 22766, 23214, 23662, 24126, 24590, 25070, 25551, 26047, 26559, 27071, 27599, 28143, 28687, 29247,
};


// ===========================================================================
// P4-10: independent 10-bit HBD header + qtx table oracle.
// expected_p4hbd.txt:
//   - hbd_hdr_<dims>_420_q100: complete TD + SPS + OBU_FRAME streams for 10-bit
//     MAIN-profile 4:2:0 keyframes (high_bitdepth = 1; no twelve_bit bit; the
//     rest of the SPS is the q100 shape), tile bytes synthetic (as the P4-9
//     header cells). Replayed by src/l8_bitstream/tests/test_p4_10_hbd.cpp
//     through the generic stream writer (StreamConfig.encoderBitDepth = 10).
//   - qtx10_dc / qtx10_ac / qtx12_dc / qtx12_ac: all 256 qindex values of the
//     reference 10/12-bit qtx tables (inv_transforms.c:3375-3464, CONFIG=1
//     surface). Replayed by src/l15_rc/tests/test_p4_10_qtx.cpp against
//     l15_rc::dcQuantQtx / acQuantQtx (all 256 entries per table).
// ===========================================================================
static int svtd_p4hbd_drive(void) {
    static const uint8_t t_h64[] = {0x00, 0x01};
    static const uint8_t t_h128[] = {0x11, 0x22, 0x33};
    static const SvtdP4Cell cells[] = {
        {"hbd_hdr_64x64_420_q100", 64, 64, 64, 64, 64, 64, 0, 8, 1, 0, 100, 1,
         {t_h64, 0}, {2, 0}, 0, 0, 10},
        {"hbd_hdr_128x128_420_q100", 128, 128, 128, 128, 128, 128, 0, 8, 1, 0, 100, 1,
         {t_h128, 0}, {3, 0}, 0, 0, 10},
    };
    const int ncells = (int)(sizeof(cells) / sizeof(cells[0]));
    for (int ci = 0; ci < ncells; ++ci) {
        const SvtdP4Cell* c = &cells[ci];
        uint8_t tu[512];
        memset(tu, 0, sizeof(tu));
        uint32_t offset = 0;
        svt_aom_encode_td_av1(tu + offset);
        offset += 2;
        offset += svtd_p4_write_sps(tu + offset, c);
        offset += svtd_p4_frame_obu(tu + offset, c, 0);
        printf("%s %u", c->id, offset);
        for (uint32_t k = 0; k < offset; ++k) printf(" %02x", tu[k]);
        printf("\n");
    }
    printf("qtx10_dc");
    for (int i = 0; i < 256; ++i) printf(" %d", (int)dc_qlookup_10_QTX[i]);
    printf("\nqtx10_ac");
    for (int i = 0; i < 256; ++i) printf(" %d", (int)ac_qlookup_10_QTX[i]);
    printf("\nqtx12_dc");
    for (int i = 0; i < 256; ++i) printf(" %d", (int)dc_qlookup_12_QTX[i]);
    printf("\nqtx12_ac");
    for (int i = 0; i < 256; ++i) printf(" %d", (int)ac_qlookup_12_QTX[i]);
    printf("\n");
    return 0;
}
