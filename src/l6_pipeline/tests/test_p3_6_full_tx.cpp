// P3-6: compiled-SVT replay for the TX search surface
// (product_coding_loop.c:4059-4071 get_end_tx_depth, :4475-4503
// search_dct_dct_only, :5222-5371 perform_tx_partitioning, :6635-6674
// get_start_end_tx_depth, plus the depth-1/2 candidate-buffer helpers
// init_tx_cand_bf / update_tx_cand_bf and the DCT-only tx_type_search arm).
//
// Oracle: tools/golden_gen/expected_p3rd.txt Section 13 tags tx_dct_only,
// tx_start_end, full_tx (golden_p3rd; svt_p3rd_gen.c verbatim extracts; see
// extract_p3rd.ps1 / p3rd_shims.h / main_p3rd.c). The TXT multi-type arms are
// gated (only DCT_DCT is reachable for the rows: mds_do_txt == 0 or an MDS3
// DCT-only shortcut), and the TXS rows are INTER + update_skip_ctx_dc_sign_ctx
// == 0 (the dc-sign neighbour-array writes are folded). The transform /
// quantize / inverse-transform leaves are the Section 11 fixture formulas;
// the rate tables are the default l7 coefficient/ext-tx tables plus the
// Section 1 skip/tx-size/txfm-partition formula values.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <entropy.h>
#include <transform.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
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

struct TxRates {
    MdRateEstimationContext me;
    FcTokenCdfs tok;
    FcSyntaxCdfs syn;
    FcSyntaxCdfs txfm;
};

TxRates gRates;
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
    for (int cat = 0; cat < 4; ++cat) {
        for (int c = 0; c < 3; ++c) {
            for (int d = 0; d <= 2; ++d)
                gRates.me.txSizeFacBits[cat][c][d] = 300 + cat * 41 + c * 13 + d * 5;
        }
    }
    for (int c = 0; c < 21; ++c) {
        gRates.me.txfmPartitionFacBits[c][0] = 400 + c * 11;
        gRates.me.txfmPartitionFacBits[c][1] = 450 + c * 13;
    }
    return true;
}();

bool gTxOrgInit = [] {
    pipeline::buildTxOrg();
    return true;
}();

// ---------------------------------------------------------------------------
// The Section 11/13 fixture (identical formulas in main_p3rd.c).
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
std::uint8_t gLevelsBuf[TX_PAD_2D];
std::int8_t gCoeffContexts[kMaxTxSquare];

struct FlBuffers {
    PicBuf src, pred, residual, recon, quant, rec_coeff, tx_coeffs;
};
FlBuffers gBuf;

struct TxBuf {
    MdCand cand;
    MdCandBf bf;
    PicBuf pred, residual, recon, quant, rec_coeff;
    std::uint8_t predY[64 * 64], predU[32 * 32], predV[32 * 32];
    std::uint8_t resY[64 * 64 * 2], resU[32 * 32 * 2], resV[32 * 32 * 2];
    std::uint8_t recY[64 * 64], recU[32 * 32], recV[32 * 32];
    std::uint8_t quantY[64 * 64 * 4], recCoeffY[64 * 64 * 4];
};
TxBuf gTx1, gTx2;
std::uint8_t gAboveCtx[64], gLeftCtx[64];
std::uint8_t gTxfmTop[64], gTxfmLft[64];
pipeline::NeighborArrayUnit gTxfmNa;

