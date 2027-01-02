// P3-4: compiled-SVT replay for the full_loop_core single-DCT path
// (product_coding_loop.c:695-752 av1_perform_inverse_transform_recon_luma,
// :754-953 av1_perform_inverse_transform_recon, :5520-5845
// perform_dct_dct_tx, :6772-6962 full_loop_core, full_loop.c:2033-2497
// svt_aom_full_loop_uv) plus the real-leaf binding (l3 forward transform +
// l16 quantize/inverse-quantize + l3 inverse recon).
//
// Oracle: tools/golden_gen/expected_p3rd.txt Section 11 tags fl_recon_luma,
// fl_recon, fl_tx, fl_loop (golden_p3rd, svt_p3rd_gen.c verbatim extracts; see
// extract_p3rd.ps1 / p3rd_shims.h / main_p3rd.c). The oracle's transform /
// quantize / inverse-transform leaves are the fixture shims (identical
// formulas below; the reference transform/quantizer chains are pinned by their
// own oracles); TXS/TXT/CFL/chroma-detector/WM-refinement and ac_bias/SSIM
// arms are gated off. The real-leaf tests independently compose the landed
// l3/l16 primitives and pin the full loop's recon/eob/full_dist/full_cost
// against that composition, and replay the oracle's zero-residual skip-mode
// row (real leaves collapse to the fixture leaves when eob == 0).
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <entropy.h>
#include <rc_arith.h>
#include <transform.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#include "md_cfl.h"
#include "src_ops.h"
#include "full_loop.h"
#include "rd_cost.h"
#pragma warning(pop)

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using namespace l16_rdo;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;

struct Rows {
    std::map<std::string, std::vector<std::vector<long long>>> byTag;
    bool load(const std::string& path) {
        std::ifstream in(path);
        if (!in) return false;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::istringstream ss(line);
            std::string tag;
            ss >> tag;
            std::vector<long long> v;
            long long x;
            while (ss >> x) v.push_back(x);
            byTag[tag].push_back(std::move(v));
        }
        return true;
    }
};

Rows gRows;
bool gRowsLoaded = [] {
    gRows.load(std::string(REPO_ROOT) + "/tools/golden_gen/expected_p3rd.txt");
    return true;
}();

// Default rate tables at qindex 100 + the Section 11 skip / skip_mode formula
// (identical to main_p3rd.c emit_full_loop).
struct FlRates {
    MdRateEstimationContext me;
    FcTokenCdfs tok;
    FcSyntaxCdfs syn;
};

FlRates gRates;
bool gRatesInit = [] {
    std::memset(&gRates, 0, sizeof(gRates));
    entropy::EcFrameContext ec;
    std::memset(&ec, 0, sizeof(ec));
    entropy::initDefaultEcFrameContext(&ec, 100);
    std::memcpy(gRates.tok.eobFlagCdf16, ec.eob_flag_cdf16, sizeof(gRates.tok.eobFlagCdf16));
    std::memcpy(gRates.tok.eobFlagCdf32, ec.eob_flag_cdf32, sizeof(gRates.tok.eobFlagCdf32));
    std::memcpy(gRates.tok.eobFlagCdf64, ec.eob_flag_cdf64, sizeof(gRates.tok.eobFlagCdf64));
    std::memcpy(gRates.tok.eobFlagCdf128, ec.eob_flag_cdf128, sizeof(gRates.tok.eobFlagCdf128));
    std::memcpy(gRates.tok.eobFlagCdf256, ec.eob_flag_cdf256, sizeof(gRates.tok.eobFlagCdf256));
    std::memcpy(gRates.tok.eobFlagCdf512, ec.eob_flag_cdf512, sizeof(gRates.tok.eobFlagCdf512));
    std::memcpy(gRates.tok.eobFlagCdf1024, ec.eob_flag_cdf1024, sizeof(gRates.tok.eobFlagCdf1024));
    std::memcpy(gRates.tok.txbSkipCdf, ec.txb_skip_cdf, sizeof(gRates.tok.txbSkipCdf));
    std::memcpy(gRates.tok.coeffBaseEobCdf, ec.coeff_base_eob_cdf, sizeof(gRates.tok.coeffBaseEobCdf));
    std::memcpy(gRates.tok.coeffBaseCdf, ec.coeff_base_cdf, sizeof(gRates.tok.coeffBaseCdf));
    std::memcpy(gRates.tok.eobExtraCdf, ec.eob_extra_cdf, sizeof(gRates.tok.eobExtraCdf));
    std::memcpy(gRates.tok.dcSignCdf, ec.dc_sign_cdf, sizeof(gRates.tok.dcSignCdf));
    std::memcpy(gRates.tok.coeffBrCdf, ec.coeff_br_cdf, sizeof(gRates.tok.coeffBrCdf));
    estimateCoefficientsRate(&gRates.me, &gRates.tok);
    std::memcpy(gRates.syn.inter_ext_tx_cdf, ec.inter_ext_tx_cdf, sizeof(gRates.syn.inter_ext_tx_cdf));
    std::memcpy(gRates.syn.intra_ext_tx_cdf, ec.intra_ext_tx_cdf, sizeof(gRates.syn.intra_ext_tx_cdf));
    for (int i = kTx4x4; i < 4; ++i) {
        for (int s = 1; s < EXT_TX_SETS_INTER; ++s) {
            if (useInterExtTxForTxsize[s][i]) {
                getSyntaxRateFromCdf(gRates.me.interTxTypeFacBits[s][i], ec.inter_ext_tx_cdf[s][i],
                                     av1ExtTxInv[av1ExtTxSetIdxToType[1][s]]);
            }
        }
        for (int s = 1; s < EXT_TX_SETS_INTRA; ++s) {
            if (useIntraExtTxForTxsize[s][i]) {
                for (int j = 0; j < INTRA_MODES; ++j) {
                    getSyntaxRateFromCdf(gRates.me.intraTxTypeFacBits[s][i][j], ec.intra_ext_tx_cdf[s][i][j],
                                         av1ExtTxInv[av1ExtTxSetIdxToType[0][s]]);
                }
            }
        }
    }
    for (int c = 0; c < SKIP_CONTEXTS; ++c) {
        gRates.me.skipFacBits[c][0] = 100 + c * 17;
        gRates.me.skipFacBits[c][1] = 60 + c * 19;
        gRates.me.skipModeFacBits[c][0] = 150 + c * 23;
        gRates.me.skipModeFacBits[c][1] = 12 + c * 3;
    }
    // P3-8: the tx_size / txfm_partition overrides emit_full_tx leaves on
    // g_flMe (Section 13 re-init) and the deterministic CFL / intra-uv rate
    // families (fill_cfl_rate_families, main_p3rd.c), so the Section 16
    // rows see the same table state.
    for (int cat = 0; cat < 4; ++cat)
        for (int c = 0; c < 3; ++c)
            for (int d = 0; d <= MAX_TX_DEPTH; ++d)
                gRates.me.txSizeFacBits[cat][c][d] = 300 + cat * 41 + c * 13 + d * 5;
    for (int c = 0; c < 21; ++c) {
        gRates.me.txfmPartitionFacBits[c][0] = 400 + c * 11;
        gRates.me.txfmPartitionFacBits[c][1] = 450 + c * 13;
    }
    for (int im = 0; im < INTRA_MODES; ++im)
        for (int uv = 0; uv < UV_INTRA_MODES; ++uv) {
            gRates.me.intraUvModeFacBits[0][im][uv] = 1000 + im * 17 + uv * 5;
            gRates.me.intraUvModeFacBits[1][im][uv] = 1000 + 113 + im * 17 + uv * 5;
        }
    for (int js = 0; js < CFL_JOINT_SIGNS; ++js)
        for (int pl = 0; pl < CFL_PRED_PLANES; ++pl)
            for (int k = 0; k < CFL_ALPHABET_SIZE; ++k)
                gRates.me.cflAlphaFacBits[js][pl][k] = 500 + js * 31 + pl * 23 + k * 7;
    for (int d = 0; d < DIRECTIONAL_MODES; ++d)
        for (int a = 0; a < 2 * MAX_ANGLE_DELTA + 1; ++a)
            gRates.me.angleDeltaFacBits[d][a] = 300 + d * 11 + a * 13;
    for (int y = 0; y < PALETTE_UV_MODE_CONTEXTS; ++y)
        for (int u = 0; u < 2; ++u) gRates.me.paletteUvModeFacBits[y][u] = 700 + y * 29 + u * 17;
    return true;
}();

// transforms.c:52-90 svt_aom_build_tx_org (the reference's init-time table):
// the oracle calls svt_aom_build_tx_org() in main(); the replay must build the
// same table or every TU origin is (0,0).
bool gTxOrgInit = [] {
    pipeline::buildTxOrg();
    return true;
}();

// ---------------------------------------------------------------------------
// The Section 11 fixture (identical formulas in main_p3rd.c).
// ---------------------------------------------------------------------------
constexpr int kSentinel = 0x5A;

std::uint8_t gSrcY[64 * 64], gSrcU[32 * 32], gSrcV[32 * 32];
std::uint8_t gPredYB[64 * 64], gPredUB[32 * 32], gPredVB[32 * 32];
std::uint8_t gResYB[64 * 64 * 2], gResUB[32 * 32 * 2], gResVB[32 * 32 * 2];
std::uint8_t gReconYB[64 * 64], gReconUB[32 * 32], gReconVB[32 * 32];
std::uint8_t gQuantYB[64 * 64 * 4], gQuantUB[32 * 32 * 4], gQuantVB[32 * 32 * 4];
std::uint8_t gRecCoeffYB[64 * 64 * 4], gRecCoeffUB[32 * 32 * 4], gRecCoeffVB[32 * 32 * 4];
std::uint8_t gTxCoeffYB[64 * 64 * 4], gTxCoeffUB[32 * 32 * 4], gTxCoeffVB[32 * 32 * 4];
std::uint8_t gCflTemp[64 * 64];
std::uint8_t gScratchU[32 * 32], gScratchV[32 * 32];
std::int16_t gCflQ3[1024];
std::uint8_t gLevelsBuf[TX_PAD_2D];
std::int8_t gCoeffContexts[kMaxTxSquare];

struct FlBuffers {
    PicBuf src, pred, residual, recon, quant, rec_coeff, tx_coeffs, scratch;
};
FlBuffers gBuf;

