#include "global_me.h"

#include <cstddef>
#include <cstring>
#include <vector>

#include <global_motion.h>
#include <l17_inter_cost.h>
#include <ransac.h>
#include <warped_motion.h>
#include <corner_detect.h>
#include <corner_match.h>

namespace pipeline {

namespace {

constexpr int kGmFull = 0;
constexpr int kMv8x8 = 3;
constexpr int kRansacNumMotions = l17_inter::kRansacNumMotions;
// global_me.c:22-26 normalized-distortion ME thresholds.
constexpr double kGmvMeSadTh0 = 1.0;
constexpr double kGmvMeSadTh1 = 5.0;
constexpr double kGmvMeSadTh2 = 10.0;

l17_inter::WarpedMotionParams toL17(const motion::amvp::WarpedMotionParams& w) {
    l17_inter::WarpedMotionParams out{};
    out.wmtype = (l17_inter::TransformationType)w.wmtype;
    for (int i = 0; i < 6; ++i) out.wmmat[i] = w.wmmat[i];
    out.alpha = w.alpha;
    out.beta = w.beta;
    out.gamma = w.gamma;
    out.delta = w.delta;
    out.invalid = 0;
    return out;
}

motion::amvp::WarpedMotionParams fromL17(const l17_inter::WarpedMotionParams& w) {
    motion::amvp::WarpedMotionParams out{};
    out.wmtype = (motion::amvp::TransformationType)w.wmtype;
    for (int i = 0; i < 6; ++i) out.wmmat[i] = w.wmmat[i];
    out.alpha = w.alpha;
    out.beta = w.beta;
    out.gamma = w.gamma;
    out.delta = w.delta;
    return out;
}

motion::amvp::WarpedMotionParams identityParams() {
    motion::amvp::WarpedMotionParams id{};
    id.wmtype = motion::amvp::IDENTITY;
    id.wmmat[0] = 0;
    id.wmmat[1] = 0;
    id.wmmat[2] = 1 << motion::kWarpedModelPrecBits;
    id.wmmat[3] = 0;
    id.wmmat[4] = 0;
    id.wmmat[5] = 1 << motion::kWarpedModelPrecBits;
    id.alpha = 0;
    id.beta = 0;
    id.gamma = 0;
    id.delta = 0;
    return id;
}

// svt_nxm_sad_kernel over the frame: sum |ref - frm| over width x height
// (global_me.c:337-339, the ref_sad_error the error-advantage ratio uses).
std::int64_t refSad(const std::uint8_t* frmY, int frmStride, const std::uint8_t* refY, int refStride,
                    int width, int height) {
    std::int64_t sad = 0;
    for (int y = 0; y < height; ++y) {
        const std::uint8_t* f = frmY + (std::size_t)y * (std::size_t)frmStride;
        const std::uint8_t* r = refY + (std::size_t)y * (std::size_t)refStride;
        for (int x = 0; x < width; ++x) {
            const int d = (int)r[x] - (int)f[x];
            sad += d < 0 ? -d : d;
        }
    }
    return sad;
}

// global_motion.c:239-337 correspondence_from_mvs, the MV_64x64/32x32/16x16/8x8
// paths for the 64x64 single-b64 cell (all PUs of the landed P2-5 ME results).
// The frame is a single b64; the loops keep the reference shape. The
// !enable_me_8x8 / !enable_me_16x16 n_idx conversion (me_idx_85_8x8_to_16x16
// / me_idx_16x16_to_parent_32x32) applies when the window came from a
// non-8x8-MEd ME results set.
int correspondenceFromMvs(const GmMeView& me, int mvSearchLvl,
                          l17_inter::Correspondence* correspondences) {
    int count = 0;
    const int blockSize = 64 >> mvSearchLvl;
    const int blocksPerLine = 1 << mvSearchLvl;
    const int numBlocksPerSb = blocksPerLine * blocksPerLine;
    const int startingNIdx = mvSearchLvl == 0 ? 0 : mvSearchLvl == 1 ? 1 : mvSearchLvl == 2 ? 5 : 21;
    const std::uint16_t picB64Width = (std::uint16_t)((me.alignedWidth + me.b64Size - 1) / me.b64Size);
    const std::uint16_t picB64Height = (std::uint16_t)((me.alignedHeight + me.b64Size - 1) / me.b64Size);
    const int shift = 0;  // gm_downsample_level == GM_FULL
    const std::int32_t listIdx = 0;  // LAST_FRAME
    const std::int32_t refIdx = 0;
    for (std::uint16_t b64Y = 0; b64Y < picB64Height; ++b64Y) {
        for (std::uint16_t b64X = 0; b64X < picB64Width; ++b64X) {
            const std::uint16_t b64Idx = (std::uint16_t)(b64Y * picB64Width + b64X);
            if (b64Idx >= me.b64TotalCount) continue;
            for (int i = 0; i < numBlocksPerSb; ++i) {
                if ((b64X * me.b64Size) + (i % blocksPerLine) * blockSize >= me.alignedWidth ||
                    (b64Y * me.b64Size) + (i / blocksPerLine) * blockSize >= me.alignedHeight) {
                    continue;
                }
                int nIdx = startingNIdx + i;
                if (!me.enableMe8x8) {
                    if (nIdx >= motion::kMaxSb64PuCountNo8x8) {
                        nIdx = motion::meIdx85To16x16Conversion[nIdx - motion::kMaxSb64PuCountNo8x8];
                    }
                    if (!me.enableMe16x16) {
                        if (nIdx >= motion::kMaxSb64PuCountWo16x16) {
                            nIdx = motion::meIdx16x16ToParent32x32Conversion[nIdx - motion::kMaxSb64PuCountWo16x16];
                        }
                    }
                }
                const std::uint8_t totalMeCnt = me.totalMeCandidateIndex[nIdx];
                const motion::MeCandidate* meCandArray = &me.meCandidateArray[nIdx * me.maxCand];
                motion::Mv mv{};
                bool foundMv = false;
                for (std::uint32_t meCandI = 0; meCandI < totalMeCnt; ++meCandI) {
                    const motion::MeCandidate* meCand = &meCandArray[meCandI];
                    if (meCand->direction == 2) continue;  // bipred candidates are not used
                    if (meCand->direction == 0) {
                        if (listIdx == (std::int32_t)meCand->ref0List && refIdx == (std::int32_t)meCand->refIdxL0) {
                            mv.as_int = me.meMvArray[nIdx * (int)me.maxRefs + (listIdx ? (int)me.maxL0 : 0) + refIdx]
                                            .as_int;
                            foundMv = true;
                            break;
                        }
                    }
                    if (meCand->direction == 1) {
                        if (listIdx == (std::int32_t)meCand->ref1List && refIdx == (std::int32_t)meCand->refIdxL1) {
                            mv.as_int = me.meMvArray[nIdx * (int)me.maxRefs + (listIdx ? (int)me.maxL0 : 0) + refIdx]
                                            .as_int;
                            foundMv = true;
                            break;
                        }
                    }
                }
                if (foundMv) {
                    l17_inter::Correspondence& c = correspondences[count];
                    c.x = ((b64X * me.b64Size) + (i % blocksPerLine) * blockSize) >> shift;
                    c.y = ((b64Y * me.b64Size) + (i / blocksPerLine) * blockSize) >> shift;
                    c.rx = ((b64X * me.b64Size) + (i % blocksPerLine) * blockSize + mv.x) >> shift;
                    c.ry = ((b64Y * me.b64Size) + (i / blocksPerLine) * blockSize + mv.y) >> shift;
                    ++count;
                }
            }
        }
    }
    return count;
}

// svt_aom_upscale_wm_params (global_me.c:305-318): scaling the translation
// terms by the downsample factor; GM_FULL (scale_factor 1) is a no-op (the
// convert_to_params clamp already bounded the terms).
void upscaleWmParams(motion::amvp::WarpedMotionParams* wm, int scaleFactor) {
    if (scaleFactor > 1) {
        const std::int64_t lo = -(std::int64_t)motion::kGmTransMax * motion::kGmTransDecodeFactor;
        const std::int64_t hi = (std::int64_t)motion::kGmTransMax * motion::kGmTransDecodeFactor;
        for (int i = 0; i < 2; ++i) {
            const std::int64_t v = (std::int64_t)wm->wmmat[i] * scaleFactor;
            wm->wmmat[i] = (std::int32_t)(v < lo ? lo : (v > hi ? hi : v));
        }
    }
}

// global_me.c:320-450 compute_global_motion body (the estimation loop for one
// ref), used by the detection half. NO level derivation / bypass gate: those
// live in the final estimation pass (svt_aom_global_motion_estimation,
// global_me.c:137-199), not in the pre-processor's compute_global_motion.
// Named deviation: the estimateGlobalMotion estimation body is duplicated
// here rather than shared, so the landed estimateGlobalMotion path stays
// byte-unchanged.
void runGlobalMotionDetection(const std::uint8_t* frmY, int frmStride,
                              const std::uint8_t* refY, int refStride,
                              int width, int height, const GmControls& ctrls,
                              const GmMeView& me, motion::amvp::WarpedMotionParams* outWm,
                              int* frmCorners = nullptr, int numFrmCorners = 0) {
    *outWm = identityParams();
    const std::int64_t refSadError = refSad(frmY, frmStride, refY, refStride, width, height);
    if (refSadError == 0) {
        *outWm = identityParams();
        return;
    }

    // Correspondences (the MV_* methods read the ME results via
    // gmComputeCorrespondence; the CORNERS method is the named gap - it
    // returns 0, matching the landed limitation).
    std::vector<l17_inter::Correspondence> correspondences((size_t)64 * me.b64TotalCount);
    const int numCorrespondences =
        (ctrls.correspondenceMethod == 4 && frmCorners != nullptr) ?
            gmComputeCorrespondence(ctrls.correspondenceMethod, me, correspondences.data(),
                                    const_cast<GmControls*>(&ctrls),
                                    const_cast<std::uint8_t*>(frmY), width, height, frmStride,
                                    frmCorners, numFrmCorners,
                                    const_cast<std::uint8_t*>(refY), refStride)
            : gmComputeCorrespondence(ctrls.correspondenceMethod, me, correspondences.data());
    if (numCorrespondences <= 0) {
        *outWm = identityParams();
        return;
    }

    motion::amvp::WarpedMotionParams globalMotion = identityParams();
    const motion::amvp::WarpedMotionParams refParams = identityParams();
    const l17_inter::WarpedMotionParams refParamsL17 = toL17(refParams);
    l17_inter::MotionModel paramsByMotion[kRansacNumMotions];
    std::memset(paramsByMotion, 0, sizeof(paramsByMotion));
    const std::size_t inliersPerMotion = (std::size_t)2 * 64 * me.b64TotalCount;
    std::vector<int> inlierStore((std::size_t)kRansacNumMotions * inliersPerMotion);
    for (int m = 0; m < kRansacNumMotions; ++m) {
        paramsByMotion[m].inliers = &inlierStore[(std::size_t)m * inliersPerMotion];
    }

    for (int model = ctrls.searchStartModel; model <= ctrls.searchEndModel; ++model) {
        std::int64_t bestWarpError = INT64_MAX;
        determineGmParams((l17_inter::TransformationType)model, paramsByMotion, kRansacNumMotions,
                          correspondences.data(), numCorrespondences, nullptr);
        for (int i = 0; i < kRansacNumMotions; ++i) {
            if (paramsByMotion[i].num_inliers == 0) continue;
            motion::amvp::WarpedMotionParams tmpWm{};
            motion::convertToParams(paramsByMotion[i].params, tmpWm.wmmat);
            tmpWm.wmtype = (motion::amvp::TransformationType)motion::getWmtype(tmpWm.wmmat);
            upscaleWmParams(&tmpWm, 1);
            if (tmpWm.wmtype == motion::amvp::IDENTITY) continue;
            const l17_inter::WarpedMotionParams tmpL17 = toL17(tmpWm);
            const int paramsCost = l17_inter::gmGetParamsCost(&tmpL17, &refParamsL17, ctrls.allowHighPrecisionMv);
            const std::int64_t cutoff = bestWarpError;
            auto errFn = [&](const std::int32_t* mat) -> std::int64_t {
                l17_inter::WarpedMotionParams w{};
                w.wmtype = (l17_inter::TransformationType)model;
                for (int k = 0; k < 6; ++k) w.wmmat[k] = mat[k];
                w.alpha = 0;
                w.beta = 0;
                w.gamma = 0;
                w.delta = 0;
                w.invalid = 0;
                return l17_inter::warpError(&w, refY, width, height, refStride,
                                            const_cast<std::uint8_t*>(frmY),
                                            0, 0, width, height, frmStride, 0, 0,
                                            (std::uint8_t)ctrls.chessRfn,
                                            cutoff == INT64_MAX ? (std::int64_t)1 << 62 : cutoff);
            };
            const std::int64_t warpErr = motion::refineIntegerizedParam(
                tmpWm.wmmat, (motion::WmType)model, ctrls.paramsRefinementSteps, errFn, bestWarpError,
                ctrls.rfnEarlyExit != 0, (double)refSadError, paramsCost);
            tmpWm.wmtype = (motion::amvp::TransformationType)motion::getWmtype(tmpWm.wmmat);
            if (warpErr < bestWarpError) {
                bestWarpError = warpErr;
                globalMotion = tmpWm;
            }
        }
        // svt_get_shear_params(&global_motion) && wmtype == model, else reset.
        {
            l17_inter::WarpedMotionParams gL17 = toL17(globalMotion);
            bool shearOk = true;
            if (globalMotion.wmtype <= motion::amvp::AFFINE) {
                shearOk = l17_inter::getShearParams(&gL17);
                if (shearOk) globalMotion = fromL17(gL17);
            }
            if (!shearOk || (int)globalMotion.wmtype != model) {
                globalMotion = identityParams();
            }
        }
        if (globalMotion.wmtype == motion::amvp::IDENTITY) continue;
        const l17_inter::WarpedMotionParams gL17 = toL17(globalMotion);
        const int paramsCost = l17_inter::gmGetParamsCost(&gL17, &refParamsL17, ctrls.allowHighPrecisionMv);
        if (!motion::isEnoughErroradvantage((double)bestWarpError / (double)refSadError, paramsCost, 0)) {
            globalMotion = identityParams();
        }
        if (globalMotion.wmtype != motion::amvp::IDENTITY) break;
    }
    *outWm = globalMotion;
}

}  // namespace

// correspondence_from_corners (global_motion.c:213-237): the CORNERS-method
// correspondence extraction. The reference computes the ref corners via
// svt_av1_fast_corner_detect (global_motion.c:218-224), scales both corner
// counts by gm_ctrls->corners / 4, and finds correspondences via
// svt_av1_determine_correspondence (corner_match.c:167-230). The frm_corners
// are the detection half's input (global_me.c:84-90); the port passes them
// through (the reference's *num_correspondences out-param becomes this
// function's return value).
//
// Named deviation: the reference uses a stack int ref_corners[2 * MAX_CORNERS]
// (global_motion.h:23, MAX_CORNERS = 4096); the port mirrors this with a
// stack buffer and threads the fast9 wall as the landed fastCornerDetect
// (the same single call, fast.c:12 -> svtAomFast9DetectNonmax).
int correspondenceFromCorners(GmControls* gm_ctrls, std::uint8_t* frm_buffer, int frm_width, int frm_height,
                              int frm_stride, int* frm_corners, int num_frm_corners, std::uint8_t* ref,
                              int ref_stride, l17_inter::Correspondence* correspondences) {
    constexpr int MAX_CORNERS = 4096;
    int ref_corners[2 * MAX_CORNERS];

    int num_ref_corners = l10_filters::corner_detect::fastCornerDetect(
        ref, frm_width, frm_height, ref_stride, ref_corners, MAX_CORNERS);

    num_ref_corners = num_ref_corners * gm_ctrls->corners / 4;
    num_frm_corners = num_frm_corners * gm_ctrls->corners / 4;

    // find correspondences between the two images
    return l10_filters::corner_match::determineCorrespondence(
        frm_buffer, frm_corners, num_frm_corners, ref, ref_corners, num_ref_corners,
        frm_width, frm_height, frm_stride, ref_stride,
        reinterpret_cast<l10_filters::corner_match::Correspondence*>(correspondences),
        static_cast<std::uint8_t>(gm_ctrls->matchSz));
}

// gm_compute_correspondence (global_motion.c:341-361): the correspondence-method
// gate. CORNERS (4) calls correspondenceFromCorners, supplied the CORNERS
// context as trailing (optional) params. The MV_* methods
// (0..3) call correspondence_from_mvs. The reference asserts the range and
// falls through to correspondence_from_mvs on the MV path; the port keeps the
// same shape. The CORNERS context is optional so the landed MV callers keep
// their 3-arg shape; when the CORNERS context is absent (the landed P2-14a
// detection half has not threaded frm_corners into the estimation call yet),
// the CORNERS arm returns 0 - the committed P2-14a named limitation, byte-
// preserved.
int gmComputeCorrespondence(int correspondenceMethod, const GmMeView& me,
                            l17_inter::Correspondence* correspondences,
                            GmControls* gmCtrls, std::uint8_t* frmBuffer, int frmWidth, int frmHeight,
                            int frmStride, int* frmCorners, int numFrmCorners,
                            std::uint8_t* ref, int refStride) {
    if (correspondenceMethod == 4) {  // CORNERS
        if (gmCtrls == nullptr || frmBuffer == nullptr || ref == nullptr || frmCorners == nullptr) {
            return 0;
        }
        return correspondenceFromCorners(gmCtrls, frmBuffer, frmWidth, frmHeight, frmStride,
                                         frmCorners, numFrmCorners, ref, refStride, correspondences);
    }
    return correspondenceFromMvs(me, correspondenceMethod, correspondences);
}

// determine_gm_params (global_motion.c:364-368): the reference's ransac
// wrapper - determines the params for the GM type via ransac. The port's
// ransacInternal never sets *memAllocFailed (named deviation in l17_inter);
// the parameter is forwarded as-is and may be null.
bool determineGmParams(l17_inter::TransformationType type,
                       l17_inter::MotionModel* paramsByMotion,
                       int numMotions,
                       l17_inter::Correspondence* correspondences,
                       int numCorrespondences,
                       bool* memAllocFailed) {
    return l17_inter::svtAomRansac(correspondences, numCorrespondences, type, paramsByMotion, numMotions,
                                   memAllocFailed);
}

// gm_pre_processor (global_me.c:41-135), slice 1: the pre-processor
// control-field fill (global_me.c:48-60). The reference writes only the 12
// fields below; skip_identity / allow_high_precision_mv keep their caller
// values (the fill is a local override for the pre-detection pass; the final
// controls are set later by the caller).
void gmPreProcessor(GmControls* c) {
    c->enabled = 1;
    c->identityExit = 1;
    c->searchStartModel = (int)motion::WmTypeTranslation;  // TRANSLATION
    c->searchEndModel = (int)motion::WmTypeRotzoom;        // ROTZOOM
    c->bypassBasedOnMe = 1;
    c->paramsRefinementSteps = 2;
    c->downsampleLevel = kGmFull;  // GM_FULL
    c->corners = 2;
    c->chessRfn = 1;
    c->matchSz = 7;
    c->injPsqGlb = 1;
    c->rfnEarlyExit = 1;
    c->correspondenceMethod = 4;  // CORNERS
}

// gm_pre_processor (global_me.c:62-135), slice 2: the detection half. The
// reference:
//   (a) the detection-image selection at the requested downsample_level
//       (global_me.c:73-82),
//   (b) frm_corners = svt_av1_fast_corner_detect(input_detection)
//       (global_me.c:84-90), and
//   (c) the per-ref loop (ref_idx 0,1; skip NULL/self) driving
//       compute_global_motion (global_me.c:92-135) and gm_pp_detected.
// The GM_FULL arm is testable here. The GM_DOWN / GM_DOWN16 arms are PARKED:
// the quarter/sixteenth downsampled sample buffers are not threaded through
// the port, so the function returns false without doing the detection work
// for those levels (no corners, no detection, no refinement). The reference's
// detect_refn_scale_factor is 1 for all levels (global_me.c:104/:108/:112),
// so the upscale is a no-op at every level (GM_FULL in particular).
bool gmPreProcessorDetection(const GmPreProcessorDetectionInput& in, int* outFrmCorners,
                             int* outNumFrmCorners) {
    if (outNumFrmCorners == nullptr || outFrmCorners == nullptr) {
        return false;
    }
    *outNumFrmCorners = 0;

    // (a) Detection-image selection (global_me.c:73-82). The GM_DOWN /
    // GM_DOWN16 arms (quarter/sixteenth downsampled buffers) are parked:
    // the function returns without doing the detection work.
    if (in.controls.downsampleLevel != 0 /* GM_FULL */) {
        return false;
    }

    // (b) frm_corners = svt_av1_fast_corner_detect(input_detection)
    // (global_me.c:84-90). The input detection image at GM_FULL is the
    // input_padded_pic (global_me.c:80-81).
    const int inputWidth = in.inputWidth;
    const int inputHeight = in.inputHeight;
    const int numFrmCorners = l10_filters::corner_detect::fastCornerDetect(
        in.inputY, inputWidth, inputHeight, in.inputStride, outFrmCorners, 4096);
    *outNumFrmCorners = numFrmCorners;

    // (c) Per-ref loop (ref_idx 0,1; skip NULL/self). The reference's
    // detect_refn_scale_factor is 1 for all levels (global_me.c:104/:108/:112).
    bool gmPpDetected = false;
    for (int refIdx = 0; refIdx < 2; ++refIdx) {
        const std::uint8_t* refY = in.refY[refIdx];
        if (refY == nullptr || in.refIsSelf[refIdx]) continue;
        motion::amvp::WarpedMotionParams wm{};
        runGlobalMotionDetection(in.inputY, in.inputStride, refY, in.refStride[refIdx],
                                 inputWidth, inputHeight, in.controls, in.me, &wm,
                                 outFrmCorners, numFrmCorners);
        if (wm.wmtype != motion::amvp::IDENTITY) {
            gmPpDetected = true;
            break;
        }
    }
    return gmPpDetected;
}

void setGmControlsLevel4(GmControls* c, int allowHighPrecisionMv) {
    *c = GmControls{};
    c->enabled = 1;
    c->identityExit = 1;
    c->searchStartModel = (int)motion::WmTypeTranslation;
    c->searchEndModel = (int)motion::WmTypeRotzoom;
    c->skipIdentity = 1;
    c->bypassBasedOnMe = 1;
    c->paramsRefinementSteps = 5;
    c->downsampleLevel = kGmFull;
    c->chessRfn = 1;
    c->rfnEarlyExit = 1;
    c->correspondenceMethod = kMv8x8;
    c->allowHighPrecisionMv = allowHighPrecisionMv;
}

void setGmControlsLevel2(GmControls* c, int allowHighPrecisionMv) {
    // enc_mode_config.c:2555-2572 (case 2, the ENC_MR low-delay P level).
    *c = GmControls{};
    c->enabled = 1;
    c->identityExit = 1;
    c->searchStartModel = (int)motion::WmTypeTranslation;
    c->searchEndModel = (int)motion::WmTypeRotzoom;
    c->skipIdentity = 0;
    c->bypassBasedOnMe = 0;
    c->paramsRefinementSteps = 5;
    c->downsampleLevel = kGmFull;
    c->corners = 2;
    c->chessRfn = 0;
    c->matchSz = 7;
    c->injPsqGlb = 0;
    c->rfnEarlyExit = 0;
    c->correspondenceMethod = 4;  // CORNERS
    c->allowHighPrecisionMv = allowHighPrecisionMv;
}

void setGlobalMotionField(const motion::amvp::WarpedMotionParams& estimate, std::uint8_t allowHp,
                          motion::amvp::WarpedMotionParams* out) {
    *out = identityParams();
    if (estimate.wmtype == motion::amvp::IDENTITY) {
        return;
    }
    *out = estimate;
    const int sf = 1;  // GM_FULL
    upscaleWmParams(out, sf);
    if (out->wmtype == motion::amvp::TRANSLATION) {
        // convert_to_trans_prec (utility.h:217-223): 3 fractional bits (or 2
        // when high precision is off, bottom bit zeroed).
        auto convertToTransPrec = [](int hp, int coor) -> int {
            if (hp) {
                return coor < 0 ? -(((-coor) + (1 << (13 - 1))) >> 13) : ((coor + (1 << (13 - 1))) >> 13);
            }
            const int v = coor < 0 ? -(((-coor) + (1 << (14 - 1))) >> 14) : ((coor + (1 << (14 - 1))) >> 14);
            return v * 2;
        };
        const int transOnlyPrecDiff = 16 - 3;
        out->wmmat[0] = convertToTransPrec(allowHp != 0, out->wmmat[0]) * (1 << transOnlyPrecDiff);
        out->wmmat[1] = convertToTransPrec(allowHp != 0, out->wmmat[1]) * (1 << transOnlyPrecDiff);
        // AV1 spec reversal (md_config_process.c:72-82): swap wmmat[0]/[1] so
        // the spec's reversed gm_get_motion_vector assignments match the model.
        const std::int32_t tmp = out->wmmat[1];
        out->wmmat[1] = out->wmmat[0];
        out->wmmat[0] = tmp;
    }
}

void estimateGlobalMotion(const std::uint8_t* frmY, int frmStride, const std::uint8_t* refY, int refStride,
                          int width, int height, std::int64_t totalMeSad, std::uint32_t b64TotalCount,
                          const GmMeView& me, const GmControls& ctrls, GmResult* out,
                          int* frmCorners, int numFrmCorners) {
    *out = GmResult{};
    out->estimate = identityParams();
    out->field = identityParams();
    out->applied = 0;
    if (!ctrls.enabled) return;

    // svt_aom_global_motion_estimation: derive the estimation level from the
    // frame-average ME SAD (global_me.c:163-199), then run the search.
    const std::int64_t frameSad = refSad(frmY, frmStride, refY, refStride, width, height);
    out->refSad = frameSad;
    // Reference integer division (global_me.c:158): average_me_sad is
    // uint32 = total_me_sad / (width * height).
    const std::uint32_t avgMeSad = (std::uint32_t)(totalMeSad / (std::int64_t)(width * height));
    int level;
    if (avgMeSad < kGmvMeSadTh0) level = 0;
    else if (avgMeSad < kGmvMeSadTh1) level = 1;
    else if (avgMeSad < kGmvMeSadTh2) level = 2;
    else level = 3;
    if (ctrls.bypassBasedOnMe) {
        // total_gm_sbs = sum of performGmDetection's rc_me_allow_gm over the
        // b64s; bypass the search when fewer than half the b64s are active.
        std::uint32_t totalGmSbs = 0;
        for (std::uint32_t b = 0; b < b64TotalCount; ++b) {
            if (me.rcMeAllowGm != nullptr) totalGmSbs += me.rcMeAllowGm[b];
        }
        if (totalGmSbs < (b64TotalCount >> 1)) level = 0;
    }
    if (level == 0) return;

    // Correspondence / inlier capacity: the reference sizes them by
    // num_frm_corners for the CORNERS method (global_me.c:344-353, 371) and by
    // the MV-block count x b64_total_count for the MV methods (64 for MV_8x8).
    int sizeCorrespondence = (int)(64u * b64TotalCount);
    if (ctrls.correspondenceMethod == 4) {
        sizeCorrespondence = (numFrmCorners > 0) ? numFrmCorners : 0;
        if (sizeCorrespondence > 4096) sizeCorrespondence = 4096;
    }
    if (sizeCorrespondence < 1) sizeCorrespondence = 1;
    std::vector<l17_inter::Correspondence> correspondences((size_t)sizeCorrespondence);
    out->numCorrespondences =
        (ctrls.correspondenceMethod == 4 && frmCorners != nullptr) ?
            gmComputeCorrespondence(ctrls.correspondenceMethod, me, correspondences.data(),
                                    const_cast<GmControls*>(&ctrls),
                                    const_cast<std::uint8_t*>(frmY), width, height, frmStride,
                                    frmCorners, numFrmCorners,
                                    const_cast<std::uint8_t*>(refY), refStride)
            : gmComputeCorrespondence(ctrls.correspondenceMethod, me, correspondences.data());
    if (out->numCorrespondences <= 0) return;

    // compute_global_motion (global_me.c:320-450).
    motion::amvp::WarpedMotionParams globalMotion = identityParams();
    const motion::amvp::WarpedMotionParams refParams = identityParams();
    const l17_inter::WarpedMotionParams refParamsL17 = toL17(refParams);
    const int64_t refSadError = frameSad;
    if (refSadError == 0) {
        *out = GmResult{};
        out->estimate = identityParams();
        out->field = identityParams();
        return;
    }

    l17_inter::MotionModel paramsByMotion[kRansacNumMotions];
    std::memset(paramsByMotion, 0, sizeof(paramsByMotion));
    // svt_aom_ransac writes the inlier point pairs into model.inliers
    // (ransac.c:461-465); the reference allocates 2*size_correspondence ints
    // per motion (global_me.c:369-372).
    const std::size_t inliersPerMotion = (std::size_t)2 * (std::size_t)sizeCorrespondence;
    std::vector<int> inlierStore((std::size_t)kRansacNumMotions * inliersPerMotion);
    for (int m = 0; m < kRansacNumMotions; ++m) {
        paramsByMotion[m].inliers = &inlierStore[(std::size_t)m * inliersPerMotion];
    }

    // ransacInternal keeps its inlier-index arena in a local vector
    // (inlier_indices dangle once svtAomRansac returns), so only num_inliers
    // and params are read here, as in the reference compute_global_motion
    // loop.
    for (int model = ctrls.searchStartModel; model <= ctrls.searchEndModel; ++model) {
        std::int64_t bestWarpError = INT64_MAX;
        determineGmParams((l17_inter::TransformationType)model, paramsByMotion, kRansacNumMotions,
                          correspondences.data(), out->numCorrespondences, nullptr);
        for (int i = 0; i < kRansacNumMotions; ++i) {
            if (paramsByMotion[i].num_inliers == 0) continue;
            motion::amvp::WarpedMotionParams tmpWm{};
            motion::convertToParams(paramsByMotion[i].params, tmpWm.wmmat);
            tmpWm.wmtype = (motion::amvp::TransformationType)motion::getWmtype(tmpWm.wmmat);
            upscaleWmParams(&tmpWm, 1);
            if (tmpWm.wmtype == motion::amvp::IDENTITY) continue;
            const l17_inter::WarpedMotionParams tmpL17 = toL17(tmpWm);
            const int paramsCost = l17_inter::gmGetParamsCost(&tmpL17, &refParamsL17, ctrls.allowHighPrecisionMv);
            const std::int64_t cutoff = bestWarpError;
            auto errFn = [&](const std::int32_t* mat) -> std::int64_t {
                // svt_av1_warp_error: get_shear_params (inside warpError) then
                // warp_error over the current wmmat against the current frame.
                l17_inter::WarpedMotionParams w{};
                w.wmtype = (l17_inter::TransformationType)model;
                for (int k = 0; k < 6; ++k) w.wmmat[k] = mat[k];
                w.alpha = 0;
                w.beta = 0;
                w.gamma = 0;
                w.delta = 0;
                w.invalid = 0;
                return l17_inter::warpError(&w, refY, width, height, refStride, const_cast<std::uint8_t*>(frmY),
                                            0, 0, width, height, frmStride, 0, 0, (std::uint8_t)ctrls.chessRfn,
                                            cutoff == INT64_MAX ? (std::int64_t)1 << 62 : cutoff);
            };
            const std::int64_t warpErr = motion::refineIntegerizedParam(
                tmpWm.wmmat, (motion::WmType)model, ctrls.paramsRefinementSteps, errFn, bestWarpError,
                ctrls.rfnEarlyExit != 0, (double)refSadError, paramsCost);
            tmpWm.wmtype = (motion::amvp::TransformationType)motion::getWmtype(tmpWm.wmmat);
            if (warpErr < bestWarpError) {
                bestWarpError = warpErr;
                globalMotion = tmpWm;
            }
        }
        // svt_get_shear_params(&global_motion) && wmtype == model, else reset.
        {
            l17_inter::WarpedMotionParams gL17 = toL17(globalMotion);
            bool shearOk = true;
            if (globalMotion.wmtype <= motion::amvp::AFFINE) {
                shearOk = l17_inter::getShearParams(&gL17);
                if (shearOk) globalMotion = fromL17(gL17);
            }
            if (!shearOk || (int)globalMotion.wmtype != model) {
                globalMotion = identityParams();
            }
        }
        if (globalMotion.wmtype == motion::amvp::IDENTITY) continue;
        const l17_inter::WarpedMotionParams gL17 = toL17(globalMotion);
        const int paramsCost = l17_inter::gmGetParamsCost(&gL17, &refParamsL17, ctrls.allowHighPrecisionMv);
        if (!motion::isEnoughErroradvantage((double)bestWarpError / (double)refSadError, paramsCost, 0)) {
            globalMotion = identityParams();
        }
        if (globalMotion.wmtype != motion::amvp::IDENTITY) break;
    }

    out->estimate = globalMotion;
    out->applied = globalMotion.wmtype != motion::amvp::IDENTITY ? 1 : 0;
    if (out->applied) {
        setGlobalMotionField(globalMotion, (std::uint8_t)ctrls.allowHighPrecisionMv, &out->field);
    } else {
        out->field = identityParams();
    }
}

}  // namespace pipeline
