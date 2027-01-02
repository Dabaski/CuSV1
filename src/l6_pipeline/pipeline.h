#pragma once

#include <cstdint>
#include <cstddef>

#include <pixels.h>
#include <intra.h>
#include <motion.h>
#include <transform.h>
#include <entropy.h>
#include "rdlite.h"
#include "coding_loop_driver.h"  // cl::InterPredictionFn + the inter-args wall (a4b)
#include "restoration_wiring.h"  // CDEF-4c-4c: KeyframeRestorationState (forward-decl only, collision-free)

namespace pipeline {

// Compose the 4x4 host block path, mirroring the SVT chain:
//   build_intra_predictors -> av1_subtract_block (int16, no clamping)
//   -> av1_tranform_two_d_core_c (4x4, shift {2,0,0})
// src window is taken from the luma Plane at (px, py); edges are supplied by
// the caller following buildIntraPredictors' convention.
void encodeBlock4x4(const pixels::Plane& plane, int px, int py, const std::uint8_t* aboveRef, int nTopPx,
                    int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx, int nBottomLeftPx,
                    std::uint8_t aboveLeft, intra::PredictionMode mode, int angleDelta,
                    transforms::TxType txType, std::int32_t coeffs[16]);

// Round trip: encode (predict + residual + fwd 2D) then reconstruct
// (invTxfm2dAdd4x4 onto the same predictor). recon = SVT's recon for the
// same chain - fixed-point fwd+inv is lossy in general, so recon is NOT
// guaranteed to equal the source block.
void encodeRecon4x4(const pixels::Plane& plane, int px, int py, const std::uint8_t* aboveRef, int nTopPx,
                    int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx, int nBottomLeftPx,
                    std::uint8_t aboveLeft, intra::PredictionMode mode, int angleDelta,
                    transforms::TxType txType, std::int32_t coeffs[16], std::uint8_t recon[16],
                    const intra::NeighborContext& neighbors = intra::NeighborContext(),
                    bool disableEdgeFilter = false);

// Frame-level intra round trip: raster order over 4x4 blocks, each block
// predicting from RECONSTRUCTED neighbors only (never source pixels).
// Availability (see note): above iff by > 0; left iff bx > 0; above-left iff
// both; top-right iff by > 0 && bx + 1 < gridW; bottom-left NEVER (not yet
// reconstructed). SVT's full rules live in svt_aom_intra_has_top_right /
// bottom_left; this raster simplification is M1's scope. Mode uniform per
// run; the transform type is DERIVED (RE7: the lossless q0 walk folds to
// DCT_DCT - the decoder's q0 rule, dav1d recon_tmpl.c:363-365). coeffs: 16
// per block, row-major block order.
void encodeFrameRecon4x4(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                         intra::PredictionMode mode, int angleDelta);

void encodeFrameRecon8x8(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                         intra::PredictionMode mode, int angleDelta);

// D3 frame-level mode decision: raster 4x4 loop, each block's mode chosen by
// decideBlockMode4x4 against RECONSTRUCTED neighbor edges (M1 availability),
// winner encoded via encodeRecon4x4; chosen modes recorded per block and fed
// into NeighborContext (filt_type live) for subsequent blocks. coeffs: 16
// per block, row-major block order; modes: one per block.
void encodeFrameAuto4x4(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                        std::uint8_t* modes);

// Q2: same D3 loop with the FP quantizer wired at a fixed qindex
// (quantize_fp_helper_c at log_scale 0): qcoeff = coded coeffs, dqcoeff
// feeds the inverse, so recon carries real quantization loss.
void encodeFrameAuto4x4Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                         std::uint8_t* modes, std::int32_t qindex,
                         entropy::AomWriter* w = nullptr, entropy::EcFrameContext* fc = nullptr,
                         entropy::DcSignLevelCoeffNa* na = nullptr);

// QW2: 8x8 round trip with the FP quantizer wired at a fixed qindex
// (quantize_fp_helper_c at n_coeffs=64, log_scale 0 per
// av1_get_tx_scale_tab[TX_8X8] = 0). qcoeff = coded coeffs; dqcoeff feeds
// invTxfm2dAdd8x8 onto the raw predictor.
void encodeFrameRecon8x8Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                          intra::PredictionMode mode, int angleDelta, std::int32_t qindex);

// QW2: D3 policy loop at 8x8 with the FP quantizer wired at a fixed qindex.
// SCAN POLICY IS OURS: fixed defaultScan8x8 for every block (see
// encodeFrameAuto4x4Q); SVT selects per mode/tx type via get_scan_order.
void encodeFrameAuto8x8Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                         std::uint8_t* modes, std::int32_t qindex,
                         entropy::AomWriter* w = nullptr, entropy::EcFrameContext* fc = nullptr,
                         entropy::DcSignLevelCoeffNa* na = nullptr);

// C7: 16x16 frame compositions. M1 availability: above iff by > 0, left iff
// bx > 0, above-left iff both, top-right iff by > 0 && bx + 1 < gridW, and
// the top-right extension carries REAL reconstructed samples (FR-series
// gather: above[B..2B-1] = recon[(py-1)][px+B..px+2B-1]). The 16x16 fwd/inv
// roundtrip is exact, so recon == source for every block.
void encodeFrameRecon16x16(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           intra::PredictionMode mode, int angleDelta);