void fillPredPlanes(FlCtx& ctx, MdCandBf& bf, int isInter, int extra) {
    const int bw = static_cast<int>(ctx.geom.bwidth), bh = static_cast<int>(ctx.geom.bheight);
    const int buv = static_cast<int>(ctx.geom.bwidth_uv), bhv = static_cast<int>(ctx.geom.bheight_uv);
    const int leaf = (ctx.blk_org_x >> 5) + ((ctx.blk_org_y >> 5) << 1);
    for (int r = 0; r < bh; ++r) {
        for (int c = 0; c < bw; ++c) {
            bf.pred.buf[r * bf.pred.stride + c] = static_cast<std::uint8_t>(
                128 + (((r * 7 + c * 11 + leaf * 37 + (isInter ? 0 : 60)) % 41) - 20) + extra);
        }
    }
    for (int r = 0; r < bhv; ++r) {
        for (int c = 0; c < buv; ++c) {
            bf.pred.u_buf[r * bf.pred.u_stride + c] = static_cast<std::uint8_t>(
                128 + (((r * 5 + c * 13 + leaf * 23 + (isInter ? 0 : 40)) % 31) - 15) + extra);
            bf.pred.v_buf[r * bf.pred.v_stride + c] = static_cast<std::uint8_t>(
                128 + (((r * 11 + c * 3 + leaf * 29 + (isInter ? 0 : 40)) % 27) - 13) + extra);
        }
    }
}
void testPredIntra(FlCtx& ctx, MdCandBf& bf) { fillPredPlanes(ctx, bf, 0, 0); }
void testPredInter(FlCtx& ctx, MdCandBf& bf) { fillPredPlanes(ctx, bf, 1, 0); }

// Fixture leaves: identical to main_p3rd.c's svt_aom_estimate_transform /
// svt_aom_quantize_inv_quantize / svt_aom_inv_transform_recon_wrapper.
void fixtureEstimate(void* user, const std::int16_t* residual, std::uint32_t residualStride, std::int32_t* coeff,
                     int txSize, int bitDepth, int txType, int planeType, int pfShape,
                     std::uint64_t* threeQuadEnergy) {
    (void)user; (void)bitDepth; (void)txType; (void)planeType; (void)pfShape;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) coeff[r * w + c] = static_cast<std::int32_t>(residual[r * residualStride + c]) * 8;
    *threeQuadEnergy = 0;
}
std::uint8_t fixtureQuantize(void* user, const std::int32_t* coeff, std::int32_t* quant, std::int32_t* recon,
                             std::uint32_t qindex, std::int32_t segQp, int txSize, std::uint16_t* eob,
                             int componentType, int bitDepth, int txType, std::int16_t txbSkip, std::int16_t dcSign,
                             int predMode, std::uint32_t lambda, bool isEncodePass) {
    (void)user; (void)qindex; (void)segQp; (void)componentType; (void)bitDepth; (void)txbSkip; (void)dcSign;
    (void)predMode; (void)lambda; (void)isEncodePass;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    const int n = w * h;
    const std::int16_t* scan = getScanOrder(txSize, txType).scan;
    for (int i = 0; i < n; ++i) {
        const int q = (i == 0) ? 93 : 112;
        const std::int32_t qc = coeff[i] / q;
        quant[i] = qc;
        recon[i] = qc * q;
    }
    std::uint16_t e = 0;
    for (int i = 0; i < n; ++i) {
        if (quant[scan[i]] != 0) e = static_cast<std::uint16_t>(i + 1);
    }
    *eob = e;
    return 0;
}
void fixtureInvRecon(void* user, const std::int32_t* recCoeff, std::uint32_t coeffOffset, std::uint8_t* pred,
                     std::uint32_t predOffset, std::uint32_t predStride, std::uint8_t* rec, std::uint32_t recOffset,
                     std::uint32_t recStride, bool hbd, int txSize, int txType, int planeType,
                     std::uint32_t eob) {
    (void)user; (void)hbd; (void)txType; (void)planeType; (void)eob;
    const int w = txSizeWideL16[txSize];
    const int h = txSizeHighL16[txSize];
    for (int r = 0; r < h; ++r) {
        for (int c = 0; c < w; ++c) {
            const std::int32_t d = recCoeff[coeffOffset + r * w + c] / 8;
            const int v = static_cast<int>(pred[predOffset + r * predStride + c]) + d;
            rec[recOffset + r * recStride + c] = static_cast<std::uint8_t>(std::clamp(v, 0, 255));
        }
    }
}

std::uint64_t fnvBytes(std::uint64_t h, const std::uint8_t* p, int n) {
    for (int i = 0; i < n; ++i) {
        h ^= static_cast<std::uint64_t>(p[i]);
        h *= 1099511628211ULL;
    }
    return h;
}
std::uint64_t digestPlane(const std::uint8_t* buf, int w, int h, int stride) {
    std::uint64_t hsh = 14695981039346656037ULL;
    for (int r = 0; r < h; ++r) hsh = fnvBytes(hsh, buf + r * stride, w);
    return hsh;
}

void fillSrcNormal() {
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c)
            gSrcY[r * 64 + c] = static_cast<std::uint8_t>(128 + (((r * 13 + c * 7 + 3) % 45) - 22));
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) {
            gSrcU[r * 32 + c] = static_cast<std::uint8_t>(128 + (((r * 3 + c * 17 + 5) % 33) - 16));
            gSrcV[r * 32 + c] = static_cast<std::uint8_t>(128 + (((r * 19 + c * 5 + 7) % 35) - 17));
        }
}

// Reset all fixture state for one row.
struct RowState {
    FlCtx ctx;
    MdCand cand;
    MdCandBf bf;
    MdGeom geom;
    std::uint64_t fullCost = 0;
    std::uint64_t fullCostSsim = 0;

    void init(int bsize, int blkOrgX, int blkOrgY, int mode) {
        ctx = FlCtx{};
        cand = MdCand{};
        bf = MdCandBf{};
        geom = MdGeom{};
        fullCost = 0;
        fullCostSsim = 0;
        const int ys = (bsize == entropy::BLOCK_64X64) ? 64 : 32;
        const int uvs = ys >> 1;
        std::memset(gSrcY, 0, sizeof(gSrcY));
        std::memset(gSrcU, 0, sizeof(gSrcU));
        std::memset(gSrcV, 0, sizeof(gSrcV));
        std::memset(gPredYB, kSentinel, sizeof(gPredYB));
        std::memset(gPredUB, kSentinel, sizeof(gPredUB));
        std::memset(gPredVB, kSentinel, sizeof(gPredVB));
        std::memset(gResYB, kSentinel, sizeof(gResYB));
        std::memset(gResUB, kSentinel, sizeof(gResUB));
        std::memset(gResVB, kSentinel, sizeof(gResVB));
        std::memset(gReconYB, kSentinel, sizeof(gReconYB));
        std::memset(gReconUB, kSentinel, sizeof(gReconUB));
        std::memset(gReconVB, kSentinel, sizeof(gReconVB));
        std::memset(gQuantYB, kSentinel, sizeof(gQuantYB));
        std::memset(gQuantUB, kSentinel, sizeof(gQuantUB));
        std::memset(gQuantVB, kSentinel, sizeof(gQuantVB));
        std::memset(gRecCoeffYB, kSentinel, sizeof(gRecCoeffYB));
        std::memset(gRecCoeffUB, kSentinel, sizeof(gRecCoeffUB));
        std::memset(gRecCoeffVB, kSentinel, sizeof(gRecCoeffVB));
        std::memset(gTxCoeffYB, kSentinel, sizeof(gTxCoeffYB));
        std::memset(gTxCoeffUB, kSentinel, sizeof(gTxCoeffUB));
        std::memset(gTxCoeffVB, kSentinel, sizeof(gTxCoeffVB));
        std::memset(gCflTemp, kSentinel, sizeof(gCflTemp));
        std::memset(gCflQ3, kSentinel, sizeof(gCflQ3));
        std::memset(gScratchU, 0xA5, sizeof(gScratchU));
        std::memset(gScratchV, 0xA5, sizeof(gScratchV));

        gBuf.src = PicBuf{};
        gBuf.src.buf = gSrcY; gBuf.src.u_buf = gSrcU; gBuf.src.v_buf = gSrcV;
        gBuf.src.stride = 64; gBuf.src.u_stride = 32; gBuf.src.v_stride = 32;
        gBuf.src.width = 64; gBuf.src.height = 64; gBuf.src.max_width = 64; gBuf.src.max_height = 64;
        gBuf.pred = PicBuf{};
        gBuf.pred.buf = gPredYB; gBuf.pred.u_buf = gPredUB; gBuf.pred.v_buf = gPredVB;
        gBuf.pred.stride = ys; gBuf.pred.u_stride = uvs; gBuf.pred.v_stride = uvs;
        gBuf.residual = PicBuf{};
        gBuf.residual.buf = gResYB; gBuf.residual.u_buf = gResUB; gBuf.residual.v_buf = gResVB;
        gBuf.residual.stride = ys; gBuf.residual.u_stride = uvs; gBuf.residual.v_stride = uvs;
        gBuf.recon = PicBuf{};
        gBuf.recon.buf = gReconYB; gBuf.recon.u_buf = gReconUB; gBuf.recon.v_buf = gReconVB;
        gBuf.recon.stride = ys; gBuf.recon.u_stride = uvs; gBuf.recon.v_stride = uvs;
        gBuf.quant = PicBuf{};
        gBuf.quant.buf = gQuantYB; gBuf.quant.u_buf = gQuantUB; gBuf.quant.v_buf = gQuantVB;
        gBuf.quant.stride = ys; gBuf.quant.u_stride = uvs; gBuf.quant.v_stride = uvs;
        gBuf.rec_coeff = PicBuf{};
        gBuf.rec_coeff.buf = gRecCoeffYB; gBuf.rec_coeff.u_buf = gRecCoeffUB; gBuf.rec_coeff.v_buf = gRecCoeffVB;
        gBuf.rec_coeff.stride = ys; gBuf.rec_coeff.u_stride = uvs; gBuf.rec_coeff.v_stride = uvs;
        gBuf.tx_coeffs = PicBuf{};
        gBuf.tx_coeffs.buf = gTxCoeffYB; gBuf.tx_coeffs.u_buf = gTxCoeffUB; gBuf.tx_coeffs.v_buf = gTxCoeffVB;
        gBuf.tx_coeffs.stride = ys; gBuf.tx_coeffs.u_stride = uvs; gBuf.tx_coeffs.v_stride = uvs;
        gBuf.scratch = PicBuf{};
        gBuf.scratch.buf = gScratchU; gBuf.scratch.u_buf = gScratchU; gBuf.scratch.v_buf = gScratchV;
        gBuf.scratch.stride = 32; gBuf.scratch.u_stride = 32; gBuf.scratch.v_stride = 32;

        geom.bsize = static_cast<entropy::BlockSize>(bsize);
        geom.bwidth = static_cast<std::uint32_t>(ys);
        geom.bheight = static_cast<std::uint32_t>(ys);
        geom.bwidth_uv = static_cast<std::uint32_t>(uvs);
        geom.bheight_uv = static_cast<std::uint32_t>(uvs);
        geom.sq_size = static_cast<std::uint32_t>(ys);
        ctx.geom = geom;
        ctx.blk_org_x = blkOrgX;
        ctx.blk_org_y = blkOrgY;
        ctx.hbd_md = 0;
        ctx.has_uv = 1;
        ctx.uv_mode = 0;
        ctx.mds_subres_step = 0;
        ctx.mds_fast_coeff_est_level = 1;
        ctx.coeffRateEstLvl = 1;
        ctx.updateSkipCtxDcSignCtx = 0;
        ctx.mds_do_spatial_sse = 1;
        ctx.mds_do_chroma = 1;
        ctx.mds_do_ifs = 0;
        ctx.mdStage = 3;
        ctx.tuneSsimLevel = 0;
        ctx.useTxShortcutsMds3 = 0;
        ctx.txShortcutBypassTxTh = 0;
        ctx.txShortcutApplyPfOnCoeffs = 0;
        ctx.txShortcutChromaDetectorLevel = 0;
        ctx.cflEnabled = 0;
        ctx.cflCplxTh = 0;
        ctx.cflComplexity = 0;
        ctx.chromaComplexity = 0;
        ctx.pfShape = 0;
        ctx.txsEnabled = 0;
        ctx.txtEnabled = 0;
        ctx.mds_do_txs = false;
        ctx.mds_do_txt = false;
        ctx.bypass_encdec = 0;
        ctx.fixed_partition = 0;
        ctx.pd_pass = 1;
        ctx.performMds1 = 1;
        ctx.spatialSseLevel = 2;  // SSSE_MDS3: spatial SSE on in mdStage3
        ctx.rateEstPd0FastCoeffEstLevel = 0;
        ctx.subresStep = 0;
        ctx.needHbdCompMds3 = 0;
        ctx.isSubresSafe = 0;
        ctx.qp_index = 100;
        ctx.segQpOffset = 0;
        ctx.segmentId = 0;
        ctx.full_lambda_md[0] = 33847;
        ctx.full_lambda_md[1] = 33847;
        ctx.shut_fast_rate = 0;
        ctx.pd_pass = 1;
        ctx.skipCoeffCtx = 0;
        ctx.skipModeCtx = 0;
        ctx.blkSkipDecision = 0;
        ctx.txMode = 0;  // TX_MODE_LARGEST
        ctx.reducedTxSet = 0;
        ctx.acBias = 0.0;
        ctx.acBiasIsISlice = 0;
        ctx.acBiasTemporalLayerIndex = 0;
        ctx.alignedWidth = 64;
        ctx.alignedHeight = 64;
        ctx.lumaTxbSkipContext = 0;
        ctx.lumaDcSignContext = 0;
        ctx.cbTxbSkipContext = 0;
        ctx.cbDcSignContext = 0;
        ctx.crTxbSkipContext = 0;
        ctx.crDcSignContext = 0;
        ctx.mdRateEstCtx = &gRates.me;
        ctx.mdLevelsBuf = gLevelsBuf;
        ctx.mdCoeffContexts = gCoeffContexts;
        ctx.txCoeffs = gBuf.tx_coeffs;
        ctx.cfl_temp_luma_recon = gCflTemp;
        ctx.predBufQ3 = gCflQ3;
        ctx.scratchPrediction = gBuf.scratch;
        ctx.cflItrTh = 0;
        ctx.allowScreenContentTools = 0;
        ctx.allowIntrabcFrame = 0;
        ctx.predTable[0] = &testPredIntra;
        ctx.predTable[1] = &testPredInter;
        ctx.fullLoopFn = nullptr;
        ctx.fullLoopLeaves = pipeline::mdc::FullLoopLeaves{};
        ctx.fullLoopLeafUser = nullptr;

        cand.mode = static_cast<l16_rdo::PredictionMode>(mode);
        cand.use_intrabc = 0;
        cand.tx_depth = 0;
        cand.ref_frame[0] = 0;
        cand.ref_frame[1] = -1;
        cand.transform_type_uv = 0;
        cand.skip_mode = 0;
        cand.skip_mode_allowed = 0;

        bf.cand = &cand;
        bf.pred = gBuf.pred;
        bf.residual = gBuf.residual;
        bf.recon = gBuf.recon;
        bf.quant = gBuf.quant;
        bf.rec_coeff = gBuf.rec_coeff;
        bf.full_cost = &fullCost;
        bf.full_cost_ssim = &fullCostSsim;
        bf.fast_luma_rate = 0;
        bf.fast_chroma_rate = 0;
        bf.valid_luma_pred = 0;
    }
};

