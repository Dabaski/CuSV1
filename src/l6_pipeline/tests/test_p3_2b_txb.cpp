// P3-2b: compiled-SVT replay for the rd_cost.c coefficient-cost chain
// (svt_aom_txb_estimate_coeff_bits_pd0 + svt_aom_txb_estimate_coeff_bits).
//
// Oracle: tools/golden_gen/expected_p3rd.txt (golden_p3rd, built from
// svt_p3rd_gen.c = verbatim rd_cost.c / coefficients.c / encode_txb_ref_c.c /
// cabac_context_model.c / md_rate_estimation.c extracts; see extract_p3rd.ps1
// and p3rd_shims.h). The oracle world's rate tables are the DEFAULT tables:
// token CDFs from svt_av1_default_coef_probs(qindex) + the default ext-tx
// CDFs, fed through the reference svt_aom_estimate_coefficients_rate and
// svt_aom_get_syntax_rate_from_cdf. This test builds the port's default tables
// from the real l7 default context (entropy::initDefaultEcFrameContext +
// l16_rdo::estimateCoefficientsRate + the port's ext-tx fill), reconstructs
// the same LCG coefficient buffers/eob/contexts rows, and calls
// l16_rdo::txbEstimateCoeffBits / txbEstimateCoeffBitsPd0.
//
// The test lives in l6_pipeline because only this target links both
// av1_entropy (the l7 default CDFs) and av1_rdo (the coefficient chain).
#include <doctest.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <entropy.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "rate_est.h"
#include "rd_cost.h"
#pragma warning(pop)

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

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

using namespace l16_rdo;

constexpr std::uint64_t kSentinel = 0x5A5A5A5AA5A5A5A5ULL;

// Default rate tables for one qindex: l7 default CDFs -> l16_rdo tables, the
// same derivation the oracle's init_default_rate_tables() runs on the
// reference side.
struct Defaults {
    MdRateEstimationContext me;
    FcTokenCdfs tok;
    FcSyntaxCdfs syn;
};

void buildDefaults(Defaults* d, int qindex) {
    std::memset(d, 0, sizeof(*d));
    entropy::EcFrameContext ec;
    std::memset(&ec, 0, sizeof(ec));
    entropy::initDefaultEcFrameContext(&ec, qindex);
    std::memcpy(d->tok.eobFlagCdf16, ec.eob_flag_cdf16, sizeof(d->tok.eobFlagCdf16));
    std::memcpy(d->tok.eobFlagCdf32, ec.eob_flag_cdf32, sizeof(d->tok.eobFlagCdf32));
    std::memcpy(d->tok.eobFlagCdf64, ec.eob_flag_cdf64, sizeof(d->tok.eobFlagCdf64));
    std::memcpy(d->tok.eobFlagCdf128, ec.eob_flag_cdf128, sizeof(d->tok.eobFlagCdf128));
    std::memcpy(d->tok.eobFlagCdf256, ec.eob_flag_cdf256, sizeof(d->tok.eobFlagCdf256));
    std::memcpy(d->tok.eobFlagCdf512, ec.eob_flag_cdf512, sizeof(d->tok.eobFlagCdf512));
    std::memcpy(d->tok.eobFlagCdf1024, ec.eob_flag_cdf1024, sizeof(d->tok.eobFlagCdf1024));
    std::memcpy(d->tok.txbSkipCdf, ec.txb_skip_cdf, sizeof(d->tok.txbSkipCdf));
    std::memcpy(d->tok.coeffBaseEobCdf, ec.coeff_base_eob_cdf, sizeof(d->tok.coeffBaseEobCdf));
    std::memcpy(d->tok.coeffBaseCdf, ec.coeff_base_cdf, sizeof(d->tok.coeffBaseCdf));
    std::memcpy(d->tok.eobExtraCdf, ec.eob_extra_cdf, sizeof(d->tok.eobExtraCdf));
    std::memcpy(d->tok.dcSignCdf, ec.dc_sign_cdf, sizeof(d->tok.dcSignCdf));
    std::memcpy(d->tok.coeffBrCdf, ec.coeff_br_cdf, sizeof(d->tok.coeffBrCdf));
    estimateCoefficientsRate(&d->me, &d->tok);
    std::memcpy(d->syn.inter_ext_tx_cdf, ec.inter_ext_tx_cdf, sizeof(d->syn.inter_ext_tx_cdf));
    std::memcpy(d->syn.intra_ext_tx_cdf, ec.intra_ext_tx_cdf, sizeof(d->syn.intra_ext_tx_cdf));
    for (int i = TX_4X4; i < EXT_TX_SIZES; ++i) {
        for (int s = 1; s < EXT_TX_SETS_INTER; ++s) {
            if (useInterExtTxForTxsize[s][i]) {
                getSyntaxRateFromCdf(d->me.interTxTypeFacBits[s][i], ec.inter_ext_tx_cdf[s][i],
                                     av1ExtTxInv[av1ExtTxSetIdxToType[1][s]]);
            }
        }
        for (int s = 1; s < EXT_TX_SETS_INTRA; ++s) {
            if (useIntraExtTxForTxsize[s][i]) {
                for (int j = 0; j < INTRA_MODES; ++j) {
                    getSyntaxRateFromCdf(d->me.intraTxTypeFacBits[s][i][j], ec.intra_ext_tx_cdf[s][i][j],
                                         av1ExtTxInv[av1ExtTxSetIdxToType[0][s]]);
                }
            }
        }
    }
}