// BSF1: optional key-frame luma symbol emission (D5: symbols only). When w
// != null, the frame emits, per block in raster order: the kf y mode symbol
// (writeKfLumaMode, entropy_coding.c:1026-1040) with the context pair from
// the DECIDED neighbor modes (getKfYModeCtx, :1004-1021; DC_PRED context
// when unavailable), the angle-delta symbol when the decided mode is
// directional (delta 0), and the filter-intra flag=0 symbol
// (writeFilterIntra with FILTER_INTRA_MODES) where filterIntraAllowed
// (mode_decision.c:108-119). fc is initialized via initDefaultEcFrameContext
// and returned ADAPTED (the caller reads the same stream back with it). The
// caller assigns w->ec.buf; the function resets the encoder, forces
// allow_update_cdf = 1 and finishes with odEcStopEncode. No partition/skip
// symbols (ECP1/ECP2) and no tile assembly (BSF3/BSF4) at this stage. GPU
// frame paths are unchanged (host-decision-path bookkeeping only).
void encodeFrameAuto16x16(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                          std::uint8_t* modes,
                          entropy::AomWriter* w = nullptr, entropy::EcFrameContext* fc = nullptr);

void encodeFrameRecon16x16Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                            intra::PredictionMode mode, int angleDelta, std::int32_t qindex);

void encodeFrameAuto16x16Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           std::uint8_t* modes, std::int32_t qindex,
                           entropy::AomWriter* w = nullptr, entropy::EcFrameContext* fc = nullptr,
                           entropy::DcSignLevelCoeffNa* na = nullptr);

// L6: 32x32 frame compositions. M1 availability + FR-series REAL recon
// top-right gather (above[B..2B-1] = recon[(py-1)][px+B..px+2B-1]); the
// 32x32 fwd/inv roundtrip is exact, so recon == source for every block.
void encodeFrameRecon32x32(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           intra::PredictionMode mode, int angleDelta);

void encodeFrameAuto32x32(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                          std::uint8_t* modes);

void encodeFrameRecon32x32Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                            intra::PredictionMode mode, int angleDelta, std::int32_t qindex);

void encodeFrameAuto32x32Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           std::uint8_t* modes, std::int32_t qindex,
                           entropy::AomWriter* w = nullptr, entropy::EcFrameContext* fc = nullptr,
                           entropy::DcSignLevelCoeffNa* na = nullptr);

// L9: 64x64 frame compositions. M1 availability + FR-series REAL recon
// top-right gather (above[B..2B-1] = recon[(py-1)][px+B..px+2B-1]). DCT-only
// at 64x64. The 64x64 fwd net shift is 0 (2-2-2) - the roundtrip is lossy
// like 8x8/32x32 (recon != source).
void encodeFrameRecon64x64(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           intra::PredictionMode mode, int angleDelta);

void encodeFrameAuto64x64(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                          std::uint8_t* modes);

void encodeFrameRecon64x64Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                            intra::PredictionMode mode, int angleDelta, std::int32_t qindex);

void encodeFrameAuto64x64Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                           std::uint8_t* modes, std::int32_t qindex,
                           entropy::AomWriter* w = nullptr, entropy::EcFrameContext* fc = nullptr,
                           entropy::DcSignLevelCoeffNa* na = nullptr);

// C1 experimental GPU-selected variant: useGpu=true selects the GPU path only
// when compiled with AV1_ENABLE_GPU_64X64 and a CUDA device is available;
// otherwise the identical host path runs.
void encodeFrameAuto64x64QEx(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                              std::uint8_t* modes, std::int32_t qindex, bool useGpu,
                              entropy::AomWriter* w = nullptr, entropy::EcFrameContext* fc = nullptr,
                              entropy::DcSignLevelCoeffNa* na = nullptr);

// D2 mode decision - THE POLICY IS THIS PROJECT'S, NOT SVT's: SVT's real
// mode decision is full RD with rate costs. The 1:1 guarantee covers every
// primitive (predict / transform / SAD); the policy (SAD-only, fixed
// candidate set of all 13 PredictionModes, deterministic tie-break = lowest
// mode index) is documented here and attributed to no one else.
// angleDelta = 0 and filter-intra off for all candidates (parked).
// neighbors: chosen neighbor modes for filt_type (default = no history).
// RE5 UPDATE: the ranking is now RD-lite (see rdlite.h); the sad field stays
// the SAD bookkeeping value, rd is the winning RDCOST.
// RE6 UPDATE: angleDelta is the winning candidate's chosen delta; 0 for every
// non-directional winner and for every 4x4 block (av1_use_angle_delta,
// intra_prediction.h:214-216 = bsize >= BLOCK_8X8). Consumed by the emission
// walks (the predict at the delta + the writeKfLumaMode symbol write).
// RE7 UPDATE: txType is the winner's DERIVED luma transform type
// (lumaIntraTxType = intra_mode_to_tx_type mode_decision.c:2975-2979 + the
// ext-tx-used fold; q0 folds DCT_DCT). Consumed by the emission walks (the
// fwd/quant/inv composition + the writeTxbCoeffs symbol).
struct ModeDecision {
    intra::PredictionMode mode;
    std::uint32_t sad;
    std::uint64_t rd;
    int angleDelta;
    // RE7: the winner's DERIVED luma tx type - the emission composes and
    // signals at it (lumaIntraTxType, rate_est.cpp:2415-2420 = intra_mode_
    // to_tx_type mode_decision.c:2975-2979 + the ext-tx-used fold). DCT_DCT
    // at q0 (the decoder's q0 rule, dav1d recon_tmpl.c:363-365).
    transforms::TxType txType;
};

