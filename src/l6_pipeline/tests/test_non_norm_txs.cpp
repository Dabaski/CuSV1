// non_normative_txs (product_coding_loop.c:9099-9227): the non-conformant
// 2x2 half-Tx path.
//
// Oracle: the reference non_normative_txs (:9099-9227) - the two half-Tx
// loops (h_part 0,1 -> tx_size_high / 2, v_part 0,1 -> tx_size_wide / 2,
// single TU at tx_depth_to_tx_size[0][bsize]), each part calling
// svt_aom_estimate_transform + svt_aom_quantize_inv_quantize_light over the
// residual, then updating min_nz_h / min_nz_v (and advancing txb_1d_offset).
//
// The port (nonNormativeTxs) is the non-conformant path behind the
// nsq_psq_txs_enabled gate; the production call site defaults to the real
// port (the walls.nonNormativeTxs callback stays an opt-in test seam).
//
// Fixture: 32x32 BLOCK_32X32 non-inter (DC_PRED) block, 8-bit, real leaves
// (bindRealFullLoopLeaves + a no-qm QuantInvQuantCarrier), a non-zero
// residual. The test exercises min_nz_h / min_nz_v / txb_1d_offset /
// quant / rec_coeff write-back and the block_has_coeff gate.
#include <doctest.h>

#include <cstdint>
#include <cstring>

#include <entropy.h>
#include <rc_arith.h>
#include <transform.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#include "full_loop.h"
#include "rd_cost.h"
#pragma warning(pop)

