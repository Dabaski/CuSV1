// l19_encoder - the M1-a4b forced-inter 2-frame driver (the first inter stream).
//
// Composes the two l6 emission walks with the real a1 prediction adapter and
// the l8 two-frame TU assembler:
//   frame 0 = pipeline::encodeFrameChromaQ (the CS4 S=32 / c32 keyframe walk,
//             lumaB 64, qindex 100);
//   frame 1 = pipeline::encodeFrameInterQ (the forced inter walk: LAST /
//             NEARESTMV / MV=(0,0) / skip=0 / EIGHTTAP_REGULAR, luma TX_64X64
//             + U/V TX_32X32) with l19_encoder::interPredictAdapter as the
//             cl::InterPredictionFn and frame 0's recon as the reference;
//   TU      = bitstream::assembleTwoFrameTUv3(key c32 tile, inter inter64 tile).
// One tile, two shown frames, 64x64 4:2:0, q100 (docs/m1_a4_design_2026-12-17.md
// section 0). The output is the committed structural_inter_64.obu stream.
#pragma once

#include <cstdint>

#include <pixels.h>

namespace pipeline {
struct InterDecisionTrace;
struct InterGridDecision;
}

namespace l19_encoder {

// Encode the forced-decision 2-frame stream over the CS4 fixture geometry.
// srcY is 64x64; srcU/srcV are 32x32 (4:2:0). Writes the temporal unit
// (TD + SPS(multi) + key OBU + TD + inter OBU) to dst and returns its size in
// bytes; returns 0 when dst is null, the planes are not the 64x64 / 32x32
// fixture geometry, or dst_bytes is smaller than the assembled TU. The
// reference for frame 1 is the internally reconstructed frame 0 (no external
// reference buffer, no l18 picmgmt: a4b scope).
std::uint32_t encodeForcedInterFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                     const pixels::Plane& srcY, const pixels::Plane& srcU,
                                     const pixels::Plane& srcV);

// M1-a4c: the 2x2-of-32x32 sibling driver (docs/m1_a4c_design_2026-12-17.md
// sec 5 a4c5). Same real-adapter, two-frame structure as encodeForcedInterFrame
// but the grid is 2x2 of 32x32 leaves and frame 0 is the CS4 S=16 (ecs416)
// keyframe:
//   frame 0 = pipeline::encodeFrameChromaQ (lumaB 32, qindex 100; ecs416);
//   frame 1 = pipeline::encodeFrameInterQ (lumaB 32: root PARTITION_SPLIT +
//             four 32x32 NONE leaves, neighbor contexts, luma TX_32X32 with
//             the inter tx-type symbol, U/V TX_16X16) with
//             l19_encoder::interPredictAdapter as the cl::InterPredictionFn
//             and frame 0's recon as the reference;
//   TU      = bitstream::assembleTwoFrameTUv3(key ecs416 tile, inter2x2 tile, 64).
// The output is the committed structural_inter_64_g32.obu stream (decode gate:
// tools/verify_decode4.ps1 -Inter2 64). encodeForcedInterFrame and its artifact
// are untouched.
std::uint32_t encodeForcedInter2x2Frame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                        const pixels::Plane& srcY, const pixels::Plane& srcU,
                                        const pixels::Plane& srcV);

// P2-10b: artifact A - the searched-decision two-frame stream (P2-10 driver +
// searched emission). srcY/srcU/srcV are the CS4 frame-0 source (64x64 /
// 32x32, as in encodeForcedInterFrame):
//   frame 0 = pipeline::encodeFrameChromaQ (CS4 S=32, lumaB 64, qindex 100);
//   frame 1 source = the P2-10 searched-cell fixture: the CS4 frame shifted
//             DOWN by 4 luma rows / 2 chroma rows (edge-clamped at row 0);
//             the decision is pipeline::decideInterBlock64 (ME b64 0 +
//             subpel refine + MVP table + injectors + mdStage0 with the real
//             l17 prediction + l16 fast cost) over frame 0's recon: dtrace
//             case 0 pins the decision (chosen NEWMV, mv (4,-32), predmv
//             (0,0), drl 0, single ref LAST);
//   frame 1 = pipeline::encodeFrameInterQ with that searched decision
//             (searched symbol block + MV prediction + residual chains);
//   TU      = bitstream::assembleTwoFrameTUv4(key c32 tile, searched inter
//             tile; the v4 header writes allow_high_precision_mv = 1 for the
//             fractional MV).
// Returns 0 on geometry / decision-oracle / assembly failure. The output is
// the committed structural_inter_search64.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearch 64). The forced v3 artifacts are
// untouched.
std::uint32_t encodeSearchedInterFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                       const pixels::Plane& srcY, const pixels::Plane& srcU,
                                       const pixels::Plane& srcV);