// ---- CH3: chroma (4:2:0) frame compositions --------------------------------
// The UV plane is its own plane (32x32 = the 4:2:0 decimation of a 64x64
// luma frame), blocks are UV-sized, availability is per-plane (chroma
// above/left mbmi). Dispatch: uv_mode folds via intra::uv2y (get_uv_mode,
// common_utils.h:130-133) and the builder never sees FI
// (enc_intra_prediction.c:641). The D2 policy scores the 13 folded UV
// candidates (uv modes 0..12; UV_CFL_PRED is NOT a candidate - the
// mode-decision CFL combine is out of scope, its prediction-surface fold is
// DC and DC_PRED is a candidate; policy named).
ModeDecision decideBlockModeUv16x16(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                    int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                    int nBottomLeftPx, std::uint8_t aboveLeft,
                                    const intra::NeighborContext& neighbors = intra::NeighborContext());

void encodeFrameReconChroma16x16(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                                 intra::UvPredictionMode mode, int angleDelta, transforms::TxType txType);

void encodeFrameAutoChroma16x16(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                                std::uint8_t* modes, transforms::TxType txType);

void encodeFrameReconChroma16x16Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                                  intra::UvPredictionMode mode, int angleDelta, std::int32_t qindex,
                                  transforms::TxType txType);

void encodeFrameAutoChroma16x16Q(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                                 std::uint8_t* modes, std::int32_t qindex, transforms::TxType txType);

// ---- CS4: the chroma-emitting Q walk ---------------------------------------
// The size-generic UV D2 decision (the CH3 policy: 13 folded candidates via
// intra::uv2y, UV_CFL_PRED excluded, SAD at the UV size, tie = lowest index).
ModeDecision decideBlockModeUv(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                               int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                               int nBottomLeftPx, std::uint8_t aboveLeft, int uvB,
                               const intra::NeighborContext& neighbors = intra::NeighborContext());

// The chroma-emitting Q loop over the 4:2:0 planes. Per luma block (lumaB in
// {8, 16, 32, 64}; the UV tx = lumaB/2 per the av1_get_max_uv_txsize map,
// common_utils.h:142-149) in raster order: [luma kf mode symbol -> uv_mode
// symbol (writeUvMode, the DECIDED chroma mode; ONE uv_mode per block - the
// V TU shares the U-plane decision, the walk's documented policy) -> the uv
// angle-delta symbol where gated (bsize >= 8X8 AND the folded mode
// directional)] then the LUMA chain -> the U chain -> the V chain (U BEFORE
// V, three separate per-plane NAs; luma whole-block txb_skip_ctx 0; chroma
// ctx_base + 7 per the :310-314 branch via the CS1 wrapper plumbing). CHROMA
// OWNERSHIP (is_chroma_reference, common_utils.h:315-320): 4:2:0, TRUE only
// at odd mi_row AND odd mi_col for 4x4 luma blocks - a single-4x4-TU frame
// codes NO chroma; the (1,1) owner carries the quad's UV TU at UV
// ((px & ~7) >> 1, (py & ~7) >> 1) (ROUND_UV, definitions.h:327). The
// modes/eobs arrays carry 0xFF/0xFFFF markers for non-referenced blocks. The
// lumaB=64 luma chain runs the TX_64X64 scan contract (the compacted
// 1024-position emission domain). No partition/skip symbols (the ratified
// TD5b-era shape extended). The v3 SPS/frame-header composition is NOT
// wired here (CS5).
// The bottom-left AVAILABILITY rule, in one named place, shared by the luma
// and the chroma call sites and parameterised only by the block size.
//
// This is the CALLER side of the RT10b policy and its counterpart: the caller
// supplies availability, the builder supplies the mode predicate.
// build_intra_predictors mutates ONE variable in sequence - seed from
// NEED_BOTTOMLEFT, force 0 for filter-intra, then OVERWRITE with
// is_dr_mode && p_angle > 180 (intra.cpp:546, needBottom = pAngle > 180) - so
// duplicating the mode predicate at a call site is the trap RT10b already paid
// for once. What is NOT duplicated here is the geometric rule.
//
// The rule: the below-left leaf of (by, bx) is (by+1, bx-1), and it is
// available exactly when it exists (bx > 0 and by+1 < grid) and precedes this
// leaf in Z-order. That axis IS decode-order dependent, unlike the top-right.
// Note there is no y + th >= h term, and dav1d's unset branch is
// (!have_left || y + th >= h) - for a WHOLE-LEAF block in a LEAF-ALIGNED frame
// the two are equivalent, because "touches the plane bottom" is "the leaf is on
// the last row" is "by + 1 < grid" being false. The one assumption that would
// make a missing term live is a frame whose dimensions are not leaf-aligned, or
// a partial block; our walk produces neither.
//
// Returns blockPx when the extension is available, 0 otherwise. CONTRACT: bx > 0
// means "this block has a left neighbour" - the l6 hasLeft conjunct is
// subsumed by the bx <= 0 test, so a caller holding a DIFFERENT notion of
// availability must not pass its own flag as bx, and the signature will not warn
// them. Exposed (not a test-only seam) so the availability rule is DIRECTLY
// CALLABLE: the CS4 walk test asserts this function's output for every leaf of
// every geometry against a sum derived from the Z-order map and the committed
// gate modes, which is the alternative to hand-transcribing a leaf count into a
// test.
int bottomLeftPx(int bIdx, int by, int bx, int grid, const int* zPos, int blockPx);

// RT21: the ABOVE-RIGHT twin of bottomLeftPx, the same shape with the diagonal
// on the other corner: the above-right owner is (by-1, bx+1), available exactly
// when its Z-order position precedes this leaf's own. The structural conjuncts
// (a right neighbour exists; a row above exists) are the bx/by guards, mirroring
// bottomLeftPx's bx <= 0 / by + 1 >= grid. Exposed for the same reason: the CS4
// walk test asserts this function's output for every leaf of every geometry
// against the rule restated from the Z-order map.
int topRightPx(int bIdx, int by, int bx, int grid, const int* zPos, int blockPx);