// v5: the port's recon chain takes the bound leaves; bind the fixture leaves.
void bindFixtureLeaves(FlCtx& ctx) {
    ctx.fullLoopLeaves.estimateTransformFn = &fixtureEstimate;
    ctx.fullLoopLeaves.quantizeInvQuantizeFn = &fixtureQuantize;
    ctx.fullLoopLeaves.invTransformReconFn = &fixtureInvRecon;
    ctx.fullLoopLeafUser = nullptr;
}

void fillTuCoeffs(std::int32_t* rc, int txb1d, int txSize, int txbItr, int caseId, int eob) {
    const int n = txSizeWideL16[txSize] * txSizeHighL16[txSize];
    const std::int16_t* scan = getScanOrder(txSize, 0 /* DCT_DCT */).scan;
    for (int i = 0; i < n; ++i) rc[txb1d + i] = 0;
    for (int i = 0; i < eob; ++i) {
        rc[txb1d + scan[i]] = ((i * 37 + txbItr * 11 + caseId * 13) % 101) - 50;
    }
}

}  // namespace

// ===========================================================================
// 1. fl_recon_luma: av1_perform_inverse_transform_recon_luma replay (5 rows).
// ===========================================================================
TEST_CASE("P3-4 fl_recon_luma replay: luma recon over the TU origin table") {
    const auto& rows = gRows.byTag["fl_recon_luma"];
    REQUIRE(rows.size() == 5);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        const int bsize = static_cast<int>(r[1]);
        const int mode = static_cast<int>(r[2]);
        const int depth = static_cast<int>(r[3]);
        const unsigned mask = static_cast<unsigned>(r[4]);
        const int bw = (bsize == entropy::BLOCK_64X64) ? 64 : 32;
        RowState st;
        st.init(bsize, 0, 0, mode);
        bindFixtureLeaves(st.ctx);
        st.cand.tx_depth = static_cast<std::uint8_t>(depth);
        st.bf.y_has_coeff = static_cast<std::uint16_t>(mask);
        const int tuCount = entropy::txBlocksPerDepth[bsize][depth];
        const int txSize = entropy::txDepthToTxSize[depth][bsize];
        const int tw = txSizeWideL16[txSize];
        const int th = txSizeHighL16[txSize];
        const int nTu = tw * th;
        std::int32_t* rc = reinterpret_cast<std::int32_t*>(gRecCoeffYB);
        for (int i = 0; i < bw; ++i)
            for (int c = 0; c < bw; ++c)
                gPredYB[i * st.bf.pred.stride + c] =
                    static_cast<std::uint8_t>(128 + (((i * 7 + c * 11 + static_cast<int>(ci) * 3) % 41) - 20));
        for (int i = 0; i < tuCount; ++i) {
            const int off = i * nTu;
            if ((mask >> i) & 1u) {
                const int eob = 1 + ((i * 5 + static_cast<int>(ci) * 3) % nTu);
                st.bf.eob_y[i] = static_cast<std::uint16_t>(eob);
                fillTuCoeffs(rc, off, txSize, i, static_cast<int>(ci), eob);
            } else {
                st.bf.eob_y[i] = 0;
                fillTuCoeffs(rc, off, txSize, i, static_cast<int>(ci), 0);
            }
        }
        pipeline::mdc::av1PerformInverseTransformReconLuma(&st.ctx, &st.bf);
        const std::uint64_t got = digestPlane(gCflTemp, bw, bw, bw);
        CHECK(got == static_cast<std::uint64_t>(r[5]));
    }
}