// P2-11b: artifact B - the searched 2x2-of-32x32 two-frame stream. Same
// two-frame composition as encodeSearchedInterFrame (frame 0 = CS4 S=32
// keyframe, frame 1 source = CS4 shifted down 4 luma / 2 chroma rows, frame 0
// recon border-extended), with frame 1 = pipeline::encodeFrameInterQ lumaB 32
// over the four decided 32x32 leaves from pipeline::decideInterGrid2x2 (the
// dtrace2 rows): frame 1's neighbour-derived AMVP/DRL/mode_ctx/single-ref
// contexts, luma TX_32X32 with the inter tx-type symbol, U/V TX_16X16; TU =
// bitstream::assembleTwoFrameTUv4 (allow_high_precision_mv = 1). Returns 0 on
// geometry / decision-oracle / assembly failure. The output is the committed
// structural_inter_search64_g32.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearch2 64). Artifact A and the forced g32
// stream are untouched.
std::uint32_t encodeSearchedInterGrid2x2Frame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                              const pixels::Plane& srcY, const pixels::Plane& srcU,
                                              const pixels::Plane& srcV);

// P2-13a: artifact D (OBMC) - the searched 2x2 motion-mode two-frame stream.
// Same composition as encodeSearchedInterGrid2x2Frame (frame 0 = CS4 S=32
// keyframe; frame 1 = searched 2x2 grid over frame 0's border-extended recon),
// except:
//   - frame 1 source is CS4 shifted by a two-zone vertical profile: rows
//     0..35 down 4 rows, rows 36..63 down 8 rows (chroma rows 0..17 / 18..31
//     down 2 / 4); the BL/BR leaves straddle the zone boundary so their top
//     overlap matches the TL leaf's (0,-4.5)-px MV while the rest follows a
//     diagonal (8,-8)-px match, which makes the OBMC candidate win;
//   - the decision runs with enableObmc = 1: obmc_mode 1 controls (enabled,
//     max_blk_size 128, refine_level 0, trans_face_off 0, fpel_search_range
//     16, fpel_search_diag 1), the real P2-8 InjNs driver set (obmc motion
//     refinement), the l17 precomputeObmcData pre-injection + OBMC prediction,
//     and the frame header is_motion_mode_switchable = 1;
//   - the emitted tile carries the write_motion_mode symbol per leaf (the
//     decoder's obmc_cdf bit for the leaves with overlappable neighbours) and
//     the TU uses bitstream::assembleTwoFrameTUv6 (SPS enable_warped_motion 0,
//     v6 header is_motion_mode_switchable 1, allow_high_precision_mv 1).
// Decisions (oracle): TL NEWMV mv (0,-36); TR NEARESTMV mv (0,-36) with
// motion_mode SIMPLE (obmc bit 0); BL NEWMV mv (64,-64) OBMC_CAUSAL (bit 1);
// BR NEWMV mv (72,-64) OBMC_CAUSAL drl 1 (bit 1). Returns 0 on geometry /
// decision-oracle / assembly failure. The output is the committed
// structural_inter_search64_obmc.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearchO 64).
std::uint32_t encodeSearchedInterObmcFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                           const pixels::Plane& srcY, const pixels::Plane& srcU,
                                           const pixels::Plane& srcV,
                                           pixels::Plane* recon1Y = nullptr,
                                           pixels::Plane* recon1U = nullptr,
                                           pixels::Plane* recon1V = nullptr,
                                           pipeline::InterGridDecision* gridOut = nullptr);