void encodeFrameChromaQ(const pixels::Plane& srcY, const pixels::Plane& srcU,
                        const pixels::Plane& srcV, pixels::Plane& reconY, pixels::Plane& reconU,
                        pixels::Plane& reconV, std::int32_t* coeffsY, std::int32_t* coeffsU,
                        std::int32_t* coeffsV, std::uint8_t* modesY, std::uint8_t* modesU,
                        std::uint8_t* modesV, std::uint16_t* eobsY, std::uint16_t* eobsU,
                        std::uint16_t* eobsV, std::int32_t qindex, int lumaB,
                        entropy::AomWriter* w,
                        entropy::EcFrameContext* fc, entropy::DcSignLevelCoeffNa* naY,
                        entropy::DcSignLevelCoeffNa* naU, entropy::DcSignLevelCoeffNa* naV,
                        const KeyframeRestorationState* rst = nullptr);

// P4-3 / P4-3 tail: the generic keyframe SB-grid walk (forced recursive
// partition tree, DC_PRED luma + UV, skip=0 / real qindex residual, TX_64X64
// luma + TX_32X32 chroma on 64x64 leaves, TX_16X16 luma + TX_8X8 chroma on
// 16x16 leaves, and TX_8X8 luma + TX_4X4/TX_8X8/TX_4X8 chroma on 8x8
// leaves). One tile, raster SB order, recursive DFS leaf order. The
// forced tree: 64x64 -> PARTITION_NONE iff has_rows && has_cols, else
// PARTITION_SPLIT (gathered 2-symbol alias when one flag is false, symbol-less
// forced SPLIT when both are false); 32x32 -> PARTITION_SPLIT; 16x16 ->
// PARTITION_NONE when both flags hold, else PARTITION_SPLIT; an incomplete
// 16x16 node splits into 8x8 leaves (8x8 -> PARTITION_NONE).
// keyframeGridGeometryValid walks that tree and accepts every W/H multiple of
// 8 up to 4096 (DcSignLevelCoeffNa / partition-context arrays hold 1024 mi
// units); reason (optional) gets the first rejection.
// keyframeLosslessGeometryValid accepts the same geometry (lossless CFL is
// gated on a 4x4 chroma block).
// keyframeGridLeafCount is the exact number of leaves in that tree.
// monochrome != 0: luma only (srcU/srcV, reconU/reconV, coeffsU/V, eobsU/V,
// naU/naV may be null). Outputs are indexed PER LEAF in tree (DFS) order:
// coeffsY[leaf*1024..] = luma qcoeff (compact 32x32 token domain for a 64x64
// leaf, 16x16 raster for a 16x16 leaf), eobsY[leaf]. The chroma stride per
// leaf depends on the subsampling: 4:2:0 uses one 1024-entry slot at
// leaf*1024 (low 256 / 64 for 16x16 / 8x8 leaves; 8x8 lossy leaves use the
// low 16 / 64 / 32); 4:4:4 uses four slots at leaf*4096 (a 64x64 leaf writes
// its four TX_32X32 TUs at +0/+1024/+2048/+3072; 16x16 / 8x8 leaves use the
// low 256 / 64 of their slot); 4:2:2 uses two slots at leaf*2048 (a 64x64
// leaf writes its two TX_32X32 TUs at +0/+1024; 16x16 / 8x8 leaves use the
// low 128 / 32). eobsU/V[leaf] holds the leaf's last chroma TU end-of-block;
// 8x8 lossless leaves write no coeffs and set eobsY/U/V = 0xFFFF. Buffers
// must hold keyframeGridLeafCount(W,H) luma slots, and leaf*4 / leaf*2 chroma
// slots for 4:4:4 / 4:2:2. reconY holds the visible WxH frame,
// reconU/V the (W/2)x(H/2) chroma. Emits nothing when w/fc are null
// (recon/coeffs still produced). Does not refactor encodeFrameChromaQ (the
// pinned 64x64 decision walk stays byte-identical).
bool keyframeGridGeometryValid(int w, int h, std::string* reason);
int keyframeGridLeafCount(int w, int h);
// P4-9: lossless surface.
// Lossless keyframes use the same forced recursive keyframe tree and generic
// grid geometry with 8x8 partial-edge leaves, so every multiple-of-8
// dimension up to 4096 is covered.
// Each leaf codes its visible area as TX_4X4 units (ONLY_4X4 derived from
// coded_lossless; the header writes no tx_mode bit and no tx_type symbol): a
// 64x64 leaf codes up to its visible 64x64 luma / 32x32 chroma extent, a 16x16
// leaf codes 16x16 luma / 8x8 chroma, and an 8x8 leaf codes 8x8 luma and 4x4
// (4:2:0), 8x8 (4:4:4) or 4x8 (4:2:2) chroma.
// Each TU is a reversible 4x4 WHT (reference
// svt_aom_estimate_transform lossless branch, transforms.c:3440-3451) with the
// qindex-0 quantizer output levels = transposed fwdFwht4x4 / 4 and dequant
// 4*levels.
bool keyframeLosslessGeometryValid(int w, int h);
// Lossless 4x4 WHT TU helper: residual[16] (raster) -> encoded levels[16]
// (raster coefficient-buffer layout: transposed fwdFwht4x4 / 4, i.e. the
// qindex-0 qcoeff) and eob in the default 4x4 scan order. Returns eob.
int losslessTx4x4(const std::int16_t residual[16], std::int32_t levels[16]);
// Decoder-conformant lossless 4x4 reconstruction: dq = 4*levels (qindex-0
// dequant), inverse WHT (eob > 1: iwht4x4_16Add; 1: iwht4x4_1Add; 0:
// prediction only), clipped and added to pred[16] (raster) -> recon[16].
void losslessRecon4x4(const std::int32_t levels[16], int eob, const std::uint8_t pred[16],
                      std::uint8_t recon[16]);