// The LCG coefficient-buffer fixture, identical to main_p3rd.c.
std::uint32_t txbLcg(std::uint32_t* s) {
    *s = *s * 1664525u + 1013904223u;
    return *s;
}

int txbNumCoeffs(int txSize) {
    return getTxbWide(txSize) * getTxbHigh(txSize);
}

void fillTxbCoeff(std::uint8_t* buf, int origin, int txSize, int txType, int eob, std::uint32_t seed) {
    const int n = txbNumCoeffs(txSize);
    std::int32_t* c = reinterpret_cast<std::int32_t*>(buf + origin * sizeof(std::int32_t));
    std::uint32_t s = seed;
    for (int i = 0; i < n; ++i) {
        std::uint32_t r = txbLcg(&s);
        std::int32_t mag = (std::int32_t)((r >> 2) % 24u);
        if ((r & 3u) == 0u) mag = 0;
        c[i] = ((r >> 8) & 1u) ? -mag : mag;
    }
    if (eob > 0) {
        const std::int16_t* scan = getScanOrder(txSize, txType).scan;
        const int pos = scan[eob - 1];
        if (c[pos] == 0) c[pos] = (eob & 1) ? 5 : -3;
    }
}

// The canonical CDF-state hash for allow_update_cdf rows, identical to
// main_p3rd.c's hash_txb_cdfs() (FNV-1a 64 over the token + ext-tx families in
// fixed order). The port splits the reference FRAME_CONTEXT into
// FcSyntaxCdfs (ext-tx) + FcTokenCdfs (token).
void fnv16(std::uint64_t* h, const AomCdfProb* p, int n) {
    for (int i = 0; i < n; ++i) {
        *h ^= (std::uint64_t)p[i];
        *h *= 1099511628211ULL;
    }
}