// P2-13b: artifact D2 (warped motion) - the searched 2x2 warped-motion
// two-frame stream. Same composition as encodeSearchedInterObmcFrame (frame
// 0 = CS4 S=32 keyframe), except:
//   - frame 1 source is CS4 rotated 6 degrees about the frame centre (luma
//     (32,32), chroma (16,16)) and bilinearly resampled, so the local motion
//     is non-translational and the neighbour-fitted affine model predicts
//     the TR/BL leaves better than a single translation;
//   - the decision runs with enableWarped = 1: wm_level 1 controls (enabled,
//     use_wm_for_mvp 1, 16 refinement iterations, refine_diag 1, refine_level
//     0), svt_aom_init_wm_samples over the decoded-neighbour grid, the real
//     P2-8 wm refinement + warped_motion_parameters bridge, and frame header
//     allow_warped_motion = 1 (SPS enable_warped_motion = 1);
//   - the emitted tile carries the 3-symbol motion_mode_cdf symbol for the
//     WARPED leaves (and the OBMC bit for the OBMC leaf) and the TU uses
//     assembleTwoFrameTUv6 with the 89-bit allow_warped_motion header;
//   - the prediction at emission uses the carried warp model (wmtype AFFINE +
//     wmmat) through the l17 warp predictor for motion_mode == WARPED_CAUSAL.
// Decisions (oracle): TL NEWMV mv (-14,10) SIMPLE; TR NEWMV mv (-14,-12)
// WARPED num_proj_ref 1; BL NEARESTMV mv (-14,10) WARPED num_proj_ref 2;
// BR NEWMV mv (-15,-21) OBMC drl 1 num_proj_ref 3. Returns 0 on geometry /
// decision-oracle / assembly failure. The output is the committed
// structural_inter_search64_warped.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearchW 64).
std::uint32_t encodeSearchedInterWarpedFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                             const pixels::Plane& srcY, const pixels::Plane& srcU,
                                             const pixels::Plane& srcV,
                                             pixels::Plane* recon1Y = nullptr,
                                             pixels::Plane* recon1U = nullptr,
                                             pixels::Plane* recon1V = nullptr,
                                             pipeline::InterGridDecision* gridOut = nullptr);

// P2-14a: artifact E (global motion + GLOBALMV) - the searched 2x2
// global-motion two-frame stream. Same composition as the other searched
// artifacts (frame 0 = keyframe), except:
//   - frame 0 source is a deterministic 8x8-block pseudo-random texture (8x8
//     blocks with hash-distinct values) so the translation is unambiguous to
//     both the ME and the GM RANSAC (the CS4 gradient is translation-
//     degenerate);
//   - frame 1 source is frame 0 source shifted right 4 / down 2 luma pixels
//     (2 / 1 chroma pixels) with edge clamp, inside the P2-5 ME search window
//     (the asymmetric shift makes the set_global_motion_field wmmat[0]/[1]
//     swap observable: estimate (-262144,-131072) -> header wmmat
//     (-131072,-262144) -> GLOBALMV MV (-32,-16));
//   - the decision runs with enableGm = 1: P2-5 performGmDetection
//     (gmEnabled), gm_level 4 controls (MV_8x8 correspondence over the ME
//     results, TRANSLATION..ROTZOOM search, 5 refinement steps, chess_rfn 1,
//     rfn_early_exit 1, skip_identity 1), set_global_motion_field conversion,
//     and GLOBALMV candidate injection through inject_global_candidates;
//   - the header writes write_global_motion (gm type TRANSLATION + wmmat
//     from the recovered model, 88-bit v6 walk + the GM params);
//   - GLOBALMV predicts by plain translation at the derived global MV.
// Decisions (oracle): TL GLOBALMV mv (-32,-16) (beats NEWMV at the same MV on
// the MV-rate saving); TR/BL/BR NEARESTMV mv (-32,-16) (the global MV,
// inherited from TL through the AMVP stack); GM estimate TRANSLATION
// (-262144,-131072) -> field/header wmmat (-131072,-262144,65536,0,0,65536).
// The optional recon0*/recon1* outputs carry frame 0 (hash keyframe, pad 16)
// and frame 1 (inter, pad 8) recons for the committed
// inter_search64_gm_recon.raw (12,288 B = F0 Y/U/V + F1 Y/U/V). Returns 0 on
// geometry / decision-oracle / assembly failure. Output: committed
// structural_inter_search64_gm.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearchG 64).
std::uint32_t encodeSearchedInterGmFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                         pixels::Plane* recon0Y = nullptr,
                                         pixels::Plane* recon0U = nullptr,
                                         pixels::Plane* recon0V = nullptr,
                                         pixels::Plane* recon1Y = nullptr,
                                         pixels::Plane* recon1U = nullptr,
                                         pixels::Plane* recon1V = nullptr,
                                         pipeline::InterGridDecision* gridOut = nullptr);