// P4-10a: 10-bit keyframe surface on the generic keyframe grid (64x64 and
// 16x16 leaves; luma DC_PRED, chroma DC_PRED; HBD intra prediction/transform/
// quant/emission/recon). 4:2:0 and monochrome (P4-10a/P4-10b); Checkpoint 1
// adds 4:4:4 lossless and lossy keyframes at 64-multiple dimensions via the
// trailing chroma444 flag (full-size chroma planes) and 4:2:2 keyframes via
// the trailing chroma422 flag (half-width, full-height chroma; 64x64 and 16x16
// lossless leaves with BLOCK_32X64/BLOCK_8X16 chroma blocks; 8/10-bit lossy
// 64x64 leaves with a BLOCK_32X64 chroma block coded as two TX_32X32 TUs and
// lossy 16x16 leaves with a BLOCK_8X16 chroma block coded as one TX_8X16 TU).
bool keyframeHbdGeometryValid(int w, int h);
// Planar 16-bit source/recon (stride = width, or width/2 for 4:2:0 chroma).
// qindex 0..255 (0 = lossless); single-frame keyframe walk; 4:2:0, monochrome
// or 4:4:4. Recon is the decoder-conformant HBD reconstruction (prediction +
// inverse HBD transform of the dequantized qcoeff); the artifact gate compares
// the decoder's yuv420p10le output against this recon raw.
void encodeFrameKeyframeGridHbd10Q(const std::uint16_t* srcY, std::uint16_t* reconY,
                                   const std::uint16_t* srcU, const std::uint16_t* srcV,
                                   std::uint16_t* reconU, std::uint16_t* reconV, int width,
                                   int height, std::int32_t qindex, entropy::AomWriter* writer,
                                   entropy::EcFrameContext* fc,
                                   entropy::DcSignLevelCoeffNaWide* naY,
                                   entropy::DcSignLevelCoeffNaWide* naU,
                                   entropy::DcSignLevelCoeffNaWide* naV,
  int monochrome = 0,
  const KeyframeRestorationState* rst = nullptr,
  int chroma444 = 0, int chroma422 = 0, int bitDepth = 10);
void encodeFrameKeyframeGridQ(const pixels::Plane& srcY, const pixels::Plane& srcU,
                              const pixels::Plane& srcV, pixels::Plane& reconY,
                              pixels::Plane& reconU, pixels::Plane& reconV,
                              std::int32_t* coeffsY, std::int32_t* coeffsU,
                                std::int32_t* coeffsV, std::uint16_t* eobsY,
                                std::uint16_t* eobsU, std::uint16_t* eobsV,
                                std::int32_t qindex, entropy::AomWriter* w,
                                entropy::EcFrameContext* fc,
                                entropy::DcSignLevelCoeffNaWide* naY,
                                entropy::DcSignLevelCoeffNaWide* naU,
                                entropy::DcSignLevelCoeffNaWide* naV, int monochrome,
                                int lossless = 0, const KeyframeRestorationState* rst = nullptr,
                                int chroma444 = 0, int chroma422 = 0,
                                int txModeSelect = 0, int txDepthSearch = 0,
                                std::uint16_t* leafTUEobsOut = nullptr,
                                int* leafTxDepthOut = nullptr);
// P4-9: trailing lossless = 1 selects the lossless 4x4 WHT leaf path
// (qindex 0; keyframeLosslessGeometryValid geometry; per-leaf coeffs/eobs
// are NOT populated - eobs are set to the 0xFFFF sentinel when supplied -
// because a 64x64 lossless leaf carries 256+64+64 4x4 TUs, not one
// whole-block TU). Default 0 keeps every P4-3/P4-4 lossy call unchanged.

// P4-4: uniform tile geometry for a multi-tile keyframe frame, mirroring
// svt_av1_get_tile_limits / setTileInfo / calculateTileCols / calculateTileRows
// (entropy_coding.c:2450-2535). Full-SB tile surface: W and H must be
// multiples of 64 (<= 4096), the uniform spacing must yield exactly
// 2^tileColsLog2 x 2^tileRowsLog2 tiles, and the layout must satisfy the
// reference tile limits (4096-px tile width, 2304-SB tile area, 64x64 max
// grid, 128 tiles). Fills the pixel bounds of each column/row and returns
// the tile count in raster order (row-major); returns 0 when the layout is
// invalid/unsupported. Arrays have room for 65 columns/rows.
int keyframeUniformTiles(int W, int H, int tileColsLog2, int tileRowsLog2, int* tileCols,
                         int* tileRows, int colStartPx[65], int colEndPx[65],
                         int rowStartPx[65], int rowEndPx[65]);

