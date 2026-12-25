// P2-8b: the l16 inter refinement-driver transcriptions + the real InjNs
// driver-set wiring. Reference spans: mode_decision.c:343-511
// (inter_intra_search), :1911-2049 (svt_aom_wm_motion_refinement), :2107-2218
// (single_motion_search), :2221-2325 (svt_aom_obmc_motion_refinement).
//
// Oracle discipline: each driver is checked against a test-side transcription
// of its reference body. The heavy kernels the bodies call are the landed
// primitives (combineInterintra / modelRdForSbWithCurvfit / pickInterintraWedge
// / obmcFullPixelSearch / findBestObmcSubPixelTreeUp) plus the caller-supplied
// fixtures (prediction stubs, variance stubs, cost tables); the driver logic
// under test is the loop/gate/cost/selection order itself.
#include <doctest.h>
#include <climits>
#include <cstdint>
#include <cstring>
#include <vector>

#include "inter_search.h"
#include "md_inject.h"

using namespace l16_rdo;

namespace {

inline Mv mvOf(int x, int y) {
    Mv m;
    m.x = (std::int16_t)x;
    m.y = (std::int16_t)y;
    return m;
}
inline motion::Mv m5Of(int x, int y) {
    motion::Mv m;
    m.x = (std::int16_t)x;
    m.y = (std::int16_t)y;
    return m;
}

// ===========================================================================
// inter_intra_search fixture + transcription oracle
// ===========================================================================
struct IiFx {
    int bsize = 6;
    int bwidth = 16;
    int bheight = 16;
    int shape = PART_N_MD;
    int salt = 0;
    int useRdModel = 1;
    int wedgeModeSq = 0;
    int wedgeModeNsq = 0;
    int srcStride = 24;
    std::vector<std::uint8_t> src;
    std::vector<std::uint8_t> intra[4];
    std::int32_t modeFac[4][4];
    int wedgeCost[16];
    std::vector<std::uint8_t> srcBufStorage;
    std::vector<const std::uint8_t*> intraPtrs;
};

struct IiPredRecord {
    int calls = 0;
    int seenInterpFilters = -1;
    int seenIIUsed = -1;
};

std::uint8_t iiInterPattern(int salt, int r, int c, int mvx, int mvy) {
    return (std::uint8_t)((r * 29 + c * 13 + salt * 7 + (mvx & 15) * 3 + (mvy & 15) * 5 + 5) & 255);
}
std::uint8_t iiSrcPattern(int salt, int r, int c) {
    return (std::uint8_t)((r * 31 + c * 17 + salt * 11 + 23) & 255);
}
std::uint8_t iiIntraPattern(int j, int salt, int r, int c) {
    return (std::uint8_t)((iiSrcPattern(salt, r, c) + 3 * j + ((r + c + j) % 7) - 3) & 255);
}

void iiPredictStub(void* ctxt, InterInjectedCandidate* cand, std::uint8_t* predBuf, int predStride) {
    IiPredRecord* rec = (IiPredRecord*)ctxt;
    rec->calls++;
    rec->seenInterpFilters = cand->interpFilters;
    rec->seenIIUsed = cand->isInterintraUsed;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c)
            predBuf[r * predStride + c] =
                iiInterPattern(0, r, c, cand->mv[0] & 15, (cand->mv[0] >> 16) & 15);
}

// Closed-form fixture builder (the salt drives the patterns). The predict stub
// uses salt 0; the src should sit between the inter pred and one intra mode so
// that both wedge-better and wedge-worse cases occur across the salts.
void iiBuildFx(IiFx& fx, int salt, int bsize, int bwidth, int bheight, int wedgeModeSq, int useRdModel) {
    fx = IiFx{};
    fx.salt = salt;
    fx.bsize = bsize;
    fx.bwidth = bwidth;
    fx.bheight = bheight;
    fx.wedgeModeSq = wedgeModeSq;
    fx.useRdModel = useRdModel;
    fx.srcStride = bwidth + 8;
    const int n = bwidth * bheight;
    fx.src.assign((std::size_t)(bheight + 1) * fx.srcStride + 32, 0);
    for (int r = 0; r < bheight; ++r)
        for (int c = 0; c < bwidth; ++c)
            fx.src[r * fx.srcStride + c] = (std::uint8_t)((iiSrcPattern(salt, r, c) +
                                                           (salt % 5 == 0 ? 0 : 0)) &
                                                          255);
    for (int j = 0; j < 4; ++j) {
        fx.intra[j].assign(n + 32, 0);
        for (int r = 0; r < bheight; ++r)
            for (int c = 0; c < bwidth; ++c) fx.intra[j][r * bwidth + c] = iiIntraPattern(j, salt, r, c);
        fx.intraPtrs.push_back(fx.intra[j].data());
    }
    for (int g = 0; g < 4; ++g)
        for (int j = 0; j < 4; ++j) fx.modeFac[g][j] = 10 + 7 * g + 13 * j;
    for (int i = 0; i < 16; ++i) fx.wedgeCost[i] = (i * 23 + 5) % 97;
    fx.srcBufStorage.assign(fx.src.begin(), fx.src.end());
}

struct IiOracleOut {
    int mode = -1;
    int useWedge = -1;
    int wedgeIndex = -99;
    std::int64_t rd = 0;
    std::int64_t rdB = 0;
};

IiOracleOut iiOracle(const IiFx& fx, const InterInjectedCandidate& init) {
    const int bsize = fx.bsize;
    const int bwidth = fx.bwidth;
    const int bheight = fx.bheight;
    const int n = bwidth * bheight;
    std::vector<std::uint8_t> tmp(n);
    for (int r = 0; r < bheight; ++r)
        for (int c = 0; c < bwidth; ++c)
            tmp[r * bwidth + c] =
                iiInterPattern(0, r, c, init.mv[0] & 15, (init.mv[0] >> 16) & 15);
    const std::uint8_t* src = fx.srcBufStorage.data();
    IiOracleOut out;
    std::int64_t bestRd = INT64_MAX;
    int bestMode = 4;
    const std::uint32_t fullLambda = 100000;
    for (int j = 0; j < 4; ++j) {
        std::vector<std::uint8_t> iiPred(n);
        inter::combineInterintra(j, 0, 0, 0, bsize, bsize, iiPred.data(), bwidth, tmp.data(), bwidth,
                                 fx.intra[j].data(), bwidth);
        const int bsizeGroup = ebSizeGroupLookup[bsize];
        const int rmode = fx.modeFac[bsizeGroup][j];
        std::int64_t rd;
        if (fx.useRdModel) {
            inter::CurvfitSbCtx c{};
            c.bsize = bsize;
            c.bw = bwidth;
            c.bh = bheight;
            c.srcBuf = src;
            c.srcStride = (std::uint32_t)fx.srcStride;
            c.predBuf = iiPred.data();
            c.predStride = (std::uint32_t)bwidth;
            c.planeFrom = 0;
            c.planeTo = 0;
            c.hbdMd = 0;
            c.fullLambdaMd[0] = fullLambda;
            c.fullLambdaMd[1] = fullLambda;
            c.quantizer = 80;
            int rateSum = 0;
            std::int64_t distSum = 0;
            inter::modelRdForSbWithCurvfit(c, &rateSum, &distSum, nullptr, nullptr, nullptr);
            rd = inter::rdCost(fullLambda, rateSum + rmode, distSum);
        } else {
            rd = inter::sse8(src, fx.srcStride, iiPred.data(), bwidth, bwidth, bheight);
        }
        if (rd < bestRd) {
            bestRd = rd;
            bestMode = j;
        }
    }
    out.mode = bestMode;
    out.rd = bestRd;
    const int iiWedgeMode = fx.shape == PART_N_MD ? fx.wedgeModeSq : fx.wedgeModeNsq;
    std::int64_t bestWedgeRd = INT64_MAX;
    if (iiWedgeMode) {
        inter::WedgePickCtx wp{};
        wp.hbdMd = 0;
        wp.fullLambdaMd[0] = fullLambda;
        wp.fullLambdaMd[1] = fullLambda;
        wp.useRate = 0;
        wp.useRdModel = (std::uint8_t)fx.useRdModel;
        wp.quantizer = 80;
        std::int8_t widx = 0;
        bestWedgeRd = inter::pickInterintraWedge(wp, bsize, fx.intra[bestMode].data(), tmp.data(), src,
                                                 (std::uint32_t)fx.srcStride, fx.wedgeCost, &widx);
        out.wedgeIndex = widx;
    }
    out.rdB = bestWedgeRd;
    out.useWedge = (iiWedgeMode == 1 || bestWedgeRd < bestRd) ? 1 : 0;
    return out;
}