// P2-14b: artifact E2 (ROTZOOM/AFFINE global motion + GLOBALMV prediction) -
// the searched 2x2 global-motion two-frame stream with a non-translational
// global model. Same composition as encodeSearchedInterGmFrame (frame 0 =
// the hash-block keyframe), except:
//   - frame 1 source is frame 0's hash-block source rotated 6 degrees about
//     the frame centre (luma (32,32), chroma (16,16)), bilinearly resampled;
//   - the decision runs with enableGm = 1: the gm_level 4 search runs
//     TRANSLATION..ROTZOOM, and on this fixture the ROTZOOM model wins the
//     error-advantage gate (paramsCost 31232; the gmGetParamsCost
//     transcription fix in this slice) and refines to
//     wmmat (-221184, 228352, 65418, 6908, -6908, 65418) (ROTZOOM:
//     wmmat[2]==wmmat[5], wmmat[4]==-wmmat[3]; the AV1 spec wmmat[0]/[1]
//     swap is TRANSLATION-only, so estimate == field model for ROTZOOM);
//   - the GLOBALMV candidates' MVs come from the shear quad
//     (gm_get_motion_vector_enc) at the leaf centres: TL (-15,15),
//     TR (-15,-12), BL (12,15), BR (12,-12); all four leaves choose GLOBALMV
//     (index 2, 3 candidates) because the warp prediction beats every
//     single-translation candidate (e.g. TL luma 1,675,360 vs NEWMV
//     12,079,904);
//   - the header writes write_global_motion LAST ROTZOOM (type bits 1,1 +
//     alpha2/alpha3 + translation at trans_bits 12 / prec diff 10); the
//     decoder reconstructs the same wmmat exactly (the alpha terms are
//     15-bit and the ROTZOOM translation terms 6-bit quantized), and warps
//     the reference with it;
//   - emission predicts each GLOBALMV leaf through the l19 adapter's
//     nontranslational GLOBALMV arm (the header GM model on ClBlk.wm[0] ->
//     getShearParams -> l17 warp predictor), the same path the decoder runs
//     for is_global_mv_block.
// The optional recon0*/recon1* outputs carry frame 0 (hash keyframe, pad 16)
// and frame 1 (inter, pad 8) recons for the committed
// inter_search64_gm_rot_recon.raw (12,288 B = F0 Y/U/V + F1 Y/U/V). Returns 0
// on geometry / decision-oracle / assembly failure. Output: committed
// structural_inter_search64_gm_rot.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearchG2 64).
std::uint32_t encodeSearchedInterGmRotFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                            pixels::Plane* recon0Y = nullptr,
                                            pixels::Plane* recon0U = nullptr,
                                            pixels::Plane* recon0V = nullptr,
                                            pixels::Plane* recon1Y = nullptr,
                                            pixels::Plane* recon1U = nullptr,
                                            pixels::Plane* recon1V = nullptr,
                                            pipeline::InterGridDecision* gridOut = nullptr);