// P4-4: multi-tile keyframe SB-grid walk. Each tile is coded independently:
// its own entropy writer (tileWriters[t].ec.buf is set by the caller; the
// function resets pos/od_ec state), a fresh default CDF frame context per
// tile (keyframes primary_ref = PRIMARY_REF_NONE; reference
// reset_entropy_coding_picture resets the frame context per tile), tile-local
// partition context (pAbove/pLeft reset), tile-local coefficient NA arrays
// (reset), and tile-relative prediction availability (up_available =
// mi_row > tile.mi_row_start, left_available = mi_col > tile.mi_col_start,
// entropy_coding.c:4687-4688). tiles = 2^(cols+rows); the caller supplies
// tileWriters/tileCdfs arrays of that length. Output coeffs/eobs are indexed
// per leaf in tile raster order then DFS tree order. Returns the leaf count,
// or 0 on an invalid geometry/tile config or null arrays.
int encodeFrameKeyframeTilesQ(const pixels::Plane& srcY, const pixels::Plane& srcU,
                              const pixels::Plane& srcV, pixels::Plane& reconY,
                              pixels::Plane& reconU, pixels::Plane& reconV,
                              std::int32_t* coeffsY, std::int32_t* coeffsU,
                              std::int32_t* coeffsV, std::uint16_t* eobsY,
                              std::uint16_t* eobsU, std::uint16_t* eobsV, std::int32_t qindex,
                              entropy::AomWriter* tileWriters,
                              entropy::EcFrameContext* tileCdfs,
                              entropy::DcSignLevelCoeffNaWide* naY,
                              entropy::DcSignLevelCoeffNaWide* naU,
                              entropy::DcSignLevelCoeffNaWide* naV, int monochrome,
                                int tileColsLog2, int tileRowsLog2, int lossless = 0,
                                const KeyframeRestorationState* rstBase = nullptr,
                                entropy::RestorationRunningRefs* const* rstRefs = nullptr,
                                int chroma444 = 0, int chroma422 = 0,
                                int txModeSelect = 0, int txDepthSearch = 0,
                                std::uint16_t* leafTUEobsOut = nullptr,
                                int* leafTxDepthOut = nullptr);

// M1-a4b/a4c: the forced-decision inter emission walk. lumaB = 64 (the
// default): the single 64x64 4:2:0 leaf of docs/m1_a4_design_2026-12-17.md
// sections 0, 1.1, 1.2, 5-a4b. lumaB = 32 (M1-a4c,
// docs/m1_a4c_design_2026-12-17.md): the 2x2 grid of 32x32 leaves (root
// PARTITION_SPLIT + four PARTITION_NONE, extent-filled neighbor grid, derived
// mode_ctx 0/51/51/85 and single-ref ctx 1/2/2/2, luma TX_32X32 with the inter
// tx-type symbol on inter_ext_tx_cdf[3][TX_32X32] = AOM_CDF2(748), U/V
// TX_16X16 DCT_DCT). Forced
// decision: reference LAST, mode NEARESTMV, MV = (0,0), skip = 0,
// EIGHTTAP_REGULAR.
// lumaB == 64: luma TX_64X64 (the compacted emission domain: top-left 32x32
// -> quantizeFp64x64Token -> expand for inv64), chroma TX_32X32; outputs
// coeffsY[0..1023] compact qcoeff then zeros to 4096, coeffsU/V[0..1023],
// eobsY/U/V[0].
// lumaB == 32: the four leaves are visited in decode-partition Z-order (TL,
// TR, BL, BR); per leaf luma TX_32X32 + U then V TX_16X16; outputs are per
// RASTER leaf bidx = by*2+bx: coeffsY[bidx*1024 + i], coeffsU/V[bidx*256 + i],
// eobsY/U/V[bidx].
// U before V in both. refY/refU/refV are the reference frame's planes (frame
// 0's recon); reconY/reconU/reconV receive frame 1's recon. The prediction
// comes through
// the caller's cl::InterPredictionFn: l6 cannot link l19, so l19's
// encodeForcedInterFrame passes the real a1 adapter and the l6 test a forced
// ref-copy callable. Per leaf the walk emits the decoder-order symbol block:
//   [partition NONE at the 64x64 root (single leaf only) or root SPLIT then
//    leaf NONE at 32x32][skip=0 ctx 0][is_inter=1 ctx 0][single ref LAST:
//    p1/p3/p4 = 0,0,0 at ctx 1 / 2][inter mode NEARESTMV at mode_ctx 0 / 51 /
//    51 / 85: newmv=1, zeromv=1, refmv=0][luma chain][U chain][V chain]
// The luma tx-type symbol is emitted only for luma TUs whose inter set has
// >1 type (TX_32X32 here: DCT_IDTX, eset 3; the 64x64 path's TX_64X64 is
// DCTONLY and emits none); chroma never signals one (derived DCT_DCT). No
// tx-size / drl / mv / motion-mode / interp / compound / cdef / delta-q
// symbols for this forced config. The mode block is emitted through the
// landed l7 inter writers (inter_emission.h). All outputs are written
// (non-null required). Emits nothing when w/fc are null (recon still
// produced). Does not refactor encodeFrameChromaQ.
struct InterSearchedMultiRefPlan;
void encodeFrameInterHbd10Q(
    const std::uint16_t* srcY, const std::uint16_t* srcU, const std::uint16_t* srcV,
    const std::uint16_t* refY, std::uint32_t refStrideY,
    const std::uint16_t* refU, std::uint32_t refStrideU,
    const std::uint16_t* refV, std::uint32_t refStrideV,
    std::uint16_t* reconY, std::uint16_t* reconU, std::uint16_t* reconV,
    std::int32_t qindex, entropy::AomWriter* w, entropy::EcFrameContext* fc,
    entropy::DcSignLevelCoeffNa* naY, entropy::DcSignLevelCoeffNa* naU,
    entropy::DcSignLevelCoeffNa* naV, cl::InterPredictionFn interPredictionFn,
    const cl::ClBlk* searchedDecision, bool keepCdfState, bool monochrome,
    const KeyframeRestorationState* rst = nullptr, int bitDepth = 10,
    int gmBorder = 0, int switchableInterp = 0, int frameGmWmtype = 0);