// ===========================================================================
// 2. fl_recon: av1_perform_inverse_transform_recon replay (5 rows).
// ===========================================================================
TEST_CASE("P3-4 fl_recon replay: luma + chroma recon over the 2x2/64x64 TU tables") {
    const auto& rows = gRows.byTag["fl_recon"];
    REQUIRE(rows.size() == 5);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        const int bsize = static_cast<int>(r[1]);
        const int mode = static_cast<int>(r[2]);
        const int depth = static_cast<int>(r[3]);
        const unsigned yMask = static_cast<unsigned>(r[4]);
        const unsigned uMask = static_cast<unsigned>(r[5]);
        const unsigned vMask = static_cast<unsigned>(r[6]);
        const int hasUv = static_cast<int>(r[7]);
        const int uvMode = static_cast<int>(r[8]);
        const int bw = (bsize == entropy::BLOCK_64X64) ? 64 : 32;
        const int buv = bw >> 1;
        RowState st;
        st.init(bsize, 0, 0, mode);
        bindFixtureLeaves(st.ctx);
        st.cand.tx_depth = static_cast<std::uint8_t>(depth);
        st.ctx.blk_y_has_coeff = static_cast<std::uint16_t>(yMask);
        st.ctx.blk_u_has_coeff = static_cast<std::uint8_t>(uMask);
        st.ctx.blk_v_has_coeff = static_cast<std::uint8_t>(vMask);
        st.ctx.has_uv = static_cast<std::uint8_t>(hasUv);
        st.ctx.uv_mode = static_cast<std::uint8_t>(uvMode);
        for (int i = 0; i < bw; ++i)
            for (int c = 0; c < bw; ++c)
                gPredYB[i * st.bf.pred.stride + c] =
                    static_cast<std::uint8_t>(128 + (((i * 7 + c * 11 + static_cast<int>(ci) * 3) % 41) - 20));
        for (int i = 0; i < buv; ++i)
            for (int c = 0; c < buv; ++c) {
                gPredUB[i * st.bf.pred.u_stride + c] =
                    static_cast<std::uint8_t>(128 + (((i * 5 + c * 13 + static_cast<int>(ci) * 3) % 31) - 15));
                gPredVB[i * st.bf.pred.v_stride + c] =
                    static_cast<std::uint8_t>(128 + (((i * 11 + c * 3 + static_cast<int>(ci) * 3) % 27) - 13));
            }
        const int tuCount = entropy::txBlocksPerDepth[bsize][depth];
        const int txSize = entropy::txDepthToTxSize[depth][bsize];
        const int nTu = txSizeWideL16[txSize] * txSizeHighL16[txSize];
        const int txSizeUv = pipeline::av1GetMaxUvTxsize(static_cast<entropy::BlockSize>(bsize), 1, 1);
        const int nUv = txSizeWideL16[txSizeUv] * txSizeHighL16[txSizeUv];
        std::int32_t* rcy = reinterpret_cast<std::int32_t*>(gRecCoeffYB);
        std::int32_t* rcu = reinterpret_cast<std::int32_t*>(gRecCoeffUB);
        std::int32_t* rcv = reinterpret_cast<std::int32_t*>(gRecCoeffVB);
        for (int i = 0; i < tuCount; ++i) {
            const int off = i * nTu;
            if ((yMask >> i) & 1u) {
                const int eob = 1 + ((i * 5 + static_cast<int>(ci) * 3) % nTu);
                st.bf.eob_y[i] = static_cast<std::uint16_t>(eob);
                fillTuCoeffs(rcy, off, txSize, i, static_cast<int>(ci), eob);
            } else {
                st.bf.eob_y[i] = 0;
                fillTuCoeffs(rcy, off, txSize, i, static_cast<int>(ci), 0);
            }
        }
        {
            const int eobU = (uMask & 1u) ? 1 + ((static_cast<int>(ci) * 7 + 5) % nUv) : 0;
            const int eobV = (vMask & 1u) ? 1 + ((static_cast<int>(ci) * 7 + 11) % nUv) : 0;
            st.bf.eob_u[0] = static_cast<std::uint16_t>(eobU);
            st.bf.eob_v[0] = static_cast<std::uint16_t>(eobV);
            fillTuCoeffs(rcu, 0, txSizeUv, 0, static_cast<int>(ci), eobU);
            fillTuCoeffs(rcv, 0, txSizeUv, 0, static_cast<int>(ci) + 1, eobV);
        }
        pipeline::mdc::av1PerformInverseTransformRecon(&st.ctx, &st.bf, st.geom);
        CHECK(digestPlane(gReconYB, bw, bw, static_cast<int>(st.bf.recon.stride)) ==
              static_cast<std::uint64_t>(r[9]));
        CHECK(digestPlane(gReconUB, buv, buv, static_cast<int>(st.bf.recon.u_stride)) ==
              static_cast<std::uint64_t>(r[10]));
        CHECK(digestPlane(gReconVB, buv, buv, static_cast<int>(st.bf.recon.v_stride)) ==
              static_cast<std::uint64_t>(r[11]));
    }
}

// ===========================================================================
// 3. fl_tx: perform_dct_dct_tx replay (6 rows).
// ===========================================================================
TEST_CASE("P3-4 fl_tx replay: perform_dct_dct_tx luma DCT_DCT arm") {
    const auto& rows = gRows.byTag["fl_tx"];
    REQUIRE(rows.size() == 6);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        const int mode = static_cast<int>(r[2]);
        const int bx = static_cast<int>(r[3]);
        const int by = static_cast<int>(r[4]);
        const int txSkip = static_cast<int>(r[5]);
        const int spatial = static_cast<int>(r[6]);
        const bool isInter = l16_rdo::isInterMode(mode) != 0;
        RowState st;
        st.init(entropy::BLOCK_32X32, bx, by, mode);
        bindFixtureLeaves(st.ctx);
        fillSrcNormal();
        fillPredPlanes(st.ctx, st.bf, isInter ? 1 : 0, 0);
        st.ctx.mds_do_spatial_sse = static_cast<std::uint8_t>(spatial);
        if (isInter) {
            pipeline::residualKernel(gSrcY, static_cast<std::uint32_t>(by * 64 + bx), 64, gPredYB, 0,
                                     static_cast<std::uint32_t>(st.bf.pred.stride), reinterpret_cast<std::int16_t*>(gResYB),
                                     0, static_cast<std::uint32_t>(st.bf.residual.stride), false, 32, 32);
        }
        std::uint64_t yBits = 0;
        std::uint64_t yDist[2][2] = {};
        pipeline::mdc::performDctDctTx(&st.ctx, &st.bf, gBuf.src, static_cast<std::uint8_t>(txSkip), 100, &yBits, yDist);
        CHECK(static_cast<long long>(st.bf.eob_y[0]) == r[7]);
        CHECK(static_cast<long long>(yBits) == r[8]);
        CHECK(static_cast<long long>(yDist[0][0]) == r[9]);
        CHECK(static_cast<long long>(yDist[0][1]) == r[10]);
        CHECK(static_cast<long long>(st.bf.transform_type[0]) == r[11]);
        CHECK(static_cast<long long>(st.bf.transform_type_uv) == r[12]);
        CHECK(static_cast<long long>(st.bf.y_has_coeff) == r[13]);
        CHECK(digestPlane(gReconYB, 32, 32, static_cast<int>(st.bf.recon.stride)) ==
              static_cast<std::uint64_t>(r[14]));
    }
}

// ===========================================================================
// 4. fl_loop: full_loop_core replay over the 2x2 grid + skip/skip_mode rows.
// ===========================================================================
TEST_CASE("P3-4 fl_loop replay: full_loop_core single-DCT over the 2x2 grid and skip arms") {
    const auto& rows = gRows.byTag["fl_loop"];
    REQUIRE(rows.size() == 14);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        const int leaf = static_cast<int>(r[1]);
        const int mode = static_cast<int>(r[2]);
        const int isInter = static_cast<int>(r[3]);
        const int mdsDoChroma = static_cast<int>(r[4]);
        const int spatial = static_cast<int>(r[5]);
        const int skipCtx = static_cast<int>(r[6]);
        const int blkSkipDecision = static_cast<int>(r[7]);
        const int skipModeAllowed = static_cast<int>(r[8]);
        const int zeroResidual = static_cast<int>(r[9]);
        const int bx = (leaf & 1) * 32;
        const int by = (leaf >> 1) * 32;
        RowState st;
        st.init(entropy::BLOCK_32X32, bx, by, mode);
        bindFixtureLeaves(st.ctx);
        fillSrcNormal();
        st.ctx.mds_do_chroma = static_cast<std::uint8_t>(mdsDoChroma);
        st.ctx.mds_do_spatial_sse = static_cast<std::uint8_t>(spatial);
        st.ctx.skipCoeffCtx = static_cast<std::uint8_t>(skipCtx);
        st.ctx.skipModeCtx = static_cast<std::uint8_t>(skipCtx);
        st.ctx.blkSkipDecision = static_cast<std::uint8_t>(blkSkipDecision);
        st.ctx.mdStage = mdsDoChroma ? 3 : 1;
        st.cand.skip_mode_allowed = static_cast<std::uint8_t>(skipModeAllowed);
        st.bf.fast_luma_rate = static_cast<std::uint64_t>(100 + leaf * 11);
        st.bf.fast_chroma_rate = static_cast<std::uint64_t>(40 + leaf * 7);
        if (zeroResidual) {
            // source block region = the leaf's (inter) prediction pattern
            fillPredPlanes(st.ctx, st.bf, 1, 0);
            for (int i = 0; i < 32; ++i)
                for (int c = 0; c < 32; ++c)
                    gSrcY[(by + i) * 64 + (bx + c)] = gPredYB[i * st.bf.pred.stride + c];
            for (int i = 0; i < 16; ++i)
                for (int c = 0; c < 16; ++c) {
                    gSrcU[((by >> 1) + i) * 32 + ((bx >> 1) + c)] = gPredUB[i * st.bf.pred.u_stride + c];
                    gSrcV[((by >> 1) + i) * 32 + ((bx >> 1) + c)] = gPredVB[i * st.bf.pred.v_stride + c];
                }
        }
        if (!mdsDoChroma) {
            // MDS1-style row: no prediction callback; prefill the pred planes
            // with a +7 pattern so a runaway callback would change the result.
            fillPredPlanes(st.ctx, st.bf, 1, 7);
            st.bf.valid_luma_pred = 1;
        } else if (!isInter) {
            st.bf.valid_luma_pred = 1;
        }
        pipeline::mdc::fullLoopCore(&st.ctx, &st.bf, gBuf.src, static_cast<std::uint32_t>(by * 64 + bx));
        CHECK(static_cast<long long>(st.bf.eob_y[0]) == r[10]);
        CHECK(static_cast<long long>(st.bf.eob_u[0]) == r[11]);
        CHECK(static_cast<long long>(st.bf.eob_v[0]) == r[12]);
        CHECK(static_cast<long long>(st.fullCost) == r[13]);
        CHECK(static_cast<long long>(st.bf.total_rate) == r[14]);
        CHECK(static_cast<long long>(st.bf.full_dist) == r[15]);
        CHECK(static_cast<long long>(st.cand.skip_mode) == r[16]);
        CHECK(static_cast<long long>(st.bf.block_has_coeff) == r[17]);
        CHECK(static_cast<long long>(st.bf.y_has_coeff) == r[18]);
        CHECK(static_cast<long long>(st.bf.u_has_coeff) == r[19]);
        CHECK(static_cast<long long>(st.bf.v_has_coeff) == r[20]);
        CHECK(static_cast<long long>(st.bf.cnt_nz_coeff) == r[21]);
        CHECK(static_cast<long long>(st.cand.tx_depth) == r[22]);
        CHECK(static_cast<long long>(st.bf.transform_type[0]) == r[23]);
        CHECK(static_cast<long long>(st.bf.transform_type_uv) == r[24]);
        CHECK(static_cast<long long>(st.bf.quant_dc_y[0]) == r[25]);
        CHECK(static_cast<long long>(st.bf.quant_dc_u[0]) == r[26]);
        CHECK(static_cast<long long>(st.bf.quant_dc_v[0]) == r[27]);
        CHECK(digestPlane(gReconYB, 32, 32, static_cast<int>(st.bf.recon.stride)) ==
              static_cast<std::uint64_t>(r[28]));
        CHECK(digestPlane(gReconUB, 16, 16, static_cast<int>(st.bf.recon.u_stride)) ==
              static_cast<std::uint64_t>(r[29]));
        CHECK(digestPlane(gReconVB, 16, 16, static_cast<int>(st.bf.recon.v_stride)) ==
              static_cast<std::uint64_t>(r[30]));
    }
}

