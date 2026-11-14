// l14_utility - the A13 math utility surface: the mathutils.h family and
// the scalar helpers of definitions.h/utility.h.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/mathutils.h.
// LANDED so far (MU1): linsolve. The reference keeps these static INLINE
// in a header so every includer carries its own copy; per-TU copies
// already landed: l9 noise_model.cpp (AN16, linsolve only), l17 ransac.cpp
// (A3W, linsolve + the least-squares trio) - those stay; this is the
// shared landing.
#pragma once

#include <cstdint>
#include <utility.h>

namespace l14_utility {

// ------------------------------------------------------------------
// utility.h macros, definition-only batch (U2b). The reference carries
// these as macros at utility.h:103-:119 and :141-:148; the port carries
// them as constexpr helpers.
// ------------------------------------------------------------------

// BITDEPTH_MIDRANGE_VALUE - utility.h:103.
constexpr std::int32_t bitdepthMidrangeValue(std::int32_t precision) {
    return 1 << (precision - 1);
}

// EB_DIFF_SQR - utility.h:106.
template <typename T>
constexpr T ebDiffSqr(T a, T b) {
    return (a - b) * (a - b);
}

// SIGN - utility.h:109.
constexpr std::int32_t signOf(std::int32_t a, std::int32_t b) {
    return (a - b) < 0 ? -1 : ((a - b) > 0 ? 1 : 0);
}

// UNSIGNED_DEC - utility.h:111-:113.
constexpr std::int32_t unsignedDec(std::int32_t x) {
    return x > 0 ? x - 1 : 0;
}

// CIRCULAR_ADD - utility.h:114.
constexpr std::int32_t circularAdd(std::int32_t x, std::int32_t max) {
    return x >= max ? x - max : (x < 0 ? max + x : x);
}

// CIRCULAR_ADD_UNSIGNED - utility.h:115.
constexpr std::uint32_t circularAddUnsigned(std::uint32_t x, std::uint32_t max) {
    return x >= max ? x - max : x;
}

// CEILING - utility.h:116.
constexpr std::int32_t ceiling(std::int32_t x, std::int32_t base) {
    return ((x + base - 1) / base) * base;
}

// POW2_CHECK - utility.h:117: x is a power of two iff x == x & -x.
constexpr bool pow2Check(std::int32_t x) {
    return x == (x & (-x));
}

// ROUND_UP_MUL_8 - utility.h:118.
constexpr std::int32_t roundUpMul8(std::int32_t x) {
    return x + ((8 - (x & 0x7)) & 0x7);
}

// ROUND_UP_MULT - utility.h:119 (power-of-two mult).
constexpr std::int32_t roundUpMult(std::int32_t x, std::int32_t mult) {
    return x + ((mult - (x & (mult - 1))) & (mult - 1));
}

// FLOOR_POW2 - utility.h:122-:129 (the OR-shift trick, value form).
constexpr std::uint32_t floorPow2(std::uint32_t x) {
    x |= (x >> 1);
    x |= (x >> 2);
    x |= (x >> 4);
    x |= (x >> 8);
    x |= (x >> 16);
    return x - (x >> 1);
}

// CEIL_POW2 - utility.h:132-:140.
constexpr std::uint32_t ceilPow2(std::uint32_t x) {
    x -= 1;
    x |= (x >> 1);
    x |= (x >> 2);
    x |= (x >> 4);
    x |= (x >> 8);
    x |= (x >> 16);
    return x + 1;
}

// LOG2F_8 - utility.h:141-:148: the 0..6 cascade saturating at 64.
constexpr std::uint32_t log2f8(std::uint32_t x) {
    return x < 0x0002u ? 0u : x < 0x0004u ? 1u : x < 0x0008u ? 2u : x < 0x0010u ? 3u : x < 0x0020u ? 4u
                                                      : x < 0x0040u ? 5u
                                                                    : 6u;
}

// MAX_UNSIGNED_VALUE / MAX_SIGNED_VALUE / CONST_SQRT2 - utility.h:163/:165/:166.
constexpr std::uint32_t kMaxUnsignedValue = ~0u;
constexpr std::int32_t kMaxSignedValue = static_cast<std::int32_t>(~0u >> 1);
constexpr double kConstSqrt2 = 1.4142135623730950488016887242097;

// FLOAT2FP / FP2FLOAT - utility.h:226/:229-:230.
template <typename FP>
constexpr FP float2fp(double x_float, std::int32_t base_move) {
    return static_cast<FP>(x_float * static_cast<double>(static_cast<FP>(1) << base_move));
}

template <typename FP>
constexpr double fp2float(FP x_fp, std::int32_t base_move) {
    return static_cast<double>(x_fp) / static_cast<double>(static_cast<FP>(1) << base_move);
}

// linsolve - mathutils.h:22-65 verbatim. Solves Ax = b, where x and b are
// column vectors of size nx1 and A is nxn. Returns 1 on success, 0 when a
// pivot magnitude falls below tiny_near_zero (singular).
std::int32_t linsolve(std::int32_t n, double* A, std::int32_t stride, double* b, double* x);

// leastSquares* - mathutils.h:90-108 verbatim: the three-step least-squares
// process for n-dim x minimizing |Ax - b|^2; mat/y are the A'A / A'b
// accumulators.
void leastSquaresInit(double* mat, double* y, int n);
void leastSquaresAccumulate(double* mat, double* y, const double* a, double b, int n);
std::int32_t leastSquaresSolve(double* mat, double* y, double* x, int n);

// multiplyMat - mathutils.h:111-125 verbatim: res = m1 * m2, m1 is
// m1_rows x inner_dim, m2 is inner_dim x m2_cols.
void multiplyMat(const double* m1, const double* m2, double* res, std::int32_t m1_rows, std::int32_t inner_dim,
                 std::int32_t m2_cols);

// ------------------------------------------------------------------
// definitions.h / utility.h scalar helpers (MU2). Only the NOT-yet-
// landed helpers land here; per-TU copies already landed elsewhere are
// named in the commit and NOT re-ported (roundPowerOfTwo*/clamp*,
// clipPixel*, negativeToZero, divideAndRound, clip3, roundUv,
// ebAbsDiff).
// ------------------------------------------------------------------

// IS_POWER_OF_TWO - definitions.h:470 verbatim body. Quirk pinned: x=0
// returns TRUE ((0 & -1) == 0), as the reference macro does.
template <typename T>
constexpr bool isPowerOfTwo(T x) {
    return (x & (x - 1)) == 0;
}

// RIGHT_SIGNED_SHIFT - definitions.h:547 verbatim: shift right or left
// depending on the sign of n.
template <typename T>
constexpr T rightSignedShift(T value, int n) {
    return n < 0 ? (value << (-n)) : (value >> n);
}

// mem_put_le16/24/32 - definitions.h:562-:584 verbatim: little-endian
// byte stores of the low bits of val.
void memPutLe16(void* vmem, std::int32_t val);
void memPutLe24(void* vmem, std::int32_t val);
void memPutLe32(void* vmem, std::int32_t val);

// svt_numbits - definitions.h:649-:654 verbatim: the portable branchless
// popcount.
int svtNumbits(unsigned int x);

// svt_log2f_safe - definitions.h:591 verbatim: getMsb((x) | 1). getMsb is
// the landed U1 portable body (utility.cpp, definitions.h:628-:644).
int svtLog2fSafe(std::uint32_t x);

// DIVIDE_AND_CEIL - utility.h:97 verbatim (DIVIDE_AND_ROUND :96 landed
// with A6C in l6_pipeline; its l14 twin is NOT re-ported).
constexpr std::int32_t divideAndCeil(std::int32_t x, std::int32_t y) {
    return (x + (y - 1)) / y;
}

// CLIP3EQ - utility.h:102 verbatim shape. FINDING: observationally
// identical to clip3 for pure inputs; the reference carries both because
// the macros double-evaluate their arguments.
constexpr std::int32_t clip3eq(std::int32_t min_val, std::int32_t max_val, std::int32_t a) {
    return (a <= min_val) ? min_val : ((a >= max_val) ? max_val : a);
}

// TWO_D_INDEX - utility.h:150 verbatim.
constexpr std::int32_t twoDIndex(std::int32_t x, std::int32_t y, std::int32_t stride) {
    return (y * stride) + x;
}

// MAX / MIN - utility.h:98-:99 verbatim bodies.
template <typename T>
constexpr T max(T x, T y) {
    return x > y ? x : y;
}
template <typename T>
constexpr T min(T x, T y) {
    return x < y ? x : y;
}

// SQR - utility.h:107 verbatim body.
template <typename T>
constexpr T sqr(T x) {
    return x * x;
}

// MIN_UNSIGNED_VALUE / MIN_SIGNED_VALUE - utility.h:162-:164. The
// reference expression ~0 - ((signed)(~0u >> 1)) evaluates to INT_MIN.
constexpr std::uint32_t kMinUnsignedValue = 0;
constexpr std::int32_t kMinSignedValue = ~0 - static_cast<std::int32_t>(~0u >> 1);

// mini_gop_offset - utility.h:171-:172 verbatim table; the size is
// MAX_HIERARCHICAL_LEVEL(6, Source/API/EbSvtAv1Enc.h:34) -
// MIN_HIERARCHICAL_LEVEL(1, utility.h:171).
constexpr std::uint32_t kMiniGopOffsetCount = 5;
extern const std::uint8_t miniGopOffset[5];

// ------------------------------------------------------------------
// common_utils.c/h remnants (CU1).
// ------------------------------------------------------------------

// TxSize - definitions.h:951-:983 verbatim order. Mirror deviation: l14
// carries its own mirror (the BlockSize mirror precedent in utility.h);
// the entropy::TxSize copies live in l7 and the transform::TxSize in l3,
// neither linkable from l14 (they are added before l6 which links l14).
enum TxSize {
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
    TX_SIZES_ALL,
    TX_SIZES = TX_4X8,
    TX_SIZES_LARGEST = TX_64X64,
    TX_INVALID = 255
};

// Dep twins, DUPLICATED from the landed l6 A6C surface (l14 cannot link
// l6: l6 links l14) - the SYM1 wb-trio / A3M svt_mv_cost precedent:
// blocksize_to_txsize (common_utils.c:214-:237, indexed by
// BLOCK_SIZES_ALL), tx_depth_to_tx_size (common_utils.c:95-:115, [3]
// [BLOCK_SIZES_ALL]), av1_get_adjusted_tx_size (common_utils.h:100-:113).
extern const TxSize blocksizeToTxsize[BLOCK_SIZES_ALL];
extern const TxSize txDepthToTxSize[3][22];
TxSize av1GetAdjustedTxSize(TxSize tx_size);

// eb_sub_tx_size_map - common_utils.c:73-:93 verbatim (the only
// common_utils.c table not landed elsewhere: grep-verified 0 hits for
// ebSubTxSizeMap before this slice).
extern const TxSize ebSubTxSizeMap[TX_SIZES_ALL];

// av1_get_tx_size - common_utils.h:152-:163 verbatim: plane 0 reads
// tx_depth_to_tx_size, plane > 0 folds the 4:2:0 plane bsize through
// blocksize_to_txsize + av1_get_adjusted_tx_size.
TxSize av1GetTxSize(std::int32_t bsize, int tx_depth, int plane);

// ------------------------------------------------------------------
// random.h (RA1). The reference keeps these static INLINE in a header;
// the port carries one copy here.
// ------------------------------------------------------------------

// ------------------------------------------------------------------
// definitions.h scalar helpers, remaining surface (D1). Only the
// NOT-yet-landed helpers land here; per-TU copies already landed
// elsewhere are named and NOT re-ported (roundPowerOfTwoSigned/64 at
// l17/l4/l5/l6, roundUv, svtCtz at l6 pd_helpers, _MVXT/_MVYT at l5
// motion_search file-local, DIFF_FACTOR family at l17).
// ------------------------------------------------------------------

// svt_ctzll - definitions.h:614-:624, the _MSC_VER branch (the build's
// branch): count trailing zeros of a 64-bit value via _BitScanForward64.
// x must be != 0 (the reference has no guard; callers guarantee it).
int svtCtzll(std::uint64_t x);

// ALIGN_POWER_OF_TWO - definitions.h:996 verbatim.
constexpr std::int32_t alignPowerOfTwo(std::int32_t value, std::int32_t n) {
    return (value + ((1 << n) - 1)) & ~((1 << n) - 1);
}

// ADD_OFFSET_OR_NULL - definitions.h:1005 verbatim: base + offset, or
// nullptr when the base is null.
template <typename T>
constexpr T addOffsetOrNull(T base, std::int32_t offset) {
    return base ? base + offset : nullptr;
}

// AOM_LEFT_TOP_MARGIN_PX / AOM_LEFT_TOP_MARGIN_SCALED - definitions.h:81-:82
// verbatim. The constants the macros fold: AOM_INTERP_EXTEND (definitions.h:80),
// AOM_BORDER_IN_PIXELS (pic_buffer_desc.h:229, 288) and SCALE_SUBPEL_BITS
// (definitions.h:441).
constexpr std::int32_t kAomInterpExtend = 4;
constexpr std::int32_t kAomBorderInPixels = 288;
constexpr std::int32_t kScaleSubpelBits = 10;
constexpr std::int32_t aomLeftTopMarginPx(std::int32_t subsampling) {
    return (kAomBorderInPixels >> subsampling) - kAomInterpExtend;
}
constexpr std::int32_t aomLeftTopMarginScaled(std::int32_t subsampling) {
    return aomLeftTopMarginPx(subsampling) << kScaleSubpelBits;
}

// IS_SFRAME_FLEXIBLE_INSERT - definitions.h:2184-:2185 verbatim. The two
// modes are the EbSFrameMode API enum (EbSvtAv1Enc.h:166-:169):
// SFRAME_FLEXIBLE_BASE = 3, SFRAME_DEC_POSI_BASE = 4.
constexpr std::int32_t kSframeFlexibleBase = 3;
constexpr std::int32_t kSframeDecPosiBase = 4;
constexpr bool isSframeFlexibleInsert(std::int32_t mode) {
    return mode == kSframeFlexibleBase || mode == kSframeDecPosiBase;
}

// AOM_BLEND_A64_ROUND_BITS / AOM_BLEND_A64_MAX_ALPHA - definitions.h:1247-:1248.
constexpr std::int32_t kAomBlendA64RoundBits = 6;
constexpr std::int32_t kAomBlendA64MaxAlpha = 1 << kAomBlendA64RoundBits;  // 64

// AOM_BLEND_A64 - definitions.h:1250-:1253 verbatim: the alpha-weighted
// two-tap blend folded through ROUND_POWER_OF_TWO (definitions.h:457,
// ((value + ((1 << n) >> 1))) >> n) at n = 6.
constexpr std::int32_t aomBlendA64(std::int32_t a, std::int32_t v0, std::int32_t v1) {
    return (a * v0 + (kAomBlendA64MaxAlpha - a) * v1 + ((1 << kAomBlendA64RoundBits) >> 1)) >>
           kAomBlendA64RoundBits;
}

// AOM_BLEND_AVG - definitions.h:1254 verbatim: the plain two-tap average.
constexpr std::int32_t aomBlendAvg(std::int32_t v0, std::int32_t v1) {
    return (v0 + v1 + ((1 << 1) >> 1)) >> 1;
}

// IS_2D_TRANSFORM - definitions.h:1101 verbatim. IDTX is the 9th entry of
// the TxType enum (definitions.h:1020-:1047: DCT_DCT = 0 .. FLIPADST_ADST
// = 8, IDTX = 9, the 1D types after).
constexpr std::int32_t kIdtx = 9;
constexpr bool is2dTransform(std::int32_t tx_type) {
    return tx_type < kIdtx;
}

// FWD_RF_OFFSET / BWD_RF_OFFSET - definitions.h:1393-:1394 verbatim.
// LAST_FRAME = 1 and BWDREF_FRAME = 5 from the frame-type enum
// (definitions.h:1357-:1386: NONE_FRAME = -1, INTRA_FRAME = 0, LAST_FRAME
// = 1, LAST2 = 2, LAST3 = 3, GOLDEN = 4, BWDREF = 5, ALTREF2 = 6,
// ALTREF = 7).
constexpr std::int32_t kLastFrame = 1;
constexpr std::int32_t kBwdrefFrame = 5;
constexpr std::int32_t fwdRfOffset(std::int32_t ref) {
    return ref - kLastFrame;
}
constexpr std::int32_t bwdRfOffset(std::int32_t ref) {
    return ref - kBwdrefFrame;
}

// lcg_next - random.h:23-:26 verbatim: advance and return the full
// 32-bit state.
std::uint32_t lcgNext(std::uint32_t* state);

// lcg_rand16 - random.h:29-:31 verbatim: [0, 32768).
std::uint32_t lcgRand16(std::uint32_t* state);

// lcg_randint - random.h:38-:41 verbatim: [0, n) via the top 32 bits.
std::uint32_t lcgRandint(std::uint32_t* state, std::uint32_t n);

// lcg_randrange - random.h:44-:47 verbatim: [lo, hi).
std::uint32_t lcgRandrange(std::uint32_t* state, std::uint32_t lo, std::uint32_t hi);

// definitions.h INLINE helpers, remaining surface (D1c). Only the
// NOT-yet-landed helpers land here; per-TU copies already landed elsewhere
// are named in the commit and NOT re-ported (is_intra_mode/is_inter_mode/
// is_inter_compound_mode/is_inter_singleref_mode at l6/l16, clamp*/fclamp/
// clip_pixel* at l6/l10/l15/l17).

// CandClass - definitions.h:766-:774 verbatim. The l14 mirror precedent
// (the TxSize mirror above): l14 cannot link l6/l16 (they link l14).
enum CandClass {
    CAND_CLASS_0,
    CAND_CLASS_1,
    CAND_CLASS_2,
    CAND_CLASS_3,
    CAND_CLASS_4,
    CAND_CLASS_TOTAL
};

// is_intra_class - definitions.h:784-:786 verbatim. If adding a class,
// the reference's own comment (:765) requires updating this function and
// MD_STAGE_NICS.
constexpr bool isIntraClass(CandClass c) {
    return (c == CAND_CLASS_0 || c == CAND_CLASS_3 || c == CAND_CLASS_4);
}

// is_valid_seq_level_idx - definitions.h:1457-:1470 verbatim. Level 31
// plus the < 24 band minus the ten undefined levels.
constexpr std::int32_t isValidSeqLevelIdx(std::uint8_t seq_level_idx) {
    return seq_level_idx == 31 || (seq_level_idx < 24 && seq_level_idx != 2 && seq_level_idx != 3 &&
                                   seq_level_idx != 6 && seq_level_idx != 7 && seq_level_idx != 10 &&
                                   seq_level_idx != 11 && seq_level_idx != 20 && seq_level_idx != 21 &&
                                   seq_level_idx != 22 && seq_level_idx != 23);
}

// Plane - definitions.h:683 verbatim. MAX_PLANES is the enum sentinel.
enum Plane {
    PLANE_Y,
    PLANE_U,
    PLANE_V,
    MAX_PLANES
};
constexpr std::int32_t kMaxPlanes = MAX_PLANES;

// ColorConfig - the API struct EbColorConfig (API/EbSvtAv1.h:197-:232),
// MINIMAL carry: only the one field av1_num_planes reads (named deviation,
// the RestorationInfo precedent in picmgmt.h). av1_num_planes -
// definitions.h:720-:722 verbatim.
struct ColorConfig {
    bool monoChrome;
};
std::int32_t av1NumPlanes(const ColorConfig* color_info);

// get_stats_buf_size - encoder.h:119-:122 verbatim: if lookahead is
// enabled return num_lap_buffers else num_lag_buffers. The reference's
// only caller is encode_context.c:22 (num_lap_buffers, MAX_LAG_BUFFERS).
constexpr std::int32_t getStatsBufSize(std::int32_t numLapBuffer, std::int32_t numLagBuffer) {
    return numLapBuffer > 0 ? numLapBuffer + 1 : numLagBuffer;
}

// lcg_pick - random.h:56-:76 verbatim: k distinct values from
// {0..n-1} by resampling.
void lcgPick(int n, int k, int* out, unsigned int* seed);

}  // namespace l14_utility