// Per-mode raw RD and rmode-added RD for the rmode discriminator sub-case.
void iiModeRds(const IiFx& fx, const std::vector<std::uint8_t>& src, std::int64_t rdRaw[4],
               std::int64_t rdWith[4]) {
    const int n = fx.bwidth * fx.bheight;
    std::vector<std::uint8_t> tmp(n), iiPred(n);
    for (int r = 0; r < fx.bheight; ++r)
        for (int c = 0; c < fx.bwidth; ++c) tmp[r * fx.bwidth + c] = iiInterPattern(0, r, c, 0, 0);
    const std::uint32_t lambda = 100000;
    const int bsizeGroup = ebSizeGroupLookup[fx.bsize];
    for (int j = 0; j < 4; ++j) {
        inter::combineInterintra(j, 0, 0, 0, fx.bsize, fx.bsize, iiPred.data(), fx.bwidth, tmp.data(),
                                 fx.bwidth, fx.intra[j].data(), fx.bwidth);
        inter::CurvfitSbCtx c{};
        c.bsize = fx.bsize;
        c.bw = fx.bwidth;
        c.bh = fx.bheight;
        c.srcBuf = src.data();
        c.srcStride = (std::uint32_t)fx.srcStride;
        c.predBuf = iiPred.data();
        c.predStride = (std::uint32_t)fx.bwidth;
        c.planeFrom = 0;
        c.planeTo = 0;
        c.hbdMd = 0;
        c.fullLambdaMd[0] = lambda;
        c.fullLambdaMd[1] = lambda;
        c.quantizer = 80;
        int rateSum = 0;
        std::int64_t distSum = 0;
        inter::modelRdForSbWithCurvfit(c, &rateSum, &distSum, nullptr, nullptr, nullptr);
        rdRaw[j] = inter::rdCost(lambda, rateSum, distSum);
        rdWith[j] = inter::rdCost(lambda, rateSum + fx.modeFac[bsizeGroup][j], distSum);
    }
}

void runIi(const IiFx& fx, InterInjectedCandidate& cand, IiPredRecord* rec) {
    InterIntraSearchCtx c{};
    c.bsize = fx.bsize;
    c.bwidth = fx.bwidth;
    c.bheight = fx.bheight;
    c.shape = fx.shape;
    c.srcBuf = fx.srcBufStorage.data();
    c.srcStride = fx.srcStride;
    c.intrapredBuf = fx.intraPtrs.data();
    c.interIntraModeFacBits = (const std::int32_t(*)[4])fx.modeFac;
    c.wedgeIdxFacBits = fx.wedgeCost;
    c.useRdModel = (std::uint8_t)fx.useRdModel;
    c.wedgeModeSq = (std::uint8_t)fx.wedgeModeSq;
    c.wedgeModeNsq = (std::uint8_t)fx.wedgeModeNsq;
    c.hbdMd = 0;
    c.fullLambdaMd[0] = 100000;
    c.fullLambdaMd[1] = 100000;
    c.quantizer = 80;
    c.predict = &iiPredictStub;
    c.predictCtxt = rec;
    interIntraSearch(c, &cand);
}

// ===========================================================================
// wm_motion_refinement fixture + transcription oracle
// ===========================================================================
struct WmTrace {
    int nPred = 0;
    Mv predSeen[512];
    int nWarp = 0;
    Mv warpSeen[512];
};

const int kWmBw = 8;
const int kWmBh = 8;
WmTrace gWmTrace;

std::uint8_t wmBase(int r, int c) {
    return (std::uint8_t)(20 + ((r * 19 + c * 7 + (r * c) % 13 + 3) % 160));
}

void wmPredictStub(void* ctxt, InterInjectedCandidate* cand, std::uint8_t* pred, int stride) {
    (void)ctxt;
    Mv mv;
    mv.as_int = (std::uint32_t)cand->mv[0];
    gWmTrace.predSeen[gWmTrace.nPred++] = mv;
    for (int r = 0; r < kWmBh; ++r) {
        for (int c = 0; c < kWmBw; ++c) {
            const int v = (int)wmBase(r, c) + 5 * (int)mv.x + 3 * (int)mv.y;
            pred[r * stride + c] = (std::uint8_t)(v & 255);
        }
    }
}

std::uint32_t wmVfStub(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                       std::uint32_t* sse) {
    std::uint32_t sum = 0;
    for (int r = 0; r < kWmBh; ++r) {
        for (int c = 0; c < kWmBw; ++c) {
            const int d = (int)a[r * aStride + c] - (int)b[r * bStride + c];
            sum += (std::uint32_t)(d * d);
        }
    }
    *sse = sum;
    return sum;
}

std::uint8_t wmParamsStub(void* ctxt, Mv testMv, int bsize, int bwidth, int bheight, int refFrame,
                          WmParamsMd* wmParams, std::int32_t* numProjRef, int lowerBandTh, int upperBandTh,
                          bool shutApprox) {
    (void)ctxt;
    (void)bsize;
    (void)bwidth;
    (void)bheight;
    (void)refFrame;
    (void)lowerBandTh;
    (void)upperBandTh;
    (void)shutApprox;
    gWmTrace.warpSeen[gWmTrace.nWarp++] = testMv;
    // Invalidate one visited position to exercise the !local_warp_valid
    // continue: (4,-3) is iter-0 neighbor i=2 of the (4,-4) start.
    if (testMv.x == 4 && testMv.y == -3) return 0;
    wmParams->wmtype = AFFINE_TT;
    wmParams->wmmat[0] = testMv.x * 8;
    wmParams->wmmat[1] = testMv.y * 8;
    *numProjRef = 1;
    return 1;
}

struct WmCostTables {
    std::int32_t joint[4];
    std::vector<std::int32_t> comp0, comp1;
    WmCostTables() : joint{7, 11, 13, 17}, comp0(2 * 16384 + 1), comp1(2 * 16384 + 1) {
        for (int i = 0; i < 2 * 16384 + 1; ++i) {
            const int v = i - 16384;
            comp0[i] = ((13 * v + 5) % 1009 + 1009) % 1009;
            comp1[i] = ((29 * v + 71) % 1013 + 1013) % 1013;
        }
    }
    const std::int32_t* row0() const { return comp0.data() + 16384; }
    const std::int32_t* row1() const { return comp1.data() + 16384; }
};

struct WmFx {
    WmCostTables tables;
    const std::int32_t* comp[2];
    CandidateMv stack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::uint8_t refMvCount[TOTAL_REFS_PER_FRAME_MV];
    std::int32_t drlModeFac[DRL_MODE_CONTEXTS_MD][2];
    std::vector<std::uint8_t> inputPic;
    int inputStride = 24;
    int blkOrgX = 4, blkOrgY = 4;
    std::vector<std::uint8_t> scratch;
    WmRefineCtx ctx;
};

void wmBuildFx(WmFx& fx) {
    fx.comp[0] = fx.tables.row0();
    fx.comp[1] = fx.tables.row1();
    std::memset(fx.stack, 0, sizeof(fx.stack));
    std::memset(fx.refMvCount, 0, sizeof(fx.refMvCount));
    fx.refMvCount[LAST_FRAME_MV] = 3;
    fx.stack[LAST_FRAME_MV][0].this_mv = mvOf(8, 0);
    fx.stack[LAST_FRAME_MV][0].weight = 700;
    fx.stack[LAST_FRAME_MV][1].this_mv = mvOf(0, 8);
    fx.stack[LAST_FRAME_MV][1].weight = 300;
    fx.stack[LAST_FRAME_MV][2].this_mv = mvOf(-8, -8);
    fx.stack[LAST_FRAME_MV][2].weight = 100;
    for (int i = 0; i < DRL_MODE_CONTEXTS_MD; ++i) {
        fx.drlModeFac[i][0] = 15 + i * 5;
        fx.drlModeFac[i][1] = 40 + i * 9;
    }
    fx.inputPic.assign((std::size_t)(kWmBh + 8) * fx.inputStride + 32, 0xCC);
    for (int r = 0; r < kWmBh + 8; ++r)
        for (int c = 0; c < 16; ++c) fx.inputPic[r * fx.inputStride + c] = wmBase(r - 4, c - 4);
    fx.scratch.assign(kWmBw * kWmBh + 32, 0xCC);

    WmRefineCtx& c = fx.ctx;
    c = WmRefineCtx{};
    c.nmvVecCost = fx.tables.joint;
    c.nmvCostStack = fx.comp;
    c.fullLambdaMd8 = 100000;
    c.inputYBuf = fx.inputPic.data();
    c.inputYStride = fx.inputStride;
    c.blkOrgX = fx.blkOrgX;
    c.blkOrgY = fx.blkOrgY;
    c.vf = &wmVfStub;
    c.allowHighPrecisionMv = 1;
    c.approxInterRate = 0;
    c.refineIterations = 6;
    c.refineDiag = 1;
    c.lowerBandTh = 3;
    c.upperBandTh = 100;
    c.shutApprox = false;
    c.bsize = 3;  // BLOCK_8X8
    c.bwidth = 8;
    c.bheight = 8;
    c.wmSampleInfo = nullptr;
    c.xd = nullptr;
    c.wmParamsFn = &wmParamsStub;
    c.wmParamsCtxt = nullptr;
    c.refMvStack = fx.stack;
    c.refMvCount = fx.refMvCount;
    c.shutFastRate = false;
    c.drlModeFacBits = (const std::int32_t(*)[2])fx.drlModeFac;
    c.corruptedMvCheck = 1;
    c.predict = &wmPredictStub;
    c.predictCtxt = nullptr;
    c.scratchPred = fx.scratch.data();
    c.scratchPredStride = kWmBw;
}