namespace {

using namespace l16_rdo;
using pipeline::mdc::MdCand;
using pipeline::mdc::MdCandBf;
using pipeline::mdc::FlCtx;
using pipeline::mdc::MdGeom;
using pipeline::mdc::PicBuf;

constexpr int kBw = 32;
constexpr int kBh = 32;

static std::uint8_t gResY[kBw * kBh * 2];
static std::uint8_t gTxCoeffY[kBw * kBh * 4];
static std::uint8_t gQuantY[kBw * kBh * 4];
static std::uint8_t gRecCoeffY[kBw * kBh * 4];

// Real quant tables (P3-4 pattern): 8-bit no-qm planes Y/U/V.
struct RealQuantTables {
    QuantTableBases bases;
    std::int16_t rows[3][7][256 * 8];
    const QmVal* const gq[16][3][kTxSizesAll] = {};
    const QmVal* const giq[16][3][kTxSizesAll] = {};
    QuantInvQuantCarrier carrier{};
};

static void invertQuant(std::int16_t* quant, std::int16_t* shift, int d) {
    std::uint32_t t = static_cast<std::uint32_t>(d);
    int l = 0;
    for (; t > 1; l++) t >>= 1;
    const int m = 1 + (1 << (16 + l)) / d;
    *quant = static_cast<std::int16_t>(m - (1 << 16));
    *shift = static_cast<std::int16_t>(1 << (16 - l));
}

static void buildRealQuantTables(RealQuantTables& rq) {
    std::memset(&rq, 0, sizeof(rq));
    for (int plane = 0; plane < 3; ++plane) {
        for (int q = 0; q < 256; ++q) {
            const int qzbin = (q == 0) ? 64 : 84;
            const int qround = (q == 0) ? 64 : 48;
            for (int i = 0; i < 2; ++i) {
                const int qtx = (i == 0) ? l15_rc::dcQuantQtx(q, 0, 8) : l15_rc::acQuantQtx(q, 0, 8);
                std::int16_t quant, shift;
                invertQuant(&quant, &shift, qtx);
                rq.rows[plane][0][q * 8 + i] = quant;
                rq.rows[plane][1][q * 8 + i] = static_cast<std::int16_t>((1 << 16) / qtx);
                rq.rows[plane][2][q * 8 + i] = static_cast<std::int16_t>((64 * qtx) >> 7);
                rq.rows[plane][3][q * 8 + i] = shift;
                rq.rows[plane][4][q * 8 + i] = static_cast<std::int16_t>((qzbin * qtx + 64) >> 7);
                rq.rows[plane][5][q * 8 + i] = static_cast<std::int16_t>((qround * qtx) >> 7);
                rq.rows[plane][6][q * 8 + i] = static_cast<std::int16_t>(qtx);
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
    // no-qm (the pinned default): the light quantize's gate folds to the
    // NUM_QM_LEVELS-1 row, which the full quantize reads through qmLevel[0].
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
    rq.carrier.me = nullptr;
    rq.carrier.mdLevelsBuf = nullptr;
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

static RealQuantTables gRealQ;

struct Fixture {
    FlCtx ctx{};
    pipeline::mdc::EncodeBlockBlk blk{};
    MdCand cand{};
    MdCandBf bf{};
    PicBuf residual, quant, rec_coeff;

    void init() {
        ctx = FlCtx{};
        cand = MdCand{};
        bf = MdCandBf{};
        std::memset(gResY, 0, sizeof(gResY));
        std::memset(gTxCoeffY, 0, sizeof(gTxCoeffY));
        std::memset(gQuantY, 0, sizeof(gQuantY));
        std::memset(gRecCoeffY, 0, sizeof(gRecCoeffY));

        // Residual: non-zero (deterministic ramp), 16-bit elements.
        for (int r = 0; r < kBh; ++r) {
            for (int c = 0; c < kBw; ++c) {
                std::int16_t v = static_cast<std::int16_t>(r * 3 + c * 5 - 200);
                reinterpret_cast<std::int16_t*>(gResY)[r * kBw + c] = v;
            }
        }

        blk = pipeline::mdc::EncodeBlockBlk{};
        blk.qindex = 100;
        ctx.blk_ptr = &blk;

        ctx.geom = MdGeom{};
        ctx.geom.bsize = entropy::BLOCK_32X32;
        ctx.geom.bwidth = kBw;
        ctx.geom.bheight = kBh;
        ctx.geom.bwidth_uv = 16;
        ctx.geom.bheight_uv = 16;
        ctx.geom.sq_size = kBw;
        ctx.geom.bsize_uv = entropy::BLOCK_16X16;

        ctx.blk_org_x = 0;
        ctx.blk_org_y = 0;
        ctx.hbd_md = 0;
        ctx.encoder_bit_depth_gt_8 = 0;
        ctx.threeQuadEnergy = 0;
        ctx.txb_1d_offset = 0;
        ctx.min_nz_h = static_cast<std::uint16_t>(~0);
        ctx.min_nz_v = static_cast<std::uint16_t>(~0);
        ctx.pfShape = 0;
        ctx.qp_index = 100;

        ctx.txCoeffs = PicBuf{};
        ctx.txCoeffs.buf = gTxCoeffY;
        ctx.txCoeffs.stride = kBw;
        ctx.txCoeffs.width = kBw;
        ctx.txCoeffs.height = kBh;

        residual = PicBuf{};
        residual.buf = gResY;
        residual.stride = kBw;
        residual.width = kBw;
        residual.height = kBh;

        quant = PicBuf{};
        quant.buf = gQuantY;
        quant.stride = kBw;

        rec_coeff = PicBuf{};
        rec_coeff.buf = gRecCoeffY;
        rec_coeff.stride = kBw;

        cand.mode = l16_rdo::DC_PRED;
        cand.use_intrabc = 0;
        cand.tx_depth = 0;

        bf.cand = &cand;
        bf.residual = residual;
        bf.quant = quant;
        bf.rec_coeff = rec_coeff;
        bf.block_has_coeff = 1;
        bf.cnt_nz_coeff = 4;
    }
};

}  // namespace

// Test 1: the direct port - nonNormativeTxs fills quant/rec_coeff and sets
// min_nz_h / min_nz_v from the quantization.
TEST_CASE("nonNormativeTxs: 2x2 half-Tx fills quant/rec_coeff and sets min_nz_h/v") {
    Fixture f;
    f.init();
    buildRealQuantTables(gRealQ);
    pipeline::mdc::bindRealFullLoopLeaves(&f.ctx, &gRealQ.carrier);

    pipeline::mdc::nonNormativeTxs(&f.ctx, &f.bf);

    // Both half-Tx loops (h and v) ran; each wrote its min_nz.
    CHECK(f.ctx.min_nz_h != static_cast<std::uint16_t>(~0));
    CHECK(f.ctx.min_nz_v != static_cast<std::uint16_t>(~0));
    // Quant/rec_coeff bufs were written (non-zero region).
    bool anyQuant = false;
    for (std::size_t i = 0; i < std::size(gQuantY); ++i)
        if (gQuantY[i] != 0) { anyQuant = true; break; }
    CHECK(anyQuant);
    bool anyRecon = false;
    for (std::size_t i = 0; i < std::size(gRecCoeffY); ++i)
        if (gRecCoeffY[i] != 0) { anyRecon = true; break; }
    CHECK(anyRecon);
}

// Test 2: block_has_coeff == 0 -> no-op (min_nz stays at the sentinel).
TEST_CASE("nonNormativeTxs: block_has_coeff == 0 is a no-op") {
    Fixture f;
    f.init();
    buildRealQuantTables(gRealQ);
    pipeline::mdc::bindRealFullLoopLeaves(&f.ctx, &gRealQ.carrier);
    f.bf.block_has_coeff = 0;

    pipeline::mdc::nonNormativeTxs(&f.ctx, &f.bf);

    CHECK(f.ctx.min_nz_h == static_cast<std::uint16_t>(~0));
    CHECK(f.ctx.min_nz_v == static_cast<std::uint16_t>(~0));
}