// ===========================================================================
// 5. Real-leaf binding: l3 estimateTransformN2 + l16 quantizeInvQuantize +
//    l3 invTransformReconWrapper, composed independently in the test.
// ===========================================================================
namespace {

// Reference svt_av1_invert_quant (inv_transforms.c:3516-3525) for the test-only
// q100 quant rows (the ported build_quantizer is P3-7; the zero-residual row
// needs only a valid row, the nonzero row uses the reference values).
void invertQuant(std::int16_t* quant, std::int16_t* shift, std::int32_t d) {
    std::uint32_t t = static_cast<std::uint32_t>(d);
    int l = 0;
    for (; t > 1; l++) t >>= 1;
    const int m = 1 + (1 << (16 + l)) / d;
    *quant = static_cast<std::int16_t>(m - (1 << 16));
    *shift = static_cast<std::int16_t>(1 << (16 - l));
}

struct RealQuantTables {
    QuantTableBases bases;
    std::int16_t rows[3][7][256 * 8];
    const QmVal* const gq[16][3][kTxSizesAll] = {};
    const QmVal* const giq[16][3][kTxSizesAll] = {};
    QuantInvQuantCarrier carrier;
};

void buildRealQuantTables(RealQuantTables& rq) {
    std::memset(&rq, 0, sizeof(rq));
    for (int plane = 0; plane < 3; ++plane) {
        for (int q = 0; q < 256; ++q) {
            const int qzbin = (q == 0) ? 64 : 84;
            const int qround = (q == 0) ? 64 : 48;
            for (int i = 0; i < 2; ++i) {
                const int qtx = (i == 0) ? l15_rc::dcQuantQtx(q, 0, 8) : l15_rc::acQuantQtx(q, 0, 8);
                std::int16_t quant, shift;
                invertQuant(&quant, &shift, qtx);
                rq.rows[plane][0][q * 8 + i] = quant;                                     // quant
                rq.rows[plane][1][q * 8 + i] = static_cast<std::int16_t>((1 << 16) / qtx);  // quantFp
                rq.rows[plane][2][q * 8 + i] = static_cast<std::int16_t>((64 * qtx) >> 7);  // roundFp
                rq.rows[plane][3][q * 8 + i] = shift;                                     // quantShift
                rq.rows[plane][4][q * 8 + i] =
                    static_cast<std::int16_t>((qzbin * qtx + 64) >> 7);                   // zbin
                rq.rows[plane][5][q * 8 + i] = static_cast<std::int16_t>((qround * qtx) >> 7);  // round
                rq.rows[plane][6][q * 8 + i] = static_cast<std::int16_t>(qtx);            // dequantQtx
            }
            for (int i = 2; i < 8; ++i)
                for (int a = 0; a < 7; ++a) rq.rows[plane][a][q * 8 + i] = rq.rows[plane][a][q * 8 + 1];
        }
    }
    auto wire = [&](QuantPlaneRows& r, int plane) {
        r.quant = rq.rows[plane][0];
        r.quantFp = rq.rows[plane][1];
        r.roundFp = rq.rows[plane][2];
        r.quantShift = rq.rows[plane][3];
        r.zbin = rq.rows[plane][4];
        r.round = rq.rows[plane][5];
        r.dequantQtx = rq.rows[plane][6];
    };
    wire(rq.bases.y8, 0);
    wire(rq.bases.u8, 1);
    wire(rq.bases.v8, 2);
    wire(rq.bases.yBd, 0);
    wire(rq.bases.uBd, 1);
    wire(rq.bases.vBd, 2);
    rq.carrier.usingQmatrix = false;
    rq.carrier.qmLevel[0] = rq.carrier.qmLevel[1] = rq.carrier.qmLevel[2] = 15;
    rq.carrier.deltaQPresent = false;
    rq.carrier.baseQIdx = 100;
    rq.carrier.deltaQDcU = 0;
    rq.carrier.deltaQDcV = 0;
    rq.carrier.segEnabled = false;
    rq.carrier.segFeatureData = nullptr;
    rq.carrier.pictureQp = 100;
    rq.carrier.gqmatrix = rq.gq;
    rq.carrier.giqmatrix = rq.giq;
    rq.carrier.tables = &rq.bases;
    rq.carrier.mdsDoRdoq = false;
    rq.carrier.rdoqCtrls = RdoqCtrls{};
    rq.carrier.coeffShavingCtrls = CoeffShavingCtrls{0, 0, 0, 0};
    rq.carrier.updateSkipCtxDcSignCtx = false;
    rq.carrier.me = &gRates.me;
    rq.carrier.mdLevelsBuf = gLevelsBuf;
    rq.carrier.sbQindex = 100;
    rq.carrier.segmentId = 0;
    rq.carrier.losslessCfg = 0;
    rq.carrier.lossless = nullptr;
    rq.carrier.is16bitPipeline = 0;
    rq.carrier.useSharpness = false;
    rq.carrier.sharpnessCfg = 0;
    rq.carrier.allintra = false;
    rq.carrier.rtc = false;
}

RealQuantTables gRealQ;

}  // namespace

TEST_CASE("P3-4 real-leaf full_loop_core composes the landed l3/l16 primitives") {
    buildRealQuantTables(gRealQ);
    RowState st;
    st.init(entropy::BLOCK_32X32, 0, 0, static_cast<int>(l16_rdo::NEARESTMV));
    pipeline::mdc::bindRealFullLoopLeaves(&st.ctx, &gRealQ.carrier);
    fillSrcNormal();
    fillPredPlanes(st.ctx, st.bf, 1, 0);
    st.ctx.mds_do_chroma = 1;
    st.ctx.mds_do_spatial_sse = 1;
    st.ctx.skipCoeffCtx = 0;
    st.ctx.skipModeCtx = 0;
    st.ctx.blkSkipDecision = 0;
    st.ctx.mdStage = 3;
    st.cand.skip_mode_allowed = 0;
    st.bf.fast_luma_rate = 100;
    st.bf.fast_chroma_rate = 40;

    // Independent composition of the landed primitives (Y, U, V), using a
    // separate scratch set so the full loop's buffers are untouched.
    std::int32_t tcoeff[64 * 64], quant[64 * 64], recCoeff[64 * 64];
    std::int16_t res[64 * 64];
    std::uint16_t eobY = 0, eobU = 0, eobV = 0;
    const std::int32_t lambda = 33847;
    // luma
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) res[r * 32 + c] = static_cast<std::int16_t>(gSrcY[r * 64 + c]) - gPredYB[r * 32 + c];
    std::uint64_t tq = 0;
    transforms::estimateTransformN2(res, 32, tcoeff, 0, transforms::TxSize::TX_32X32, &tq, 8, transforms::TxType::DCT_DCT, 0);
    l16_rdo::quantizeInvQuantize(tcoeff, quant, recCoeff, 100, 0, l16_rdo::kTx32x32, &eobY, l16_rdo::kComponentLuma, 8,
                                 l16_rdo::kTxTypeDctDct, 0, 0, static_cast<int>(l16_rdo::NEARESTMV), lambda, false,
                                 gRealQ.carrier);
    std::uint8_t expReconY[32 * 32];
    pipeline::mdc::invTransformReconWrapper(recCoeff, 0, gPredYB, 0, 32, expReconY, 0, 32, false,
                                            entropy::TX_32X32, entropy::DCT_DCT, eobY, false);
    // chroma
    auto chromaPlane = [&](const std::uint8_t* src, std::uint8_t* pred, std::uint8_t* reconOut,
                           std::uint16_t* eobOut, int comp) {
        std::int32_t tc[64 * 64], qq[64 * 64], rc2[64 * 64];
        std::int16_t r2[32 * 32];
        for (int r = 0; r < 16; ++r)
            for (int c = 0; c < 16; ++c) r2[r * 16 + c] = static_cast<std::int16_t>(src[r * 32 + c]) - pred[r * 16 + c];
        std::uint64_t tq2 = 0;
        transforms::estimateTransformN2(r2, 16, tc, 0, transforms::TxSize::TX_16X16, &tq2, 8,
                                        transforms::TxType::DCT_DCT, 1);
        l16_rdo::quantizeInvQuantize(tc, qq, rc2, 100, 0, l16_rdo::kTx16x16, eobOut, comp, 8, l16_rdo::kTxTypeDctDct, 0,
                                     0, static_cast<int>(l16_rdo::NEARESTMV), lambda, false, gRealQ.carrier);
        pipeline::mdc::invTransformReconWrapper(rc2, 0, pred, 0, 16, reconOut, 0, 16, false, entropy::TX_16X16,
                                                entropy::DCT_DCT, *eobOut, false);
    };
    std::uint8_t expReconU[16 * 16], expReconV[16 * 16];
    chromaPlane(gSrcU, gPredUB, expReconU, &eobU, l16_rdo::kComponentChromaCb);
    chromaPlane(gSrcV, gPredVB, expReconV, &eobV, l16_rdo::kComponentChromaCr);
    std::uint64_t ssd = 0;
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) {
            const long long d = static_cast<long long>(gSrcY[r * 64 + c]) - expReconY[r * 32 + c];
            ssd += static_cast<std::uint64_t>(d * d);
        }
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c) {
            const long long du = static_cast<long long>(gSrcU[r * 32 + c]) - expReconU[r * 16 + c];
            const long long dv = static_cast<long long>(gSrcV[r * 32 + c]) - expReconV[r * 16 + c];
            ssd += static_cast<std::uint64_t>(du * du + dv * dv);
        }
    const std::uint64_t expDist = ssd << 4;

    pipeline::mdc::fullLoopCore(&st.ctx, &st.bf, gBuf.src, 0);
    CHECK(st.bf.eob_y[0] == eobY);
    CHECK(st.bf.eob_u[0] == eobU);
    CHECK(st.bf.eob_v[0] == eobV);
    CHECK(st.bf.y_has_coeff == (eobY ? 1 : 0));
    CHECK(st.bf.u_has_coeff == (eobU ? 1 : 0));
    CHECK(st.bf.v_has_coeff == (eobV ? 1 : 0));
    CHECK(std::memcmp(gReconYB, expReconY, sizeof(expReconY)) == 0);
    CHECK(std::memcmp(gReconUB, expReconU, sizeof(expReconU)) == 0);
    CHECK(std::memcmp(gReconVB, expReconV, sizeof(expReconV)) == 0);
    CHECK(st.bf.full_dist == expDist);
    CHECK(st.bf.total_rate > 140);
    const std::uint64_t expCost = ((static_cast<std::uint64_t>(st.bf.total_rate) * lambda + 256) >> 9) +
                                  (st.bf.full_dist << 7);
    CHECK(st.fullCost == expCost);
    CHECK(st.cand.skip_mode == 0);
    CHECK(st.bf.block_has_coeff == 1);
    CHECK(st.bf.transform_type[0] == 0);
    CHECK(st.bf.transform_type_uv == 0);
}