void initTxBuf(TxBuf& t, int ys, int uvs) {
    t = TxBuf{};
    std::memset(t.predY, kSentinel, sizeof(t.predY));
    std::memset(t.predU, kSentinel, sizeof(t.predU));
    std::memset(t.predV, kSentinel, sizeof(t.predV));
    std::memset(t.resY, kSentinel, sizeof(t.resY));
    std::memset(t.resU, kSentinel, sizeof(t.resU));
    std::memset(t.resV, kSentinel, sizeof(t.resV));
    std::memset(t.recY, kSentinel, sizeof(t.recY));
    std::memset(t.recU, kSentinel, sizeof(t.recU));
    std::memset(t.recV, kSentinel, sizeof(t.recV));
    std::memset(t.quantY, kSentinel, sizeof(t.quantY));
    std::memset(t.recCoeffY, kSentinel, sizeof(t.recCoeffY));
    t.pred = PicBuf{};
    t.pred.buf = t.predY; t.pred.u_buf = t.predU; t.pred.v_buf = t.predV;
    t.pred.stride = ys; t.pred.u_stride = uvs; t.pred.v_stride = uvs;
    t.residual = PicBuf{};
    t.residual.buf = t.resY; t.residual.u_buf = t.resU; t.residual.v_buf = t.resV;
    t.residual.stride = ys; t.residual.u_stride = uvs; t.residual.v_stride = uvs;
    t.recon = PicBuf{};
    t.recon.buf = t.recY; t.recon.u_buf = t.recU; t.recon.v_buf = t.recV;
    t.recon.stride = ys; t.recon.u_stride = uvs; t.recon.v_stride = uvs;
    t.quant = PicBuf{};
    t.quant.buf = t.quantY; t.quant.u_buf = t.quantY; t.quant.v_buf = t.quantY;
    t.quant.stride = ys; t.quant.u_stride = ys; t.quant.v_stride = ys;
    t.rec_coeff = PicBuf{};
    t.rec_coeff.buf = t.recCoeffY; t.rec_coeff.u_buf = t.recCoeffY; t.rec_coeff.v_buf = t.recCoeffY;
    t.rec_coeff.stride = ys; t.rec_coeff.u_stride = ys; t.rec_coeff.v_stride = ys;
    t.bf.cand = &t.cand;
    t.bf.pred = t.pred;
    t.bf.residual = t.residual;
    t.bf.recon = t.recon;
    t.bf.quant = t.quant;
    t.bf.rec_coeff = t.rec_coeff;
}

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
        std::memset(gLevelsBuf, 0, sizeof(gLevelsBuf));
        std::memset(gCoeffContexts, 0, sizeof(gCoeffContexts));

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
        gBuf.rec_coeff.buf = gRecCoeffYB; gBuf.rec_coeff.u_buf = gRecCoeffUB;
        gBuf.rec_coeff.v_buf = gRecCoeffVB;
        gBuf.rec_coeff.stride = ys; gBuf.rec_coeff.u_stride = uvs; gBuf.rec_coeff.v_stride = uvs;
        gBuf.tx_coeffs = PicBuf{};
        gBuf.tx_coeffs.buf = gTxCoeffYB; gBuf.tx_coeffs.u_buf = gTxCoeffUB; gBuf.tx_coeffs.v_buf = gTxCoeffVB;
        gBuf.tx_coeffs.stride = ys; gBuf.tx_coeffs.u_stride = uvs; gBuf.tx_coeffs.v_stride = uvs;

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
        ctx.mds_do_txs = 0;
        ctx.mds_do_txt = 0;
        ctx.txsPrevDepthCoeffExitTh = 0;
        ctx.txsQuadrantThSf = 0;
        ctx.txsIntraClassMaxDepthSq = 2;
        ctx.txsIntraClassMaxDepthNsq = 2;
        ctx.txsInterClassMaxDepthSq = 2;
        ctx.txsInterClassMaxDepthNsq = 2;
        ctx.cand_bf_tx_depth_1 = nullptr;
        ctx.cand_bf_tx_depth_2 = nullptr;
        ctx.shape = 0;
        ctx.bypass_encdec = 0;
        ctx.fixed_partition = 0;
        ctx.pd_pass = 1;
        ctx.performMds1 = 1;
        ctx.spatialSseLevel = 2;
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
        ctx.skipCoeffCtx = 0;
        ctx.skipModeCtx = 0;
        ctx.blkSkipDecision = 0;
        ctx.txMode = 0;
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
        bf.block_has_coeff = 0;
        bf.y_has_coeff = 0;
        bf.u_has_coeff = 0;
        bf.v_has_coeff = 0;
        bf.cnt_nz_coeff = 0;
        bf.luma_fast_dist = 0;
        bf.valid_luma_pred = 0;
    }

    // P3-6: the depth-1/2 candidate buffers + txfm-context array.
    void txSetup() {
        initTxBuf(gTx1, gBuf.pred.stride, gBuf.pred.u_stride);
        initTxBuf(gTx2, gBuf.pred.stride, gBuf.pred.u_stride);
        ctx.cand_bf_tx_depth_1 = &gTx1.bf;
        ctx.cand_bf_tx_depth_2 = &gTx2.bf;
        std::memset(gAboveCtx, kSentinel, sizeof(gAboveCtx));
        std::memset(gLeftCtx, kSentinel, sizeof(gLeftCtx));
        for (int i = 0; i < 64; ++i) {
            gTxfmTop[i] = static_cast<std::uint8_t>((i * 7 + 3) & 0xFF);
            gTxfmLft[i] = static_cast<std::uint8_t>((i * 5 + 11) & 0xFF);
        }
        gTxfmNa = pipeline::NeighborArrayUnit{};
        gTxfmNa.left_array = gTxfmLft;
        gTxfmNa.top_array = gTxfmTop;
        gTxfmNa.granularity_log2 = 2;
        ctx.txfmContextArray = &gTxfmNa;
        ctx.aboveTxfmContext = gAboveCtx;
        ctx.leftTxfmContext = gLeftCtx;
    }

    void fillSrcTxBlock8() {
        const int bx = ctx.blk_org_x, by = ctx.blk_org_y;
        const int bw = static_cast<int>(geom.bwidth), bh = static_cast<int>(geom.bheight);
        const int leaf = (bx >> 5) + ((by >> 5) << 1);
        fillPredPlanes(ctx, bf, 1, 0);
        for (int r = 0; r < bh; ++r) {
            for (int c = 0; c < bw; ++c) {
                int delta = 0;
                if (r < 8 && c < 8) delta = (((r + c + leaf) & 1) ? 16 : -16);
                if ((r == 16 && c == 0) || (r == 0 && c == 16) || (r == 16 && c == 16) ||
                    (r == 8 && c == 8))
                    delta = 12;
                const int v = static_cast<int>(gPredYB[r * gBuf.pred.stride + c]) + delta;
                gSrcY[(by + r) * 64 + (bx + c)] = static_cast<std::uint8_t>(std::clamp(v, 0, 255));
            }
        }
        for (int r = 0; r < static_cast<int>(geom.bheight_uv); ++r) {
            for (int c = 0; c < static_cast<int>(geom.bwidth_uv); ++c) {
                gSrcU[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = gPredUB[r * gBuf.pred.u_stride + c];
                gSrcV[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = gPredVB[r * gBuf.pred.v_stride + c];
            }
        }
    }

    void fillSrcTxSmall() {
        const int bx = ctx.blk_org_x, by = ctx.blk_org_y;
        const int bw = static_cast<int>(geom.bwidth), bh = static_cast<int>(geom.bheight);
        const int leaf = (bx >> 5) + ((by >> 5) << 1);
        fillPredPlanes(ctx, bf, 1, 0);
        for (int r = 0; r < bh; ++r) {
            for (int c = 0; c < bw; ++c) {
                const int delta = ((r * 3 + c * 5 + leaf * 7) % 5) - 2;
                const int v = static_cast<int>(gPredYB[r * gBuf.pred.stride + c]) + delta;
                gSrcY[(by + r) * 64 + (bx + c)] = static_cast<std::uint8_t>(std::clamp(v, 0, 255));
            }
        }
        for (int r = 0; r < static_cast<int>(geom.bheight_uv); ++r) {
            for (int c = 0; c < static_cast<int>(geom.bwidth_uv); ++c) {
                gSrcU[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = gPredUB[r * gBuf.pred.u_stride + c];
                gSrcV[((by >> 1) + r) * 32 + ((bx >> 1) + c)] = gPredVB[r * gBuf.pred.v_stride + c];
            }
        }
    }
};

RowState gSt;

// tx_dct_only row: <case> <bsize> <txDepth> <isInter> <reducedTxSet>
//   <mdsDoTxt> <mdStage> <useTxShortcutsMds3> <performMds1> <bypassTxTh>
//   <blockHasCoeff> <lumaFastDist> <bwidth> <bheight> <qpIndex> <result>
TEST_CASE("P3-6 tx_dct_only replay") {
    const auto& v = gRows.byTag.at("tx_dct_only");
    REQUIRE(v.size() == 22);
    for (const auto& r : v) {
        const int bsize = static_cast<int>(r[1]);
        gSt.init(bsize, 0, 0, r[3] ? NEARESTMV : DC_PRED);
        gSt.geom.bsize = static_cast<entropy::BlockSize>(bsize);
        gSt.geom.bwidth = static_cast<std::uint32_t>(r[12]);
        gSt.geom.bheight = static_cast<std::uint32_t>(r[13]);
        gSt.ctx.geom = gSt.geom;
        gSt.ctx.qp_index = static_cast<std::uint8_t>(r[14]);
        gSt.ctx.mds_do_txt = static_cast<std::uint8_t>(r[5]);
        gSt.ctx.mdStage = static_cast<std::uint8_t>(r[6]);
        gSt.ctx.useTxShortcutsMds3 = static_cast<std::uint8_t>(r[7]);
        gSt.ctx.performMds1 = static_cast<std::uint8_t>(r[8]);
        gSt.ctx.txShortcutBypassTxTh = static_cast<std::uint32_t>(r[9]);
        gSt.ctx.reducedTxSet = static_cast<std::uint8_t>(r[4]);
        gSt.bf.block_has_coeff = static_cast<std::uint8_t>(r[10]);
        gSt.bf.luma_fast_dist = static_cast<std::uint64_t>(r[11]);
        const bool got =
            pipeline::mdc::searchDctDctOnly(gSt.ctx, gSt.bf, static_cast<std::uint8_t>(r[2]),
                                            static_cast<std::uint8_t>(r[3]));
        CHECK((got ? 1 : 0) == static_cast<int>(r[15]));
    }
}

// tx_start_end row: <case> <bsize> <blkOrgX> <blkOrgY> <alignedW> <alignedH>
//   <shape> <isIntraMode> <mdsDoTxs> <txsEnabled> <candTxDepth> <performMds1>
//   <mdStage> <bypassTxTh> <blockHasCoeff> <lumaFastDist> <bwidth> <bheight>
//   <qpIndex> <mimicOnlyTx4x4> <intraSq> <intraNsq> <interSq> <interNsq>
//   <startTxDepth> <endTxDepth>
TEST_CASE("P3-6 tx_start_end replay") {
    const auto& v = gRows.byTag.at("tx_start_end");
    REQUIRE(v.size() == 19);
    for (const auto& r : v) {
        const int bsize = static_cast<int>(r[1]);
        gSt.init(bsize, static_cast<int>(r[2]), static_cast<int>(r[3]), r[7] ? DC_PRED : NEARESTMV);
        gSt.geom.bsize = static_cast<entropy::BlockSize>(bsize);
        gSt.geom.bwidth = static_cast<std::uint32_t>(r[16]);
        gSt.geom.bheight = static_cast<std::uint32_t>(r[17]);
        gSt.geom.sq_size = static_cast<std::uint32_t>(r[16] > r[17] ? r[16] : r[17]);
        gSt.ctx.geom = gSt.geom;
        gSt.ctx.alignedWidth = static_cast<int>(r[4]);
        gSt.ctx.alignedHeight = static_cast<int>(r[5]);
        gSt.ctx.mimicOnlyTx4x4 = static_cast<std::uint8_t>(r[19]);
        gSt.ctx.shape = static_cast<std::uint8_t>(r[6]);
        gSt.ctx.qp_index = static_cast<std::uint8_t>(r[18]);
        gSt.ctx.txsEnabled = static_cast<std::uint8_t>(r[9]);
        gSt.ctx.mds_do_txs = static_cast<std::uint8_t>(r[8]);
        gSt.ctx.txsIntraClassMaxDepthSq = static_cast<std::uint8_t>(r[20]);
        gSt.ctx.txsIntraClassMaxDepthNsq = static_cast<std::uint8_t>(r[21]);
        gSt.ctx.txsInterClassMaxDepthSq = static_cast<std::uint8_t>(r[22]);
        gSt.ctx.txsInterClassMaxDepthNsq = static_cast<std::uint8_t>(r[23]);
        gSt.ctx.performMds1 = static_cast<std::uint8_t>(r[11]);
        gSt.ctx.mdStage = static_cast<std::uint8_t>(r[12]);
        gSt.ctx.txShortcutBypassTxTh = static_cast<std::uint32_t>(r[13]);
        gSt.bf.block_has_coeff = static_cast<std::uint8_t>(r[14]);
        gSt.bf.luma_fast_dist = static_cast<std::uint64_t>(r[15]);
        gSt.cand.tx_depth = static_cast<std::uint8_t>(r[10]);
        std::uint8_t start = 0xAA, end = 0xAA;
        pipeline::mdc::getStartEndTxDepth(&gSt.ctx, &gSt.bf, &start, &end);
        CHECK(static_cast<int>(start) == static_cast<int>(r[24]));
        CHECK(static_cast<int>(end) == static_cast<int>(r[25]));
    }
}

// full_tx row: 30 inputs + 37 outputs (order in main_p3rd.c emit_full_tx).
TEST_CASE("P3-6 full_tx replay") {
    const auto& v = gRows.byTag.at("full_tx");
    REQUIRE(v.size() == 27);
    for (const auto& r : v) {
        INFO("full_tx case ", static_cast<int>(r[0]));
        const int leaf = static_cast<int>(r[1]);
        const int bsize = static_cast<int>(r[2]);
        const int mode = static_cast<int>(r[3]);
        const int yStride = (bsize == entropy::BLOCK_64X64) ? 64 : 32;
        const int bx = (bsize == entropy::BLOCK_64X64) ? 0 : (leaf & 1) * 32;
        const int by = (bsize == entropy::BLOCK_64X64) ? 0 : (leaf >> 1) * 32;
        gSt.init(bsize, bx, by, mode);
        gSt.txSetup();
        gSt.ctx.fullLoopLeaves.estimateTransformFn = &fixtureEstimate;
        gSt.ctx.fullLoopLeaves.quantizeInvQuantizeFn = &fixtureQuantize;
        gSt.ctx.fullLoopLeaves.invTransformReconFn = &fixtureInvRecon;
        gSt.ctx.fullLoopLeafUser = nullptr;
        gSt.cand.ref_frame[0] = 1;  // LAST_FRAME
        gSt.cand.ref_frame[1] = -1;
        std::memset(gSrcY, 0, sizeof(gSrcY));
        std::memset(gSrcU, 0, sizeof(gSrcU));
        std::memset(gSrcV, 0, sizeof(gSrcV));
        const int srcMode = static_cast<int>(r[26]);
        if (srcMode == 0) {
            fillSrcNormal();
        } else if (srcMode == 1) {
            fillPredPlanes(gSt.ctx, gSt.bf, 1, 0);
            const int bw = static_cast<int>(gSt.geom.bwidth), bh = static_cast<int>(gSt.geom.bheight);
            const int buv = static_cast<int>(gSt.geom.bwidth_uv), bhv = static_cast<int>(gSt.geom.bheight_uv);
            for (int rr = 0; rr < bh; ++rr)
                for (int cc = 0; cc < bw; ++cc)
                    gSrcY[(by + rr) * 64 + (bx + cc)] = gPredYB[rr * gBuf.pred.stride + cc];
            for (int rr = 0; rr < bhv; ++rr)
                for (int cc = 0; cc < buv; ++cc) {
                    gSrcU[((by >> 1) + rr) * 32 + ((bx >> 1) + cc)] =
                        gPredUB[rr * gBuf.pred.u_stride + cc];
                    gSrcV[((by >> 1) + rr) * 32 + ((bx >> 1) + cc)] =
                        gPredVB[rr * gBuf.pred.v_stride + cc];
                }
        } else if (srcMode == 3) {
            gSt.fillSrcTxBlock8();
        } else {
            gSt.fillSrcTxSmall();
        }
        gSt.ctx.mds_do_chroma = static_cast<std::uint8_t>(r[4]);
        gSt.ctx.mds_do_txt = static_cast<std::uint8_t>(r[5]);
        gSt.ctx.txMode = static_cast<std::uint8_t>(r[6]);
        gSt.ctx.txsEnabled = static_cast<std::uint8_t>(r[7]);
        gSt.ctx.mds_do_txs = static_cast<std::uint8_t>(r[8]);
        gSt.ctx.txsInterClassMaxDepthSq = static_cast<std::uint8_t>(r[9]);
        gSt.ctx.txsInterClassMaxDepthNsq = static_cast<std::uint8_t>(r[10]);
        gSt.ctx.shape = static_cast<std::uint8_t>(r[11]);
        gSt.ctx.performMds1 = static_cast<std::uint8_t>(r[12]);
        gSt.ctx.mdStage = static_cast<std::uint8_t>(r[13]);
        gSt.ctx.txShortcutBypassTxTh = static_cast<std::uint32_t>(r[14]);
        gSt.bf.block_has_coeff = static_cast<std::uint8_t>(r[15]);
        gSt.bf.luma_fast_dist = static_cast<std::uint64_t>(r[16]);
        gSt.ctx.txsPrevDepthCoeffExitTh = static_cast<std::uint8_t>(r[17]);
        gSt.ctx.txsQuadrantThSf = static_cast<std::uint32_t>(r[18]);
        gSt.ctx.useTxShortcutsMds3 = static_cast<std::uint8_t>(r[19]);
        gSt.ctx.txShortcutApplyPfOnCoeffs = static_cast<std::uint8_t>(r[20]);
        gSt.ctx.mimicOnlyTx4x4 = static_cast<std::uint8_t>(r[21]);
        gSt.ctx.mds_do_spatial_sse = static_cast<std::uint8_t>(r[22]);
        gSt.ctx.skipCoeffCtx = static_cast<std::uint8_t>(r[23]);
        gSt.ctx.skipModeCtx = static_cast<std::uint8_t>(r[23]);
        gSt.ctx.blkSkipDecision = static_cast<std::uint8_t>(r[24]);
        gSt.cand.skip_mode_allowed = static_cast<std::uint8_t>(r[25]);
        gSt.ctx.coeffRateEstLvl = static_cast<std::uint8_t>(r[27]);
        gSt.ctx.full_lambda_md[0] = static_cast<std::uint32_t>(r[28]);
        gSt.ctx.full_lambda_md[1] = static_cast<std::uint32_t>(r[28]);
        gSt.ctx.qp_index = static_cast<std::uint8_t>(r[29]);
        gSt.bf.fast_luma_rate = 100 + leaf * 11;
        gSt.bf.fast_chroma_rate = 40 + leaf * 7;
        if (!gSt.ctx.mds_do_chroma) {
            fillPredPlanes(gSt.ctx, gSt.bf, 1, 7);
            gSt.bf.valid_luma_pred = 1;
        } else {
            fillPredPlanes(gSt.ctx, gSt.bf, 1, 0);
        }
        const std::uint32_t inputOrigin = static_cast<std::uint32_t>(by * 64 + bx);
        pipeline::mdc::fullLoopCore(&gSt.ctx, &gSt.bf, gBuf.src, inputOrigin);

        CHECK(static_cast<long long>(gSt.bf.eob_y[0]) == r[30]);
        CHECK(static_cast<long long>(gSt.bf.eob_u[0]) == r[31]);
        CHECK(static_cast<long long>(gSt.bf.eob_v[0]) == r[32]);
        CHECK(static_cast<long long>(gSt.fullCost) == r[33]);
        CHECK(static_cast<long long>(gSt.bf.total_rate) == r[34]);
        CHECK(static_cast<long long>(gSt.bf.full_dist) == r[35]);
        CHECK(static_cast<long long>(gSt.cand.skip_mode) == r[36]);
        CHECK(static_cast<long long>(gSt.bf.block_has_coeff) == r[37]);
        CHECK(static_cast<long long>(gSt.bf.y_has_coeff) == r[38]);
        CHECK(static_cast<long long>(gSt.bf.u_has_coeff) == r[39]);
        CHECK(static_cast<long long>(gSt.bf.v_has_coeff) == r[40]);
        CHECK(static_cast<long long>(gSt.bf.cnt_nz_coeff) == r[41]);
        CHECK(static_cast<long long>(gSt.cand.tx_depth) == r[42]);
        CHECK(static_cast<long long>(gSt.bf.transform_type[0]) == r[43]);
        CHECK(static_cast<long long>(gSt.bf.transform_type_uv) == r[44]);
        CHECK(static_cast<long long>(gSt.bf.quant_dc_y[0]) == r[45]);
        CHECK(static_cast<long long>(digestPlane(gReconYB, 32, 32, yStride)) == r[46]);
        CHECK(static_cast<long long>(digestPlane(gReconUB, 16, 16, gBuf.recon.u_stride)) == r[47]);
        CHECK(static_cast<long long>(digestPlane(gReconVB, 16, 16, gBuf.recon.v_stride)) == r[48]);
        CHECK(static_cast<long long>(digestPlane(gQuantYB, yStride, yStride, gBuf.quant.stride)) == r[49]);
        CHECK(static_cast<long long>(digestPlane(gRecCoeffYB, yStride, yStride, gBuf.rec_coeff.stride)) ==
              r[50]);
        for (int i = 0; i < 8; ++i) {
            CHECK(static_cast<long long>(gAboveCtx[i]) == r[51 + i]);
            CHECK(static_cast<long long>(gLeftCtx[i]) == r[59 + i]);
        }
    }
}

}  // namespace