struct WmOracleOut {
    std::uint8_t ret = 0;
    std::int32_t mv = 0;
    std::int32_t predMv = 0;
    int drlIndex = 0;
    int numProjRef = 0;
    std::int32_t wmmat0 = 0;
    std::int32_t wmmat1 = 0;
    int nPred = 0;
    int nWarp = 0;
    Mv predSeen[512];
    Mv warpSeen[512];
};

// Transcription of mode_decision.c:1911-2049 (the reference loop, written
// directly; shares only the caller-supplied fixtures with the driver).
WmOracleOut wmOracle(const WmRefineCtx& c, const InterInjectedCandidate& init, WmTrace* trace) {
    const Mv neighbors[9] = {{{0, 0}},  {{-1, 0}}, {{0, 1}},  {{1, 0}},  {{0, -1}},
                             {{1, -1}}, {{1, 1}},   {{-1, 1}}, {{-1, -1}}};
    gWmTrace = WmTrace{};
    InterInjectedCandidate cand = init;
    const int errorPerBit = (int)(c.fullLambdaMd8 >> 6) + ((int)(c.fullLambdaMd8 >> 6) == 0 ? 1 : 0);
    const int mvPrecShift = c.allowHighPrecisionMv ? 0 : 1;
    int bestCost = INT_MAX;
    Mv searchCentre;
    searchCentre.as_int = (std::uint32_t)cand.mv[0];
    Mv bestMv = searchCentre;
    Mv prevMv = searchCentre;
    Mv refMv;
    refMv.as_int = (std::uint32_t)cand.predMv[0];
    int totCheckedPos = 0;
    std::uint32_t mvRecord[256];
    const std::uint8_t* srcY = c.inputYBuf + c.blkOrgX + c.blkOrgY * c.inputYStride;
    for (int iter = 0; iter < c.refineIterations; iter++) {
        for (int i = (iter ? 1 : 0); i < (c.refineDiag ? 9 : 5); i++) {
            Mv testMv;
            testMv.x = (std::int16_t)(searchCentre.x + neighbors[i].x * (1 << mvPrecShift));
            testMv.y = (std::int16_t)(searchCentre.y + neighbors[i].y * (1 << mvPrecShift));
            if (iter) {
                if (prevMv.as_int == testMv.as_int) continue;
                int match = 0;
                for (int j = 0; j < totCheckedPos; j++)
                    if (testMv.as_int == mvRecord[j]) match = 1;
                if (match) continue;
            }
            mvRecord[totCheckedPos++] = testMv.as_int;
            WmParamsMd wm{};
            wm.wmtype = AFFINE_TT;
            std::int32_t numProj = 0;
            const std::uint8_t localValid = c.wmParamsFn(c.wmParamsCtxt, testMv, c.bsize, c.bwidth, c.bheight,
                                                         cand.refFrame[0], &wm, &numProj, c.lowerBandTh,
                                                         c.upperBandTh, c.shutApprox);
            if (!localValid) continue;
            cand.wmParamsL0 = wm;
            cand.numProjRef = numProj;
            cand.mv[0] = (std::int32_t)testMv.as_int;
            c.predict(c.predictCtxt, &cand, c.scratchPred, c.scratchPredStride);
            std::uint32_t sse = 0;
            int var = (int)c.vf(c.scratchPred, c.scratchPredStride, srcY, c.inputYStride, &sse);
            if (c.approxInterRate) {
                const std::uint32_t dx = (std::uint32_t)std::abs((int)testMv.x - (int)refMv.x);
                const std::uint32_t dy = (std::uint32_t)std::abs((int)testMv.y - (int)refMv.y);
                var += (int)(1296u + 50u * (dx + dy));
            } else {
                // mvErrCost transcription via the landed motion::mvErrCost.
                Mv diff;
                diff.x = (std::int16_t)(testMv.x - refMv.x);
                diff.y = (std::int16_t)(testMv.y - refMv.y);
                const motion::Mv diffL5 = m5Of(diff.x, diff.y);
                const motion::Mv refM5 = m5Of(refMv.x, refMv.y);
                var += motion::mvErrCost(&diffL5, &refM5, c.nmvVecCost, c.nmvCostStack, errorPerBit);
            }
            if (var < bestCost) {
                bestMv.as_int = testMv.as_int;
                bestCost = var;
            }
        }
        prevMv.as_int = searchCentre.as_int;
        searchCentre.as_int = bestMv.as_int;
        if (prevMv.as_int == bestMv.as_int) break;
    }
    cand.mv[0] = (std::int32_t)bestMv.as_int;
    Mv zero{};
    zero.as_int = 0;
    Mv bestPredMv[2] = {{{0}}, {{0}}};
    chooseBestAv1MvPred(c.refMvStack, c.refMvCount, c.shutFastRate, c.approxInterRate, c.nmvVecCost,
                        c.nmvCostStack, c.drlModeFacBits, (MvReferenceFrame)cand.refFrame[0],
                        (PredictionMode)cand.mode, bestMv, zero, &cand.drlIndex, bestPredMv);
    cand.predMv[0] = (std::int32_t)bestPredMv[0].as_int;
    WmOracleOut o;
    o.mv = cand.mv[0];
    o.predMv = cand.predMv[0];
    o.drlIndex = cand.drlIndex;
    o.numProjRef = cand.numProjRef;
    o.wmmat0 = cand.wmParamsL0.wmmat[0];
    o.wmmat1 = cand.wmParamsL0.wmmat[1];
    o.nPred = gWmTrace.nPred;
    o.nWarp = gWmTrace.nWarp;
    for (int i = 0; i < gWmTrace.nPred; ++i) o.predSeen[i] = gWmTrace.predSeen[i];
    for (int i = 0; i < gWmTrace.nWarp; ++i) o.warpSeen[i] = gWmTrace.warpSeen[i];
    o.ret = (!c.corruptedMvCheck || isValidMvDiff((std::int32_t)bestPredMv[0].as_int,
                                                  (std::int32_t)bestPredMv[1].as_int,
                                                  (std::int32_t)bestMv.as_int, (std::int32_t)bestMv.as_int, 0))
        ? 1
        : 0;
    if (trace) *trace = gWmTrace;
    return o;
}

// ===========================================================================
// single_motion_search / obmc_motion_refinement fixtures + transcription
// ===========================================================================
const int kObmcBw = 8;
const int kObmcBh = 8;

std::uint32_t obmcBlockSum(const std::uint8_t* p, int stride) {
    std::uint32_t s = 0;
    for (int r = 0; r < kObmcBh; ++r)
        for (int c = 0; c < kObmcBw; ++c) s += p[r * stride + c];
    return s;
}

std::uint32_t obmcOsdfStub(const std::uint8_t* pred, int predStride, const std::int32_t* wsrc,
                           const std::int32_t* msk) {
    (void)wsrc;
    (void)msk;
    return obmcBlockSum(pred, predStride);
}
std::uint32_t obmcOvfStub(const std::uint8_t* pred, int predStride, const std::int32_t* wsrc,
                          const std::int32_t* msk, std::uint32_t* sse) {
    (void)wsrc;
    (void)msk;
    *sse = 7;
    return obmcBlockSum(pred, predStride);
}
std::uint32_t obmcOsvfStub(const std::uint8_t* pred, int predStride, int xOff, int yOff,
                           const std::int32_t* wsrc, const std::int32_t* msk, std::uint32_t* sse) {
    (void)wsrc;
    (void)msk;
    *sse = 11;
    return obmcBlockSum(pred, predStride) + (std::uint32_t)(xOff * 3 + yOff * 5);
}
void obmcUpsampledStub(const std::uint8_t* ref, int refStride, std::uint8_t* pred, int w, int h, int sx, int sy,
                       int sst) {
    (void)sst;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) pred[r * w + c] = (std::uint8_t)((ref[r * refStride + c] + sx * 7 + sy * 11) & 255);
}

struct ObmcFx {
    WmCostTables tables;
    const std::int32_t* comp[2];
    CandidateMv stack[MODE_CTX_REF_FRAMES_MV][MAX_REF_MV_STACK_SIZE_MD];
    std::uint8_t refMvCount[TOTAL_REFS_PER_FRAME_MV];
    std::int32_t drlModeFac[DRL_MODE_CONTEXTS_MD][2];
    std::vector<std::uint8_t> refPic;  // 16x16 stride 16
    std::vector<std::uint8_t> enhPic;
    std::vector<std::int32_t> wsrc, wmask;
    inter::ObmcXd xd{};
    inter::ObmcNbMi cells[8 * 8];
    std::uint8_t obmcBuff0[128], obmcBuff1[128];
    std::uint8_t ready = 0;
    ObmcRefineCtx ctx;
};

