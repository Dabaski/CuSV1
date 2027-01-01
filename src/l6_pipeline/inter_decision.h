// l6_pipeline P2-10 - the searched single-ref inter decision driver.
//
// P2/M2 slice P2-10a: the md_encode_block inter spine for the P2 artifact-A
// cell (docs/p2_m2_searched_me_design_2026-12-17.md sec 2, sec 5 P2-10):
//   1. motion::motionEstimationB64 for b64 0 (P2-5 entry; HME off, GM off -
//      the P2 cell's ME fixture, the P2-5 MeEntryFixture search window 8x8),
//      then readRefineMeMvs with the real l5 pruned subpel tree (P2-3/P2-4),
//      which books ctx->sb_me_mv (the NEWMV MV, subpel-refined).
//   2. motion::amvp::generateAv1MvpTable: the MVP table for the single 64x64
//      leaf at (0,0) with no neighbours (stack zeroed, ref_mv_count 0,
//      inter_mode_ctx 0).
//   3. svt_aom_inject_inter_candidates (l16_rdo::injectInterCandidates) in the
//      reference order: inject_mvp_candidates_ii, inject_new_nearest_new_comb
//      (allow_bipred = false: single reference), inject_new_candidates,
//      inject_global_candidates; II/OBMC/WM disabled by the cell controls;
//      3x3 / PME off.
//   4. classifyStage0Candidates + mdStage0 / fastLoopCore with the landed
//      projection: predTable[1] = the l17 interPuPredictionAv1 dispatcher,
//      fastCostTable[1] = svt_aom_inter_fast_cost over the default-CDF rate
//      tables (inter_rate_bridge), mds0_use_hadamard_blk = 0 (VF variance),
//      IFS off (frame filter EIGHTAP_REGULAR, non-switchable).
//   5. P3-10: the full-RD chooser. The MDS0 pass above is kept for the fast
//      cost + fast trace; the same candidate buffers then run MDS1..MDS3
//      (fullLoopCore with the real l3/l16 leaves, TXS and the P3-7b ENC_MR
//      config composition) followed by productFullModeDecision, whose
//      strict-< first-min over full_cost selects the winner. TXT and the
//      update-stats flags stay at their P3 named folds. The P2 fast-cost trace
//      is unchanged; dtrace9 rows pin the full-RD outcome.
//   6. write the selected block into the coding-loop ClBlk carrier
//      (block_mi, predmv, drl fields, inter_mode_ctx, overlappable 0) and
//      return/record the decision trace.
//
// The decision trace (dtrace G2 rows, expected_rdo.txt Section 14): per
// candidate in injection order, the candidate descriptor, the luma fast
// distortion (the VF variance << 4), the fast cost and (P3-10) the full-RD
// full_cost / full_dist / total_rate; then the full-RD chosen index, its
// cost and the chosen block's skip / TX / EOB / quant / recon-digest summary
// (dtrace9, expected_rdo.txt Section 19). runInterDecisionTrace replays an
// explicit candidate+distortion fixture through the fast-cost path only; the
// full driver must reproduce the artifact cell's dtrace rows exactly.
#pragma once

#include <cstdint>

#include "coding_loop_driver.h"  // cl::ClBlk