// P4-12w: switchableInterp (1 = frame-header SWITCHABLE) adds the per-leaf
// write_mb_interp_filter symbol for the decided HBD searchedDecision pack
// (block_mi.interp_filters; 0 = EIGHTTAP_REGULAR) after the mode/MV suffix;
// frameGmWmtype is the frame-level GM model of the LAST slot (index 1). The
// defaults keep every pre-P4-12w caller and stream byte-identical.

void encodeFrameInterQ(const pixels::Plane& srcY, const pixels::Plane& srcU,
                       const pixels::Plane& srcV, const pixels::Plane& refY,
                       const pixels::Plane& refU, const pixels::Plane& refV,
                       pixels::Plane& reconY, pixels::Plane& reconU, pixels::Plane& reconV,
                       std::int32_t* coeffsY, std::int32_t* coeffsU, std::int32_t* coeffsV,
                       std::uint16_t* eobsY, std::uint16_t* eobsU, std::uint16_t* eobsV,
                       std::int32_t qindex, entropy::AomWriter* w,
                       entropy::EcFrameContext* fc, entropy::DcSignLevelCoeffNa* naY,
                       entropy::DcSignLevelCoeffNa* naU, entropy::DcSignLevelCoeffNa* naV,
                       cl::InterPredictionFn interPredictionFn, int lumaB = 64,
                       const cl::ClBlk* searchedDecision = nullptr,
                       const cl::ClBlk* searchedGrid = nullptr,
                       std::uint8_t searchedAllowHighPrecisionMv = 0,
                       const pixels::Plane* ref1Y = nullptr,
                       const pixels::Plane* ref1U = nullptr,
                       const pixels::Plane* ref1V = nullptr,
                       const InterSearchedMultiRefPlan* searchedMultiRef = nullptr,
                       int motionModeLevel = 0,
                       int ifsLevel = 0,
                      int interintraLevel = 0,
                      bool keepCdfState = false,
                       const KeyframeRestorationState* rst = nullptr,
                       bool monochrome = false,
                       int gmBorder = 0,
                       int switchableInterp = 0,
                       int frameGmWmtype = 0);

// Checkpoint 1: 8-bit low-delay P tile for 4:4:4 / 4:2:2. The predictor is a
// zero-MV single-reference LAST copy (luma 64x64; chroma 64x64 for 4:4:4 or
// 32x64 for 4:2:2), followed by the inter leaf plan (LAST, NEARESTMV, zero MV)
// and residual
// coding. qindex 0: ONLY_4X4 WHT TUs (luma BLOCK_64X64; chroma BLOCK_64X64 or
// BLOCK_32X64). qindex != 0: luma TX_64X64 DCT_DCT and chroma TX_32X32 DCT_DCT
// TUs (four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane). The optional
// rst state emits the tile's keyframe restoration block before the partition
// symbol for the restoration pass-2 emission. The caller restores the carried
// inter CDFs and passes the tile's carried luma CDF; this function begins and
// ends the inter CDF frame around the tile. Returns without writing on
// plane-shape mismatches. Steering item 3: when searchedDecision is non-null
// and interPredictionFn is set, the zero-MV reference copy is replaced by the
// searched mode/MV prediction through the wall with the real 4:4:4/4:2:2
// subsampling, and the searched leaf symbols (mode, MV, predmv, DRL) are
// written; the residual chain is unchanged.
// P4-12v: switchableInterp (1 = frame-header SWITCHABLE) adds the per-leaf
// write_mb_interp_filter symbol for the decided searchedDecision pack
// (block_mi.interp_filters; 0 = EIGHTTAP_REGULAR) after the mode/MV suffix;
// frameGmWmtype is the frame-level GM model of the LAST slot (index 1), so a
// translational GLOBALMV leaf still signals its filter while nontranslation
// GM/warp leaves do not. The defaults keep every pre-P4-12v caller and stream
// byte-identical.
void encodeFrameInterZeroMvChromaQ(
    const pixels::Plane& srcY, const pixels::Plane& srcU, const pixels::Plane& srcV,
    const pixels::Plane& refY, const pixels::Plane& refU, const pixels::Plane& refV,
    pixels::Plane& reconY, pixels::Plane& reconU, pixels::Plane& reconV,
    std::int32_t* coeffsY, std::int32_t* coeffsU, std::int32_t* coeffsV,
    std::uint16_t* eobsY, std::uint16_t* eobsU, std::uint16_t* eobsV,
    std::int32_t qindex, entropy::AomWriter* w, entropy::EcFrameContext* fc,
    entropy::DcSignLevelCoeffNa* naY, entropy::DcSignLevelCoeffNa* naU,
    entropy::DcSignLevelCoeffNa* naV, int chroma444, int chroma422,
    const KeyframeRestorationState* rst = nullptr,
    const cl::ClBlk* searchedDecision = nullptr,
    cl::InterPredictionFn interPredictionFn = nullptr,
    int gmBorder = 0, int switchableInterp = 0, int frameGmWmtype = 0);

