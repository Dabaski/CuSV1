#pragma once

#include <cstdint>

#include "restoration.h"

// A8E RP: the DRIVER spans of restoration_pick.c land in this header's
// tail (the RestSearchCtxt carrier + the search/finish/seg drivers, one
// slice per span group). The SgFilterCtrls minimal carry below gains
// enabled/use_chroma in RP1 (the search drivers gate on them).

// A8R (A8 campaign): 1:1 port of the PURE-MATH spans of
// third_party/SVT-AV1/Source/Lib/Codec/restoration_pick.c:
//   svt_av1_lowbd_pixel_proj_error_c :161-:226,
//   svt_av1_highbd_pixel_proj_error_c :228-:299 (uint16 planes aliased
//   through the uint8 params; MC1 sseHighbd precedent, named deviation),
//   get_pixel_proj_error :301-:322 (the CONFIG_ENABLE_HIGH_BIT_DEPTH=0
//   shape: use_highbitdepth is UNUSED and the lowbd path always runs),
//   finer_search_pixel_proj_error :324-:420,
//   svt_get_proj_subspace_c :422-:510,
//   encode_xq :512-:524,
//   apply_sgr :526-:552,
//   search_selfguided_restoration :554-:630,
//   count_sgrproj_bits :634-:650,
//   svt_av1_compute_stats_c :652-:690,
//   svt_av1_compute_stats_highbd_c :692-:743 (EbBitDepth folded to its
//   integer values 8/10/12, API/EbSvtAv1Formats.h:102-:105; named
//   deviation),
//   wrap_index :745-:750,
//   linsolve_wiener :752-:796,
//   update_a_sep_sym :798-:848,
//   update_b_sep_sym :850-:899,
//   wiener_decompose_sep_sym :901-:932,
//   compute_score :934-:971,
//   finalize_sym_filter :973-:1003,
//   count_wiener_bits :1005-:1039.
// CARRIED DEPENDENCIES (not restoration_pick.c lines): find_average /
// find_average_highbd are static INLINE in the reference HEADER
// restoration_pick.h:21-:43; the count chain
// svt_aom_count_primitive_refsubexpfin (entropy_coding.c:2992-:2994) needs
// recenter_nonneg :2842-:2850, recenter_finite_nonneg :2854-:2860,
// svt_aom_count_primitive_quniform :2891-:2898,
// svt_aom_count_primitive_subexpfin :2947-:2970 - ported here file-local
// because the l7 entropy surface does not export them (grep-verified); the
// per-module duplication precedent is l13 palette.cpp av1CeilLog2.
// PARKED (named, port nothing): the RestSearchCtxt/rsc driver functions -
// sse_part_extractors/sse_restoration_unit :33-:52 (Yv12BufferConfig-walled),
// rsc_on_tile :85-:93, reset_rsc :95-:98, init_rsc_seg :100-:121,
// try_restoration_unit_seg :123-:159, finer_tile_search_wiener_seg
// :1041-:1152, search_switchable :1154-:1218, copy_unit_info :1220-:1229,
// rest_tiles_in_plane :1231-:1234, search_sgrproj_seg :1237-:1273,
// search_sgrproj_finish :1276-:1303, search_wiener_seg :1306-:1380,
// search_wiener_finish :1383-:1430, search_norestore_seg :1432-:1441,
// search_norestore_finish :1444-:1455, search_rest_type_finish :1458-:1467,
// restoration_seg_search :1474-:1556, rest_finish_search :1561-:1646.
// Coverage-only slice: moves no conformance count, touches no bitstream;
// the restoration header surface stays disabled (enable_restoration 0).