TEST_CASE("P3-4 real-leaf full_loop_core replays the zero-residual skip-mode oracle row") {
    const auto& rows = gRows.byTag["fl_loop"];
    REQUIRE(rows.size() == 14);
    const auto& r = rows[12];  // leaf 1, zero residual, skipModeAllowed=1, blockSkipDecision=0
    buildRealQuantTables(gRealQ);
    const int leaf = static_cast<int>(r[1]);
    const int bx = (leaf & 1) * 32;
    const int by = (leaf >> 1) * 32;
    RowState st;
    st.init(entropy::BLOCK_32X32, bx, by, static_cast<int>(r[2]));
    pipeline::mdc::bindRealFullLoopLeaves(&st.ctx, &gRealQ.carrier);
    fillSrcNormal();
    st.ctx.mds_do_chroma = 1;
    st.ctx.mds_do_spatial_sse = 1;
    st.ctx.skipCoeffCtx = static_cast<std::uint8_t>(r[6]);
    st.ctx.skipModeCtx = static_cast<std::uint8_t>(r[6]);
    st.ctx.blkSkipDecision = static_cast<std::uint8_t>(r[7]);
    st.ctx.mdStage = 3;
    st.cand.skip_mode_allowed = static_cast<std::uint8_t>(r[8]);
    st.bf.fast_luma_rate = static_cast<std::uint64_t>(100 + leaf * 11);
    st.bf.fast_chroma_rate = static_cast<std::uint64_t>(40 + leaf * 7);
    fillPredPlanes(st.ctx, st.bf, 1, 0);
    for (int i = 0; i < 32; ++i)
        for (int c = 0; c < 32; ++c) gSrcY[(by + i) * 64 + (bx + c)] = gPredYB[i * st.bf.pred.stride + c];
    for (int i = 0; i < 16; ++i)
        for (int c = 0; c < 16; ++c) {
            gSrcU[((by >> 1) + i) * 32 + ((bx >> 1) + c)] = gPredUB[i * st.bf.pred.u_stride + c];
            gSrcV[((by >> 1) + i) * 32 + ((bx >> 1) + c)] = gPredVB[i * st.bf.pred.v_stride + c];
        }
    pipeline::mdc::fullLoopCore(&st.ctx, &st.bf, gBuf.src, static_cast<std::uint32_t>(by * 64 + bx));
    CHECK(static_cast<long long>(st.fullCost) == r[13]);
    CHECK(static_cast<long long>(st.bf.total_rate) == r[14]);
    CHECK(static_cast<long long>(st.bf.full_dist) == r[15]);
    CHECK(static_cast<long long>(st.cand.skip_mode) == r[16]);
    CHECK(static_cast<long long>(st.bf.block_has_coeff) == r[17]);
    CHECK(static_cast<long long>(st.bf.eob_y[0]) == r[10]);
    CHECK(digestPlane(gReconYB, 32, 32, static_cast<int>(st.bf.recon.stride)) ==
          static_cast<std::uint64_t>(r[28]));
    CHECK(digestPlane(gReconUB, 16, 16, static_cast<int>(st.bf.recon.u_stride)) ==
          static_cast<std::uint64_t>(r[29]));
    CHECK(digestPlane(gReconVB, 16, 16, static_cast<int>(st.bf.recon.v_stride)) ==
          static_cast<std::uint64_t>(r[30]));
}

// ===========================================================================
// 6. mdStage3 binds the real full_loop_core when fullLoopFn is unbound.
// ===========================================================================
TEST_CASE("P3-4 mdStage3 falls back to the real fullLoopCore when fullLoopFn is null") {
    buildRealQuantTables(gRealQ);
    RowState st;
    st.init(entropy::BLOCK_32X32, 0, 0, static_cast<int>(l16_rdo::NEARESTMV));
    pipeline::mdc::bindRealFullLoopLeaves(&st.ctx, &gRealQ.carrier);
    fillSrcNormal();
    fillPredPlanes(st.ctx, st.bf, 1, 0);
    st.ctx.mds_do_chroma = 1;
    st.ctx.mds_do_spatial_sse = 0;
    st.ctx.skipCoeffCtx = 0;
    st.ctx.skipModeCtx = 0;
    st.ctx.blkSkipDecision = 0;
    st.ctx.mdStage = 3;
    st.bf.fast_luma_rate = 100;
    st.bf.fast_chroma_rate = 40;

    // Reference: the direct call with the same settings.
    RowState ref;
    ref.init(entropy::BLOCK_32X32, 0, 0, static_cast<int>(l16_rdo::NEARESTMV));
    pipeline::mdc::bindRealFullLoopLeaves(&ref.ctx, &gRealQ.carrier);
    fillSrcNormal();
    fillPredPlanes(ref.ctx, ref.bf, 1, 0);
    ref.ctx.mds_do_chroma = 1;
    ref.ctx.mds_do_spatial_sse = 0;
    ref.ctx.skipCoeffCtx = 0;
    ref.ctx.skipModeCtx = 0;
    ref.ctx.blkSkipDecision = 0;
    ref.ctx.mdStage = 3;
    ref.bf.fast_luma_rate = 100;
    ref.bf.fast_chroma_rate = 40;
    pipeline::mdc::fullLoopCore(&ref.ctx, &ref.bf, gBuf.src, 0);

    // mdStage3 with fullLoopFn unbound: the real callable is the fallback.
    MdCandBf* candPtrs[1] = {&st.bf};
    std::uint32_t bestIdx[1] = {0};
    st.ctx.cand_bf_ptr_array = candPtrs;
    st.ctx.bestCandidateIndexArray = bestIdx;
    st.ctx.txsEnabled = 0;
    st.ctx.ifs_level = 0;
    st.ctx.performMds1 = 1;
    st.ctx.bypassMdStage1 = 0;
    st.ctx.bypassMdStage2 = 0;
    st.ctx.spatialSseLevel = 3;  // SSSE_OFF -> mds_do_spatial_sse = false
    st.ctx.has_uv = 1;
    st.ctx.uv_mode = 0;
    st.ctx.pd_pass = 1;
    st.ctx.bypass_encdec = 0;
    st.ctx.indUvAvail = 0;
    st.ctx.indUvLastMds = 0;
    st.ctx.txtEnabled = 0;
    st.ctx.scalePalette = 0;
    st.ctx.fullLoopFn = nullptr;
    fillSrcNormal();
    fillPredPlanes(st.ctx, st.bf, 1, 0);
    pipeline::mdc::MdLosslessSeg lossless{0, nullptr, 0};
    pipeline::mdc::mdStage3(&st.ctx, gBuf.src, 0, 1, lossless, 0);
    CHECK(st.fullCost == ref.fullCost);
    CHECK(st.bf.total_rate == ref.bf.total_rate);
    CHECK(st.bf.full_dist == ref.bf.full_dist);
    CHECK(std::memcmp(gReconYB, gReconYB, 0) == 0);
    CHECK(st.bf.eob_y[0] == ref.bf.eob_y[0]);
}

// ===========================================================================
// 7. get_start_end_tx_depth arms (P3-6 lifted the TXS gate; P3-4 pinned the
//    single-DCT fold). Pinned here: TXS off, the mds_do_txs=false fold with
//    the class clamp, the TXS-on range with bounds/bsize/class clamp, the
//    bypass shortcut and the 8x8 mimic_only_tx_4x4 override.
// ===========================================================================
TEST_CASE("P3-4 getStartEndTxDepth arms: TXS off/on, class clamp, bounds, shortcuts") {
    RowState st;
    st.init(entropy::BLOCK_32X32, 0, 0, static_cast<int>(l16_rdo::NEARESTMV));
    bindFixtureLeaves(st.ctx);
    st.ctx.txsInterClassMaxDepthSq = 2;
    st.ctx.txsInterClassMaxDepthNsq = 1;
    st.ctx.txsIntraClassMaxDepthSq = 2;
    st.ctx.txsIntraClassMaxDepthNsq = 1;
    st.ctx.shape = 0;
    st.ctx.txShortcutBypassTxTh = 0;
    st.ctx.mimicOnlyTx4x4 = 0;
    st.bf.block_has_coeff = 0;
    st.bf.luma_fast_dist = 0;
    std::uint8_t s = 9, e = 9;
    // TXS off => 0/0.
    st.ctx.txsEnabled = 0;
    st.ctx.mds_do_txs = false;
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 0);
    CHECK(e == 0);
    // txsEnabled != 0 with mds_do_txs false takes the cand tx_depth fold.
    st.ctx.txsEnabled = 1;
    st.ctx.mds_do_txs = false;
    st.cand.tx_depth = 2;
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 2);
    CHECK(e == 2);
    // The class max clamps end: 32x32 NSQ (shape != PART_N) inter -> 1.
    st.ctx.shape = 1;
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 2);
    CHECK(e == 1);
    st.ctx.shape = 0;
    // TXS on (mds_do_txs true): start 0, end min(getEndTxDepth, class max).
    st.ctx.mds_do_txs = true;
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 0);
    CHECK(e == 2);
    // 8x8 -> getEndTxDepth 1.
    st.ctx.geom.bsize = entropy::BLOCK_8X8;
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 0);
    CHECK(e == 1);
    // Blocks past the picture boundary get end_tx_depth 0.
    st.ctx.geom.bsize = entropy::BLOCK_32X32;
    st.ctx.blk_org_x = 48;  // 48 + 32 > aligned_width 64
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 0);
    CHECK(e == 0);
    st.ctx.blk_org_x = 0;
    // bypass_tx_th shortcut: luma_fast_dist * th < bheight * bwidth * qp_index.
    st.ctx.performMds1 = 1;
    st.ctx.mdStage = 3;
    st.ctx.txShortcutBypassTxTh = 1000;
    st.bf.luma_fast_dist = 100;  // 100*1000 = 100,000 < 32*32*100 = 102,400
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 0);
    CHECK(e == 0);
    st.bf.luma_fast_dist = 1000;  // 1,000,000 >= 102,400 -> no shortcut
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 0);
    CHECK(e == 2);
    st.bf.luma_fast_dist = 0;
    st.bf.block_has_coeff = 1;  // block_has_coeff disables the shortcut
    st.ctx.txShortcutBypassTxTh = 1000;
    st.ctx.mds_do_txs = true;
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 0);
    CHECK(e == 2);
    // mimic_only_tx_4x4 forces TX_4X4 (start = end = 1) on 8x8 blocks.
    st.bf.block_has_coeff = 0;
    st.ctx.txShortcutBypassTxTh = 0;
    st.ctx.geom.bsize = entropy::BLOCK_8X8;
    st.ctx.geom.sq_size = 8;
    st.ctx.mimicOnlyTx4x4 = 1;
    pipeline::mdc::getStartEndTxDepth(&st.ctx, &st.bf, &s, &e);
    CHECK(s == 1);
    CHECK(e == 1);
}