// P2-15a: artifact F1 (interpolation filter search at MDS0) - the searched
// 2x2 IFS two-frame stream. Same composition as
// encodeSearchedInterGrid2x2Frame (frame 0 = CS4 S=32 keyframe; frame 1
// source = CS4 shifted down 4 luma / 2 chroma rows; frame 0 recon border-
// extended 8 px), except:
//   - the frame header interpolation_filter = SWITCHABLE (4) and
//     enable_dual_filter = 0;
//   - decideInterGrid2x2 runs with enableIfs = 1 (IFS_MDS0): the l17 IFS
//     search runs inside every candidate prediction and the switchable rate
//     is charged in the fast cost; the chosen leaves are TL NEWMV (0,-36),
//     TR NEARESTMV (0,-36), BL NEWMV (-18,-32), BR NEWMV (-26,-32) drl 1,
//     all with the EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH pack 0x00010001 (65537);
//   - the emission adds write_mb_interp_filter per leaf at the reference
//     position (after the motion-mode / compound group, before coefficients).
// The optional recon0*/recon1* outputs carry frame 0 (CS4 keyframe, pad 16)
// and frame 1 (IFS inter, pad 8) recons for the committed
// inter_search64_ifs_recon.raw (12,288 B = F0 Y/U/V + F1 Y/U/V). Returns 0
// on geometry / decision-oracle / assembly failure. Output: committed
// structural_inter_search64_ifs.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearchF 64).
std::uint32_t encodeSearchedInterIfsFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                          pixels::Plane* recon0Y = nullptr,
                                          pixels::Plane* recon0U = nullptr,
                                          pixels::Plane* recon0V = nullptr,
                                          pixels::Plane* recon1Y = nullptr,
                                          pixels::Plane* recon1U = nullptr,
                                          pixels::Plane* recon1V = nullptr,
                                          pipeline::InterGridDecision* gridOut = nullptr);

// P2-15b: artifact F2 (inter-intra on the top-left 32x32 leaf) - the searched
// 2x2 two-frame stream. Same composition as encodeSearchedInterIfsFrame
// (frame 0 = CS4 S=32 keyframe; frame 0 recon border-extended 8 px), except:
//   - frame 1 source = the CS4 shift (down 4 luma / 2 chroma rows) BLENDED
//     50/50 with 128: (shifted + 128 + 1) >> 1, so a top-left inter-intra
//     block's DC-mask blend of the inter prediction and the 128-default intra
//     predictor reproduces the source;
//   - the SPS enable_interintra_compound = 1 (SPS payload ...9c 30 21) and
//     the frame-header interpolation_filter = EIGHTTAP_REGULAR (0);
//   - decideInterGrid2x2 runs with enableInterintra = 1: the l16
//     interIntraSearch driver injects the inter-intra candidate for the
//     top-left leaf; the chosen TL leaf is NEWMV mv (26,-4) with
//     is_interintra_used = 1, interintra_mode = DC (0), non-wedge; TR is
//     NEWMV mv (36,-6), BL/BR NEARESTMV mv (26,-4), all non-II and paying the
//     interintra_cdf session flag 0 rate;
//   - emission writes writeInterIntraBlock per leaf after the MV suffix
//     (TL: flag 1 + mode 0 + wedge flag 0; TR/BL/BR: flag 0) and the l19
//     adapter combines the inter prediction with the top-left intra
//     predictor per component mask.
// The optional recon0*/recon1* outputs carry frame 0 (CS4 keyframe, pad 16)
// and frame 1 (II inter, pad 8) recons for the committed
// inter_search64_interintra_recon.raw (12,288 B = F0 Y/U/V + F1 Y/U/V).
// Returns 0 on geometry / decision-oracle / assembly failure. Output:
// committed structural_inter_search64_interintra.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearchII 64).
std::uint32_t encodeSearchedInterIiFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                         pixels::Plane* recon0Y = nullptr,
                                         pixels::Plane* recon0U = nullptr,
                                         pixels::Plane* recon0V = nullptr,
                                         pixels::Plane* recon1Y = nullptr,
                                         pixels::Plane* recon1U = nullptr,
                                         pixels::Plane* recon1V = nullptr,
                                         pipeline::InterGridDecision* gridOut = nullptr);