std::uint64_t hashTxbCdfs(const FcSyntaxCdfs& syn, const FcTokenCdfs& tok) {
    std::uint64_t h = 14695981039346656037ULL;
    fnv16(&h, &syn.inter_ext_tx_cdf[0][0][0], EXT_TX_SETS_INTER * EXT_TX_SIZES * CDF_SIZE(TX_TYPES));
    fnv16(&h, &syn.intra_ext_tx_cdf[0][0][0][0], EXT_TX_SETS_INTRA * EXT_TX_SIZES * INTRA_MODES * CDF_SIZE(TX_TYPES));
    fnv16(&h, &tok.eobFlagCdf16[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(5));
    fnv16(&h, &tok.eobFlagCdf32[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(6));
    fnv16(&h, &tok.eobFlagCdf64[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(7));
    fnv16(&h, &tok.eobFlagCdf128[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(8));
    fnv16(&h, &tok.eobFlagCdf256[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(9));
    fnv16(&h, &tok.eobFlagCdf512[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(10));
    fnv16(&h, &tok.eobFlagCdf1024[0][0][0], PLANE_TYPES * 2 * CDF_SIZE(11));
    fnv16(&h, &tok.txbSkipCdf[0][0][0], L16_TX_SIZES * TXB_SKIP_CONTEXTS * CDF_SIZE(2));
    fnv16(&h, &tok.coeffBaseEobCdf[0][0][0][0], L16_TX_SIZES * PLANE_TYPES * SIG_COEF_CONTEXTS_EOB * CDF_SIZE(3));
    fnv16(&h, &tok.coeffBaseCdf[0][0][0][0], L16_TX_SIZES * PLANE_TYPES * SIG_COEF_CONTEXTS * CDF_SIZE(4));
    fnv16(&h, &tok.eobExtraCdf[0][0][0][0], L16_TX_SIZES * PLANE_TYPES * EOB_COEF_CONTEXTS * CDF_SIZE(2));
    fnv16(&h, &tok.dcSignCdf[0][0][0], PLANE_TYPES * DC_SIGN_CONTEXTS * CDF_SIZE(2));
    fnv16(&h, &tok.coeffBrCdf[0][0][0][0], (TX_32X32 + 1) * PLANE_TYPES * LEVEL_CONTEXTS * CDF_SIZE(BR_CDF_SIZE));
    return h;
}

struct TxbScratch {
    std::vector<std::uint8_t> y, u, v;
    std::vector<std::uint8_t> levels;
    std::vector<std::int8_t> coeffCtx;
    TxbScratch()
        : y((kMaxTxSquare + 4) * 4, 0),
          u((kMaxTxSquare + 4) * 4, 0),
          v((kMaxTxSquare + 4) * 4, 0),
          levels(TX_PAD_2D, 0),
          coeffCtx(kMaxTxSquare, 0) {}
};

// Builds the ctx carrier from a row's printed inputs.
TxbEstimateCtx makeCtx(const Defaults& d, TxbScratch& s, int mode, int fim, int reduced, int subres, int fast,
                       int skipY, int skipCb, int skipCr, int dcY, int dcCb, int dcCr, int allowUpdate,
                       FcTokenCdfs* fc, FcSyntaxCdfs* fcSyntax) {
    std::fill(s.levels.begin(), s.levels.end(), 0);
    std::fill(s.coeffCtx.begin(), s.coeffCtx.end(), 0);
    TxbEstimateCtx ctx{};
    ctx.me = &d.me;
    ctx.mdsSubresStep = subres;
    ctx.mdsFastCoeffEstLevel = fast;
    ctx.levelsBuf = s.levels.data();
    ctx.coeffContexts = s.coeffCtx.data();
    ctx.lumaMode = mode;
    ctx.filterIntraMode = fim;
    ctx.isInter = isInterMode(mode) != 0;
    ctx.reducedTxSet = reduced != 0;
    ctx.lumaTxbSkipCtx = (std::int16_t)skipY;
    ctx.cbTxbSkipCtx = (std::int16_t)skipCb;
    ctx.crTxbSkipCtx = (std::int16_t)skipCr;
    ctx.lumaDcSignCtx = (std::int16_t)dcY;
    ctx.cbDcSignCtx = (std::int16_t)dcCb;
    ctx.crDcSignCtx = (std::int16_t)dcCr;
    ctx.allowUpdateCdf = (std::uint8_t)allowUpdate;
    ctx.fc = fc;
    ctx.fcSyntax = fcSyntax;
    return ctx;
}

struct DefaultCache {
    std::map<int, std::unique_ptr<Defaults>> byQ;
    const Defaults& get(int qindex) {
        auto it = byQ.find(qindex);
        if (it == byQ.end()) {
            auto d = std::make_unique<Defaults>();
            buildDefaults(d.get(), qindex);
            it = byQ.emplace(qindex, std::move(d)).first;
        }
        return *it->second;
    }
};

// txb: 0 case,1 qindex,2 txSize,3 txType,4 uvShape,5 txTypeUv,6 mode,7 fim,
// 8 reduced,9 subres,10 fast,11 skipY,12 skipCb,13 skipCr,14 dcY,15 dcCb,
// 16 dcCr,17 yOrigin,18 cbOrigin,19 yEob,20 cbEob,21 crEob,22 yBits,23 cbBits,
// 24 crBits.
void replayTxb(const Rows& rows, DefaultCache& cache) {
    const auto& v = rows.byTag.at("txb");
    REQUIRE(v.size() == 95);
    TxbScratch s;
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 25);
        REQUIRE(r[0] == (long long)ci);
        const Defaults& d = cache.get((int)r[1]);
        const int txSize = (int)r[2];
        const int txType = (int)r[3];
        const int uvShape = (int)r[4];
        const int txTypeUv = (int)r[5];
        const int mode = (int)r[6];
        const int yOrigin = (int)r[17];
        const int cbOrigin = (int)r[18];
        const int yEob = (int)r[19];
        const int cbEob = (int)r[20];
        const int crEob = (int)r[21];
        TxbEstimateCtx ctx = makeCtx(d, s, mode, (int)r[7], (int)r[8], (int)r[9], (int)r[10], (int)r[11], (int)r[12],
                                     (int)r[13], (int)r[14], (int)r[15], (int)r[16], 0, nullptr, nullptr);
        std::memset(s.y.data(), 0, s.y.size());
        std::memset(s.u.data(), 0, s.u.size());
        std::memset(s.v.data(), 0, s.v.size());
        const std::uint32_t seed = 0x5EED0000u + (std::uint32_t)ci * 2654435761u;
        fillTxbCoeff(s.y.data(), yOrigin, txSize, txType, yEob, seed);
        fillTxbCoeff(s.u.data(), cbOrigin, uvShape, txTypeUv, cbEob, seed ^ 0xA5A5A5A5u);
        fillTxbCoeff(s.v.data(), cbOrigin, uvShape, txTypeUv, crEob, seed ^ 0x5A5A5A5Au);
        TxbCoeffBufs bufs{s.y.data(), s.u.data(), s.v.data()};
        TxbEstimateIn in{};
        in.ctx = &ctx;
        in.bufs = &bufs;
        in.yOrigin = (std::uint32_t)yOrigin;
        in.cbOrigin = (std::uint32_t)cbOrigin;
        in.yEob = (std::uint32_t)yEob;
        in.cbEob = (std::uint32_t)cbEob;
        in.crEob = (std::uint32_t)crEob;
        in.txSize = txSize;
        in.txSizeUv = uvShape;
        in.txType = txType;
        in.txTypeUv = txTypeUv;
        in.componentType = kComponentAll;
        TxbEstimateOut out{kSentinel, kSentinel, kSentinel};
        txbEstimateCoeffBits(in, &out);
        INFO("txb case " << ci);
        CHECK(out.y == (std::uint64_t)r[22]);
        CHECK(out.cb == (std::uint64_t)r[23]);
        CHECK(out.cr == (std::uint64_t)r[24]);
    }
}

// txb_pd0: 0 case,1 qindex,2 txSize,3 mode,4 fim,5 reduced,6 subres,7 fast,
// 8 yOrigin,9 yEob,10 yBits.
void replayTxbPd0(const Rows& rows, DefaultCache& cache) {
    const auto& v = rows.byTag.at("txb_pd0");
    REQUIRE(v.size() == 76);
    TxbScratch s;
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 11);
        REQUIRE(r[0] == (long long)ci);
        const Defaults& d = cache.get((int)r[1]);
        const int txSize = (int)r[2];
        const int yOrigin = (int)r[8];
        const int yEob = (int)r[9];
        TxbEstimateCtx ctx = makeCtx(d, s, (int)r[3], (int)r[4], (int)r[5], (int)r[6], (int)r[7], 0, 0, 0, 0, 0, 0,
                                     0, nullptr, nullptr);
        std::memset(s.y.data(), 0, s.y.size());
        const std::uint32_t seed = 0x5EED1000u + (std::uint32_t)ci * 2654435761u;
        fillTxbCoeff(s.y.data(), yOrigin, txSize, 0 /* DCT_DCT */, yEob, seed);
        TxbCoeffBufs bufs{s.y.data(), s.u.data(), s.v.data()};
        std::uint64_t yb = kSentinel;
        const std::uint64_t ret = txbEstimateCoeffBitsPd0(ctx, bufs, (std::uint32_t)yOrigin, (std::uint32_t)yEob,
                                                          txSize, &yb);
        INFO("txb_pd0 case " << ci);
        CHECK(yb == (std::uint64_t)r[10]);
        CHECK(ret == (std::uint64_t)r[10]);
    }
}

// txb_comp: 0 case,1 qindex,2 txSize,3 txType,4 uvShape,5 txTypeUv,6 mode,
// 7 fim,8 reduced,9 subres,10 fast,11 skipY,12 skipCb,13 skipCr,14 dcY,
// 15 dcCb,16 dcCr,17 yOrigin,18 cbOrigin,19 yEob,20 cbEob,21 crEob,
// 22 component,23 yBits,24 cbBits,25 crBits.
void replayTxbComp(const Rows& rows, DefaultCache& cache) {
    const auto& v = rows.byTag.at("txb_comp");
    REQUIRE(v.size() == 5);
    TxbScratch s;
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 26);
        REQUIRE(r[0] == (long long)ci);
        const Defaults& d = cache.get((int)r[1]);
        const int txSize = (int)r[2];
        const int txType = (int)r[3];
        const int uvShape = (int)r[4];
        const int txTypeUv = (int)r[5];
        const int yOrigin = (int)r[17];
        const int cbOrigin = (int)r[18];
        const int yEob = (int)r[19];
        const int cbEob = (int)r[20];
        const int crEob = (int)r[21];
        TxbEstimateCtx ctx = makeCtx(d, s, (int)r[6], (int)r[7], (int)r[8], (int)r[9], (int)r[10], (int)r[11],
                                     (int)r[12], (int)r[13], (int)r[14], (int)r[15], (int)r[16], 0, nullptr, nullptr);
        std::memset(s.y.data(), 0, s.y.size());
        std::memset(s.u.data(), 0, s.u.size());
        std::memset(s.v.data(), 0, s.v.size());
        const std::uint32_t seed = 0x5EED2000u + (std::uint32_t)ci * 2654435761u;
        fillTxbCoeff(s.y.data(), yOrigin, txSize, txType, yEob, seed);
        fillTxbCoeff(s.u.data(), cbOrigin, uvShape, txTypeUv, cbEob, seed ^ 0xA5A5A5A5u);
        fillTxbCoeff(s.v.data(), cbOrigin, uvShape, txTypeUv, crEob, seed ^ 0x5A5A5A5Au);
        TxbCoeffBufs bufs{s.y.data(), s.u.data(), s.v.data()};
        TxbEstimateIn in{};
        in.ctx = &ctx;
        in.bufs = &bufs;
        in.yOrigin = (std::uint32_t)yOrigin;
        in.cbOrigin = (std::uint32_t)cbOrigin;
        in.yEob = (std::uint32_t)yEob;
        in.cbEob = (std::uint32_t)cbEob;
        in.crEob = (std::uint32_t)crEob;
        in.txSize = txSize;
        in.txSizeUv = uvShape;
        in.txType = txType;
        in.txTypeUv = txTypeUv;
        in.componentType = (int)r[22];
        TxbEstimateOut out{kSentinel, kSentinel, kSentinel};
        txbEstimateCoeffBits(in, &out);
        INFO("txb_comp case " << ci);
        CHECK(out.y == (std::uint64_t)r[23]);
        CHECK(out.cb == (std::uint64_t)r[24]);
        CHECK(out.cr == (std::uint64_t)r[25]);
    }
}