namespace l10_filters {

namespace restoration_pick {

// WIENER_HALFWIN / WIENER_HALFWIN1 / WIENER_WIN / WIENER_WIN2 /
// WIENER_WIN_CHROMA (restoration.h:115-:124).
constexpr std::int32_t wienerHalfwin   = 3;
constexpr std::int32_t wienerHalfwin1  = wienerHalfwin + 1;
constexpr std::int32_t wienerWin       = 2 * wienerHalfwin + 1;
constexpr std::int32_t wienerWin2      = wienerWin * wienerWin;
constexpr std::int32_t wienerWinChroma = wienerWin - 2;

// SGRPROJ_PRJ_MIN0/MAX0/MIN1/MAX1 (restoration.h:101-:104) and
// SGRPROJ_PARAMS_BITS (:90) / SGRPROJ_PRJ_SUBEXP_K (:106).
constexpr std::int32_t sgrprojPrjMin0    = -(1 << restoration::sgrprojPrjBits) * 3 / 4;
constexpr std::int32_t sgrprojPrjMax0    = sgrprojPrjMin0 + (1 << restoration::sgrprojPrjBits) - 1;
constexpr std::int32_t sgrprojPrjMin1    = -(1 << restoration::sgrprojPrjBits) / 4;
constexpr std::int32_t sgrprojPrjMax1    = sgrprojPrjMin1 + (1 << restoration::sgrprojPrjBits) - 1;
constexpr std::int32_t sgrprojParamsBits = 4;
constexpr std::int32_t sgrprojPrjSubexpK = 4;

// NUM_WIENER_ITERS (restoration_pick.c:29) and WIENER_TAP_SCALE_FACTOR
// (restoration_pick.c:31), the working precision of the wiener taps.
constexpr std::int32_t numWienerIters    = 5;
constexpr std::int64_t wienerTapScaleFactor = 1 << 16;

// The WIENER_FILT_* tap family (restoration.h:125-:151): precision, the
// three free-tap midvalues/bits, the derived MINV/MAXV ranges and the
// per-tap subexpfin k.
constexpr std::int32_t wienerFiltPrecBits = 7;
constexpr std::int32_t wienerFiltStep     = 1 << wienerFiltPrecBits;
constexpr std::int32_t wienerFiltTap0Midv = 3;
constexpr std::int32_t wienerFiltTap1Midv = -7;
constexpr std::int32_t wienerFiltTap2Midv = 15;
constexpr std::int32_t wienerFiltTap0Bits = 4;
constexpr std::int32_t wienerFiltTap1Bits = 5;
constexpr std::int32_t wienerFiltTap2Bits = 6;
constexpr std::int32_t wienerFiltTap0Minv = wienerFiltTap0Midv - (1 << wienerFiltTap0Bits) / 2;
constexpr std::int32_t wienerFiltTap1Minv = wienerFiltTap1Midv - (1 << wienerFiltTap1Bits) / 2;
constexpr std::int32_t wienerFiltTap2Minv = wienerFiltTap2Midv - (1 << wienerFiltTap2Bits) / 2;
constexpr std::int32_t wienerFiltTap0Maxv = wienerFiltTap0Midv - 1 + (1 << wienerFiltTap0Bits) / 2;
constexpr std::int32_t wienerFiltTap1Maxv = wienerFiltTap1Midv - 1 + (1 << wienerFiltTap1Bits) / 2;
constexpr std::int32_t wienerFiltTap2Maxv = wienerFiltTap2Midv - 1 + (1 << wienerFiltTap2Bits) / 2;
constexpr std::int32_t wienerFiltTap0SubexpK = 1;
constexpr std::int32_t wienerFiltTap1SubexpK = 2;
constexpr std::int32_t wienerFiltTap2SubexpK = 3;

// wrap_index (restoration_pick.c:745-:750): fold an index in
// [0, wiener_win-1] onto the first (wiener_win>>1)+1 taps (the symmetric
// half). File-local static INLINE in the reference; exported for direct
// testability (named deviation, LR1 boxsum1 precedent).
std::int32_t wrapIndex(std::int32_t i, std::int32_t wiener_win);

// find_average (restoration_pick.h:21-:31, the reference HEADER): the
// uint64 sum of the src window floored at (v_end-v_start)*(h_end-h_start),
// truncated to uint8. Static INLINE in the reference; exported (named
// deviation).
std::uint8_t findAverage(const std::uint8_t* src, std::int32_t h_start, std::int32_t h_end, std::int32_t v_start,
    std::int32_t v_end, std::int32_t stride);

// find_average_highbd (restoration_pick.h:33-:43): the uint16 twin.
// Static INLINE in the reference; exported (named deviation).
std::uint16_t findAverageHighbd(const std::uint16_t* src, std::int32_t h_start, std::int32_t h_end,
    std::int32_t v_start, std::int32_t v_end, std::int32_t stride);

// svt_av1_compute_stats_c (restoration_pick.c:652-:690): the wiener
// normal-equation statistics. M is wiener_win*wiener_win; H is
// wiener_win2*wiener_win2, filled on the upper triangle inside the walk and
// mirrored after. The average is taken over the DGD window.
// Non-static in the reference (rtcd-dispatched); ported under the reference
// name with the _c suffix dropped.
void computeStats(std::int32_t wiener_win, const std::uint8_t* dgd, const std::uint8_t* src, std::int32_t h_start,
    std::int32_t h_end, std::int32_t v_start, std::int32_t v_end, std::int32_t dgd_stride, std::int32_t src_stride,
    std::int64_t* M, std::int64_t* H);

// svt_av1_compute_stats_highbd_c (restoration_pick.c:692-:743): the uint16
// twin. The uint16 planes are ALIASED through the uint8 params (the
// reference's CONVERT_TO_SHORTPTR reads; MC1 sseHighbd precedent, named
// deviation). EbBitDepth is folded to its integer values (8/10/12,
// API/EbSvtAv1Formats.h:102-:105): the divider is 16 at 12, 4 at 10, else
// 1, applied to M and H after the walk.
void computeStatsHighbd(std::int32_t wiener_win, const std::uint8_t* dgd8, const std::uint8_t* src8,
    std::int32_t h_start, std::int32_t h_end, std::int32_t v_start, std::int32_t v_end, std::int32_t dgd_stride,
    std::int32_t src_stride, std::int64_t* M, std::int64_t* H, std::int32_t bit_depth);

// svt_av1_lowbd_pixel_proj_error_c (restoration_pick.c:161-:226): the
// four-branch SGR projection SSE - both filters, flt0 only, flt1 only, and
// the plain (dat - src) SSE fallback, selected by params->r[0]/r[1].
// Non-static in the reference (rtcd-dispatched); ported under the
// reference name with the _c suffix dropped.
std::int64_t lowbdPixelProjError(const std::uint8_t* src8, std::int32_t width, std::int32_t height,
    std::int32_t src_stride, const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t* flt0,
    std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride, const std::int32_t* xq,
    const restoration::SgrParamsType* params);

// svt_av1_highbd_pixel_proj_error_c (restoration_pick.c:228-:299): the
// uint16 twin. TRUNCATING shift form - v starts at
// 1 << (RST + PRJ - 1) and e = (v >> (RST + PRJ)) + d - s - which differs
// from the lowbd ROUND_POWER_OF_TWO form at v = +-(1 << (RST+PRJ-1))
// (pinned by test). The uint16 planes are ALIASED through the uint8 params
// (CONVERT_TO_SHORTPTR read; MC1 sseHighbd precedent, named deviation).
std::int64_t highbdPixelProjError(const std::uint8_t* src8, std::int32_t width, std::int32_t height,
    std::int32_t src_stride, const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t* flt0,
    std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride, const std::int32_t* xq,
    const restoration::SgrParamsType* params);

// get_pixel_proj_error (restoration_pick.c:301-:322): decode_xq then the
// projection. use_highbitdepth selects highbdPixelProjError on the real uint16
// planes and the lowbd path otherwise (the pinned reference's normal build has
// CONFIG_ENABLE_HIGH_BIT_DEPTH=1). File-local static in the reference; exported (named
// deviation).
std::int64_t getPixelProjError(const std::uint8_t* src8, std::int32_t width, std::int32_t height,
    std::int32_t src_stride, const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t use_highbitdepth,
    std::int32_t* flt0, std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride, std::int32_t* xqd,
    const restoration::SgrParamsType* params);

// encode_xq (restoration_pick.c:512-:524): the xq -> xqd inverse map with
// the per-branch clamps. Static INLINE in the reference; exported (named
// deviation).
void encodeXq(std::int32_t* xq, std::int32_t* xqd, const restoration::SgrParamsType* params);

// linsolve_wiener (restoration_pick.c:752-:796): Gaussian elimination with
// partial pivoting over int64, the LOSSY forward elimination
// (c / 256 * A / cd * 256 truncation chain) and the back-substitution at
// the WIENER_TAP_SCALE_FACTOR (1 << 16) tap scale. Returns 0 on a zero
// pivot (which the lossy elimination can produce for solvable systems -
// pinned by test). File-local static in the reference; exported (named
// deviation). A and b are CONSUMED (row-swapped/eliminated in place).
std::int32_t linsolveWiener(std::int32_t n, std::int64_t* A, std::int32_t stride, std::int64_t* b, std::int32_t* x);

// finer_search_pixel_proj_error (restoration_pick.c:324-:420): the xqd
// hill-climb - halving steps from start_step down to 1, per-tap negative
// then positive walks bounded by SGRPROJ_PRJ_MIN/MAX, the skip flag that
// abandons the remaining taps at a step once a negative move succeeded,
// and the continue-same-direction behavior at the highest step.
// xqd is CONSUMED (walked in place). use_highbitdepth is threaded UNUSED
// (the CONFIG_ENABLE_HIGH_BIT_DEPTH=0 shape, named deviation). File-local
// static in the reference; exported (named deviation).
std::int64_t finerSearchPixelProjError(const std::uint8_t* src8, std::int32_t width, std::int32_t height,
    std::int32_t src_stride, const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t use_highbitdepth,
    std::int32_t* flt0, std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride,
    std::int32_t start_step, std::int32_t* xqd, std::int8_t do_refine, const restoration::SgrParamsType* params);

// svt_get_proj_subspace_c (restoration_pick.c:422-:510): the least-squares
// projection subsolve - the double H/C accumulation (u = dat << RST, s =
// (src << RST) - u, f = flt - u), the /size normalization, then the three
// r-branches (scalar H11, scalar H00, full 2x2) with the 1e-8 ill-posed
// guard returning the {0, 0} default and rint at SGRPROJ_PRJ_BITS.
// The use_highbitdepth else-branch reads the uint16 planes ALIASED through
// the uint8 params (CONVERT_TO_SHORTPTR fold, named deviation).
// Non-static in the reference; ported under the reference name with the
// _c suffix dropped.
void getProjSubspace(const std::uint8_t* src8, std::int32_t width, std::int32_t height, std::int32_t src_stride,
    const std::uint8_t* dat8, std::int32_t dat_stride, std::int32_t use_highbitdepth, std::int32_t* flt0,
    std::int32_t flt0_stride, std::int32_t* flt1, std::int32_t flt1_stride, std::int32_t* xq,
    const restoration::SgrParamsType* params);

// apply_sgr (restoration_pick.c:526-:552): tile the restoration unit into
// pu_width x pu_height blocks (AOMMIN-truncated edges) and run the landed
// restoration::selfguidedRestoration on each. The flt planes share
// flt_stride across the WHOLE unit. Static INLINE in the reference;
// exported (named deviation).
void applySgr(std::int32_t sgr_params_idx, const std::uint8_t* dat8, std::int32_t width, std::int32_t height,
    std::int32_t dat_stride, std::int32_t use_highbd, std::int32_t bit_depth, std::int32_t pu_width,
    std::int32_t pu_height, std::int32_t* flt0, std::int32_t* flt1, std::int32_t flt_stride);

// SgFilterCtrls (av1_common.h:47-:56): the four per-plane search control
// arrays search_selfguided_restoration reads PLUS enabled/use_chroma
// (RP1 - the search drivers gate on them; the A8R minimal carry grows).
struct SgFilterCtrls {
    bool enabled;
    std::int8_t startEp[2];
    std::int8_t endEp[2];
    std::int8_t epInc[2];
    std::int8_t refine[2];
    bool useChroma;
};

// search_selfguided_restoration (restoration_pick.c:554-:630): the SGR
// search capstone - per ep in [start_ep, end_ep): apply_sgr into rstbuf
// (flt1 = flt0 + RESTORATION_UNITPELS_MAX, flt_stride = ((width+7)&~7)+8),
// svt_get_proj_subspace, encode_xq, then finer_search_pixel_proj_error at
// start_step 2; the (ep, xqd) with the best err wins. plane is normalized
// !!plane. Static in the reference; exported (named deviation). rstbuf
// needs 2 * RESTORATION_UNITPELS_MAX int32.
restoration::SgrprojInfo searchSelfguidedRestoration(const std::uint8_t* dat8, std::int32_t width,
    std::int32_t height, std::int32_t dat_stride, const std::uint8_t* src8, std::int32_t src_stride,
    std::int32_t use_highbitdepth, std::int32_t bit_depth, std::int32_t pu_width, std::int32_t pu_height,
    std::int32_t* rstbuf, SgFilterCtrls* ctrls, std::int32_t plane);

// The subexpfin COUNT chain, carried from entropy_coding.c because the l7
// entropy surface does not export it (grep-verified; per-module
// duplication precedent): recenter_nonneg :2842-:2850,
// recenter_finite_nonneg :2854-:2860, svt_aom_count_primitive_quniform
// :2891-:2898, svt_aom_count_primitive_subexpfin :2947-:2970,
// svt_aom_count_primitive_refsubexpfin :2992-:2994. All file-local static
// in the reference; exported for direct testability (named deviation).
std::int32_t countPrimitiveQuniform(std::uint16_t n, std::uint16_t v);
std::int32_t countPrimitiveSubexpfin(std::uint16_t n, std::uint16_t k, std::uint16_t v);
std::int32_t countPrimitiveRefsubexpfin(std::uint16_t n, std::uint16_t k, std::uint16_t ref, std::uint16_t v);

// count_sgrproj_bits (restoration_pick.c:634-:650): SGRPROJ_PARAMS_BITS
// plus one refsubexpfin count per active radius, over the
// SGRPROJ_PRJ_MIN/MAX-normalized xqd deltas. Static in the reference;
// exported (named deviation).
std::int32_t countSgrprojBits(restoration::SgrprojInfo* sgrproj_info, restoration::SgrprojInfo* ref_sgrproj_info);

// count_wiener_bits (restoration_pick.c:1005-:1039): one refsubexpfin
// count per free tap of each filter; at wiener_win == WIENER_WIN the tap0
// terms are added for BOTH vfilter and hfilter (2 per side), taps 1/2
// always. Static in the reference; exported (named deviation).
std::int32_t countWienerBits(std::int32_t wiener_win, restoration::WienerInfo* wiener_info,
    restoration::WienerInfo* ref_wiener_info);

// update_a_sep_sym (restoration_pick.c:798-:848): fix vector b, update
// vector a - the A[jj]/B[ll*halfwin1+kk] accumulation over the mc/hc row
// pointers (hc index j*win + i), the normalization-enforcement algebra on
// A/B, then linsolve at halfwin1-1 unknowns; on success a is the mirrored
// S with S[center] = WIENER_TAP_SCALE_FACTOR - 2*(symmetric taps); on
// linsolve failure a is UNTOUCHED. mc is win row pointers into M (row
// stride win); hc is win2 row pointers into H (row stride win2). Static
// in the reference; exported (named deviation).
void updateASepSym(std::int32_t wiener_win, std::int64_t** mc, std::int64_t** hc, std::int32_t* a, std::int32_t* b);

// update_b_sep_sym (restoration_pick.c:850-:899): fix vector a, update
// vector b - the twin with a[j] in the A[ii] accumulation, the hc row
// index i*win + j (NOT update_a's j*win + i) and the transposed
// B[jj*halfwin1 + ii] slot. On linsolve failure b is UNTOUCHED. Static in
// the reference; exported (named deviation).
void updateBSepSym(std::int32_t wiener_win, std::int64_t** Mc, std::int64_t** hc, std::int32_t* a, std::int32_t* b);

// wiener_decompose_sep_sym (restoration_pick.c:901-:932): seed a/b from
// the init_filt taps (WIENER_FILT_TAP0/1/2_MIDV and the derived center
// 106) scaled by WIENER_TAP_SCALE_FACTOR / WIENER_FILT_STEP = 512, offset
// by plane_off = (WIENER_WIN - wiener_win) >> 1, then NUM_WIENER_ITERS-1
// = 4 alternating (update_a, update_b) iterations. Static in the
// reference; exported (named deviation).
void wienerDecomposeSepSym(std::int32_t wiener_win, std::int64_t* M, std::int64_t* H, std::int32_t* a,
    std::int32_t* b);

// compute_score (restoration_pick.c:934-:971): the x'Ax - x'b quadratic
// form of the finalized taps against the normal equations, compared to
// the identity-filter score at the M/H center - the caller reverts to
// RESTORE_NONE when this is positive. P accumulates ab[k]*M[k] with two
// sequential /WIENER_FILT_STEP truncations, Q ab[k]*H[k][l]*ab[l] with
// four. Static in the reference; exported (named deviation). vfilt/hfilt
// are the finalized InterpKernel taps (only [0..2] read).
std::int64_t computeScore(std::int32_t wiener_win, std::int64_t* M, std::int64_t* H,
    restoration::WienerKernel vfilt, restoration::WienerKernel hfilt);

// finalize_sym_filter (restoration_pick.c:973-:1003): round the first
// halfwin tap-scaler entries into filter units (round-half-away-from-zero
// at WIENER_FILT_STEP / WIENER_TAP_SCALE_FACTOR), clamp per tap (at
// wiener_win == WIENER_WIN taps 0/1/2 clamp to their own ranges; else
// fi[2] = CLIP(fi[1], TAP2 range), fi[1] = CLIP(fi[0], TAP1 range),
// fi[0] = 0 - the UNCLAMPED fi[1] feeds fi[2], order pinned by test),
// then mirror and set fi[3] = -2*(fi[0]+fi[1]+fi[2]). Static in the
// reference; exported (named deviation).
void finalizeSymFilter(std::int32_t wiener_win, std::int32_t* f, restoration::WienerKernel fi);

// ---------------------------------------------------------------------------
// A8E RP1: the driver carriers + the rsc plumbing
// (restoration_pick.c:54-:121, :1220-:1234; restoration.h:243-:257,
// :347-:358; av1_common.h:32-:56; coding_unit.h:113-:118).
// ---------------------------------------------------------------------------

// WnFilterCtrls (av1_common.h:32-:45), verbatim.
struct WnFilterCtrls {
    bool enabled;
    std::uint8_t filterTapLvl; // 1 = Y-7tap/UV-5tap; 2 = 5/5; 3 = 3/3
    bool useRefinement;
    bool maxOneRefinementStep;
    bool usePrevFrameCoeffs;
    bool useChroma;
};

// The Yv12BufferConfig surface the drivers consume: per-plane buffers +
// the [is_uv]-indexed strides/crop dims (the reference's crop_widths[2]).
struct RestFrame {
    std::uint8_t* buf[3];
    std::int32_t stride[2];
    std::int32_t cropWidth[2];
    std::int32_t cropHeight[2];
};

// The threaded Av1Common + child_pcs + ppcs surface of the restoration
// search drivers (av1_common.h:58-:89), one field per consumed reference
// field (the DeblockContext pattern).
struct RestCm {
    restoration::FrameSize frmSize; // cm->frm_size
    std::int32_t subsamplingX;
    std::int32_t subsamplingY;
    std::int32_t bitDepth;
    std::int32_t useHighbd;
    std::int32_t useBoundariesInRestSearch;
    WnFilterCtrls wnFilterCtrls;
    SgFilterCtrls sgFilterCtrls;
    const RestFrame* frameToShow; // cm->frame_to_show
    std::int32_t* rstEndStripe; // cm->child_pcs->rst_end_stripe
    restoration::RestorationInfo rstInfo[3]; // cm->child_pcs->rst_info[plane]
    bool frameIsIntraOnly; // frame_is_intra_only(cm->child_pcs->ppcs)
    std::uint32_t pictureNumber; // ppcs->picture_number
};

// The Macroblock surface (coding_unit.h:113-:118), verbatim fields.
struct RestMb {
    std::int32_t rdmult;
    std::int32_t switchableRestoreCost[4]; // RESTORE_SWITCHABLE_TYPES
    std::int32_t wienerRestoreCost[2];
    std::int32_t sgrprojRestoreCost[2];
};

// RestUnitSearchInfo (restoration.h:347-:358), verbatim fields.
// C4324 (alignment padding from the WienerInfo alignas) expected - the
// landed restoration.h pragma pattern.
#pragma warning(push)
#pragma warning(disable : 4324)
struct RestUnitSearchInfo {
    restoration::WienerInfo wiener;
    restoration::SgrprojInfo sgrproj;
    std::int64_t sse[3]; // [RESTORE_SWITCHABLE_TYPES]
    restoration::RestorationType bestRtype[3]; // [RESTORE_TYPES - 1]
};

// The sse_part_extractors call-site wall (restoration_pick.c:38-:47, the
// svt_psnr.c _part trio - the l14 PS1 surface, l10 does not link l14):
// threads as the RestSearchCtxt::ssePart field (the carriers grow one
// field, named deviation). (a, b, plane, hstart, width, vstart, height).
using SsePartFn = std::int64_t (*)(const RestFrame* a, const RestFrame* b, std::int32_t plane,
    std::int32_t hstart, std::int32_t width, std::int32_t vstart, std::int32_t height);

// RestSearchCtxt (restoration_pick.c:54-:83), verbatim fields; the
// Yv12BufferConfig/Av1Common/Macroblock walls are the carriers above and
// the sse_part wall threads as ssePart. (The C4324 push above covers this
// struct too.)
struct RestSearchCtxt {
    const RestFrame* src;
    RestFrame* dst;
    RestCm* cm;
    const RestMb* x;
    std::int32_t plane;
    std::int32_t planeWidth;
    std::int32_t planeHeight;
    RestUnitSearchInfo* rusi;
    RestUnitSearchInfo* rusiPic;
    std::uint32_t picNum;
    RestFrame* orgFrameToShow;
    std::int32_t* tmpbuf;