// P2-12b: artifact C - the multi-reference + compound three-frame stream
// (P2-12b driver + searched multi-ref emission). srcY/srcU/srcV are the CS4
// frame-0 source (64x64 / 32x32):
//   frame 0 = keyframe (CS4 S=32, lumaB 64, qindex 100), refreshed into slot 0;
//   frame 1 source = CS4 shifted DOWN 4 luma rows / 2 chroma rows; the
//             single-ref LAST searched decision over frame 0's recon (the
//             artifact-A cell: NEWMV, mv (4,-32), predmv (0,0), drl 0); header
//             v5: refresh 0x02 (slot 1), ref_dpb all 0, reference_mode SELECT,
//             allow_high_precision_mv 1; recon r1 refreshed into slot 1;
//   frame 2 source = the 50/50 average of frame 0's recon and frame 1's recon;
//             the multi-ref + compound decision (pipeline::
//             decideInterCompoundBlock64) over ref list {LAST=r1 (slot 1),
//             BWDREF=f0 (slot 0), LAST+BWDREF} with reference_mode SELECT,
//             masked compound on (diffwtd at BLOCK_64X64; wedge is not
//             signalable above 32x32), jnt comp off; header v5: refresh 0x04
//             (slot 2), ref_dpb LAST=1 / BWDREF=0, SELECT, hp 1;
//   TU      = bitstream::assembleThreeFrameTUv5 (TD + SPS(multi, masked=1) +
//             key OBU + TD + inter1 OBU + TD + inter2 OBU).
// Returns 0 on geometry / decision-oracle / assembly failure. The output is
// the committed structural_inter_search64_compound.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearchC 64).
std::uint32_t encodeSearchedInterCompoundFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                               const pixels::Plane& srcY, const pixels::Plane& srcU,
                                               const pixels::Plane& srcV,
                                               pixels::Plane* recon2Y = nullptr,
                                               pixels::Plane* recon2U = nullptr,
                                               pixels::Plane* recon2V = nullptr);

// P2-12d: artifact C2 - the decoded masked-compound three-frame stream. The
// same three frames and headers as encodeSearchedInterCompoundFrame, except
// frame 2's source is the DIFFWTD_38 masked blend of the two references
// (r1 = LAST, f0 = BWDREF): the group-1 candidate 3 (NEAREST_NEARESTMV
// LAST+BWDREF at MV (0,0)/(0,0), comp_group_idx 1, COMPOUND_DIFFWTD,
// mask_type 0) wins the searched decision, so frame 2's tile signals
// comp_group_idx = 1 and the diffwtd mask literal through writeCompoundMode
// and the decoder rebuilds the mask from the two reference predictions. The
// wedge branch is not signalable at 64x64 (DIFFWTD-only masked compound at
// this geometry; is_interinter_compound_used(COMPOUND_WEDGE, BLOCK_64X64) is
// false), so the exercised group-1 symbols here are comp_group_idx and the
// mask literal. Returns 0 on geometry failure, an unexpected chosen block
// (not a group-1 DIFFWTD compound), or assembly failure. The output is the
// committed structural_inter_search64_masked.obu stream (decode gate:
// tools/verify_decode4.ps1 -InterSearchM 64). Artifacts A/B/C are untouched.
// When trace2 is non-null, the frame-2 decision trace is written to it.
std::uint32_t encodeSearchedInterMaskedFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                             const pixels::Plane& srcY, const pixels::Plane& srcU,
                                             const pixels::Plane& srcV,
                                             pixels::Plane* recon2Y = nullptr,
                                             pixels::Plane* recon2U = nullptr,
                                             pixels::Plane* recon2V = nullptr,
                                             pipeline::InterDecisionTrace* trace2 = nullptr);

// P4-6 F0: the 4-frame all-intra stream (64x64 4:2:0 q100, 30 fps,
// still_picture=0). Frames 0..3 are deterministic CS4-derived sources
// (frame 0 = the CS4 c32 base; frame 1 = shifted down 4 luma rows / 2 chroma
// rows; frame 2 = shifted right 4 luma cols / 2 chroma cols; frame 3 =
// shifted down+right). Each frame is the pinned 64x64 keyframe walk
// (pipeline::encodeFrameChromaQ) with a fresh default EcFrameContext (a
// KEY_FRAME resets CDFs; primary_ref none); the per-frame RPS output
// (pipeline::pd::generateRpsInfo allintra KEY_FRAME -> refresh_frame_mask
// 0xFF, primary_ref none) feeds the l8 FrameConfig; one TU per frame
// (bitstream::assembleFrameTu: TD + SPS + OBU_FRAME, the SPS repeated on each
// KEY_FRAME like the reference packetizer) so an IVF carries one packet per
// frame and a concatenated .obu is TD-delimited. reconOut is 4 x 6,144 B
// (per frame Y 4096, U 1024, V 1024); may be null. Returns the TU byte count
// or 0 on geometry / capacity / assembly failure. Output = the committed
// structural_f0_4frame.obu stream (decode gate: verify_decode4 -F0 64).
void f0FourFrameSources(std::uint8_t y[4][4096], std::uint8_t u[4][1024],
                        std::uint8_t v[4][1024]);