// txb_upd: same 0..21 inputs as txb, 22 component (ALL), 23 yBits, 24 cbBits,
// 25 crBits, 26 cdfHash; allow_update_cdf = 1.
void replayTxbUpd(const Rows& rows, DefaultCache& cache) {
    const auto& v = rows.byTag.at("txb_upd");
    REQUIRE(v.size() == 8);
    TxbScratch s;
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 27);
        REQUIRE(r[0] == (long long)ci);
        Defaults work = cache.get((int)r[1]);
        const int txSize = (int)r[2];
        const int txType = (int)r[3];
        const int uvShape = (int)r[4];
        const int txTypeUv = (int)r[5];
        const int yOrigin = (int)r[17];
        const int cbOrigin = (int)r[18];
        const int yEob = (int)r[19];
        const int cbEob = (int)r[20];
        const int crEob = (int)r[21];
        TxbEstimateCtx ctx = makeCtx(work, s, (int)r[6], (int)r[7], (int)r[8], (int)r[9], (int)r[10], (int)r[11],
                                     (int)r[12], (int)r[13], (int)r[14], (int)r[15], (int)r[16], 1, &work.tok, &work.syn);
        std::memset(s.y.data(), 0, s.y.size());
        std::memset(s.u.data(), 0, s.u.size());
        std::memset(s.v.data(), 0, s.v.size());
        const std::uint32_t seed = 0x5EED3000u + (std::uint32_t)ci * 2654435761u;
        fillTxbCoeff(s.y.data(), yOrigin, txSize, txType, yEob, seed);
        fillTxbCoeff(s.u.data(), cbOrigin, uvShape, txTypeUv, cbEob, seed ^ 0xA5A5A5A5u);
        fillTxbCoeff(s.v.data(), cbOrigin, uvShape, txTypeUv, crEob, seed ^ 0x5A5A5A5Au);
        TxbCoeffBufs bufs{s.y.data(), s.u.data(), s.v.data()};
        TxbEstimateIn in{};
        in.ctx = &ctx;
        in.bufs = &bufs;
        in.yOrigin = (std::uint32_t)yOrigin;
        in.cbOrigin = (std::uint32_t)cbOrigin;
        in.yEob = (std::uint32_t)yEob;
        in.cbEob = (std::uint32_t)cbEob;
        in.crEob = (std::uint32_t)crEob;
        in.txSize = txSize;
        in.txSizeUv = uvShape;
        in.txType = txType;
        in.txTypeUv = txTypeUv;
        in.componentType = (int)r[22];
        TxbEstimateOut out{kSentinel, kSentinel, kSentinel};
        txbEstimateCoeffBits(in, &out);
        const std::uint64_t hash = hashTxbCdfs(work.syn, work.tok);
        INFO("txb_upd case " << ci);
        CHECK(out.y == (std::uint64_t)r[23]);
        CHECK(out.cb == (std::uint64_t)r[24]);
        CHECK(out.cr == (std::uint64_t)r[25]);
        CHECK(hash == (std::uint64_t)r[26]);
    }
}

}  // namespace