namespace pipeline {

// P2-12b: the multi-reference + compound cell injects 7 candidates (the
// single-ref LAST/BWDREF ones, the compound pair's average/diffwtd variants
// and the ME NEWMV ones); the single-ref cells use <= 5. 24 is unchanged.
constexpr std::uint32_t kInterDecisionMaxCands = 24;
constexpr std::uint32_t kInterDecisionMaxTraceCands = 8;

// The P2 artifact-A cell: 64x64 4:2:0 8-bit frame, qindex 100, single
// reference (LAST = frame 0's recon), EIGHTAP_REGULAR, reduced_tx_set 1,
// allow_high_precision_mv 1 (qindex 100 < HIGH_PRECISION_MV_QTHRESH_0 128).
struct InterDecisionInput {
    const std::uint8_t* srcY;       // 64x64 luma source (frame 1)
    std::uint32_t srcStrideY;
    // P3-10: the frame-1 4:2:0 source chroma planes (32x32) the full-loop
    // chroma distortion / residual / transform chain reads. Required by the
    // full-RD driver; the fast-cost-only trace replay never touches them.
    const std::uint8_t* srcU;
    std::uint32_t srcStrideU;
    const std::uint8_t* srcV;
    std::uint32_t srcStrideV;
    // 64x64 luma / 32x32 chroma reference planes (frame 0 recon). P2-10b
    // contract: the planes must be BORDER-EXTENDED (edge-replicated into
    // their padding by at least the subpel/MV reach; the artifact-A cell
    // reads 4 luma rows / 2 chroma rows above the frame and its pixels::Plane
    // padding is 8). Without the extension the l17 predictor reads zero
    // padding where the decoder clamps to the frame edge (found in the P2-10b
    // decode gate: 395 Y bytes diverged before the fixture extended the
    // reference borders; the dtrace case-0 luma distortions are measured over
    // the extended planes).
    const std::uint8_t* refY;
    std::uint32_t refStrideY;
    const std::uint8_t* refU;
    std::uint32_t refStrideU;
    const std::uint8_t* refV;
    std::uint32_t refStrideV;
    // P2-12b: multi-reference cell (artifact C frame 2). ref1* are the list1
    // ref0 (BWDREF) 64x64/32x32 planes with the same border-extended contract.
    // multiRef 0 keeps the P2-10/P2-11 single-ref cells byte-identical; 1 is
    // the ref list {LAST, BWDREF, LAST+BWDREF} with reference_mode SELECT.
    const std::uint8_t* ref1Y;
    std::uint32_t ref1StrideY;
    const std::uint8_t* ref1U;
    std::uint32_t ref1StrideU;
    const std::uint8_t* ref1V;
    std::uint32_t ref1StrideV;
    std::uint8_t multiRef;
    std::uint8_t enableMaskedCompound;  // SPS enable_masked_compound
    // P2-13: motion-mode controls. enableObmc selects the reference obmc_mode
    // 1 control set (enabled=1, max_blk_size 128, refine_level 0,
    // trans_face_off 0, fpel_search_range 16, fpel_search_diag 1) and makes
    // the inter header is_motion_mode_switchable = 1; enableWarped adds the
    // wm_level 1 controls (enabled, use_wm_for_mvp, 16 refinement iterations,
    // refine_diag 1, refine_level 0), init_wm_samples over the decided
    // neighbour grid, the P2-8 wm refinement + warped_motion_parameters
    // bridge, and the WARPED candidate injection / 3-way motion_mode
    // emission / warp prediction.
    std::uint8_t enableObmc;
    std::uint8_t enableWarped;
    // P2-14a: frame-level global motion (artifact E cell). enableGm = 1 runs
    // the reference gm_level 4 estimation over the landed P2-5 ME results
    // (performGmDetection + MV_8x8 correspondence + RANSAC/refinement); the
    // estimated model is converted by set_global_motion_field and drives the
    // GLOBALMV candidate injection + header write. gmRefY/gmRefStrideY are
    // the REFERENCE source frame the estimation compares against (the
    // reference input_padded_pic twin; distinct from refY = frame 0 recon
    // used for prediction).
    std::uint8_t enableGm;
    const std::uint8_t* gmRefY;
    std::uint32_t gmRefStrideY;
    // P4-12j: a frame-level GM model preset by the caller (wmtype 1..3 +
    // wmmat[6], the set_global_motion_field model used by the frame header).
    // A non-zero wmtype seeds the same state the in-driver estimation seeds
    // (s.gmApplied / s.gmGlobal / the ppcs global_motion entry the GLOBALMV
    // injector and fillClBlk read) instead of running estimateGlobalMotion;
    // enableGm / gmRefY remain the in-driver estimation path. Zero = none.
    std::int32_t gmPresetWmtype;
    std::int32_t gmPresetWmmat[6];
    // P2-15: interpolation filter search at MDS0 (IFS_MDS0). enableIfs = 1
    // sets the frame-header interpolation_filter to SWITCHABLE (4), runs
    // interpolation_filter_search inside the l17 dispatcher for every
    // predicted candidate (mds_do_ifs + IFS_MDS0), carries the selected
    // filter pack back onto the candidate and charges the switchable rate in
    // the fast cost. 0 keeps every pre-P2-15 cell byte-identical.
    std::uint8_t enableIfs;
    // P3-6d: multi-type TXT search in the full-RD chain (MDS3 tx_type_search).
    // enableTxt = 1 enables the ENC_MR txt controls (txtLevel 3: the
    // DCT_DCT/IDTX reduced-set candidates, the satd early exit and the
    // txt_rate_cost_th skip) for this decision call. 0 keeps the P3-6b
    // DCT_DCT-only fold, so every pre-P3-6d caller (artifact/legacy/re-rank
    // proxy decisions) stays byte-identical.
    std::uint8_t enableTxt;
    // P2-15b: inter-intra on the top-left 32x32 leaf (artifact F2 cell).
    // enableInterintra = 1 sets SPS enable_interintra_compound = 1, runs the
    // reference inj_non_simple_modes II injection through the real
    // l16_rdo::interIntraSearch driver (interintra mode/wedge pick + the
    // combineInterintra prediction against the top-left 128-default intra
    // predictors), and charges the II rate in the fast cost for every 32x32
    // candidate. Restricted to the top-left leaf (px == 0 && py == 0): the
    // other three leaves have no current-frame reconstructed neighbour arrays
    // in this decision state (named deviation); they still emit the session
    // flag 0. 0 keeps every pre-P2-15b cell byte-identical.
    std::uint8_t enableInterintra;
    std::int32_t qindex;            // 100
    std::uint32_t fullLambda;       // av1LambdaAssignMd full_lambda_md[0]
    std::uint8_t allowHighPrecisionMv;  // 1
    // MDS0 pruning gate: 0xFFFF disables the distortion-vs-best check (the P2
    // cell default); a small value exercises the kMaxModeCost sentinel arm of
    // fastLoopCore (md_core.cpp:2078 = product_coding_loop.c:1271).
    std::uint16_t distToCostTh;
};

// One candidate of the decision trace (injection order).
struct InterDecisionCand {
    std::int32_t mode;        // PredictionMode (NEARESTMV 13 ..)
    std::int32_t refFrame[2];
    std::int32_t mv[2];       // packed Mv as_int (mv[0], mv[1] = 0 unused)
    std::int32_t predMv[2];   // packed cand->pred_mv
    std::uint8_t drlIndex;
    std::uint8_t candClass;
    std::uint64_t lumaFastDist;   // VF variance << 4 (fastLoopCore)
    std::uint64_t fastCost;       // svt_aom_inter_fast_cost
    std::uint64_t fastLumaRate;
    std::uint64_t fastChromaRate;
    // P3-10: the candidate's full-RD outcome (fullLoopCore -> fullCost):
    // full_cost = RDCOST(lambda, total_rate, full_dist), plus the distortion
    // and total rate it was formed from. Zero when fullRdValid is false (the
    // fast-cost trace replay path).
    std::uint64_t fullCost;
    std::uint64_t fullDist;
    std::uint64_t totalRate;
    // P2-12b: the candidate's compound fields (the decision trace's hybrid
    // row carries them into the G2 replay).
    std::int32_t compoundType;
    std::int32_t compGroupIdx;
    std::int32_t compoundIdx;
    std::int32_t wedgeIndex;
    std::int32_t wedgeSign;
    std::int32_t maskType;
    // P2-13: the candidate's motion mode (MotionMode: 0 simple, 1 OBMC, 2
    // warped) and num_proj_ref (warped sample count).
    std::int32_t motionMode;
    std::int32_t numProjRef;
    // P2-15: the candidate's selected interpolation filter pack after IFS
    // (broadcast EIGHTTAP_REGULAR = 0 when IFS is off).
    std::int32_t interpFilters;
    // P2-15b: the candidate's inter-intra fields (the dtrace8 hybrid rows
    // echo them into the compiled-SVT fast-cost replay).
    std::int32_t isInterintraUsed;
    std::int32_t interintraMode;
    std::int32_t useWedgeInterintra;
    std::int32_t interintraWedgeIndex;
};

struct InterDecisionTrace {
    std::uint32_t numCands;
    InterDecisionCand cands[kInterDecisionMaxCands];
    std::uint32_t chosenIndex;
    std::uint64_t chosenCost;
    std::int32_t meMv;        // b64 0 ME MV after subpel refinement (1/8 pel)
    std::int32_t meFpMv;      // b64 0 ME MV before subpel refinement (1/8 pel)
    std::uint32_t meSad;     // post-subpel ME cost (md_me_dist)
    // P3-10: the full-RD outcome of the chosen candidate (the fullLoopCore /
    // productFullModeDecision path). fullRdValid is false for the fast-cost
    // replay fixtures (runInterDecisionTrace / runInterGridTrace), which do
    // not run the full loop. For the full drivers chosenIndex/chosenCost are
    // the full-RD winner and its full_cost (RDCOST(lambda, total_rate,
    // full_dist)); the per-candidate fastCost fields stay the P2 fast-cost
    // trace values.
    std::uint8_t fullRdValid;
    std::uint32_t txDepth;
    std::uint64_t totalRate;
    std::uint64_t fullDist;
    std::uint32_t skip;
    std::uint32_t blockHasCoeff;
    std::uint32_t cntNzCoeff;
    std::int32_t txTypeY;
    std::int32_t txTypeUv;
    std::int32_t eobY[16];
    std::int32_t eobU[4];
    std::int32_t eobV[4];
    std::int32_t quantDcY[16];
    std::int32_t quantDcU[4];
    std::int32_t quantDcV[4];
    std::uint64_t reconHashY;
    std::uint64_t reconHashU;
    std::uint64_t reconHashV;
};

// P2 chooser: first-min strict-< argmin over the candidate fast costs in
// injection order (the product_full_mode_decision rule; a tie keeps the
// earlier candidate; the initial lowest is UINT64_MAX with index 0, so an
// all-sentinel list keeps candidate 0).
std::uint32_t chooseBestInterCandidate(const std::uint64_t* fastCosts, std::uint32_t count);

// The explicit trace fixture: candidate descriptors + luma fast distortions +
// lambda; the fast cost runs through the same default-CDF rate tables and
// the same InterCostCtx surface the full driver uses.
struct InterTraceCandInput {
    std::int32_t mode;
    std::int32_t refFrame[2];
    std::int32_t mv[2];
    std::int32_t predMv[2];
    std::uint8_t drlIndex;
    std::uint64_t lumaFastDist;
};

struct InterTraceInput {
    std::uint32_t fullLambda;
    std::uint32_t numCands;
    InterTraceCandInput cands[kInterDecisionMaxTraceCands];
};

// Fast-cost + chooser replay over a trace fixture (no ME / injection /
// prediction). Fills the trace fields (candClass 0, rates, costs, chosen).
void runInterDecisionTrace(const InterTraceInput& in, InterDecisionTrace* out);

// P4-3b: caller-owned copies of the full-RD winner's carried state (recon
// planes + quantized coefficients) so the ClBlk pointers filled by fillClBlk
// (recon_tmp_y/u/v, coeff_tmp_y/u/v) outlive the local DecisionState inside
// the drivers. One per leaf. Layout: reconY is the full 64x64 store at
// stride 64; reconU/V are 32x32 stores at the recorded reconStrideU/V
// (cb.recon.u_stride: 32 for a 64x64 leaf, 16 for a 32x32 leaf); quantY is
// the flat int32 TU-order buffer at stride 64 for a 64x64 leaf (natural
// 64x64) and 32/16-wide natural TUs packed at txb_1d_offset for the smaller
// leaves; quantU/V are flat natural-order per component.
struct InterCarriedState {
    std::uint8_t reconY[64 * 64];
    std::uint8_t reconU[32 * 32];
    std::uint8_t reconV[32 * 32];
    std::int32_t quantY[64 * 64];
    std::int32_t quantU[32 * 32];
    std::int32_t quantV[32 * 32];
    // P4-3b: the winner's dequantized coefficients (same flat per-TU layout as
    // quantY/U/V) so the emitter rebuilds recon from the emitted syntax with
    // its decoder-conformant prediction instead of copying cb.recon (the MD
    // predictor and the decoder predictor differ by +/-1 on fractional MVs).
    std::int32_t dqY[64 * 64];
    std::int32_t dqU[32 * 32];
    std::int32_t dqV[32 * 32];
    int reconStrideU = 32, reconStrideV = 32;
};

// Steering item 1: the high-bit-depth re-rank of the 64x64 low-delay P leaf.
// The 8-bit mechanical front-end (runMeB64 / refineLeafMe / injection) still
// proposes the candidate MVs, which is faithful to the pinned reference: its
// hierarchical/full-pel ME has no high-bit-depth path and runs on 8-bit
// pictures even for HBD content (me_context.h / motion_estimation.c /
// me_process.c). The reference's HBD switch is the mode-decision arm
// (SVT_EFFECTIVE_HBD_MD in mode_decision.c: input_frame16bit as the uint16
// source, the high-bit-depth lambda and highbd distortion). This re-rank is
// that decision half for the leaf: every injected candidate is re-predicted on
// the real high-bit-depth reference planes through the landed inter prediction
// wall (cl::InterPredictionFn, l19 l19_encoder::interPredictAdapter). For lossy
// qindex > 0 the distortion and rate are measured on the real high-bit-depth
// fixed-emission chain the HBD inter leaf writes: HBD forward transform
// (TX_64X64 luma in the 32x32 token domain, TX_32X32 chroma), quantizeFpHb
// with buildQuantTablesBd(qindex, bitDepth), inverse transform on the
// prediction (reconstruction SSE over luma + chroma when !monochrome), and the
// txbEstimateCoeffBits coefficient-bit estimate over the default inter rate
// tables (rate = fastLumaRate + luma/chroma coefficient bits). Lossless
// qindex == 0 keeps the slice-1 prediction-SSE scoring with the 8-bit full-RD
// total rate. The candidate cost is RDCOST(full_lambda_md[1], rate, dist);
// strict-< argmin in injection order is the decision.
struct InterHbdRerankInput {
    const std::uint16_t* srcY;   // 64x64 luma source, stride srcStrideY
    std::uint32_t srcStrideY;
    const std::uint16_t* srcU;   // 32x32 chroma source (null when monochrome)
    std::uint32_t srcStrideU;
    const std::uint16_t* srcV;
    std::uint32_t srcStrideV;
    // Reference planes at the leaf origin with enough border for the candidate
    // MVs. Strides are element (uint16) strides, the real-address convention.
    const std::uint16_t* refY;
    std::uint32_t refStrideY;
    const std::uint16_t* refU;
    std::uint32_t refStrideU;
    const std::uint16_t* refV;
    std::uint32_t refStrideV;
    std::uint32_t fullLambdaHbd;  // av1LambdaAssignMd full_lambda_md[1]
    int bitDepth;                 // 10 or 12
    bool monochrome;
    // Chroma format for the real-plane prediction/distortion/rate geometry:
    // 4:4:4 (64x64 chroma, subsampling 0/0), 4:2:2 (32x64 chroma, 1/0) or the
    // default 4:2:0 (32x32, 1/1) when both flags are 0.
    int chroma444;
    int chroma422;
    // Lossy/lossless selector and rate-table selector. qindex == 0 is the
    // lossless path (prediction-SSE scoring); qindex > 0 uses the HBD
    // transform + quantize + coefficient-bit scoring above.
    std::int32_t qindex;
    std::uint8_t allowHighPrecisionMv;  // 1 for the low-delay P cell
    cl::InterPredictionFn interPredictionFn;
    // Steering item 1: when set, lossy scoring also evaluates the skip option
    // (reconstruction = prediction, distortion = prediction SSE, rate =
    // fastLumaRate with no coefficient bits) and picks it when its RDCOST is
    // <= the coded-residual cost. The 4:2:0/mono HBD low-delay P cell sets
    // this: its leaf emits skip=1 blocks. The 4:4:4/4:2:2 HBD leaf keeps
    // skip=0 and leaves this 0.
    int skipSearch;
    // Steering item 1, slice 2: when set, lossy scoring evaluates the two TX
    // depths the ENC_MR TXS inter class admits for a 64x64 block (depth 0 =
    // one TX_64X64 luma TU; depth 1 = four TX_32X32 luma TUs) and the result
    // records the cheaper depth in candHbdTxDepth. The HBD leaf emits the
    // chosen depth. The 4:4:4/4:2:2 HBD leaf stays depth 0.
    int txSearch;
    // P3-6f: multi-type TXT in the HBD real-plane re-rank. When set (with
    // txSearch) each lossy depth-1 luma TX_32X32 TU evaluates DCT_DCT and
    // IDTX under the ENC_MR level-3 TXT controls (tx-type symbol rate gate
    // 250, 15% inter SATD early exit, IDTX with eob 0 rejected, strict
    // RDCOST with the IDTX symbol rate in the non-skip rate) and the chosen
    // type is reported per TU in InterHbdRerankResult::candHbdTxType. Inter
    // chroma TUs follow the luma TU at their origin (av1_get_tx_type). Zero
    // keeps DCT_DCT only (the HBD 4:4:4/4:2:2 leaf stays DCT_DCT only).
    int txtSearch;
    // P4-12s: see InterRerankInput::gmBorder. When gmBorder > 0 only the
    // GLOBALMV single-reference candidate is eligible and is predicted through
    // the native 16-bit windowed warp on the real HBD planes, so skip and luma
    // TX depth are decided on the real planes for ROTZOOM leaves too. Zero
    // keeps the adapter prediction path.
    int gmBorder;
    int gmWmtype;
    int gmWmmat[6];
};

struct InterHbdRerankResult {
    std::uint32_t chosenIndex;       // kInterDecisionMaxCands when none evaluated
    std::uint64_t chosenCost;
    std::uint64_t candCost[kInterDecisionMaxCands];
    std::uint64_t candHbdSse[kInterDecisionMaxCands];   // distortion used in the cost
    std::uint64_t candHbdRate[kInterDecisionMaxCands];  // rate used in the cost (fac bits)
    std::uint64_t candHbdCoeffBits[kInterDecisionMaxCands];  // coefficient bits in that rate
    std::uint8_t candHbdSkip[kInterDecisionMaxCands];   // 1 = skip option chosen for the candidate
    std::uint8_t candHbdTxDepth[kInterDecisionMaxCands];  // luma TX depth of the cost (0 or 1)
    // P3-6f: chosen luma TX_32X32 transform types in txOrg raster order
    // (TU0 (0,0), TU1 (32,0), TU2 (0,32), TU3 (32,32); 0 = DCT_DCT, 9 = IDTX).
    // All zero when skip is chosen, TX depth 0 won, TXT is off or lossless.
    std::uint8_t candHbdTxType[kInterDecisionMaxCands][4];
    std::uint32_t evaluated;
};

// Re-evaluate trace.cands[0..numCands) on the high-bit-depth planes. Single
// reference, simple-translation, non-interintra candidates are evaluated; the
// others (compound, warped, OBMC, inter-intra) are left at kMaxCost and cannot
// win. For lossy qindex > 0 the cost follows svt_aom_full_cost
// (rd_cost.c:1349-1470): modeRate = fastLumaRate + fastChromaRate + the
// coefficient bits + getTxSizeBits for the chosen depth + skipFacBits[0][0]
// for a coded residual, or the no-coefficient arm fastChromaRate +
// skipFacBits[0][1] when every TU eobs to zero (then the leaf emits skip=1).
// With in.skipSearch set, a coded residual also compares the skip option
// (reconstruction = prediction, distortion = prediction SSE, rate =
// fastLumaRate + fastChromaRate + skipFacBits[0][1]; inter skip has no TX-size
// symbol bits) and skips only when its RDCOST is strictly smaller;
// candHbdSkip records the choice. With in.txSearch set, each candidate also
// evaluates TX depth 1 (four TX_32X32 luma TUs) against depth 0 (one
// TX_64X64) at HBD (each depth's rate includes its own TX-size bits) and
// candHbdTxDepth records the cheaper depth. Lossless qindex == 0 uses the
// With in.txtSearch the depth-1 luma TUs also search DCT_DCT vs IDTX (the
// ENC_MR level-3 rate-cost threshold 250 and 15% inter SATD early exit) and
// the chosen per-TU types are reported in candHbdTxType; the tx-type symbol
// rate joins the non-skip rate and the chroma TUs use the type of the luma TU
// at their origin. Lossless qindex == 0 uses the
// real-plane 4x4 WHT coefficient bits with the same fullCost rate arms: a
// coded residual costs fastLumaRate + fastChromaRate + coefficient bits +
// skipFacBits[0][0] (TX-size bits are 0 at lossless; the lossless-segment gate
// forbids skipping a coded residual) and a block whose WHT TUs all eob to zero
// costs fastLumaRate + fastChromaRate + skipFacBits[0][1] with skip=1 (then
// the leaf emits skip=1 and recon stays the prediction). Returns the chosen
// index, or kInterDecisionMaxCands when nothing could be evaluated (the
// caller then keeps its 8-bit decision).
std::uint32_t chooseInterHbdCandidate(const InterDecisionTrace& trace,
                                      const InterHbdRerankInput& in,
                                      InterHbdRerankResult* out = nullptr);

// Steering item 3: the 8-bit real-plane re-rank for the 4:4:4 / 4:2:2
// low-delay P leaf. The 64x64 inter decision runs on the real luma tile and a
// 4:2:0 chroma proxy; this re-evaluates every simple single-reference
// candidate on the real 8-bit planes at the real chroma subsampling (4:4:4
// 0/0, 4:2:2 1/0, 4:2:0 1/1). Lossless qindex == 0 scores the real-plane
// prediction SSE with the trace candidate's totalRate; lossy qindex > 0 scores
// the fixed-emission 8-bit chain (TX_64X64 luma DCT_DCT compacted to the 32x32
// token domain at depth 0, four TX_32X32 luma TUs at depth 1, TX_32X32 chroma
// TUs: four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane), quantize with
// buildQuantTables(qindex), inverse
// transform on the prediction for the reconstruction SSE, and the
// txbEstimateCoeffBits coefficient-bit estimate (rate = fastLumaRate + coeff
// bits). The candidate cost is RDCOST(full_lambda_md[0], rate, dist);
// strict-< argmin in injection order is the decision.
struct InterRerankInput {
    const std::uint8_t* srcY;   // 64x64 luma source, stride srcStrideY
    std::uint32_t srcStrideY;
    const std::uint8_t* srcU;   // real chroma source (null when monochrome)
    std::uint32_t srcStrideU;
    const std::uint8_t* srcV;
    std::uint32_t srcStrideV;
    // Reference planes at the leaf origin with enough border for the candidate
    // MVs (byte strides, the pixels::Plane convention).
    const std::uint8_t* refY;
    std::uint32_t refStrideY;
    const std::uint8_t* refU;
    std::uint32_t refStrideU;
    const std::uint8_t* refV;
    std::uint32_t refStrideV;
    std::uint32_t fullLambda;  // av1LambdaAssignMd full_lambda_md[0] (8-bit)
    int chroma444;
    int chroma422;
    std::int32_t qindex;
    std::uint8_t allowHighPrecisionMv;  // 1 for the low-delay P cell
    cl::InterPredictionFn interPredictionFn;
    // Steering item 3: when set, lossy scoring compares the coded residual
    // against the skip option (reconstruction = prediction, distortion =
    // prediction SSE, rate = fastLumaRate + fastChromaRate + skipFacBits[0][1];
    // inter skip has no TX-size symbol bits) and chooses skip only when its
    // RDCOST is strictly smaller. The 8-bit 4:4:4/4:2:2 low-delay P leaf sets
    // this; its emitter codes skip=1 blocks.
    int skipSearch;
    // Steering item 3: when set, lossy scoring also searches luma TX depth 1
    // (four TX_32X32 TUs) beside depth 0 (one TX_64X64 TU) for the 8-bit
    // 4:4:4/4:2:2 low-delay P leaf, mirroring the HBD re-rank txSearch.
    int txSearch;
    // P3-6e: multi-type TXT in the 8-bit real-plane re-rank. When set (with
    // txSearch) each lossy depth-1 luma TX_32X32 TU evaluates DCT_DCT and
    // IDTX under the ENC_MR level-3 TXT controls (tx-type symbol rate gate
    // txtRateCostTh 250; 15% inter SATD early exit; IDTX with eob 0 is
    // rejected) and the chosen type is reported per TU in
    // InterRerankResult::candTxType. Inter chroma TUs follow the luma TU at
    // their origin (av1_get_tx_type). Zero keeps DCT_DCT only.
    int txtSearch;
    // P4-12s: ROTZOOM frame leaf scoring. When gmBorder > 0 only the
    // GLOBALMV single-reference candidate is eligible and its prediction is
    // the windowed warp (the frame ROTZOOM model in tile-window coordinates,
    // passed as gmWmtype/gmWmmat, refs at the tile origin with gmBorder pixels
    // of padding) on the real planes; skip and luma TX depth are then decided
    // on the real planes. Zero keeps the translational adapter path.
    int gmBorder;
    int gmWmtype;
    int gmWmmat[6];
};

struct InterRerankResult {
    std::uint32_t chosenIndex;       // kInterDecisionMaxCands when none evaluated
    std::uint64_t chosenCost;
    std::uint64_t candCost[kInterDecisionMaxCands];
    std::uint64_t candSse[kInterDecisionMaxCands];   // distortion used in the cost
    std::uint64_t candRate[kInterDecisionMaxCands];  // rate used in the cost
    std::uint64_t candCoeffBits[kInterDecisionMaxCands];  // coefficient bits in that rate
    std::uint8_t candSkip[kInterDecisionMaxCands];        // 1 = skip option chosen
    std::uint8_t candTxDepth[kInterDecisionMaxCands];     // luma TX depth chosen (0 or 1)
    // P3-6e: chosen luma TX_32X32 transform types in txOrg raster order
    // (TU0 (0,0), TU1 (32,0), TU2 (0,32), TU3 (32,32); 0 = DCT_DCT, 9 = IDTX).
    // All zero when skip is chosen, TX depth 0 won, TXT is off or lossless.
    std::uint8_t candTxType[kInterDecisionMaxCands][4];
    std::uint32_t evaluated;
};

// Re-evaluate trace.cands[0..numCands) on the real 8-bit planes. Single
// reference, simple-translation, non-interintra candidates are evaluated; the
// others (compound, warped, OBMC, inter-intra) are left at the max sentinel
// and cannot win. For lossy qindex > 0 the cost follows svt_aom_full_cost
// (rd_cost.c:1349-1470): coded residual rate = fastLumaRate + fastChromaRate +
// coefficient bits + getTxSizeBits(depth, true) at the 64x64 cell's zero TX
// context + skipFacBits[0][0]; a zero-coefficient block takes the no-coeff arm
// (fastLumaRate + fastChromaRate + skipFacBits[0][1]) and the emitter codes
// skip=1; with in.skipSearch the skip option uses the skip rate and wins only
// when strictly cheaper. With in.txSearch the lossy path also scores luma TX
// depth 1 (four TX_32X32 TUs) beside depth 0 (one TX_64X64 TU) and keeps the
// cheaper RDCOST option (candTxDepth; skip always reports depth 0). Lossless
// With in.txtSearch the depth-1 luma TUs also search DCT_DCT vs IDTX (the
// ENC_MR level-3 rate-cost threshold 250 and 15% inter SATD early exit) and
// the chosen per-TU types are reported in candTxType; the tx-type symbol rate
// joins the non-skip rate and the chroma TUs use the type of the luma TU at
// their origin. Lossless
// qindex == 0 uses the real-plane 4x4 WHT coefficient bits with the same
// fullCost rate arms: a coded residual costs fastLumaRate + fastChromaRate +
// coefficient bits + skipFacBits[0][0] (TX-size bits are 0 at lossless; the
// lossless-segment gate forbids skipping a coded residual) and a block whose
// WHT TUs all eob to zero costs fastLumaRate + fastChromaRate +
// skipFacBits[0][1] with skip=1 (then the leaf emits skip=1 and recon stays
// the prediction); depth stays 0. Returns the chosen index, or
// kInterDecisionMaxCands when nothing could be evaluated (the caller then
// keeps its proxy decision).
std::uint32_t chooseInterCandidate(const InterDecisionTrace& trace,
                                   const InterRerankInput& in,
                                   InterRerankResult* out = nullptr);

// The reference av1LambdaAssignMd lambda pair for the ENC_MR base-inter
// decision cell (the chain configureFullRd uses): full_lambda_md[0] and the
// high-bit-depth full_lambda_md[1].
void interDecisionLambdas(std::int32_t qindex, std::uint32_t* fullLambda0,
                          std::uint32_t* fullLambda1);

// The full decision driver for the single 64x64 searched leaf. Fills *blk
// (the ClBlk carrier) and, when non-null, *trace. Returns the chosen index
// (or kInterDecisionMaxCands on failure: null planes, wrong geometry).
// P4-3b: when carried != nullptr and the full-RD winner exists, the winner's
// recon/quant state is copied into *carried and blk->recon_tmp_*/coeff_tmp_*
// point at it (otherwise those ClBlk pointers stay null and the emitter keeps
// its fixed recomputation).
std::uint32_t decideInterBlock64(const InterDecisionInput& in, cl::ClBlk* blk,
                                 InterDecisionTrace* trace,
                                 InterCarriedState* carried = nullptr);

// Build the production low-delay-P subpel controls from the mode-config
// meSubpelLevel value. Exposed so tests can verify production consumption.
mdc::MdSubPelCtrls deriveInterDecisionSubpelCtrls(std::uint8_t meSubpelLevel);

// Test observation hook: the controls read by refineLeafMe on the most recent
// inter-decision call on this thread.
mdc::MdSubPelCtrls lastInterDecisionSubpelCtrls();

// P2-12b: the multi-reference + compound form of the single 64x64 leaf
// decision (artifact C frame 2). Forces multiRef = 1 on a copy of the input
// (ref list {LAST, BWDREF, LAST+BWDREF}, reference_mode SELECT, masked
// compound per enableMaskedCompound, jnt comp off) and runs the same driver.
// P4-3b: the optional carried state is filled like decideInterBlock64.
std::uint32_t decideInterCompoundBlock64(const InterDecisionInput& in, cl::ClBlk* blk,
                                         InterDecisionTrace* trace,
                                         InterCarriedState* carried = nullptr);

// ---------------------------------------------------------------------------
// P2-11a: the per-leaf searched driver over the 2x2 grid of 32x32 leaves
// (artifact B). Same 64x64 4:2:0 cell and fixture as artifact A; the four
// leaves are decided in decode Z-order (TL, TR, BL, BR). Each leaf's AMVP
// stack / DRL / mode_ctx and the single-ref neighbour contexts come from the
// already-decided neighbours through the same rules the decoder mirrors
// (generate_av1_mvp_table over the extent-filled mi grid,
// compute_inter_mode_ctx_light, collect_neighbors_ref_counts).
// ---------------------------------------------------------------------------
constexpr std::uint32_t kInterGridLeaves = 4;

struct InterGridLeafDecision {
    std::uint32_t leafIndex;             // Z-order 0..3 (TL, TR, BL, BR)
    std::int32_t x, y;                   // leaf pixel origin
    cl::ClBlk blk;                       // the decided leaf (mode/MV/predmv/drl/mode ctx)
    InterDecisionTrace trace;            // candidate list + luma dists + costs + chosen
    std::int16_t modeCtx;                // inter_mode_ctx[LAST]
    std::uint8_t refMvCount;             // ref_mv_count[LAST]
    std::int32_t refMvWeight[4];         // ref_mv_stack[LAST][0..3].weight
    std::uint8_t neighborsRefCounts[8];  // collect_neighbors_ref_counts result
    std::uint64_t estimateRefBits;       // estimate_ref_frames_num_bits[LAST]
    std::int8_t drlCtx[2];               // blk->drl_ctx (NEWMV): -1 slots when absent
    std::int8_t drlCtxNear[2];           // blk->drl_ctx_near (NEARMV): -1 slots when absent
};

struct InterGridDecision {
    std::uint32_t numLeaves;
    InterGridLeafDecision leaves[kInterGridLeaves];
    // P2-14a: the frame-level GM outcome (estimated model + the
    // set_global_motion_field model that the header and prediction use).
    std::uint8_t gmApplied;
    std::int32_t gmWmtype;
    std::int32_t gmWmmat[6];
    std::int32_t gmEstWmtype;
    std::int32_t gmEstWmmat[6];
    std::int32_t gmCorrespondences;
    std::int64_t gmRefSad;
};

// Returns 0 on success, nonzero on bad input. P4-3b: when carried != nullptr
// it must point at kInterGridLeaves (4) InterCarriedState entries in leaf
// Z-order; each decided leaf's ClBlk.recon_tmp_*/coeff_tmp_* then point into
// the matching entry (full-RD winner copied out of the local DecisionState).
std::uint32_t decideInterGrid2x2(const InterDecisionInput& in, InterGridDecision* out,
                                 InterCarriedState* carried = nullptr);

// dtrace2 row replay: explicit candidate + neighbour-context fixture through
// the same fast cost + chooser (estimate_ref_frames_num_bits is recomputed
// from the echoed neighbor ref counts, as the compiled-SVT generator does).
struct InterGridTraceContext {
    std::int16_t modeCtx;
    std::uint8_t refMvCount;
    std::int32_t refMvWeight[4];
    std::uint8_t neighborsRefCounts[8];
};
void runInterGridTrace(const InterTraceInput& in, const InterGridTraceContext& ctx,
                       InterDecisionTrace* out);

// ---------------------------------------------------------------------------
// P2-12a: the multi-reference + compound G2 replay (expected_rdo Section 15).
// The artifact-C inter2 cell: ref list {LAST, BWDREF, LAST+BWDREF}, reference
// mode SELECT, masked compound on, jnt comp off, order hints off.
// ---------------------------------------------------------------------------
// One echoed neighbour state (above or left mbmi) of the row.
struct InterP212Neighbor {
    int avail;   // up_available / left_available
    int second;  // has_second_ref
    int group;   // comp_group_idx
    int idx;     // compound_idx
    int rf0;     // ref_frame[0]
};

// Row `refs`: estimate_ref_frame_type_bits for the three ref types and
// estimate_ref_frames_num_bits over the 3-entry list, from the echoed
// neighbour state + neighbour ref counts.
struct InterRefsTraceInput {
    InterP212Neighbor above;
    InterP212Neighbor left;
    std::uint8_t neighborsRefCounts[8];
};
struct InterRefsTraceOutput {
    std::uint64_t frameTypeBits[3];  // LAST, BWDREF, LAST+BWDREF
    std::uint64_t framesNumBits[3];  // estimate_ref_frames_num_bits slots
    std::int32_t compRefType;        // av1_ref_frame_type({LAST,BWDREF}) = 8
};
void runInterRefsTrace(const InterRefsTraceInput& in, InterRefsTraceOutput* out);

// Row `cmp`: the artifact-C candidate fast-cost/compound-rate matrix.
constexpr std::uint32_t kInterCompoundMaxCands = 16;
struct InterCompoundCandInput {
    std::int32_t mode;
    std::int32_t refFrame[2];
    std::int32_t mv[2];       // packed Mv as_int
    std::int32_t predMv[2];   // packed pred_mv as_int
    std::uint8_t drlIndex;
    std::int32_t compGroupIdx;
    std::int32_t compoundIdx;
    std::int32_t compoundType;
    std::int32_t wedgeIdx;
    std::int32_t wedgeSign;
    std::int32_t maskType;
    std::uint64_t lumaFastDist;
};
struct InterCompoundTraceInput {
    std::uint32_t fullLambda;
    InterP212Neighbor above;
    InterP212Neighbor left;
    std::uint8_t neighborsRefCounts[8];
    std::int32_t enableMaskedCompound;
    std::int32_t enableJntComp;
    std::int32_t bsize;  // l16_rdo::BlockSize (BLOCK_32X32 = 9, BLOCK_8X8 = 3)
    std::int16_t modeCtx[3];        // LAST, BWDREF, LAST+BWDREF
    std::uint8_t refMvCount[3];
    std::int32_t refMvWeight[3][4];
    std::uint32_t numCands;
    InterCompoundCandInput cands[kInterCompoundMaxCands];
};
struct InterCompoundCandOutput {
    std::uint64_t fastCost;
    std::uint64_t fastLumaRate;
    std::uint64_t fastChromaRate;
    std::uint32_t compoundRate;
};
struct InterCompoundTraceOutput {
    std::uint32_t numCands;
    InterCompoundCandOutput cands[kInterCompoundMaxCands];
};
void runInterCompoundTrace(const InterCompoundTraceInput& in, InterCompoundTraceOutput* out);

}  // namespace pipeline