std::uint32_t encodeF0FourFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                std::uint8_t* reconOut, std::uint32_t reconBytes);

// P4-6 F1: per-frame decision/cost record for the low-delay P chain (P frames
// only; the keyframe leaves it zero). chosenIndex/chosenCost/fullDist/
// totalRate are the full-RD trace fields (InterDecisionTrace); mode/mv/skip/
// txDepth are the decided ClBlk fields.
struct F1FrameDecision {
    std::uint32_t chosenIndex;
    std::uint64_t chosenCost;
    std::uint64_t fullDist;
    std::uint64_t totalRate;
    std::int32_t mode;
    std::int32_t mvX;
    std::int32_t mvY;
    std::uint32_t skip;
    std::uint32_t txDepth;
    // P4-12j: the frame-level global-motion model applied to this P frame
    // (0 = none; wmtype 1 TRANSLATION / 2 ROTZOOM; wmmat[6] the header model).
    std::uint32_t gmApplied;
    std::int32_t gmWmtype;
    std::int32_t gmWmmat[6];
    // P4-12l: the restoration pass-2 re-decision outcome for tile 0. Pass 2
    // re-decides and re-emits the P tiles with restoration state and must use
    // the same frame-level GM preset as pass 1 (the frame header carries it).
    // Zero when no restoration pass ran.
    std::uint32_t pass2GmApplied;
    std::int32_t pass2Mode;
    // P4-12u/P4-12v: tile-0 interpolation filter reporting for the 8-bit
    // low-delay P multi-tile leaf (4:2:0/mono P4-12u; 4:4:4/4:2:2 P4-12v).
    // interpFilters is the decided pack (0 = EIGHTTAP_REGULAR; pack = y | (x
    // << 16)); ifs is 1 when the frame header signalled switchable
    // interpolation filters on this P frame. Zero on keyframes and on paths
    // without IFS.
    std::uint32_t interpFilters;
    std::uint32_t ifs;
    // P3-6d: tile-0 luma TU0 transform type and the inter chroma transform
    // type (the ClBlk tx_type[0] / tx_type_uv; both 0 = DCT_DCT) reported by
    // the 8-bit low-delay P multi-tile leaf. Zero when multi-type TXT search
    // is off (keyframes, the pinned legacy 64x64 path, the 4:4:4/4:2:2 and
    // HBD leaves).
    std::uint32_t txTypeY;
    std::uint32_t txTypeUv;
    // P3-6e: per-TU transform types for tile 0 of the 8-bit 4:4:4/4:2:2
    // low-delay P leaf. txTypeYTu is in txOrg[64x64][inter][depth 1] raster
    // order (TU0 (0,0), TU1 (32,0), TU2 (0,32), TU3 (32,32)); txTypeUvTu is
    // in chroma TU order with each entry derived from the luma TU at that
    // chroma TU's origin (4:4:4: 4 entries 1:1; 4:2:2: entries 0,1 are the
    // chroma TUs at (0,0) and (0,32), mapped from luma TU0 and TU2). Values
    // are 0 = DCT_DCT, 9 = IDTX. Zero on paths without multi-type TXT and
    // on keyframes.
    std::uint32_t txTypeYTu[4];
    std::uint32_t txTypeUvTu[4];
    // P3-6d: the restoration pass-2 re-decision's tile-0 transform types
    // (blk2.tx_type[0] / blk2.tx_type_uv at the pass-2 decideInterBlock64).
    // Pass 2 must run the same TXT search as pass 1 so the emitted stream
    // carries the transform types the restoration drive filtered. Zero when
    // no restoration pass ran or multi-type TXT search is off.
    std::uint32_t pass2TxTypeY;
    std::uint32_t pass2TxTypeUv;
};