TEST_CASE("P3-2b expected_p3rd.txt row counts and the reference coefficient TX domain") {
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    // P3-1 (4 tags) + P3-2 rd_quad (1) + P3-2b txb/txb_pd0/txb_comp/txb_upd
    // (4) + P3-3 ctxgen (1) + P3-4 fl_recon_luma/fl_recon/fl_tx/fl_loop (4) +
    // P3-5 full_md_drl/full_md (2) + P3-6 tx_dct_only/tx_start_end/full_tx (3)
    // + P3-7 tx_cdf (1) + P3-7b mode_cfg/coeff_lvl (2) + P3-8a cfl_alpha/
    // cfl_predict/cfl_ac/cfl_ac_comp/cfl_cost/cfl_pick/cfl_uvrate (7) + P3-9a
    // part_ctx/part_rate/part_depth (3) + P3-9b part_tree (1).
    CHECK(rows.byTag.size() == 33);
    CHECK(rows.byTag["ctxgen"].size() == 24);
    CHECK(rows.byTag["txb"].size() == 95);
    CHECK(rows.byTag["txb_pd0"].size() == 76);
    CHECK(rows.byTag["txb_comp"].size() == 5);
    CHECK(rows.byTag["txb_upd"].size() == 8);
    CHECK(rows.byTag["tx_dct_only"].size() == 22);
    CHECK(rows.byTag["tx_start_end"].size() == 19);
    CHECK(rows.byTag["full_tx"].size() == 27);
    CHECK(rows.byTag["tx_cdf"].size() == 4);
    CHECK(rows.byTag["mode_cfg"].size() == 118);
    CHECK(rows.byTag["coeff_lvl"].size() == 36);
    CHECK(rows.byTag["cfl_alpha"].size() == 256);
    CHECK(rows.byTag["cfl_predict"].size() == 126);
    CHECK(rows.byTag["cfl_ac"].size() == 7);
    CHECK(rows.byTag["cfl_ac_comp"].size() == 7);
    CHECK(rows.byTag["cfl_cost"].size() == 33);
    CHECK(rows.byTag["cfl_pick"].size() == 6);
    CHECK(rows.byTag["cfl_uvrate"].size() == 20);
    CHECK(rows.byTag["part_ctx"].size() == 10);
    CHECK(rows.byTag["part_rate"].size() == 47);
    CHECK(rows.byTag["part_depth"].size() == 34);
    CHECK(rows.byTag["part_tree"].size() == 42);
    // Reference token/coefficient domain: TX_SIZES = 5 (TX_4X4..TX_64X64,
    // TX_4X8) and txs_ctx = 4 for the 64-participating shapes.
    CHECK(L16_TX_SIZES == 5);
    CHECK(getTxsizeEntropyCtx(TXS_64X64) == 4);
    CHECK(getTxsizeEntropyCtx(TXS_32X64) == 4);
    CHECK(getTxsizeEntropyCtx(TXS_64X32) == 4);
    CHECK(getTxsizeEntropyCtx(TXS_32X32) == 3);
    CHECK(getTxsizeEntropyCtx(TXS_16X64) == 3);
}