void obmcBuildFx(ObmcFx& fx) {
    fx.comp[0] = fx.tables.row0();
    fx.comp[1] = fx.tables.row1();
    std::memset(fx.stack, 0, sizeof(fx.stack));
    std::memset(fx.refMvCount, 0, sizeof(fx.refMvCount));
    fx.refMvCount[LAST_FRAME_MV] = 2;
    fx.stack[LAST_FRAME_MV][0].this_mv = mvOf(0, 0);
    fx.stack[LAST_FRAME_MV][0].weight = 700;
    fx.stack[LAST_FRAME_MV][1].this_mv = mvOf(8, 0);
    fx.stack[LAST_FRAME_MV][1].weight = 300;
    for (int i = 0; i < DRL_MODE_CONTEXTS_MD; ++i) {
        fx.drlModeFac[i][0] = 15 + i * 5;
        fx.drlModeFac[i][1] = 40 + i * 9;
    }
    // The search window reaches MV limits [-16, 64] around the pred origin, so
    // the reference picture carries a 32-pixel margin on every side (as a real
    // frame does; an unpadded 16x16 fixture reads past its end).
    const int kRefStride = 128;
    const int kRefBase = 32 * kRefStride + 32;
    fx.refPic.assign((std::size_t)kRefStride * kRefStride, 0);
    for (int r = 0; r < kRefStride; ++r)
        for (int c = 0; c < kRefStride; ++c) fx.refPic[r * kRefStride + c] = (std::uint8_t)((r * 7 + c * 13) & 255);
    fx.enhPic.assign((std::size_t)16 * 16, 0);
    for (int i = 0; i < 16 * 16; ++i) fx.enhPic[i] = (std::uint8_t)((i * 7 + 3) & 255);
    fx.wsrc.assign(64, 1);
    fx.wmask.assign(64, 1);
    std::memset(fx.cells, 0, sizeof(fx.cells));
    for (int i = 0; i < 64; ++i) fx.cells[i].bsize = 0;
    fx.xd = inter::ObmcXd{};
    fx.xd.mi = &fx.cells[2 * 8 + 2];
    fx.xd.miStride = 8;
    fx.xd.n4W = 2;
    fx.xd.n4H = 2;
    fx.xd.upAvailable = 0;
    fx.xd.leftAvailable = 0;
    fx.xd.bsize = 3;
    fx.xd.mbToLeftEdge = -8 * 4;
    fx.xd.mbToTopEdge = -8 * 4;
    fx.xd.mbToRightEdge = 16 * 4;
    fx.xd.mbToBottomEdge = 16 * 4;
    for (int i = 0; i < 128; ++i) {
        fx.obmcBuff0[i] = (std::uint8_t)(i & 255);
        fx.obmcBuff1[i] = (std::uint8_t)((i * 3 + 1) & 255);
    }
    fx.ready = 1;

    ObmcRefineCtx& c = fx.ctx;
    c = ObmcRefineCtx{};
    c.bsize = 3;
    c.bwidth = 8;
    c.bheight = 8;
    c.maxBlkSizeToRefine = 64;
    c.blkOrgX = 8;
    c.blkOrgY = 8;
    c.enhancedPicYBuf = fx.enhPic.data();
    c.enhancedPicYStride = 16;
    c.maskBuf = fx.wmask.data();
    c.wsrcBuf = fx.wsrc.data();
    c.obmcBuff0 = fx.obmcBuff0;
    c.obmcBuff1 = fx.obmcBuff1;
    c.obmcIsLumaNeigh10bit = 0;
    c.obmcWeightedPredReady = &fx.ready;
    c.unpack2d = nullptr;
    c.miRows = 16;
    c.miCols = 16;
    c.xd = &fx.xd;
    c.refYBuf = fx.refPic.data() + kRefBase;
    c.refYStride = kRefStride;
    c.srcBuf = nullptr;
    c.srcStride = 0;
    c.nmvVecCost = fx.tables.joint;
    c.nmvCostStack = fx.comp;
    c.fullLambdaMd8 = 100000;
    c.approxInterRate = 0;
    c.sadPerBit = 35;
    c.osdf = &obmcOsdfStub;
    c.ovf = &obmcOvfStub;
    c.varParams = motion::SubpelVarParams{};
    c.varParams.refBuf = fx.refPic.data() + kRefBase;
    c.varParams.refStride = kRefStride;
    c.varParams.ovf = &obmcOvfStub;
    c.varParams.osvf = &obmcOsvfStub;
    c.varParams.subpelSearchType = 2;
    c.varParams.w = 8;
    c.varParams.h = 8;
    c.varParams.upsampledPredFn = &obmcUpsampledStub;
    c.fpelSearchRange = 4;
    c.fpelSearchDiag = 1;
    c.corruptedMvCheck = 1;
    c.refMvStack = fx.stack;
    c.refMvCount = fx.refMvCount;
    c.shutFastRate = false;
    c.drlModeFacBits = (const std::int32_t(*)[2])fx.drlModeFac;
    c.allowHighPrecisionMv = 1;
}

struct MotionOracleOut {
    std::uint8_t ret = 0;
    std::int32_t mv = 0;
    std::int32_t predMv = 0;
    int drlIndex = 0;
    int rateMv = 0;
};