    std::uint8_t* dgdBuffer;
    std::int32_t dgdStride;
    const std::uint8_t* srcBuffer;
    std::int32_t srcStride;

    std::int64_t sse;
    std::int64_t bits;
    std::int32_t tileY0;
    std::int32_t tileStripe0;

    restoration::SgrprojInfo sgrproj;
    restoration::WienerInfo wiener;

    // the threaded sse_part_extractors wall (RP4)
    SsePartFn ssePart;
};
#pragma warning(pop)

// rd_cost.h AV1_PROB_COST_SHIFT (= 9) and restoration.h:341-:345
// RDCOST_DBL / RDDIV_BITS (= 7), carried locally (l10 does not link l16).
constexpr std::int32_t av1ProbCostShift = 9;
constexpr std::int32_t rddivBits = 7;
inline double rdCostDbl(std::int32_t rdmult, std::int64_t rate, std::int64_t dist) {
    return ((static_cast<double>(rate) * rdmult) / static_cast<double>(1 << av1ProbCostShift)) +
        static_cast<double>(dist) * (1 << rddivBits);
}
// set_default_sgrproj (restoration.h:243-:246) / set_default_wiener
// (restoration.h:248-:257): the reference HEADER statics; exported (named
// deviation).
void setDefaultSgrproj(restoration::SgrprojInfo* sgrproj_info);
void setDefaultWiener(restoration::WienerInfo* wiener_info);

// The visitor shapes (restoration.h:306-:309).
using RestUnitVisitor = void (*)(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv);
using RestTileStartVisitor = void (*)(std::int32_t tile_row, std::int32_t tile_col, void* priv);

// rsc_on_tile (restoration_pick.c:85-:93): reset both filter defaults and
// read tile_stripe0 from rst_end_stripe[tile_row - 1] (tile_row 0 -> 0).
void rscOnTile(std::int32_t tile_row, std::int32_t tile_col, void* priv);

// reset_rsc (restoration_pick.c:95-:98).
void resetRsc(RestSearchCtxt* rsc);

// init_rsc_seg (restoration_pick.c:100-:121): the field copies; the
// crop-width/height identity asserts are pinned by the caller fixtures.
void initRscSeg(RestFrame* org_fts, const RestFrame* src, RestCm* cm, const RestMb* x, std::int32_t plane,
    RestUnitSearchInfo* rusi, RestFrame* dst, RestSearchCtxt* rsc);

// copy_unit_info (restoration_pick.c:1220-:1229): the frame_rtype >= 1
// type selection and the wiener/sgrproj filter copy.
void copyUnitInfo(restoration::RestorationType frame_rtype, const RestUnitSearchInfo* rusi,
    restoration::RestorationUnitInfo* rui);

// rest_tiles_in_plane (restoration_pick.c:1231-:1234).
std::int32_t restTilesInPlane(const RestCm* cm, std::int32_t plane);

// ---------------------------------------------------------------------------
// A8E RP2: the unit walkers (restoration.c:1227-:1297).
// ---------------------------------------------------------------------------

// foreach_rest_unit_in_tile (restoration.c:1227-:1272): the restoration
// unit grid walk over one tile - the ext_size = unit_size * 3 / 2 edge
// extension, the RESTORATION_UNIT_OFFSET >> ss_y voffset shift (clamped at
// the tile top, skipped at the tile bottom) and the unit index arithmetic
// (tile_idx * units_per_tile + i * hunits_per_tile + j). File-local static
// in the reference; exported (named deviation).
void foreachRestUnitInTile(const restoration::Av1PixelRect* tile_rect, std::int32_t tile_row,
    std::int32_t tile_col, std::int32_t tile_cols, std::int32_t hunits_per_tile, std::int32_t units_per_tile,
    std::int32_t unit_size, std::int32_t ss_y, RestUnitVisitor on_rest_unit, void* priv);

// svt_aom_foreach_rest_unit_in_frame (restoration.c:1274-:1297): the
// whole-frame rect (whole_frame_rect over the RestCm frm_size + the
// subsampling) and the single-tile walk (tile 0,0; tile_cols 1).
void foreachRestUnitInFrame(const RestCm* cm, std::int32_t plane, RestTileStartVisitor on_tile,
    RestUnitVisitor on_rest_unit, void* priv);

// ---------------------------------------------------------------------------
// A8E RP3: the segment unit walkers (restoration.c:1299-:1408).
// The SEGMENT_* macros (av1_common.h:25-:30): CONVERT_IDX_TO_XY (y = index
// / column_count, x = the remainder), START_IDX (index * size / num_seg),
// END_IDX ((index + 1) * size / num_seg).
// ---------------------------------------------------------------------------

// foreach_rest_unit_in_tile_seg (restoration.c:1299-:1374): the segmented
// form of the tile walk - the walk covers the segment's unit-rect range
// (x/y start/end from the SEGMENT_*_IDX arithmetic over the per-tile unit
// counts), with the interior end clamp AOMMIN(x_end * unit, tile_w) and
// the same 150%/voffset rules inside the walk.
void foreachRestUnitInTileSeg(const restoration::Av1PixelRect* tile_rect, std::int32_t tile_row,
    std::int32_t tile_col, std::int32_t tile_cols, std::int32_t hunits_per_tile, std::int32_t units_per_tile,
    std::int32_t unit_size, std::int32_t ss_y, RestUnitVisitor on_rest_unit, void* priv,
    std::int32_t vunits_per_tile, std::uint8_t rest_segments_column_count,
    std::uint8_t rest_segments_row_count, std::uint32_t segment_index);

// svt_aom_foreach_rest_unit_in_frame_seg (restoration.c:1379-:1408).
void foreachRestUnitInFrameSeg(const RestCm* cm, std::int32_t plane, RestTileStartVisitor on_tile,
    RestUnitVisitor on_rest_unit, void* priv, std::uint8_t rest_segments_column_count,
    std::uint8_t rest_segments_row_count, std::uint32_t segment_index);

// ---------------------------------------------------------------------------
// A8E RP4: sse_restoration_unit + try_restoration_unit_seg +
// search_norestore_seg/finish (restoration_pick.c:48-:52, :123-:159,
// :1432-:1455).
// ---------------------------------------------------------------------------

// sse_restoration_unit (restoration_pick.c:48-:52): the extractor-table
// dispatch folds to the threaded ssePart call with the arg adaptation
// (h_end - h_start, v_end - v_start). The hbd table entries
// (:42-:46) are CONFIG_ENABLE_HIGH_BIT_DEPTH-dead in the pinned build -
// highbd threads but the dispatch is the lowbd row (named deviation).
std::int64_t sseRestorationUnit(const restoration::RestorationTileLimits* limits, const RestFrame* src,
    const RestFrame* dst, std::int32_t plane, std::int32_t highbd, SsePartFn sse_part);

// try_restoration_unit_seg (restoration_pick.c:123-:159): run the filter
// unit on org_frame_to_show with the rst_info[plane] boundaries and
// return the unit SSE.
std::int64_t tryRestorationUnitSeg(const RestSearchCtxt* rsc, const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, const restoration::RestorationUnitInfo* rui);

// search_norestore_seg (restoration_pick.c:1432-:1441): the unfiltered
// unit SSE (rsc->src vs cm->frame_to_show).
void searchNorestoreSeg(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv);

// search_norestore_finish (restoration_pick.c:1444-:1455): the rusi_pic
// SSE copy and the rsc->sse accumulation.
void searchNorestoreFinish(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv);

// ---------------------------------------------------------------------------
// A8E RP5: search_sgrproj_seg + search_sgrproj_finish
// (restoration_pick.c:1237-:1303).
// ---------------------------------------------------------------------------

// search_sgrproj_seg (restoration_pick.c:1237-:1273): the selfguided
// search into rusi->sgrproj (the landed searchSelfguidedRestoration with
// the procunit dims RESTORATION_PROC_UNIT_SIZE >> ss_x/y) and the unit
// SSE through the try chain with a RESTORE_SGRPROJ unit.
void searchSgrprojSeg(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile, std::int32_t rest_unit_idx, void* priv);

// search_sgrproj_finish (restoration_pick.c:1276-:1303): the rusi_pic
// copy, the bits_none/bits_sgr costs (x->sgrproj_restore_cost + the
// count_sgrproj_bits << AV1_PROB_COST_SHIFT), the RDCOST_DBL comparison,
// the best_rtype[RESTORE_SGRPROJ - 1] write, the rsc->sse/bits
// accumulation and the winning-params copy into rsc->sgrproj.
void searchSgrprojFinish(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile, std::int32_t rest_unit_idx, void* priv);

// ---------------------------------------------------------------------------
// A8E RP6: search_wiener_seg + finer_tile_search_wiener_seg
// (restoration_pick.c:1306-:1380, :1041-:1152).
// ---------------------------------------------------------------------------

// finer_tile_search_wiener_seg (restoration_pick.c:1041-:1152): the
// refinement hill-climb around the unit's wiener taps - start_step 4 down
// to end_step (4 when max_one_refinement_step, else 1), the hfilter walk
// then the vfilter walk per step (plane_off..WIENER_HALFWIN), the
// negative-then-positive do-loops with the skip flag that abandons the
// positive loop after a kept negative move, the continue-same-direction
// at the highest step gated on !max_one_refinement_step, and the tap
// clamp bounds. Returns the best unit SSE through the try chain.
std::int64_t finerTileSearchWienerSeg(const RestSearchCtxt* rsc,
    const restoration::RestorationTileLimits* limits, const restoration::Av1PixelRect* tile,
    restoration::RestorationUnitInfo* rui, std::int32_t wiener_win);

// search_wiener_seg (restoration_pick.c:1306-:1380): the wiener tap
// selection - the filter_tap_lvl gate (1 -> Y 7-tap, else 5-tap; chroma
// always 5-tap), the prev-frame coeffs path (use_prev_frame_coeffs && !
// frame_is_intra_only && the prev unit is WIENER), else the fresh path
// (computeStats / computeStatsHighbd, wienerDecomposeSepSym,
// finalizeSymFilter, the compute_score identity revert to INT64_MAX),
// then finerTileSearchWienerSeg into rusi->sse[RESTORE_WIENER] and the
// rusi->wiener copy.
void searchWienerSeg(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv);

// ---------------------------------------------------------------------------
// A8E RP7: search_wiener_finish + search_switchable
// (restoration_pick.c:1383-:1430, :1154-:1218).
// ---------------------------------------------------------------------------

// search_wiener_finish (restoration_pick.c:1383-:1430): the rusi_pic
// copy; the INT64_MAX revert (bits_none added, the NONE sse added,
// best_rtype[RESTORE_NONE] = RESTORE_NONE); else the wiener cost
// comparison (x->wiener_restore_cost + the count_wiener_bits << 9), the
// best_rtype[RESTORE_NONE] write, the rsc->sse/bits accumulation and the
// conditional rsc->wiener copy.
void searchWienerFinish(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv);

// search_switchable (restoration_pick.c:1154-:1218): the 3-way cost
// enumeration over RESTORE_SWITCHABLE_TYPES - the skip rule (a candidate
// whose finish search picked RESTORE_NONE is skipped), the r == 0 seed,
// the coeff cost (count_wiener_bits / count_sgrproj_bits per type), the
// best_rtype[RESTORE_SWITCHABLE - 1] write, the rsc->sse/bits
// accumulation and the winning rsc->wiener / rsc->sgrproj copies.
void searchSwitchable(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv);

// ---------------------------------------------------------------------------
// A8E RP8: search_rest_type_finish + rest_finish_search
// (restoration_pick.c:1458-:1467, :1561-:1646).
// ---------------------------------------------------------------------------

// The PictureControlSet surface of rest_finish_search: the per-plane
// rusi_picture arrays and the pcs-side rst_info (the [1]/[2] RESTORE_NONE
// writes when the search covers luma only). The svt_aom_memalign/free
// wall parks - the rusi buffer threads as the caller-owned rusiBuf.
struct RestFinishPcs {
    RestUnitSearchInfo* rusiPicture[3]; // pcs->rusi_picture[plane]
    restoration::RestorationInfo rstInfo[3]; // pcs->rst_info[plane]
};

// search_rest_type_finish (restoration_pick.c:1458-:1467): reset the rsc
// counters, walk the frame with the rtype's finish visitor
// (norestore/wiener/sgrproj/switchable) and return the RDCOST_DBL of the
// accumulated bits/sse.
double searchRestTypeFinish(RestSearchCtxt* rsc, restoration::RestorationType rtype);

// rest_finish_search (restoration_pick.c:1561-:1646): the force gate
// (wn/sg enabled combos), the per-plane loop (plane_end from the
// use_chroma flags), the per-rtype cost search with the force and chroma
// skip rules, the rst_info frame_restoration_type writes, the
// copy_unit_info walk and the luma-only chroma NONE forcing.
// rest_finish_search (restoration_pick.c:1561-:1646): the force gate
// (wn/sg enabled combos), the per-plane loop (plane_end from the
// use_chroma flags), the per-rtype cost search with the force and chroma
// skip rules, the rst_info frame_restoration_type writes, the
// copy_unit_info walk and the luma-only chroma NONE forcing.
void restFinishSearch(RestFinishPcs* pcs, RestCm* cm, const RestMb* x, RestUnitSearchInfo* rusi_buf);

// ---------------------------------------------------------------------------
// A8E RP9: restoration_seg_search (restoration_pick.c:1474-:1556).
// ---------------------------------------------------------------------------

// The PictureControlSet surface of restoration_seg_search: the per-plane
// rusi_picture arrays, the rest_extend_flag[3] (rw - the one-shot extend
// gate) and the segment counts. The svt_block_on_mutex /
// svt_release_mutex walls park - the single-threaded form runs (the A8D
// RestKernelWalls precedent).
struct RestSegPcs {
    RestUnitSearchInfo* rusiPicture[3];
    bool restExtendFlag[3];
    std::uint8_t restSegmentsColumnCount;
    std::uint8_t restSegmentsRowCount;
    SsePartFn ssePart; // the threaded sse_part_extractors wall (RP4)
};

// restoration_seg_search (restoration_pick.c:1474-:1556): per plane (the
// use_chroma gate) - init_rsc_seg, the one-shot dgd extend (the align16
// pad: border = RESTORATION_BORDER + 1 + ((plane_width % 16) ? 16 - pad :
// 0) horz, RESTORATION_BORDER vert), then the norestore walk and the
// wn/sg gated wiener/sgrproj seg walks.
void restorationSegSearch(std::int32_t* rst_tmpbuf, RestFrame* org_fts, const RestFrame* src,
    RestFrame* trial_frame_rst, RestSegPcs* pcs, RestCm* cm, const RestMb* x, std::uint32_t segment_index);

// CDEF-4b: the drive of the landed restoration search over a real recon
// frame, from OUTSIDE the hand-built fixtures - the encode-loop wiring seam.
// Builds the carriers the way the session will (bordered copies of the
// tight-stride recon as org_fts, the tight-stride input as src), runs
// restorationSegSearch then restFinishSearch (the rest_process.c:325/:339
// contract: seg search, then finish once all segments are searched), and
// reports the per-plane frame restoration type through outType. outPcs
// receives the rest_extend_flag state the search produced. Returns false only
// if the search could not run. The apply (the filtered recon) is the next
// brick; the decode gate is CDEF-4d.
// CDEF-4d: outRsi/outUnitInfo optionally copy the search's per-plane result
// out - one RestorationInfo per plane plus one RestorationUnitInfo per 64x64 unit
// (the drive's single-unit configuration), with each copied rsi's unit_info
// pointer re-pointed at the caller's outUnitInfo storage. Both must be
// non-null for the copy-out to run; existing callers keep the defaults.
// When monochrome is non-zero, only plane 0 is searched and filtered; the
// reconU/reconV/inputU/inputV/preFilteredU/preFilteredV arguments may be null
// and planes 1/2 are reported as RESTORE_NONE (av1_num_planes == 1).
// chroma444 = 1 selects full-size chroma (subsampling 0/0);
// chroma422 = 1 selects half-width/full-height chroma (subsampling 1/0).
// Partial-edge frame dimensions are supported: unit counts are ceil over the
// frame (unit blocks clamp at the frame edge) and the search runs as one
// segment covering every unit of each plane.
bool restorationDriveFrame(std::uint8_t* reconY, std::uint8_t* reconU, std::uint8_t* reconV,
    const std::uint8_t* inputY, const std::uint8_t* inputU, const std::uint8_t* inputV,
    std::int32_t strideY, std::int32_t strideU, std::int32_t strideV, std::int32_t width,
    std::int32_t height, RestSegPcs* outPcs, std::int32_t outType[3],
    restoration::RestorationInfo* outRsi = nullptr,
    restoration::RestorationUnitInfo* outUnitInfo = nullptr,
    const std::uint8_t* preFilteredY = nullptr, const std::uint8_t* preFilteredU = nullptr,
const std::uint8_t* preFilteredV = nullptr, int monochrome = 0, int chroma444 = 0,
int chroma422 = 0);

// 10/12-bit drive:
// full high-bit-depth search on the real uint16 planes (highbd stats, highbd
// projection error, highbd SSE walker, highbd trial filtering), then filter the
// real uint16 planes with the selected coefficients. Strides are uint16_t
// elements.
// reconY/U/V are filtered in place; input planes are read only.
// outRsi/outUnitInfo receive the chosen per-plane/unit parameters.
bool restorationDriveFrameHighbd(std::uint16_t* reconY, std::uint16_t* reconU,
    std::uint16_t* reconV, const std::uint16_t* inputY, const std::uint16_t* inputU,
    const std::uint16_t* inputV, std::int32_t strideY, std::int32_t strideU,
    std::int32_t strideV, std::int32_t width, std::int32_t height, RestSegPcs* outPcs,
    std::int32_t outType[3], restoration::RestorationInfo* outRsi,
    restoration::RestorationUnitInfo* outUnitInfo, int monochrome = 0,
    const std::uint16_t* preFilteredY = nullptr,
const std::uint16_t* preFilteredU = nullptr,
const std::uint16_t* preFilteredV = nullptr, int chroma444 = 0, int chroma422 = 0,
    int bitDepth = 10);

// ---------------------------------------------------------------------------
// A8E Slice E: the restoration frame walker (restoration.c:1112-:1225). The
// Av1Common-walled frame walker the restoration.h:420 park note named; it
// drives the landed foreachRestUnitInFrame + extendFrame + the threaded
// filterUnit/realloc/copy/forEach callbacks. RANGE: the plane loop is 0..2
// (num_planes = 3, restoration.c:1157).
// ---------------------------------------------------------------------------

// FilterUnitFn: the landed loopRestorationFilterUnit (restoration.h:421-:426)
// threaded as a callback (the slice-C CdefSegSearchFn precedent - the kernel
// test counts the dispatch without re-executing the heavy stripe filter). The
// 17 reference arguments minus the trailing defaulted highbd_convolve.
using FilterUnitFn = void (*)(std::uint8_t needBounadaries,
    const restoration::RestorationTileLimits* limits, const restoration::RestorationUnitInfo* rui,
    const restoration::RestorationStripeBoundaries* rsb, restoration::RestorationLineBuffers* rlbs,
    const restoration::Av1PixelRect* tile_rect, std::int32_t tileStripe0, std::int32_t ssX, std::int32_t ssY,
    std::int32_t highbd, std::int32_t bitDepth, std::uint8_t* data8, std::int32_t stride, std::uint8_t* dst8,
    std::int32_t dstStride, std::int32_t* tmpbuf, std::int32_t optimizedLr);

// ReallocFrameBufferFn (restoration.c:1166-:1178): the dst realloc alloc wall.
// The reference only logs on failure (no early return); the port calls and
// ignores the result (named deviation: the SVT_LOG failure path has no port
// counterpart).
using ReallocFrameBufferFn = std::int32_t (*)(void* dst, std::int32_t width, std::int32_t height,
    std::int32_t subsamplingX, std::int32_t subsamplingY, std::int32_t useHighbitdepth, std::int32_t border,
    std::int32_t byteAlignment);

// CopyFun (restoration.c:1158): the yv12 copy trio - the landed l6 picops
// copies (PO1) are a different library with a flattened per-plane signature,
// threaded per plane. copy_funs[plane](dst, frame) copies rst_frame -> frame
// (the restored pixels back into the source frame buffer).
using CopyFun = void (*)(void* srcFrame, void* dstFrame);

// ForEachRestUnitFn: the landed foreachRestUnitInFrame (restoration_pick.h:483)
// threaded as a callback so the walker test counts the per-plane dispatch and
// invokes the visitors without a full tile-grid fixture (the slice-C seam).
using ForEachRestUnitFn = void (*)(const RestCm* cm, std::int32_t plane, RestTileStartVisitor on_tile,
    RestUnitVisitor on_unit, void* priv);

// FilterFrameCtxt (restoration.c:1112-:1122): the per-plane walk context. The
// reference's cm/child_pcs surface rides the RestCm carrier; the threaded
// filterUnit callback + optimizedLr join the carry.
struct FilterFrameCtxt {
    const restoration::RestorationInfo* rsi;
    restoration::RestorationLineBuffers* rlbs;
    const RestCm* cm; // rstEndStripe (filter_frame_on_tile)
    std::int32_t tileStripe0;
    std::int32_t ssX;
    std::int32_t ssY;
    std::int32_t highbd;
    std::int32_t bitDepth;
    std::uint8_t* data8;
    std::uint8_t* dst8;
    std::int32_t dataStride;
    std::int32_t dstStride;
    std::int32_t* tmpbuf;
    std::int32_t optimizedLr;
    FilterUnitFn filterUnit;
};

// The frame-walker walls (restoration.c:1154-:1225). The cm surface the
// walker consumes (child_pcs->rst_end_stripe / rst_info / subsampling / bit
// depth) rides the RestCm carrier; the dst frame, the source frame config and
// the parked callees carry flat.
struct RestFrameWalkerWalls {
    RestCm* cm; // child_pcs->rst_end_stripe / rst_info (rw: optimized_lr)
    // the dst frame (cm->rst_frame, :1162): the Yv12BufferConfig the copy funs
    // take, the plane buffers + strides and the trailing free surface
    void* rstFrame;
    void* rstFrameBuffers[3];
    std::int32_t rstFrameStrides[2]; // [is_uv]
    std::uint32_t rstFrameBufferAllocSz; // :1221 (rw)
    void* rstFrameBufferAlloc;          // :1223 (the free parks)
    // the source frame (Yv12BufferConfig, :1164-:1219)
    void* frame; // the Yv12BufferConfig the copy funs take
    void* frameBuffers[3];
    std::int32_t frameStrides[2]; // [is_uv]
    std::int32_t cropWidths[2];
    std::int32_t cropHeights[2];
    std::int32_t byteAlignment; // cm->byte_alignment (:1173)
    // the scratch + the config (:1154-:1155, :1181-:1182)
    std::int32_t* rstTmpbuf;
    std::int32_t optimizedLr;
    // the parked callees
    ReallocFrameBufferFn reallocFrameBuffer;
    CopyFun copyFun[3];
    FilterUnitFn filterUnit;
    ForEachRestUnitFn forEachRestUnit;
};

// filter_frame_on_tile (restoration.c:1124-:1128): tile_stripe0 from
// rst_end_stripe[tile_row - 1] (tile_row 0 -> 0). File-local static in the
// reference; exported (named deviation, the foreachRestUnitInTile precedent).
void filterFrameOnTile(std::int32_t tile_row, std::int32_t tile_col, void* priv);

// filter_frame_on_unit (restoration.c:1130-:1152): the per-unit dispatch to
// the landed loopRestorationFilterUnit (threaded as FilterUnitFn). File-local
// static in the reference; exported (named deviation).
void filterFrameOnUnit(const restoration::RestorationTileLimits* limits,
    const restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv);

// svt_av1_loop_restoration_filter_frame (restoration.c:1154-:1225): the frame
// walker. The trailing dst free (:1221-:1224) parks (the caller owns the
// buffer, the restKernelIter precedent); the bufferAllocSz write stays.
void loopRestorationFilterFrame(std::int32_t* rstTmpbuf, RestFrameWalkerWalls& w);

} // namespace restoration_pick

} // namespace l10_filters