TEST_CASE("P3-2b txbEstimateCoeffBits replays the compiled-SVT txb rows") {
    DefaultCache cache;
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    replayTxb(rows, cache);
}

TEST_CASE("P3-2b txbEstimateCoeffBitsPd0 replays the compiled-SVT txb_pd0 rows") {
    DefaultCache cache;
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    replayTxbPd0(rows, cache);
}

TEST_CASE("P3-2b txbEstimateCoeffBits replays the compiled-SVT txb_comp component arms") {
    DefaultCache cache;
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    replayTxbComp(rows, cache);
}

TEST_CASE("P3-2b txbEstimateCoeffBits replays the compiled-SVT txb_upd CDF-update rows") {
    DefaultCache cache;
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    replayTxbUpd(rows, cache);
}

TEST_CASE("P3-2b TX_64X64 / TX_32X64 read the 5th coefficient table (P3-1 TX_SIZES fix extended)") {
    // The pre-P3-2b port sized coeffFacBits[TX_SIZES=4] and estimateCoefficientsRate
    // looped 4, so TX_64X64/TX_32X64/TX_64X32 (txs_ctx 4) read out of bounds.
    // Pin: for a TX_64X64 luma block, only coeffFacBits[4][0].txbSkipCost is read
    // for the non-skip base; perturbing [4] moves the cost by the exact delta,
    // perturbing [3] does not.
    Defaults d;
    buildDefaults(&d, 100);
    TxbScratch s;
    const int mode = 16;  // NEWMV (inter)
    TxbEstimateCtx ctx = makeCtx(d, s, mode, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, nullptr, nullptr);
    std::memset(s.y.data(), 0, s.y.size());
    fillTxbCoeff(s.y.data(), 0, TXS_64X64, 0 /* DCT_DCT */, 8, 0x12345678u);
    TxbCoeffBufs bufs{s.y.data(), s.u.data(), s.v.data()};
    TxbEstimateIn in{};
    in.ctx = &ctx;
    in.bufs = &bufs;
    in.yEob = 8;
    in.txSize = TXS_64X64;
    in.txType = 0;  // DCT_DCT
    in.componentType = kComponentLuma;
    TxbEstimateOut out{kSentinel, kSentinel, kSentinel};
    txbEstimateCoeffBits(in, &out);
    const std::uint64_t base = out.y;
    CHECK(base != kSentinel);
    // Perturb the 4th (index 3) table: the TX_64X64 read must not move.
    d.me.coeffFacBits[3][0].txbSkipCost[0][0] += 1000;
    out = TxbEstimateOut{kSentinel, kSentinel, kSentinel};
    txbEstimateCoeffBits(in, &out);
    CHECK(out.y == base);
    // Perturb the 5th (index 4) table: the cost moves by exactly 1000.
    d.me.coeffFacBits[4][0].txbSkipCost[0][0] += 1000;
    out = TxbEstimateOut{kSentinel, kSentinel, kSentinel};
    txbEstimateCoeffBits(in, &out);
    CHECK(out.y == base + 1000);
}