// Transcription of single_motion_search (mode_decision.c:2107-2218) + the
// surrounding obmc_motion_refinement selection (mode_decision.c:2221-2325).
MotionOracleOut obmcOracle(const ObmcRefineCtx& c, const InterInjectedCandidate& init, int refineLevel,
                           int* wsrcSeen, int* wmaskSeen, int* fpelSeen, int* sadSeen) {
    MotionOracleOut out;
    *wsrcSeen = -1;
    *wmaskSeen = -1;
    *fpelSeen = -1;
    *sadSeen = -1;
    if ((int)blockSizeWide[c.bsize] > c.maxBlkSizeToRefine || (int)blockSizeHigh[c.bsize] > c.maxBlkSizeToRefine) {
        out.ret = 1;
        return out;
    }
    InterInjectedCandidate cand = init;
    const int miRow = -c.xd->mbToTopEdge / 32;
    const int miCol = -c.xd->mbToLeftEdge / 32;
    const int miWidth = miSizeWide[c.bsize];
    const int miHeight = miSizeHigh[c.bsize];
    const std::uint8_t* refBuf = c.refYBuf + (std::size_t)(miRow * 4) * c.refYStride + miCol * 4;
    Mv refMv;
    refMv.as_int = (std::uint32_t)cand.predMv[0];
    Mv bestPredArg;
    bestPredArg.as_int = (std::uint32_t)cand.mv[0];

    bool doFull = false, doFrac = false;
    switch (refineLevel) {
    case 0:
    case 1:
    case 3:
        doFull = true;
        doFrac = true;
        break;
    case 2:
    case 4:
        doFrac = true;
        break;
    default:
        break;
    }
    const std::uint32_t fullLambda = c.fullLambdaMd8;
    motion::MvLimits limits;
    limits.row_min = -(((miRow + miHeight) * 4) + 4);
    limits.col_min = -(((miCol + miWidth) * 4) + 4);
    limits.row_max = (c.miRows - miRow) * 4 + 4;
    limits.col_max = (c.miCols - miCol) * 4 + 4;
    int sadperbit16 = c.sadPerBit;
    int errorperbit = (int)(fullLambda >> 6);
    errorperbit += (errorperbit == 0);

    Mv best;
    if (doFull) {
        const motion::MvLimits tmp = limits;
        motion::MvLimits l5Limits{limits.col_min, limits.col_max, limits.row_min, limits.row_max};
        motion::Mv l5Ref;
        l5Ref.x = refMv.x;
        l5Ref.y = refMv.y;
        motion::setMvSearchRange(&l5Limits, &l5Ref);
        Mv mvpFull = bestPredArg;
        mvpFull.x >>= 3;
        mvpFull.y >>= 3;
        best.as_int = 0x7fffffff;
        motion::SearchCtx x{};
        x.srcBuf = c.srcBuf;
        x.srcStride = c.srcStride;
        x.refBuf = refBuf;
        x.refStride = c.refYStride;
        x.mvLimits = l5Limits;
        x.secondBestMv = nullptr;
        x.approxInterRate = c.approxInterRate;
        x.nmvVecCost = c.nmvVecCost;
        x.mvCostStack = c.nmvCostStack;
        x.errorperbit = errorperbit;
        motion::Mv bestL5;
        bestL5.as_int = best.as_int;
        motion::Mv mvpL5 = m5Of(mvpFull.x, mvpFull.y);
        motion::obmcFullPixelSearch(x, c.wsrcBuf, c.maskBuf, &mvpL5, sadperbit16, c.osdf, c.ovf, &l5Ref,
                                    &bestL5, c.fpelSearchRange, c.fpelSearchDiag, c.approxInterRate, refBuf,
                                    c.refYStride);
        *wsrcSeen = 1;
        *fpelSeen = c.fpelSearchRange;
        *sadSeen = sadperbit16;
        (void)wmaskSeen;
        best.x = bestL5.x;
        best.y = bestL5.y;
        limits = tmp;
    } else {
        best.x = (std::int16_t)(bestPredArg.x >> 3);
        best.y = (std::int16_t)(bestPredArg.y >> 3);
    }
    if (doFrac) {
        int dis = 0;
        std::uint32_t sse1 = 0;
        motion::ObmcSubpelTreeParams x{};
        x.wsrcBuf = c.wsrcBuf;
        x.maskBuf = c.maskBuf;
        x.mvLimits = motion::MvLimits{limits.col_min, limits.col_max, limits.row_min, limits.row_max};
        x.refBuf = refBuf;
        x.refStride = c.refYStride;
        x.bsize = c.bsize;
        x.approxInterRate = c.approxInterRate;
        motion::Mv bestL5 = m5Of(best.x, best.y);
        motion::Mv l5Ref = m5Of(refMv.x, refMv.y);
        motion::findBestObmcSubPixelTreeUp(x, &bestL5, &l5Ref, c.allowHighPrecisionMv, errorperbit, c.varParams, 0,
                                           2, const_cast<std::int32_t*>(c.nmvVecCost), c.nmvCostStack, &dis, &sse1,
                                           0, 2);
        best.x = bestL5.x;
        best.y = bestL5.y;
    } else {
        best.x = (std::int16_t)(best.x * 8);
        best.y = (std::int16_t)(best.y * 8);
    }
    cand.mv[0] = (std::int32_t)best.as_int;
    if (c.approxInterRate) {
        const std::uint32_t dx = (std::uint32_t)std::abs((int)best.x - (int)refMv.x);
        const std::uint32_t dy = (std::uint32_t)std::abs((int)best.y - (int)refMv.y);
        out.rateMv = (int)(1296u + 50u * (dx + dy));
    } else {
        // mvBitCost with MV_COST_WEIGHT: the landed twin drives the joint/comp
        // table (mv0=best, ref=refMv): own transcription of rd_cost.c:70-81.
        const std::int16_t dx = (std::int16_t)(best.x - refMv.x);
        const std::int16_t dy = (std::int16_t)(best.y - refMv.y);
        const std::int32_t jn = (dx == 0 ? (dy == 0 ? 0 : 2) : (dy == 0 ? 1 : 3));
        // The real mvBitCost clamps the difference to [-MV_UPP, MV_UPP]
        // (MV_UPP = 1 << 14 = 16384) before indexing the cost rows. The
        // oracle skipped that clamp, so the corrupted-MV fixture (MV 20000)
        // indexed far outside the table (ASan access-violation, 2026-12-25).
        const std::int32_t cy = dy < -16384 ? -16384 : (dy > 16384 ? 16384 : (std::int32_t)dy);
        const std::int32_t cx = dx < -16384 ? -16384 : (dx > 16384 ? 16384 : (std::int32_t)dx);
        const std::int32_t c0 = c.nmvCostStack[0][cy];
        const std::int32_t c1 = c.nmvCostStack[1][cx];
        const std::int32_t cost = c.nmvVecCost[jn] + c0 + c1;
        out.rateMv = (int)((cost * 108 + 64) >> 7);
    }

    Mv zero{};
    zero.as_int = 0;
    Mv bestPredMv[2] = {{{0}}, {{0}}};
    chooseBestAv1MvPred(c.refMvStack, c.refMvCount, c.shutFastRate, c.approxInterRate, c.nmvVecCost,
                        c.nmvCostStack, c.drlModeFacBits, (MvReferenceFrame)cand.refFrame[0],
                        (PredictionMode)cand.mode, best, zero, &cand.drlIndex, bestPredMv);
    cand.predMv[0] = (std::int32_t)bestPredMv[0].as_int;
    out.mv = cand.mv[0];
    out.predMv = cand.predMv[0];
    out.drlIndex = cand.drlIndex;
    out.ret = (!c.corruptedMvCheck || isValidMvDiff((std::int32_t)bestPredMv[0].as_int,
                                                    (std::int32_t)bestPredMv[1].as_int,
                                                    (std::int32_t)cand.mv[0], (std::int32_t)cand.mv[0], 0))
        ? 1
        : 0;
    return out;
}

}  // namespace

// ===========================================================================
// Tests
// ===========================================================================

TEST_CASE("interIntraSearch matches the reference transcription over the mode/wedge matrix") {
    // Encoder-init prerequisites: init_ii_masks (inter_prediction.c:2293) and
    // svt_av1_init_wedge_masks (:2217), the reference encoder-start tables.
    inter::initIiMasks();
    inter::initWedgeMasks();
    int seenWedge1 = 0, seenWedge0 = 0;
    for (int salt = 0; salt < 12; ++salt) {
        IiFx fx;
        const int wmSq = (salt < 4) ? 0 : (salt < 8 ? 1 : 2);
        iiBuildFx(fx, salt, 6 /*BLOCK_16X16*/, 16, 16, wmSq, 1);
        InterInjectedCandidate cand{};
        cand.mv[0] = 0;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.interintraMode = 2;
        cand.useWedgeInterintra = 0;
        cand.interintraWedgeIndex = 77;
        InterInjectedCandidate init = cand;
        IiPredRecord rec{};
        runIi(fx, cand, &rec);
        const IiOracleOut want = iiOracle(fx, init);
        const bool ok = cand.interintraMode == want.mode && (int)cand.useWedgeInterintra == want.useWedge &&
            (wmSq == 0 ? cand.interintraWedgeIndex == 77 : (int)cand.interintraWedgeIndex == want.wedgeIndex);
        INFO("salt=", salt, " wedgeMode=", wmSq, " got mode=", cand.interintraMode, " wedge=",
             (int)cand.useWedgeInterintra, " widx=", cand.interintraWedgeIndex, " want mode=", want.mode,
             " wedge=", want.useWedge, " widx=", want.wedgeIndex);
        CHECK(ok);
        CHECK(rec.calls == 1);
        CHECK(rec.seenInterpFilters == 0);
        CHECK(rec.seenIIUsed == 0);
        if (want.useWedge) ++seenWedge1; else ++seenWedge0;
    }
    // Both branches of the wedge-vs-nonwedge comparison must be exercised by
    // the fixture matrix (otherwise the mode-2 gate would be untested).
    CHECK(seenWedge1 > 0);
    CHECK(seenWedge0 > 0);
}

TEST_CASE("interIntraSearch SSE arm (use_rd_model=0) and NSQ wedge mode") {
    // use_rd_model=0 -> the sse8 arm; PART_H_MD selects wedgeModeNsq.
    inter::initIiMasks();
    inter::initWedgeMasks();
    IiFx fx;
    iiBuildFx(fx, 3, 4 /*BLOCK_8X16*/, 8, 16, 0, 0);
    fx.shape = PART_H_MD;
    fx.wedgeModeNsq = 1;
    InterInjectedCandidate cand{};
    cand.mv[0] = 0;
    cand.refFrame[0] = LAST_FRAME_MV;
    cand.mode = (std::int32_t)NEWMV_PM;
    cand.interintraMode = 2;
    cand.useWedgeInterintra = 0;
    cand.interintraWedgeIndex = 77;
    InterInjectedCandidate init = cand;
    IiPredRecord rec{};
    runIi(fx, cand, &rec);
    CHECK(rec.calls == 1);
    const IiOracleOut want = iiOracle(fx, init);
    CHECK(cand.interintraMode == want.mode);
    CHECK((int)cand.useWedgeInterintra == want.useWedge);
    CHECK((int)cand.interintraWedgeIndex == want.wedgeIndex);
    CHECK(rec.calls == 1);
}