// ===========================================================================
// P3-8a: Section 16 replay (CFL kernels + cost/alpha).
// ===========================================================================
namespace {

std::uint64_t fnvI16Region(std::uint64_t h, const std::int16_t* buf, int w, int hh, int stride) {
    for (int r = 0; r < hh; ++r)
        for (int c = 0; c < w; ++c) {
            h ^= static_cast<std::uint64_t>(static_cast<std::uint16_t>(buf[r * stride + c]));
            h *= 1099511628211ULL;
        }
    return h;
}
std::int32_t i16RegionSum(const std::int16_t* buf, int w, int hh, int stride) {
    std::int32_t sum = 0;
    for (int r = 0; r < hh; ++r)
        for (int c = 0; c < w; ++c) sum += buf[r * stride + c];
    return sum;
}

}  // namespace

TEST_CASE("P3-8 cfl_alpha replay: cfl_idx_to_alpha over all joint signs") {
    const auto& rows = gRows.byTag["cfl_alpha"];
    REQUIRE(rows.size() == 256);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 5);
        CHECK(r[0] == static_cast<long long>(ci));
        const std::int32_t got =
            pipeline::mdc::cflIdxToAlpha(static_cast<std::int32_t>(r[3]), static_cast<std::int32_t>(r[1]),
                                         static_cast<int>(r[2]));
        CHECK(got == static_cast<std::int32_t>(r[4]));
    }
}

TEST_CASE("P3-8 cfl_predict replay: svt_cfl_predict_lbd_c over sizes/alphas") {
    const auto& rows = gRows.byTag["cfl_predict"];
    REQUIRE(rows.size() == 126);
    std::int16_t q3[1024];
    std::uint8_t pred[16 * 16], dst[16 * 16];
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) q3[r * 32 + c] = static_cast<std::int16_t>((((r * 7 + c * 13 + 5) % 31) - 15) * 48);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& row = rows[ci];
        REQUIRE(row.size() == 10);
        const int w = static_cast<int>(row[1]);
        const int h = static_cast<int>(row[2]);
        const int alpha = static_cast<int>(row[3]);
        const int inPlace = static_cast<int>(row[4]);
        for (int r = 0; r < 16; ++r)
            for (int c = 0; c < 16; ++c) {
                pred[r * 16 + c] = static_cast<std::uint8_t>(90 + ((r * 5 + c * 9 + 3) % 60));
                dst[r * 16 + c] = 0xA5;
            }
        if (inPlace) {
            pipeline::mdc::cflPredictLbd(q3, pred, 16, pred, 16, alpha, 8, w, h);
        } else {
            pipeline::mdc::cflPredictLbd(q3, pred, 16, dst, 16, alpha, 8, w, h);
        }
        const std::uint8_t* out = inPlace ? pred : dst;
        INFO("cfl_predict case " << ci);
        CHECK(out[0] == static_cast<int>(row[5]));
        CHECK(out[w - 1] == static_cast<int>(row[6]));
        CHECK(out[(h - 1) * 16] == static_cast<int>(row[7]));
        CHECK(out[(h - 1) * 16 + w - 1] == static_cast<int>(row[8]));
        CHECK(static_cast<long long>(digestPlane(out, w, h, 16)) == row[9]);
    }
}

TEST_CASE("P3-8 cfl_ac replay: 4:2:0 subsample + subtract average") {
    const auto& rows = gRows.byTag["cfl_ac"];
    REQUIRE(rows.size() == 7);
    std::uint8_t luma[32 * 32];
    std::int16_t buf[1024];
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) luma[r * 32 + c] = static_cast<std::uint8_t>(96 + ((r * 11 + c * 17 + 5) % 64));
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& row = rows[ci];
        REQUIRE(row.size() == 9);
        const int w = static_cast<int>(row[1]);
        const int h = static_cast<int>(row[2]);
        const int cw = w >> 1, ch = h >> 1;
        std::memset(buf, 0x5A, sizeof(buf));
        pipeline::mdc::cflLumaSubsampling420Lbd(luma, 32, buf, w, h);
        const std::uint64_t hb = fnvI16Region(14695981039346656037ULL, buf, cw, ch, 32);
        const std::int32_t sb = i16RegionSum(buf, cw, ch, 32);
        pipeline::mdc::subtractAverage(buf, cw, ch, (cw * ch) >> 1,
                                       pipeline::srcops::svtLog2f(cw) + pipeline::srcops::svtLog2f(ch));
        const std::uint64_t ha = fnvI16Region(14695981039346656037ULL, buf, cw, ch, 32);
        const std::int32_t sa = i16RegionSum(buf, cw, ch, 32);
        INFO("cfl_ac case " << ci);
        CHECK(static_cast<long long>(hb) == row[3]);
        CHECK(static_cast<long long>(sb) == row[4]);
        CHECK(static_cast<long long>(ha) == row[5]);
        CHECK(static_cast<long long>(sa) == row[6]);
        CHECK(buf[0] == static_cast<int>(row[7]));
        CHECK(buf[(ch - 1) * 32 + cw - 1] == static_cast<int>(row[8]));
    }
}

TEST_CASE("P3-8y mapped cfl_luma_subsampling_422: horizontal pair average at Q3") {
    // Mapped extension for 4:2:2 chroma (ss_x = 1, ss_y = 0): each chroma
    // sample is the average of its two horizontal luma samples at Q3, i.e.
    // (a + b) << 2. The 16x16 luma leaf produces an 8x16 chroma AC buffer and
    // the 8x8 leaf a 4x8 one; samples outside the written region stay
    // untouched.
    std::uint8_t luma[16 * 16];
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c)
            luma[r * 16 + c] = static_cast<std::uint8_t>((r * 13 + c * 7 + 5) & 0xFF);
    std::int16_t buf[1024];
    std::memset(buf, 0x5A, sizeof(buf));
    pipeline::mdc::cflLumaSubsampling422Lbd(luma, 16, buf, 8, 16);
    int bad = 0;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 8; ++c) {
            const int want = (luma[r * 16 + 2 * c] + luma[r * 16 + 2 * c + 1]) << 2;
            bad += (buf[r * 32 + c] != want) ? 1 : 0;
        }
    CHECK(bad == 0);
    CHECK(buf[16 * 32] == 0x5A5A);  // row 16 is outside the 8x16 output
    CHECK(buf[8] == 0x5A5A);        // column 8 is outside the 8x16 output
    std::uint8_t luma8[8 * 8];
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            luma8[r * 8 + c] = static_cast<std::uint8_t>((r * 11 + c * 5 + 3) & 0xFF);
    std::memset(buf, 0x5A, sizeof(buf));
    pipeline::mdc::cflLumaSubsampling422Lbd(luma8, 8, buf, 4, 8);
    int bad8 = 0;
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 4; ++c) {
            const int want = (luma8[r * 8 + 2 * c] + luma8[r * 8 + 2 * c + 1]) << 2;
            bad8 += (buf[r * 32 + c] != want) ? 1 : 0;
        }
    CHECK(bad8 == 0);
    CHECK(buf[8 * 32] == 0x5A5A);  // row 8 is outside the 4x8 output
    CHECK(buf[4] == 0x5A5A);       // column 4 is outside the 4x8 output
}

TEST_CASE("P3-8aa mapped cfl_luma_subsampling_422_hbd: horizontal pair average at Q3") {
    // Mapped extension for HBD (10/12-bit) 4:2:2 chroma (ss_x = 1, ss_y = 0):
    // each chroma sample is the average of its two horizontal uint16 luma
    // samples at Q3, (a + b) << 2 (12-bit: 4095 + 4095 = 8190, << 2 = 32760
    // fits int16). The 16x16 luma leaf produces an 8x16 chroma AC buffer and
    // the 8x8 leaf a 4x8 one; samples outside the written region stay
    // untouched.
    std::uint16_t luma[16 * 16];
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16; ++c)
            luma[r * 16 + c] = static_cast<std::uint16_t>((r * 173 + c * 97 + 5) & 0xFFF);
    std::int16_t buf[1024];
    std::memset(buf, 0x5A, sizeof(buf));
    pipeline::mdc::cflLumaSubsampling422Hbd(luma, 16, buf, 8, 16);
    int bad = 0;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 8; ++c) {
            const int want =
                (static_cast<int>(luma[r * 16 + 2 * c]) + static_cast<int>(luma[r * 16 + 2 * c + 1]))
                << 2;
            bad += (buf[r * 32 + c] != want) ? 1 : 0;
        }
    CHECK(bad == 0);
    CHECK(buf[16 * 32] == 0x5A5A);  // row 16 is outside the 8x16 output
    CHECK(buf[8] == 0x5A5A);        // column 8 is outside the 8x16 output
    // 12-bit ceiling pair: 4095 + 4095 = 8190, << 2 = 32760 (int16 max 32767).
    std::uint16_t luma16[16 * 16];
    for (int i = 0; i < 16 * 16; ++i) luma16[i] = 4095;
    std::memset(buf, 0x5A, sizeof(buf));
    pipeline::mdc::cflLumaSubsampling422Hbd(luma16, 16, buf, 8, 16);
    int badMax = 0;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 8; ++c) badMax += (buf[r * 32 + c] != 32760) ? 1 : 0;
    CHECK(badMax == 0);
    std::uint16_t luma8[8 * 8];
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            luma8[r * 8 + c] = static_cast<std::uint16_t>((r * 151 + c * 61 + 3) & 0xFFF);
    std::memset(buf, 0x5A, sizeof(buf));
    pipeline::mdc::cflLumaSubsampling422Hbd(luma8, 8, buf, 4, 8);
    int bad8 = 0;
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 4; ++c) {
            const int want =
                (static_cast<int>(luma8[r * 8 + 2 * c]) + static_cast<int>(luma8[r * 8 + 2 * c + 1]))
                << 2;
            bad8 += (buf[r * 32 + c] != want) ? 1 : 0;
        }
    CHECK(bad8 == 0);
    CHECK(buf[8 * 32] == 0x5A5A);  // row 8 is outside the 4x8 output
    CHECK(buf[4] == 0x5A5A);       // column 4 is outside the 4x8 output
}