// P4-6 F1: the low-delay P session state (64x64 tile grid; 4:2:0/mono full-RD
// or HBD candidate re-rank, 8/10/12-bit 4:4:4/4:2:2 searched leaf on a 4:2:0
// proxy decision): the slot
// table state that matters for the LD-CQP single-REFERENCE chain - the LAST
// slot's reconstructed plane (border-extended for the predictor), its saved
// CDF context (primary_ref_frame 0 loads ref_frame_idx[0] = LAST; each frame
// writes refresh_frame_context = BACKWARD and refreshes the slot the next
// frame's LAST points at), and the RPS DPB/toggle state. One frame per call:
// frameIndex % gopSize == 0 is a KEY_FRAME (refresh_mask 0xFF, primary_ref
// NONE, CDFs reset to defaults, all 8 DPB slots refreshed); every other frame
// is an INTER_FRAME P_SLICE (single reference LAST, pruned refs; LD-CQP RPS
// refresh masks 0x02/0x04/0x01 cycling). The keyframe tile is the pinned
// 64x64 keyframe walk (encodeFrameChromaQ); a P frame runs the real full-RD
// searched single-leaf decision (decideInterBlock64) over the previous
// frame's extended recon and emits the carried TX_MODE_SELECT syntax
// (encodeFrameInterQ, keepCdfState = true) with the real a1 adapter.
struct LowDelayPEncoder;
// restoration (CDEF-4d R7): the wire for the inter-frame restoration slice;
// the create-time gate (l20_api) refuses multi-frame restoration, so the flag
// is never set by an accepted CLI session today. It is the anchor for the
// later search/emission slices.
LowDelayPEncoder* lowDelayPCreate(int gopSize, bool restoration = false, int width = 64,
                                  int height = 64, bool monochrome = false,
                                  bool hbd10 = false, bool deblock = false,
                                  bool cdef = false, bool chroma444 = false,
                                  bool chroma422 = false, int bitDepth = 10);
void lowDelayPDestroy(LowDelayPEncoder* enc);

// Encode one frame into its complete per-frame temporal unit (KEY_FRAME TU =
// TD + SPS + OBU_FRAME; INTER_FRAME TU = TD + OBU_FRAME) and its recon
// planes. dst must have >= 1 MiB capacity (64x64 key/inter TU worst case);
// reconY/U/V are written in their visible regions. Returns the TU byte count,
// or 0 on geometry/capacity/assembly failure. result may be null.
std::uint32_t lowDelayPEncodeFrame(LowDelayPEncoder* enc, const pixels::Plane& srcY,
                                   const pixels::Plane& srcU, const pixels::Plane& srcV,
                                   std::uint8_t* dst, std::uint32_t dstBytes,
                                   pixels::Plane* reconY, pixels::Plane* reconU,
                                   pixels::Plane* reconV, F1FrameDecision* result,
                                   std::uint8_t baseQIdx = 100,
                                   std::uint32_t fullLambda = 33847u,
                                   double frameRate = 30.0, int maxWidth = 64,
                                   int maxHeight = 64, int level = 0);

// 10-bit low-delay P (64x64 first slice): HBD keyframe at gop boundaries and
// HBD inter residual coding for P frames, using an 8-bit downshifted decision.
std::uint32_t lowDelayPEncodeFrame10(
    LowDelayPEncoder* enc, const std::uint16_t* srcY, const std::uint16_t* srcU,
    const std::uint16_t* srcV, std::uint8_t* dst, std::uint32_t dstBytes,
    std::uint16_t* reconY, std::uint16_t* reconU, std::uint16_t* reconV,
    F1FrameDecision* result, std::uint8_t baseQIdx = 100,
    std::uint32_t fullLambda = 33847u, double frameRate = 30.0, int maxWidth = 64,
    int maxHeight = 64, int level = 0);

// P4-6 F1: the committed 4-frame low-delay P fixture/artifact producer: the
// same four CS4-derived frames as F0 (base, down 4, right 4, down+right),
// encoded through lowDelayPCreate(4) / lowDelayPEncodeFrame (frame 0 keyframe
// + frames 1..3 P). Output = committed structural_f1_4frame.obu (4 TUs) and
// f1_4frame_recon.raw (4 x 6,144 B = per frame Y 4096 + U 1024 + V 1024).
// decisions (optional, 4 entries) receives the per-frame decision/cost
// record. Returns the TU byte count or 0 on failure.
std::uint32_t encodeF1FourFrame(std::uint8_t* dst, std::uint32_t dstBytes,
                                std::uint8_t* reconOut, std::uint32_t reconBytes,
                                F1FrameDecision* decisions);

}  // namespace l19_encoder