TEST_CASE("interIntraSearch wedge-mode-1 always gate and the rmode fold") {
    // Encoder-init prerequisites (see the first II test).
    inter::initIiMasks();
    inter::initWedgeMasks();

    // (A) wedge_mode_sq=1 with the inter source exact (src == tmp == intra):
    // the non-wedge winner is exact (RD == rate-only, rmode zeroed) while the
    // wedge RD adds the best wedge cost (0 at index 4), so rdB >= rd; the
    // reference STILL sets use_wedge_interintra=1 solely because
    // ii_wedge_mode == 1 (mode_decision.c:506).
    {
        IiFx fx;
        iiBuildFx(fx, 0, 6 /*BLOCK_16X16*/, 16, 16, 1, 1);
        for (int j = 0; j < 4; ++j) fx.modeFac[2][j] = 0;  // 16x16 group rmode 0
        for (int r = 0; r < 16; ++r) {
            for (int c = 0; c < 16; ++c) {
                const std::uint8_t Tv = iiInterPattern(0, r, c, 0, 0);
                fx.srcBufStorage[r * fx.srcStride + c] = Tv;
                for (int j = 0; j < 4; ++j) fx.intra[j][r * 16 + c] = Tv;
            }
        }
        InterInjectedCandidate cand{};
        cand.mv[0] = 0;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.interintraMode = 2;
        cand.useWedgeInterintra = 0;
        cand.interintraWedgeIndex = 77;
        InterInjectedCandidate init = cand;
        IiPredRecord rec{};
        runIi(fx, cand, &rec);
        const IiOracleOut want = iiOracle(fx, init);
        INFO("A: got mode=", cand.interintraMode, " wedge=", (int)cand.useWedgeInterintra,
             " widx=", cand.interintraWedgeIndex, " want mode=", want.mode, " wedge=", want.useWedge,
             " rd=", want.rd, " rdB=", want.rdB);
        CHECK(want.useWedge == 1);
        CHECK(want.rdB >= want.rd);  // the mode-1 arm is the only reason to inject wedge
        CHECK((int)cand.useWedgeInterintra == 1);
        CHECK(cand.interintraMode == want.mode);
        CHECK((int)cand.interintraWedgeIndex == want.wedgeIndex);
    }

    // (B) rmode discriminator: raw RD argmin vs rmode-added RD argmin differ,
    // and the driver must match the rmode oracle. Construction: src == tmp ==
    // intra[1..3] (so modes 1..3 are exact, raw RD 0), while intra[0] is nudged
    // by +8 at the single pixel (0,0) with T=5: the DC 1/8 blend rounds to T+1
    // there, so mode 0 raw RD = 1 SSE * 128 * 256 = 32768. With a
    // real-table-shaped rmode row (200/400/600/800): mode 0 adds
    // 200*lambda>>9 = 39062 and mode 1 adds 400*lambda>>9 = 78125, so the raw
    // argmin is mode 1 but the rmode argmin is mode 0.
    {
        IiFx fx;
        iiBuildFx(fx, 0, 6, 16, 16, 0, 1);
        fx.modeFac[2][0] = 200;
        fx.modeFac[2][1] = 400;
        fx.modeFac[2][2] = 600;
        fx.modeFac[2][3] = 800;
        for (int r = 0; r < 16; ++r) {
            for (int c = 0; c < 16; ++c) {
                const std::uint8_t Tv = iiInterPattern(0, r, c, 0, 0);
                fx.srcBufStorage[r * fx.srcStride + c] = Tv;
                for (int j = 0; j < 4; ++j) fx.intra[j][r * 16 + c] = Tv;
            }
        }
        fx.intra[0][0] = (std::uint8_t)((iiInterPattern(0, 0, 0, 0, 0) + 8) & 255);
        std::int64_t rdRaw[4], rdWith[4];
        iiModeRds(fx, fx.srcBufStorage, rdRaw, rdWith);
        int rawWin = 0, rmodeWin = 0;
        for (int j = 1; j < 4; ++j) {
            if (rdRaw[j] < rdRaw[rawWin]) rawWin = j;
            if (rdWith[j] < rdWith[rmodeWin]) rmodeWin = j;
        }
        InterInjectedCandidate cand{};
        cand.mv[0] = 0;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.interintraMode = 2;
        cand.useWedgeInterintra = 0;
        cand.interintraWedgeIndex = 77;
        InterInjectedCandidate init = cand;
        IiPredRecord rec{};
        runIi(fx, cand, &rec);
        const IiOracleOut want = iiOracle(fx, init);
        INFO("B: rawWin=", rawWin, " rmodeWin=", rmodeWin, " got mode=", cand.interintraMode, " rdRaw0=",
             (long long)rdRaw[0], " rdWith0=", (long long)rdWith[0], " rdWith1=", (long long)rdWith[1]);
        CHECK(rawWin == 1);
        CHECK(rmodeWin == 0);
        CHECK(cand.interintraMode == rmodeWin);
        CHECK(cand.interintraMode == want.mode);
        CHECK(cand.interintraMode != rawWin);  // the rmode fold is what decides
    }
}
TEST_CASE("wmMotionRefinement matches the loop transcription and pins the dedup list") {
    WmFx fx;
    wmBuildFx(fx);
    // Case 1: refineDiag=1, allowHp=1 (1/8-pel neighbors), full cost arm.
    {
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(4, -4).as_int;
        cand.predMv[0] = 0;
        cand.drlIndex = 0;
        cand.numProjRef = 0;
        cand.wmParamsL0.wmtype = AFFINE_TT;
        InterInjectedCandidate init = cand;
        WmTrace driverTrace;
        gWmTrace = WmTrace{};
        const std::uint8_t ret = wmMotionRefinement(fx.ctx, &cand);
        driverTrace = gWmTrace;
        const WmOracleOut want = wmOracle(fx.ctx, init, nullptr);
        INFO("ret=", (int)ret, " want ret=", (int)want.ret, " mv=", cand.mv[0], " want mv=", want.mv);
        CHECK((int)ret == (int)want.ret);
        CHECK(cand.mv[0] == want.mv);
        CHECK(cand.predMv[0] == want.predMv);
        CHECK((int)cand.drlIndex == want.drlIndex);
        CHECK(cand.numProjRef == want.numProjRef);
        CHECK(cand.wmParamsL0.wmmat[0] == want.wmmat0);
        CHECK(cand.wmParamsL0.wmmat[1] == want.wmmat1);
        CHECK(driverTrace.nPred == want.nPred);
        CHECK(driverTrace.nWarp == want.nWarp);
        // The dedup list is pinned by the exact evaluated-position sequence.
        bool same = driverTrace.nPred == want.nPred && driverTrace.nWarp == want.nWarp;
        for (int i = 0; i < driverTrace.nPred && same; ++i)
            if (driverTrace.predSeen[i].as_int != want.predSeen[i].as_int) same = false;
        for (int i = 0; i < driverTrace.nWarp && same; ++i)
            if (driverTrace.warpSeen[i].as_int != want.warpSeen[i].as_int) same = false;
        CHECK(same);
        // The fixture cost surface 5*dx+3*dy has its zero on the 5x+3y=0 line;
        // the walk lands on (3,-5) (5*3+3*(-5) = 0) with the rate fold picking it.
        CHECK(want.mv == (std::int32_t)mvOf(3, -5).as_int);
        CHECK(want.nWarp >= 10);  // multi-iteration dedup is live (14 warp probes)
    }
    // Case 2: refineDiag=0 (5-point), allowHp=0 (1/4-pel steps of 2), light cost.
    {
        WmRefineCtx c = fx.ctx;
        c.allowHighPrecisionMv = 0;
        c.refineDiag = 0;
        c.refineIterations = 8;
        c.approxInterRate = 1;
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(4, -4).as_int;
        cand.predMv[0] = 0;
        cand.drlIndex = 0;
        cand.numProjRef = 0;
        cand.wmParamsL0.wmtype = AFFINE_TT;
        InterInjectedCandidate init = cand;
        WmTrace driverTrace;
        gWmTrace = WmTrace{};
        const std::uint8_t ret = wmMotionRefinement(c, &cand);
        driverTrace = gWmTrace;
        const WmOracleOut want = wmOracle(c, init, nullptr);
        CHECK((int)ret == (int)want.ret);
        CHECK(cand.mv[0] == want.mv);
        CHECK(cand.predMv[0] == want.predMv);
        CHECK((int)cand.drlIndex == want.drlIndex);
        bool same = driverTrace.nPred == want.nPred && driverTrace.nWarp == want.nWarp;
        for (int i = 0; i < driverTrace.nPred && same; ++i)
            if (driverTrace.predSeen[i].as_int != want.predSeen[i].as_int) same = false;
        for (int i = 0; i < driverTrace.nWarp && same; ++i)
            if (driverTrace.warpSeen[i].as_int != want.warpSeen[i].as_int) same = false;
        CHECK(same);
    }
    // Case 3: the corrupted-MV gate: a start MV 20000 away from the stack MVP
    // fails is_valid_mv_diff (> 1<<14) -> returns 0.
    {
        WmRefineCtx c = fx.ctx;
        c.refineIterations = 1;
        c.refineDiag = 0;
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(20000, 0).as_int;
        cand.predMv[0] = 0;
        cand.drlIndex = 0;
        cand.numProjRef = 0;
        cand.wmParamsL0.wmtype = AFFINE_TT;
        InterInjectedCandidate init = cand;
        WmTrace driverTrace;
        gWmTrace = WmTrace{};
        const std::uint8_t ret = wmMotionRefinement(c, &cand);
        driverTrace = gWmTrace;
        const WmOracleOut want = wmOracle(c, init, nullptr);
        CHECK((int)ret == 0);
        CHECK((int)want.ret == 0);
        CHECK(cand.mv[0] == want.mv);
        CHECK(cand.predMv[0] == want.predMv);
        CHECK((int)cand.drlIndex == want.drlIndex);

        // corrupted_mv_check=0 bypasses the gate -> returns 1.
        WmRefineCtx c2 = c;
        c2.corruptedMvCheck = 0;
        InterInjectedCandidate cand2 = init;
        gWmTrace = WmTrace{};
        CHECK((int)wmMotionRefinement(c2, &cand2) == 1);
    }
}