// Checkpoint 1: 10-bit (HBD) twin of encodeFrameInterZeroMvChromaQ for one
// 64x64 tile at 4:4:4 / 4:2:2. Planes are contiguous uint16 samples: luma
// stride 64, chroma stride 64 (4:4:4) or 32 (4:2:2). qindex 0 codes HBD 4x4
// WHT residual TUs; qindex != 0 codes TX_64X64 luma (compacted token domain)
// and TX_32X32 chroma TUs. The optional rst state emits the tile restoration
// block for pass-2 emission. Returns without writing on shape mismatch.
// Steering item 3: when searchedDecision is non-null and interPredictionFn is
// set, the zero-MV copy is replaced by searched mode/MV prediction through the
// HBD wall with the real subsampling and explicit reference plane strides
// (refStrideY/U/V in uint16 elements; 0 selects the flat 64/uvW layout), and
// the searched leaf symbols are written; the residual chain is unchanged.
void encodeFrameInterZeroMvChromaHbd10Q(
    const std::uint16_t* srcY, const std::uint16_t* srcU, const std::uint16_t* srcV,
    const std::uint16_t* refY, const std::uint16_t* refU, const std::uint16_t* refV,
    std::uint16_t* reconY, std::uint16_t* reconU, std::uint16_t* reconV,
    std::int32_t qindex, entropy::AomWriter* w, entropy::EcFrameContext* fc,
    entropy::DcSignLevelCoeffNa* naY, entropy::DcSignLevelCoeffNa* naU,
    entropy::DcSignLevelCoeffNa* naV, int chroma444, int chroma422,
    const KeyframeRestorationState* rst = nullptr, int bitDepth = 10,
    const cl::ClBlk* searchedDecision = nullptr,
    cl::InterPredictionFn interPredictionFn = nullptr,
    std::uint32_t refStrideY = 64, std::uint32_t refStrideU = 0,
    std::uint32_t refStrideV = 0, int gmBorder = 0, int switchableInterp = 0,
    int frameGmWmtype = 0);
// P4-12w: switchableInterp / frameGmWmtype add the per-leaf
// write_mb_interp_filter symbol for the HBD 4:4:4/4:2:2 searched leaf from
// searchedDecision->block_mi.interp_filters (identity GM default; defaults
// keep every pre-P4-12w caller and stream byte-identical).

// P2-10b: the searched-decision form of encodeFrameInterQ (single 64x64 leaf
// only). When searchedDecision != nullptr the block mode/MV/predmv/DRL come
// from that carrier (the P2-10 decision driver's output), the real prediction
// wall runs at that MV (READ from blk.block_mi.mv[0]), the searched symbol
// block is emitted (writeSearchedInterLeafSymbols: inter mode, drl (empty on
// the P2 empty MVP stack), NEWMV mv = mv - predmv with allow_high_precision_mv
// 1 for the v4 header), and the residual/recon chains are unchanged. The
// forced path (searchedDecision == nullptr) is byte-for-byte unchanged.
//
// P2-11b: the searched 2x2 grid form (lumaB == 32): searchedGrid is an array
// of four ClBlk (decode Z-order TL, TR, BL, BR). Per leaf the wall runs at the
// decided MV and writeSearchedInterGridLeaf emits the decided mode/MV/DRL; the
// residual chains (luma TX_32X32 + U/V TX_16X16) are unchanged.
// searchedAllowHighPrecisionMv threads the v4 header's high-precision bit to
// encodeMv. Null searchedGrid = the forced a4c walk, byte-for-byte unchanged.

// Sum of squared sample differences over the full frame (integer, exact).
std::int64_t frameMse8(const pixels::Plane& a, const pixels::Plane& b);

// RE5: RD-lite keyframe multiplier. Reference-equivalent to
// svt_aom_compute_rd_mult for the production 8-bit KEY_FRAME configuration
// (l15_rc::computeRdMult: KF update, rtc=false, stats-based modulation=false).
// The historical name rdliteLambda is retained for callers; it is no longer a
// custom linear approximation.
std::uint32_t rdliteLambda(std::int32_t qindex);

ModeDecision decideBlockMode4x4(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                int nBottomLeftPx, std::uint8_t aboveLeft,
                                const intra::NeighborContext& neighbors,
                                const RdliteFrameCtx& rdlite);

// D3 policy generalized to 8x8 blocks: decideBlockMode8x8 scores all 13
// candidates with motion::sad8x8 (bit-exact with svt_nxm_sad_kernel_helper_c
// at 8x8); same tie-break = lowest mode index. Policy is ours.
ModeDecision decideBlockMode8x8(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                int nBottomLeftPx, std::uint8_t aboveLeft,
                                const intra::NeighborContext& neighbors,
                                const RdliteFrameCtx& rdlite);

// C7 policy generalized to 16x16 blocks: same D2 policy scored with
// motion::sad16x16 (bit-exact with svt_nxm_sad_kernel_helper_c at 16x16).
ModeDecision decideBlockMode16x16(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                  int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                  int nBottomLeftPx, std::uint8_t aboveLeft,
                                  const intra::NeighborContext& neighbors,
                                  const RdliteFrameCtx& rdlite);

// L5 policy generalized to 32x32 blocks: same D2 policy scored with
// motion::sad32x32 (bit-exact with svt_nxm_sad_kernel_helper_c at 32x32).
ModeDecision decideBlockMode32x32(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                  int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                  int nBottomLeftPx, std::uint8_t aboveLeft,
                                  const intra::NeighborContext& neighbors,
                                  const RdliteFrameCtx& rdlite);

// L9 policy generalized to 64x64 blocks: same D2 policy scored with
// motion::sad64x64 (bit-exact with svt_nxm_sad_kernel_helper_c at 64x64).
ModeDecision decideBlockMode64x64(const std::uint8_t* src, const std::uint8_t* aboveRef, int nTopPx,
                                  int nTopRightPx, const std::uint8_t* leftRef, int nLeftPx,
                                  int nBottomLeftPx, std::uint8_t aboveLeft,
                                  const intra::NeighborContext& neighbors,
                                  const RdliteFrameCtx& rdlite);

void encodeFrameAuto8x8(const pixels::Plane& src, pixels::Plane& recon, std::int32_t* coeffs,
                        std::uint8_t* modes);

std::string subtractCuSource();

}  // namespace pipeline