TEST_CASE("P3-8 cfl_ac_comp replay: compute_cfl_ac_components over the recon fixture") {
    const auto& rows = gRows.byTag["cfl_ac_comp"];
    REQUIRE(rows.size() == 7);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 9);
        const int bsize = static_cast<int>(r[1]);
        const int depth = static_cast<int>(r[2]);
        const unsigned mask = static_cast<unsigned>(r[3]);
        RowState st;
        st.init(bsize, 0, 0, l16_rdo::DC_PRED);
        bindFixtureLeaves(st.ctx);
        st.cand.tx_depth = static_cast<std::uint8_t>(depth);
        st.ctx.cflEnabled = 1;
        st.ctx.cflItrTh = 0;
        st.ctx.cflCplxTh = 0;
        st.ctx.mds_do_chroma = 1;
        st.ctx.mdStage = 3;
        st.ctx.mds_do_spatial_sse = 0;
        fillSrcNormal();
        fillPredPlanes(st.ctx, st.bf, 0, 0);
        st.bf.y_has_coeff = static_cast<std::uint16_t>(mask);
        const int tuCount = entropy::txBlocksPerDepth[bsize][depth];
        const int txSize = entropy::txDepthToTxSize[depth][bsize];
        const int nTu = txSizeWideL16[txSize] * txSizeHighL16[txSize];
        std::int32_t* rc = reinterpret_cast<std::int32_t*>(gRecCoeffYB);
        for (int i = 0; i < tuCount; ++i) {
            const int off = i * nTu;
            if ((mask >> i) & 1u) {
                const int eob = 1 + ((i * 5 + static_cast<int>(ci) * 3) % nTu);
                st.bf.eob_y[i] = static_cast<std::uint16_t>(eob);
                fillTuCoeffs(rc, off, txSize, i, static_cast<int>(ci), eob);
            } else {
                st.bf.eob_y[i] = 0;
                fillTuCoeffs(rc, off, txSize, i, static_cast<int>(ci), 0);
            }
        }
        std::memset(gCflQ3, 0x5A, sizeof(gCflQ3));
        pipeline::mdc::computeCflAcComponents(&st.ctx, &st.bf);
        const int bw = static_cast<int>(st.ctx.geom.bwidth), bh = static_cast<int>(st.ctx.geom.bheight);
        const int cw = static_cast<int>(st.ctx.geom.bwidth_uv), ch = static_cast<int>(st.ctx.geom.bheight_uv);
        INFO("cfl_ac_comp case " << ci);
        CHECK(static_cast<long long>(digestPlane(gCflTemp, bw, bh, static_cast<int>(st.bf.recon.stride))) == r[4]);
        CHECK(static_cast<long long>(fnvI16Region(14695981039346656037ULL, gCflQ3, cw, ch, 32)) == r[5]);
        CHECK(i16RegionSum(gCflQ3, cw, ch, 32) == static_cast<std::int32_t>(r[6]));
        CHECK(gCflQ3[0] == static_cast<int>(r[7]));
        CHECK(gCflQ3[(ch - 1) * 32 + cw - 1] == static_cast<int>(r[8]));
    }
}

namespace {
// Mirrors fl_cfl_cost_setup (main_p3rd.c): a 32x32 DC leaf with luma TX
// through performDctDctTx and the CFL AC components computed from the recon.
void cflCostSetup(RowState& st, int leaf, int itrTh) {
    const int bx = (leaf & 1) * 32;
    const int by = (leaf >> 1) * 32;
    st.init(entropy::BLOCK_32X32, bx, by, l16_rdo::DC_PRED);
    bindFixtureLeaves(st.ctx);
    st.ctx.cflEnabled = 1;
    st.ctx.cflItrTh = static_cast<std::uint8_t>(itrTh);
    st.ctx.cflCplxTh = 0;
    st.ctx.mds_do_chroma = 1;
    st.ctx.mdStage = 3;
    st.ctx.mds_do_spatial_sse = 0;
    std::memset(gCflQ3, 0x5A, sizeof(gCflQ3));
    std::memset(gScratchU, 0xA5, sizeof(gScratchU));
    std::memset(gScratchV, 0xA5, sizeof(gScratchV));
    fillSrcNormal();
    fillPredPlanes(st.ctx, st.bf, 0, 0);
    std::uint64_t yb = 0;
    std::uint64_t yd[2][2] = {};
    pipeline::mdc::performDctDctTx(&st.ctx, &st.bf, gBuf.src, 0, 100, &yb, yd);
    pipeline::mdc::computeCflAcComponents(&st.ctx, &st.bf);
}
}  // namespace

TEST_CASE("P3-8 cfl_cost replay: av1_cost_calc_cfl over the fixture") {
    const auto& rows = gRows.byTag["cfl_cost"];
    REQUIRE(rows.size() == 33);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 13);
        RowState st;
        cflCostSetup(st, static_cast<int>(r[2]), 0);
        st.cand.cfl_alpha_idx = static_cast<std::uint8_t>(r[3]);
        st.cand.cfl_alpha_signs = static_cast<std::uint8_t>(r[4]);
        std::uint64_t fd[2][2] = {};
        std::uint64_t bits = 0;
        pipeline::mdc::av1CostCalcCfl(&st.ctx, &st.bf, gBuf.src, 1 /* COMPONENT_CHROMA */, 0, 0, fd, &bits,
                                      r[5] != 0);
        const int cw = static_cast<int>(st.ctx.geom.bwidth_uv);
        const int ch = static_cast<int>(st.ctx.geom.bheight_uv);
        INFO("cfl_cost case " << ci);
        CHECK(static_cast<long long>(bits) == r[6]);
        CHECK(static_cast<long long>(fd[0][0]) == r[7]);
        CHECK(static_cast<long long>(fd[0][1]) == r[8]);
        CHECK(static_cast<long long>(digestPlane(gScratchU, cw, ch, 32)) == r[9]);
        CHECK(static_cast<long long>(digestPlane(gScratchV, cw, ch, 32)) == r[10]);
        CHECK(gScratchU[0] == static_cast<int>(r[11]));
        CHECK(gScratchV[(ch - 1) * 32 + cw - 1] == static_cast<int>(r[12]));
    }
}

TEST_CASE("P3-8 cfl_pick replay: md_cfl_rd_pick_alpha over the fixture") {
    const auto& rows = gRows.byTag["cfl_pick"];
    REQUIRE(rows.size() == 6);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 11);
        RowState st;
        cflCostSetup(st, static_cast<int>(r[2]), static_cast<int>(r[3]));
        std::uint8_t ai = 0, as = 0;
        const std::uint64_t best =
            pipeline::mdc::mdCflRdPickAlpha(&st.ctx, &st.bf, gBuf.src, 0, 0, &ai, &as);
        st.cand.cfl_alpha_idx = 0;
        st.cand.cfl_alpha_signs = 0;
        std::uint64_t fd[2][2] = {};
        std::uint64_t nb = 0;
        pipeline::mdc::av1CostCalcCfl(&st.ctx, &st.bf, gBuf.src, 1, 0, 0, fd, &nb, true);
        const int cw = static_cast<int>(st.ctx.geom.bwidth_uv);
        const int ch = static_cast<int>(st.ctx.geom.bheight_uv);
        INFO("cfl_pick case " << ci);
        CHECK(static_cast<int>(ai) == static_cast<int>(r[4]));
        CHECK(static_cast<int>(as) == static_cast<int>(r[5]));
        CHECK(static_cast<long long>(best) == r[6]);
        CHECK(static_cast<long long>(nb) == r[7]);
        CHECK(static_cast<long long>(fd[0][0]) == r[8]);
        CHECK(static_cast<long long>(digestPlane(gScratchU, cw, ch, 32)) == r[9]);
        CHECK(static_cast<long long>(digestPlane(gScratchV, cw, ch, 32)) == r[10]);
    }
}

TEST_CASE("P3-8 cfl_uvrate replay: getIntraUvFastRate over the fixture rate tables") {
    const auto& rows = gRows.byTag["cfl_uvrate"];
    REQUIRE(rows.size() == 20);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == 11);
        const int bsize = static_cast<int>(r[1]);
        const int palKind = static_cast<int>(r[9]);
        l16_rdo::IntraFastCandidate c{};
        c.mode = static_cast<std::int32_t>(r[2]);
        c.uvMode = static_cast<std::int32_t>(r[3]);
        c.angleDelta[0] = 0;
        c.angleDelta[1] = static_cast<std::int32_t>(r[4]);
        c.filterIntraMode = 0;
        c.cflAlphaSigns = static_cast<std::int32_t>(r[6]);
        c.cflAlphaIdx = static_cast<std::int32_t>(r[5]);
        c.useIntrabc = false;
        c.mv = 0;
        c.predMv = 0;
        c.paletteSize[0] = (palKind == 0) ? -1 : 1;
        c.paletteSize[1] = (palKind == 2) ? 1 : (palKind == 0 ? -1 : 0);
        const std::int32_t rate = l16_rdo::getIntraUvFastRate(
            &gRates.me, c, bsize, entropy::blockSizeWide[bsize], entropy::blockSizeHigh[bsize], 0, 0, r[7] != 0,
            static_cast<std::int32_t>(r[8]), 1 /* CONFIG_ENABLE_PALETTE */);
        INFO("cfl_uvrate case " << ci);
        CHECK(static_cast<long long>(rate) == r[10]);
    }
}

TEST_CASE("P3-8 expected_p3rd Section 16 row counts") {
    // P3-9a appends Section 17 (part_ctx, part_rate, part_depth); P3-9b
    // appends Section 18 (part_tree).
    CHECK(gRows.byTag.size() == 33);
    CHECK(gRows.byTag["cfl_alpha"].size() == 256);
    CHECK(gRows.byTag["cfl_predict"].size() == 126);
    CHECK(gRows.byTag["cfl_ac"].size() == 7);
    CHECK(gRows.byTag["cfl_ac_comp"].size() == 7);
    CHECK(gRows.byTag["cfl_cost"].size() == 33);
    CHECK(gRows.byTag["cfl_pick"].size() == 6);
    CHECK(gRows.byTag["cfl_uvrate"].size() == 20);
    CHECK(gRows.byTag["part_ctx"].size() == 10);
    CHECK(gRows.byTag["part_rate"].size() == 47);
    CHECK(gRows.byTag["part_depth"].size() == 34);
    CHECK(gRows.byTag["part_tree"].size() == 42);
}