TEST_CASE("wmParamsBridge solves the pure-translation model and passes the early-return gates") {
    motion::amvp::WmSampleInfo slots[TOTAL_REFS_PER_FRAME_MV];
    std::memset(slots, 0, sizeof(slots));
    motion::amvp::MacroBlockD xd;
    std::memset(&xd, 0, sizeof(xd));
    xd.mi_row = 0;
    xd.mi_col = 0;
    WmParamsMd wm{};
    wm.wmtype = AFFINE_TT;
    for (int i = 0; i < 6; ++i) wm.wmmat[i] = 0;
    std::int32_t numProj = -1;

    // Gate: zero samples -> apply_wm false, num_samples 0, wm untouched.
    CHECK((int)wmParamsBridge(slots, &xd, mvOf(2, 3), 3 /*BLOCK_8X8*/, 8, 8, LAST_FRAME_MV, &wm, &numProj, 3,
                              100, true) == 0);
    CHECK(numProj == 0);
    CHECK(wm.wmmat[2] == 0);

    // Valid pure-translation samples: pts2 = pts1 + mv. Block 8x8 at mi (0,0):
    // center (24,24). Expected: wmmat[2..5] = {65536,0,0,65536},
    // wmmat[0] = mv.x<<13 = 16384, wmmat[1] = mv.y<<13 = 24576.
    slots[LAST_FRAME_MV].num = 4;
    const std::int32_t pts1[8] = {24, 24, 28, 24, 24, 28, 28, 28};
    const std::int32_t mvx = 2, mvy = 3;
    for (int i = 0; i < 8; i += 2) {
        slots[LAST_FRAME_MV].pts[i] = pts1[i];
        slots[LAST_FRAME_MV].pts[i + 1] = pts1[i + 1];
        slots[LAST_FRAME_MV].pts_inref[i] = pts1[i] + mvx;
        slots[LAST_FRAME_MV].pts_inref[i + 1] = pts1[i + 1] + mvy;
    }
    wm.wmtype = AFFINE_TT;
    for (int i = 0; i < 6; ++i) wm.wmmat[i] = 0;
    numProj = -1;
    const int ok = (int)wmParamsBridge(slots, &xd, mvOf(2, 3), 3, 8, 8, LAST_FRAME_MV, &wm, &numProj, 3, 100,
                                       true);
    CHECK(ok == 1);
    CHECK(numProj == 4);
    CHECK(wm.wmtype == AFFINE_TT);
    CHECK(wm.wmmat[0] == 2 * 8192);
    CHECK(wm.wmmat[1] == 3 * 8192);
    CHECK(wm.wmmat[2] == 65536);
    CHECK(wm.wmmat[3] == 0);
    CHECK(wm.wmmat[4] == 0);
    CHECK(wm.wmmat[5] == 65536);

    // The band gate: with shut_approx false and bands 3/100, a zero-shear
    // model passes both gates (alpha..delta are 0: lower-band check
    // 0 < 3 && 0 < 3 -> apply_wm 0!). So the same samples with shut_approx
    // false must be rejected by the lower band gate.
    WmParamsMd wm2{};
    wm2.wmtype = AFFINE_TT;
    numProj = -1;
    CHECK((int)wmParamsBridge(slots, &xd, mvOf(2, 3), 3, 8, 8, LAST_FRAME_MV, &wm2, &numProj, 3, 100, false) ==
          0);
    CHECK(numProj == 4);
}

TEST_CASE("obmcMotionRefinement + single_motion_search match the OBMC-arm transcription") {
    for (int refineLevel : {0, 2, 4}) {
        ObmcFx fx;
        obmcBuildFx(fx);
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(24, 16).as_int;
        cand.predMv[0] = 0;
        cand.drlIndex = 0;
        InterInjectedCandidate init = cand;
        int wsrcSeen, wmaskSeen, fpelSeen, sadSeen;
        const MotionOracleOut want =
            obmcOracle(fx.ctx, init, refineLevel, &wsrcSeen, &wmaskSeen, &fpelSeen, &sadSeen);
        ObmcRefineCtx c = fx.ctx;
        const std::uint8_t ret = obmcMotionRefinement(c, &cand, refineLevel);
        INFO("refineLevel=", refineLevel, " ret=", (int)ret, " want=", (int)want.ret, " mv=", cand.mv[0],
             " want mv=", want.mv);
        CHECK((int)ret == (int)want.ret);
        CHECK(cand.mv[0] == want.mv);
        CHECK(cand.predMv[0] == want.predMv);
        CHECK((int)cand.drlIndex == want.drlIndex);
    }
    // Size gate: 8x8 current block with max_blk_size_to_refine=4 -> return 1
    // without touching best_mv / pred_mv; with max_blk_size_to_refine=8 the
    // reference's strict `>` admits the 8x8 block and the refinement runs.
    {
        ObmcFx fx;
        obmcBuildFx(fx);
        ObmcRefineCtx c = fx.ctx;
        c.maxBlkSizeToRefine = 4;
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(24, 16).as_int;
        cand.predMv[0] = 0;
        CHECK((int)obmcMotionRefinement(c, &cand, 0) == 1);
        CHECK(cand.mv[0] == (std::int32_t)mvOf(24, 16).as_int);
    }
    {
        ObmcFx fx;
        obmcBuildFx(fx);
        ObmcRefineCtx c = fx.ctx;
        c.maxBlkSizeToRefine = 8;
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(24, 16).as_int;
        cand.predMv[0] = 0;
        InterInjectedCandidate init = cand;
        int a, b, d, e;
        const MotionOracleOut want = obmcOracle(fx.ctx, init, 0, &a, &b, &d, &e);
        CHECK((int)obmcMotionRefinement(c, &cand, 0) == (int)want.ret);
        CHECK(cand.mv[0] == want.mv);
        CHECK(cand.mv[0] != init.mv[0]);  // the search ran (strict > gate)
        CHECK(cand.predMv[0] == want.predMv);
    }
    // Direct single_motion_search (mode_decision.c:2107-2218): best MV and the
    // rate_mv output (the OBMC driver discards rate_mv, so the direct call pins
    // the MV-rate fold).
    {
        ObmcFx fx;
        obmcBuildFx(fx);
        ObmcRefineCtx c = fx.ctx;
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(24, 16).as_int;
        cand.predMv[0] = 0;
        InterInjectedCandidate init = cand;
        int a, b, d, e;
        const MotionOracleOut want = obmcOracle(fx.ctx, init, 0, &a, &b, &d, &e);
        SingleMotionSearchCtx sc{};
        sc.nmvVecCost = c.nmvVecCost;
        sc.mvCostStack = c.nmvCostStack;
        sc.fullLambdaMd8 = c.fullLambdaMd8;
        sc.approxInterRate = c.approxInterRate;
        sc.sadPerBit = c.sadPerBit;
        sc.miRows = c.miRows;
        sc.miCols = c.miCols;
        sc.xd = c.xd;
        sc.bsize = c.bsize;
        sc.bwidth = c.bwidth;
        sc.bheight = c.bheight;
        sc.allowHighPrecisionMv = c.allowHighPrecisionMv;
        sc.srcBuf = nullptr;
        sc.srcStride = 0;
        sc.refBuf = c.refYBuf + (std::size_t)(4 * 1) * c.refYStride + 4 * 1;
        sc.refStride = c.refYStride;
        sc.wsrcBuf = c.wsrcBuf;
        sc.maskBuf = c.maskBuf;
        sc.fpelSearchRange = c.fpelSearchRange;
        sc.fpelSearchDiag = c.fpelSearchDiag;
        sc.osdf = c.osdf;
        sc.ovf = c.ovf;
        sc.varParams = c.varParams;
        Mv bestPred = mvOf(24, 16);
        Mv best{};
        Mv refMv = mvOf(0, 0);
        int rateMv = -1;
        singleMotionSearch(sc, &cand, bestPred, &best, &refMv, &rateMv, 0);
        CHECK((std::int32_t)best.as_int == want.mv);
        CHECK(rateMv == want.rateMv);
        CHECK(cand.mv[0] == init.mv[0]);  // single_motion_search does not write cand
    }

    // Weighted-pred not ready path: calcTargetWeightedPred runs and sets the
    // ready flag; the driver result still matches the transcription (which
    // uses the same wsrc/mask buffers).
    {
        ObmcFx fx;
        obmcBuildFx(fx);
        fx.ready = 0;
        ObmcRefineCtx c = fx.ctx;
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(24, 16).as_int;
        cand.predMv[0] = 0;
        InterInjectedCandidate init = cand;
        int a, b, d, e;
        const MotionOracleOut want = obmcOracle(fx.ctx, init, 0, &a, &b, &d, &e);
        const std::uint8_t ret = obmcMotionRefinement(c, &cand, 0);
        CHECK(fx.ready == 1);  // the driver ran the OBMC weighted-pred setup
        CHECK((int)ret == (int)want.ret);
        CHECK(cand.mv[0] == want.mv);
    }
    // Corrupted-MV gate on the OBMC arm: MV 20000 away from the stack MVP.
    {
        ObmcFx fx;
        obmcBuildFx(fx);
        ObmcRefineCtx c = fx.ctx;
        c.maxBlkSizeToRefine = 64;
        InterInjectedCandidate cand{};
        cand.mode = (std::int32_t)NEWMV_PM;
        cand.refFrame[0] = LAST_FRAME_MV;
        cand.mv[0] = (std::int32_t)mvOf(20000, 0).as_int;
        cand.predMv[0] = 0;
        InterInjectedCandidate init = cand;
        int a, b, d, e;
        const MotionOracleOut want = obmcOracle(fx.ctx, init, 2, &a, &b, &d, &e);
        // Level 2 = frac only: best_mv starts at best_pred>>3 = 2500; diff
        // 2500*8? No: refine_level 2 skips full-pel and runs the frac tree on
        // the >>3 fullpel start; the resulting MV stays far from MVP.
        const std::uint8_t ret = obmcMotionRefinement(c, &cand, 2);
        CHECK((int)ret == (int)want.ret);
        CHECK(cand.mv[0] == want.mv);
    }
}

// ===========================================================================
// P2-8: the real InjNs driver/callback set through inj_non_simple_modes
// ===========================================================================
TEST_CASE("injNonSimpleModes invokes the real InjNs driver set (II / WARP / OBMC)") {
    inter::initIiMasks();
    // Fixture: 16x16 NEWMV unipred LAST candidate; II (no wedge split),
    // WARP (wm refinement disabled -> the :956 warped_motion_parameters
    // bridge) and OBMC (size-gated driver returning 1) all enabled.
    RefPruningCtrls pruning{};
    RefFilteringRes filtering{};
    std::memset(&filtering, 0, sizeof(filtering));

    InjNsCtrls ctrls{};
    ctrls.bsize = BLOCK_16X16;
    ctrls.shape = PART_N_MD;
    ctrls.iiEnabled = 1;
    ctrls.interIntraCfg = 1;
    ctrls.wedgeModeSq = 0;
    ctrls.wedgeModeNsq = 0;
    ctrls.wmUseForMvp = 0;
    ctrls.wmRefineLevel = 0;
    ctrls.wmRefineIters = 0;
    ctrls.obmcEnabled = 1;
    ctrls.obmcMaxBlkSize = 64;
    ctrls.obmcTransFaceOff = 0;
    ctrls.obmcRefineLevel = 0;
    ctrls.isMotionModeSwitchable = true;
    ctrls.forceIntegerMv = 1;
    ctrls.gmTypeRf0 = IDENTITY_TT;
    ctrls.overlappableNeighbors = 2;
    ctrls.allowWarpedMotion = true;
    ctrls.wmEnabled = 1;

    auto makeSimple = [&]() {
        InterInjectedCandidate c{};
        c.mode = (std::int32_t)NEWMV_PM;
        c.motionMode = 0;
        c.refFrame[0] = LAST_FRAME_MV;
        c.refFrame[1] = NONE_FRAME_MV;
        c.mv[0] = (std::int32_t)mvOf(2, 3).as_int;
        c.predMv[0] = 0;
        c.interintraMode = 2;
        c.useWedgeInterintra = 0;
        c.interintraWedgeIndex = 77;
        c.wmParamsL0.wmtype = AFFINE_TT;
        return c;
    };

    // Real driver contexts.
    IiFx iiFx;
    iiBuildFx(iiFx, 0, 6 /*BLOCK_16X16*/, 16, 16, 0, 1);
    IiPredRecord iiRec{};
    InterIntraSearchCtx iiCtx{};
    iiCtx.bsize = iiFx.bsize;
    iiCtx.bwidth = 16;
    iiCtx.bheight = 16;
    iiCtx.shape = PART_N_MD;
    iiCtx.srcBuf = iiFx.srcBufStorage.data();
    iiCtx.srcStride = iiFx.srcStride;
    iiCtx.intrapredBuf = iiFx.intraPtrs.data();
    iiCtx.interIntraModeFacBits = (const std::int32_t(*)[4])iiFx.modeFac;
    iiCtx.wedgeIdxFacBits = iiFx.wedgeCost;
    iiCtx.useRdModel = 1;
    iiCtx.wedgeModeSq = 0;
    iiCtx.wedgeModeNsq = 0;
    iiCtx.hbdMd = 0;
    iiCtx.fullLambdaMd[0] = 100000;
    iiCtx.fullLambdaMd[1] = 100000;
    iiCtx.quantizer = 80;
    iiCtx.predict = &iiPredictStub;
    iiCtx.predictCtxt = &iiRec;

    // 16x16 pure-translation sample slot at mi (0,0): center (56,56).
    motion::amvp::WmSampleInfo slots[TOTAL_REFS_PER_FRAME_MV];
    std::memset(slots, 0, sizeof(slots));
    slots[LAST_FRAME_MV].num = 4;
    const std::int32_t pts1[8] = {56, 56, 60, 56, 56, 60, 60, 60};
    for (int i = 0; i < 8; i += 2) {
        slots[LAST_FRAME_MV].pts[i] = pts1[i];
        slots[LAST_FRAME_MV].pts[i + 1] = pts1[i + 1];
        slots[LAST_FRAME_MV].pts_inref[i] = pts1[i] + 2;
        slots[LAST_FRAME_MV].pts_inref[i + 1] = pts1[i + 1] + 3;
    }
    motion::amvp::MacroBlockD wmXd;
    std::memset(&wmXd, 0, sizeof(wmXd));

    // OBMC driver: 16x16 size-gated (max_blk=4) so the dispatch returns 1
    // without needing a full prediction fixture; the adapter call itself is
    // what the candidate injection proves.
    ObmcRefineCtx obmcCtx{};
    obmcCtx.bsize = 6;
    obmcCtx.bwidth = 16;
    obmcCtx.bheight = 16;
    obmcCtx.maxBlkSizeToRefine = 4;

    InjNsDriverCtxt dctx{};
    dctx.ii = &iiCtx;
    dctx.obmc = &obmcCtx;
    dctx.wmSampleInfo = slots;
    dctx.wmXd = &wmXd;
    dctx.wmBsize = 6;
    dctx.wmBwidth = 16;
    dctx.wmBheight = 16;
    dctx.wmLowerBandTh = 0;  // the identity affine has zero shear; lower=0 lets it through
    dctx.wmUpperBandTh = 100;

    // The II mode the fixture selects for the simple candidate (the driver
    // must land exactly the transcription winner in the injected copy).
    const InterInjectedCandidate simple0 = makeSimple();
    const IiOracleOut wantI = iiOracle(iiFx, simple0);

    // Bound-driver run.
    {
        InterInjectedCandidate cands[8] = {};
        cands[0] = simple0;
        InjNsWalls walls{};
        walls.drivers = makeInjNsDrivers(&dctx);
        std::uint32_t cnt = 1;
        injNonSimpleModes(cands, &cnt, 8, true, true, true, ctrls, pruning, filtering, walls);
        CHECK(cnt == 4);  // base + II + WARP + OBMC
        // II: the real driver ran (predict saw interpFilters=0/isInterintraUsed=0)
        // and its interintra_mode write propagated.
        CHECK(iiRec.calls == 1);
        CHECK(iiRec.seenInterpFilters == 0);
        CHECK(iiRec.seenIIUsed == 0);
        CHECK(walls.iiSearchCalled == true);
        CHECK(cands[1].isInterintraUsed == 1);
        CHECK(cands[1].refFrame[1] == INTRA_FRAME_MV);
        CHECK(cands[1].interintraMode == wantI.mode);  // the transcription winner
        CHECK(wantI.useWedge == 0);
        CHECK(cands[1].useWedgeInterintra == 0);
        // WARP: the :956 real bridge solved the translation model and the
        // candidate carries AFFINE + the wmmat prefix + num_proj_ref.
        CHECK(cands[2].motionMode == 2);  // WARPED_CAUSAL
        CHECK(walls.wmParamsValid == 1);
        CHECK(cands[2].wmParamsL0.wmtype == AFFINE_TT);
        CHECK(cands[2].wmParamsL0.wmmat[0] == 2 * 8192);
        CHECK(cands[2].wmParamsL0.wmmat[1] == 3 * 8192);
        CHECK(cands[2].wmParamsL0.wmmat[2] == 65536);
        CHECK(cands[2].wmParamsL0.wmmat[5] == 65536);
        CHECK(cands[2].numProjRef == 4);
        // OBMC: the real OBMC driver ran and returned 1 (size gate).
        CHECK(cands[3].motionMode == 1);  // OBMC_CAUSAL
        CHECK(walls.obmcRefineValid == 1);
    }

    // Legacy fallback: no drivers bound -> the recorded flags decide. With
    // flags left zero the walls report invalid, so WARP/OBMC are rejected; II
    // still fires (the flag records the call) and the candidate holds its
    // input interintra_mode.
    {
        InterInjectedCandidate cands[8] = {};
        cands[0] = makeSimple();
        InjNsWalls walls{};
        std::uint32_t cnt = 1;
        injNonSimpleModes(cands, &cnt, 8, true, true, true, ctrls, pruning, filtering, walls);
        CHECK(cnt == 2);  // base + II only
        CHECK(walls.iiSearchCalled == true);
        CHECK(walls.wmRefineValid == 0);
        CHECK(walls.wmParamsValid == 0);
        CHECK(walls.obmcRefineValid == 0);
    }
}
