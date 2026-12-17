// M1 driver-integration slice 1: a forced-decision inter block at a NON-ZERO origin
// flows through the real coding-loop driver (cl::performInterCodingLoop, the parked
// perform_inter_coding_loop at coding_loop.c:1129-:1342) and the three landed l19
// adapters, and lands at its own block origin in the frame-base recon buffer.
//
// Contract this pins (the real driver shape): the driver passes c.recon_y (the frame
// ORIGIN, not the block origin) to cl::InterPredictionFn, and its transform/recon
// loops read the prediction at org_x + org_y * stride (coding_loop_driver.cpp:567-569,
// :1322-1327, :1369-1370). The adapter therefore owns the destination placement:
// dstPtr = recon_y + blk_org_x + blk_org_y * recon_y_stride, while the reference
// origin stays preX/preY = blk_org_x / blk_org_y.
//
// Scope discipline: zero residual (input == ref in the block region) so the identity
// reduces to "the forced MV=0 prediction lands at the block origin". A non-identity
// transform/quantize oracle is a later slice; this test does not claim it.
//
// This test deliberately does NOT include convolve.h (the l12/l6 TU-order constraint
// the a1 test documents): the driver + adapter headers are enough.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "inter_prediction_adapter.h"
#include "transform_adapter.h"
#include "quantize_adapter.h"
#include <coding_loop_driver.h>   // pipeline::cl driver types + pipeline::buildTxOrg

namespace cl = pipeline::cl;

TEST_CASE("l19 inter coding loop: forced-decision block at a non-zero origin lands at its origin") {
    const int FW = 64, FH = 64, stride = 64;
    const int bx = 16, by = 16, bw = 16, bh = 16;

    // Full distinguishing reference pattern; the input plane is the same pattern,
    // so the block residual is zero.
    std::vector<std::uint8_t> ref((size_t)stride * FH, 0);
    for (int r = 0; r < FH; ++r)
        for (int c = 0; c < FW; ++c) ref[(size_t)r * stride + c] = (std::uint8_t)(r * 7 + c * 3 + 1);
    std::vector<std::uint8_t> input = ref;

    // Sentinel seed: the frame origin and every cell outside the block must keep it.
    std::vector<std::uint8_t> recon((size_t)stride * FH, 0xAB);

    // The carrier scratch set (the S7Fixture shape, sized for a 64x64 frame).
    std::vector<std::uint8_t> luma_recon_buf(4096, 0);
    std::vector<std::uint8_t> luma_dcs_buf(1024, 0x10);
    std::vector<std::int32_t> coeff_sb(64 * 64, 0);
    std::vector<std::int16_t> residual(64 * 64, 0);
    std::vector<std::int32_t> transform(64 * 64, 0);
    std::vector<std::int32_t> inverse_quant(64 * 64, 0);

    cl::NeighborArrayUnit luma_recon{};
    luma_recon.top_array = luma_recon_buf.data();
    luma_recon.left_array = luma_recon_buf.data() + 1024;
    luma_recon.top_left_array = luma_recon_buf.data() + 2048;
    luma_recon.granularity_log2 = 1;  // the sample NA
    luma_recon.unit_size = 1;
    luma_recon.left_array_size = 64;

    cl::NeighborArrayUnit luma_dcs{};
    luma_dcs.top_array = luma_dcs_buf.data();
    luma_dcs.left_array = luma_dcs_buf.data() + 256;
    luma_dcs.granularity_log2 = 2;  // the dc-sign NA

    cl::ClPcs pcs{};
    pcs.aligned_width = FW;
    pcs.aligned_height = FH;
    pcs.sb_size = 64;

    cl::ClEdCtx ed{};
    ed.bit_depth = 0;
    ed.bwidth = bw;
    ed.bheight = bh;
    ed.bwidth_uv = 8;
    ed.bheight_uv = 8;

    // The forced decision lives in block_mi: NEARESTMV, single ref L0, MV=0, tx_depth 0.
    cl::ClBlk blk{};
    blk.block_mi.mode = l16_rdo::NEARESTMV;
    blk.block_mi.ref_frame[0] = 1;
    blk.block_mi.tx_depth = 0;
    blk.qindex = 60;

    cl::InterCodingLoopCarrier c{};
    c.pcs = &pcs;
    c.ed = &ed;
    c.blk = &blk;
    c.bsize = entropy::BLOCK_16X16;
    c.blk_org_x = static_cast<std::uint32_t>(bx);
    c.blk_org_y = static_cast<std::uint32_t>(by);
    c.bwidth = static_cast<std::uint32_t>(bw);
    c.bheight = static_cast<std::uint32_t>(bh);
    c.bwidth_uv = 8;
    c.bheight_uv = 8;
    c.is_16bit = 0;
    c.bit_depth = 0;
    c.has_uv = 0;  // luma-only carrier: no chroma planes take part in this slice
    c.shape = 0;
    c.txb_itr = 0;
    c.coded_area_sb = 64;
    c.coded_area_sb_uv = 16;
    c.ep_luma_recon_na = &luma_recon;
    c.ep_cb_recon_na = nullptr;
    c.ep_cr_recon_na = nullptr;
    c.ep_luma_dc_sign_na = &luma_dcs;
    c.ep_cb_dc_sign_na = nullptr;
    c.ep_cr_dc_sign_na = nullptr;
    c.coeff_sb_y = coeff_sb.data();
    c.coeff_sb_u = nullptr;
    c.coeff_sb_v = nullptr;
    c.recon_y = recon.data();
    c.recon_y_stride = static_cast<std::uint32_t>(stride);
    c.recon_u = nullptr;
    c.recon_u_stride = 0;
    c.recon_v = nullptr;
    c.recon_v_stride = 0;
    c.input_y = input.data();
    c.input_y_stride = static_cast<std::uint32_t>(stride);
    c.input_u = nullptr;
    c.input_u_stride = 0;
    c.input_v = nullptr;
    c.input_v_stride = 0;
    c.residual_y = residual.data();
    c.residual_y_stride = static_cast<std::uint32_t>(stride);
    c.residual_u = nullptr;
    c.residual_u_stride = 0;
    c.residual_v = nullptr;
    c.residual_v_stride = 0;
    c.transform_y = transform.data();
    c.transform_u = nullptr;
    c.transform_v = nullptr;
    c.inverse_quant_y = inverse_quant.data();
    c.inverse_quant_u = nullptr;
    c.inverse_quant_v = nullptr;
    c.sb_origin_x = 0;
    c.sb_origin_y = 0;
    c.full_lambda_md[0] = 500;
    c.full_lambda_md[1] = 600;
    c.sb_size = 64;
    c.ref_pic_l0 = ref.data();
    c.ref_l0_stride = static_cast<std::uint32_t>(stride);
    c.ref_pic_l1 = nullptr;
    c.ref_l1_stride = 0;
    c.encoder_bit_depth = 8;
    c.interPredictionFn = &l19_encoder::interPredictAdapter;
    c.estimateTransformFn = &l19_encoder::estimateTransformAdapter;
    c.quantizeInvQuantizeFn = &l19_encoder::quantizeInvQuantizeAdapter;

    pipeline::buildTxOrg();  // the txOrg table is built at init (the A6C convention)

    cl::performInterCodingLoop(c);

    // Independent expectation: forced MV=0 fullpel prediction is a straight ref copy,
    // and it must land at the block's own origin in the frame-base recon buffer.
    for (int r = 0; r < bh; ++r)
        for (int col = 0; col < bw; ++col)
            CHECK_EQ((int)recon[(size_t)(by + r) * stride + (bx + col)],
                     (int)ref[(size_t)(by + r) * stride + (bx + col)]);

    // The frame origin and every cell outside the block keep the 0xAB sentinel.
    for (int r = 0; r < FH; ++r) {
        for (int col = 0; col < FW; ++col) {
            const bool in_block = r >= by && r < by + bh && col >= bx && col < bx + bw;
            if (!in_block)
                CHECK_EQ((int)recon[(size_t)r * stride + col], 0xAB);
        }
    }
    CHECK_EQ((int)recon[0], 0xAB);
}

// ---------------------------------------------------------------------------
// a3c1: geometry contract + fractional-MV luma oracle.
// The oracle below is an independent transcription of the EIGHTTAP_REGULAR
// convolution (design 2.2: convolveXSR at round0=3, bits=4; convolve2dSr at
// round0=3/round1=11 with the (1<<19, -384) offset and the 8-tap EIGHTTAP_REGULAR
// rows). It does NOT call the port; the fixture's input_y is that oracle
// prediction so the residual is zero and recon == prediction.
// ---------------------------------------------------------------------------

namespace {

constexpr int kFrameW = 64;
constexpr int kFrameH = 64;
constexpr int kLumaStride = 64;

struct EightTapRow {
    int phase;
    int k[8];
};
// AV1 EIGHTTAP_REGULAR sub-pel table rows, phases used by the a3c1/a3c4 fixtures.
const EightTapRow kRegularTaps[] = {
    {2, {0, 2, -10, 122, 18, -4, 0, 0}},
    {3, {0, 2, -12, 116, 28, -8, 2, 0}},
    {6, {0, 2, -16, 94, 58, -12, 2, 0}},
    {8, {0, 2, -14, 76, 76, -14, 2, 0}},
    {12, {0, 2, -10, 38, 110, -14, 2, 0}},
    {14, {0, 0, -4, 18, 122, -10, 2, 0}},
};
const int* regularTaps(int phase) {
    for (const auto& row : kRegularTaps)
        if (row.phase == phase) return row.k;
    return nullptr;
}
inline int clipPixel8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

std::vector<std::uint8_t> makeLumaRef() {
    std::vector<std::uint8_t> ref(static_cast<std::size_t>(kLumaStride) * kFrameH, 0);
    for (int r = 0; r < kFrameH; ++r)
        for (int c = 0; c < kFrameW; ++c)
            ref[static_cast<std::size_t>(r) * kLumaStride + c] = static_cast<std::uint8_t>(r * 7 + c * 3 + 1);
    return ref;
}

// convolveXSR (inter_prediction.cpp:528-551; design 2.2): sum = sum_k xf[k] *
// ref[(posY+y)*stride + (posX-3+x+k)]; r0 = (sum+4)>>3; dst = clip((r0+8)>>4).
std::vector<std::uint8_t> oracleConvolveX(const std::vector<std::uint8_t>& ref, int stride, int posX, int posY,
                                          int w, int h, int phaseX) {
    const int* xf = regularTaps(phaseX);
    REQUIRE(xf != nullptr);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int k = 0; k < 8; ++k)
                sum += xf[k] * ref[static_cast<std::size_t>(posY + y) * stride + (posX - 3 + x + k)];
            const int r0 = (sum + 4) >> 3;
            out[static_cast<std::size_t>(y) * w + x] = static_cast<std::uint8_t>(clipPixel8((r0 + 8) >> 4));
        }
    }
    return out;
}

// convolve2dSr (inter_prediction.cpp:458-500; design 2.2): horizontal into the
// int16 im (h+7 rows), then vertical sum = (1<<19) + sum_k yf[k]*im[y+k][x],
// res = ((sum+1024)>>11) - 384, clip to 0..255.
std::vector<std::uint8_t> oracleConvolve2d(const std::vector<std::uint8_t>& ref, int stride, int posX, int posY,
                                           int w, int h, int phaseX, int phaseY) {
    const int* xf = regularTaps(phaseX);
    const int* yf = regularTaps(phaseY);
    REQUIRE(xf != nullptr);
    REQUIRE(yf != nullptr);
    std::vector<int> im(static_cast<std::size_t>(w) * (h + 7), 0);
    for (int y = 0; y < h + 7; ++y) {
        for (int x = 0; x < w; ++x) {
            int sum = (1 << 14);
            for (int k = 0; k < 8; ++k)
                sum += xf[k] * ref[static_cast<std::size_t>(posY - 3 + y) * stride + (posX - 3 + x + k)];
            im[static_cast<std::size_t>(y) * w + x] = (sum + 4) >> 3;
        }
    }
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int sum = (1 << 19);
            for (int k = 0; k < 8; ++k) sum += yf[k] * im[static_cast<std::size_t>(y + k) * w + x];
            const int res = ((sum + 1024) >> 11) - 384;
            out[static_cast<std::size_t>(y) * w + x] = static_cast<std::uint8_t>(clipPixel8(res));
        }
    }
    return out;
}

// The luma-only 64x64 driver fixture: 16x16 block at (16,16), forced single-ref
// NEARESTMV with the given q3 MV, input_y = the oracle prediction inside the
// block (zero residual), recon seeded 0xAB. Same scratch/NA shape as the S7
// fixture (test_coding_loop_driver.cpp:1522-1589).
struct LumaLoopFixture {
    static constexpr int bx = 16, by = 16, bw = 16, bh = 16;

    std::vector<std::uint8_t> ref;
    std::vector<std::uint8_t> input;
    std::vector<std::uint8_t> recon;
    std::vector<std::uint8_t> luma_recon_buf = std::vector<std::uint8_t>(4096, 0);
    std::vector<std::uint8_t> luma_dcs_buf = std::vector<std::uint8_t>(1024, 0x10);
    std::vector<std::int32_t> coeff_sb = std::vector<std::int32_t>(64 * 64, 0);
    std::vector<std::int16_t> residual = std::vector<std::int16_t>(64 * 64, 0);
    std::vector<std::int32_t> transform = std::vector<std::int32_t>(64 * 64, 0);
    std::vector<std::int32_t> inverse_quant = std::vector<std::int32_t>(64 * 64, 0);
    cl::NeighborArrayUnit luma_recon{};
    cl::NeighborArrayUnit luma_dcs{};
    cl::ClPcs pcs{};
    cl::ClEdCtx ed{};
    cl::ClBlk blk{};
    cl::InterCodingLoopCarrier c{};

    LumaLoopFixture(int mvx, int mvy, const std::vector<std::uint8_t>& pred) {
        ref = makeLumaRef();
        input = ref;
        for (int r = 0; r < bh; ++r)
            for (int col = 0; col < bw; ++col)
                input[static_cast<std::size_t>(by + r) * kLumaStride + (bx + col)] =
                    pred[static_cast<std::size_t>(r) * bw + col];
        recon.assign(static_cast<std::size_t>(kLumaStride) * kFrameH, 0xAB);

        luma_recon.top_array = luma_recon_buf.data();
        luma_recon.left_array = luma_recon_buf.data() + 1024;
        luma_recon.top_left_array = luma_recon_buf.data() + 2048;
        luma_recon.granularity_log2 = 1;
        luma_recon.unit_size = 1;
        luma_recon.left_array_size = 64;
        luma_dcs.top_array = luma_dcs_buf.data();
        luma_dcs.left_array = luma_dcs_buf.data() + 256;
        luma_dcs.granularity_log2 = 2;

        pcs.aligned_width = kFrameW;
        pcs.aligned_height = kFrameH;
        pcs.sb_size = 64;
        ed.bit_depth = 0;
        ed.bwidth = bw;
        ed.bheight = bh;
        ed.bwidth_uv = 8;
        ed.bheight_uv = 8;

        blk.block_mi.mode = l16_rdo::NEARESTMV;
        blk.block_mi.ref_frame[0] = 1;
        blk.block_mi.tx_depth = 0;
        blk.block_mi.mv[0][0] = mvx;
        blk.block_mi.mv[0][1] = mvy;
        blk.qindex = 60;

        c.pcs = &pcs;
        c.ed = &ed;
        c.blk = &blk;
        c.bsize = entropy::BLOCK_16X16;
        c.blk_org_x = bx;
        c.blk_org_y = by;
        c.bwidth = bw;
        c.bheight = bh;
        c.bwidth_uv = 8;
        c.bheight_uv = 8;
        c.is_16bit = 0;
        c.bit_depth = 0;
        c.has_uv = 0;
        c.shape = 0;
        c.txb_itr = 0;
        c.coded_area_sb = 64;
        c.coded_area_sb_uv = 16;
        c.ep_luma_recon_na = &luma_recon;
        c.ep_cb_recon_na = nullptr;
        c.ep_cr_recon_na = nullptr;
        c.ep_luma_dc_sign_na = &luma_dcs;
        c.ep_cb_dc_sign_na = nullptr;
        c.ep_cr_dc_sign_na = nullptr;
        c.coeff_sb_y = coeff_sb.data();
        c.coeff_sb_u = nullptr;
        c.coeff_sb_v = nullptr;
        c.recon_y = recon.data();
        c.recon_y_stride = kLumaStride;
        c.recon_u = nullptr;
        c.recon_u_stride = 0;
        c.recon_v = nullptr;
        c.recon_v_stride = 0;
        c.input_y = input.data();
        c.input_y_stride = kLumaStride;
        c.input_u = nullptr;
        c.input_u_stride = 0;
        c.input_v = nullptr;
        c.input_v_stride = 0;
        c.residual_y = residual.data();
        c.residual_y_stride = kLumaStride;
        c.residual_u = nullptr;
        c.residual_u_stride = 0;
        c.residual_v = nullptr;
        c.residual_v_stride = 0;
        c.transform_y = transform.data();
        c.transform_u = nullptr;
        c.transform_v = nullptr;
        c.inverse_quant_y = inverse_quant.data();
        c.inverse_quant_u = nullptr;
        c.inverse_quant_v = nullptr;
        c.sb_origin_x = 0;
        c.sb_origin_y = 0;
        c.full_lambda_md[0] = 500;
        c.full_lambda_md[1] = 600;
        c.sb_size = 64;
        c.ref_pic_l0 = ref.data();
        c.ref_l0_stride = kLumaStride;
        c.ref_pic_l1 = nullptr;
        c.ref_l1_stride = 0;
        c.encoder_bit_depth = 8;
        c.interPredictionFn = &l19_encoder::interPredictAdapter;
        c.estimateTransformFn = &l19_encoder::estimateTransformAdapter;
        c.quantizeInvQuantizeFn = &l19_encoder::quantizeInvQuantizeAdapter;
    }
};

void checkLumaBlockAndSentinel(const LumaLoopFixture& f, const std::vector<std::uint8_t>& expect) {
    for (int r = 0; r < LumaLoopFixture::bh; ++r)
        for (int col = 0; col < LumaLoopFixture::bw; ++col)
            CHECK_EQ((int)f.recon[static_cast<std::size_t>(LumaLoopFixture::by + r) * kLumaStride +
                                  (LumaLoopFixture::bx + col)],
                     (int)expect[static_cast<std::size_t>(r) * LumaLoopFixture::bw + col]);
    for (int r = 0; r < kFrameH; ++r)
        for (int col = 0; col < kFrameW; ++col) {
            const bool in_block = r >= LumaLoopFixture::by && r < LumaLoopFixture::by + LumaLoopFixture::bh &&
                col >= LumaLoopFixture::bx && col < LumaLoopFixture::bx + LumaLoopFixture::bw;
            if (!in_block) CHECK_EQ((int)f.recon[static_cast<std::size_t>(r) * kLumaStride + col], 0xAB);
        }
}

}  // namespace

// a3c1 clamp anchor. mv (163,0) q3 -> luma mvQ4 x = 326. The true 16x16 block at
// (16,16) in a 64x64 frame has edges (-128,256,-128,256): the clamp box is
// [-576,816] = [-320-256, 304+512], so 326 survives -> pos (36,16), phase 6
// (convolveXSR). HEAD hardcodes edges 0,0,0,0 -> box [-320,304] -> clamped to
// 304 -> subpel 0 -> fullpel copy at col 35 (251/256 cells differ).
TEST_CASE("l19 inter coding loop: luma clamp anchor mv (163,0) uses the true MB edges") {
    pipeline::buildTxOrg();
    const std::vector<std::uint8_t> ref = makeLumaRef();
    const std::vector<std::uint8_t> expect = oracleConvolveX(ref, kLumaStride, 36, 16, 16, 16, 6);

    // Design 2.3 anchors (independent Python transcription, re-pinned here).
    const int row0[16] = {222, 225, 228, 231, 234, 237, 240, 243, 246, 245, 255, 159, 0, 9, 8, 11};
    const int row1[16] = {229, 232, 235, 238, 241, 244, 247, 246, 255, 160, 0, 10, 9, 12, 15, 18};
    int sum = 0;
    for (int col = 0; col < 16; ++col) {
        CHECK_EQ((int)expect[col], row0[col]);
        CHECK_EQ((int)expect[16 + col], row1[col]);
    }
    for (int i = 0; i < 256; ++i) sum += expect[i];
    CHECK_EQ(sum, 19494);

    LumaLoopFixture f(163, 0, expect);
    cl::performInterCodingLoop(f.c);

    checkLumaBlockAndSentinel(f, expect);
    CHECK_EQ((int)f.blk.y_has_coeff, 0);
    CHECK_EQ((int)f.blk.eob.y[0], 0);
    CHECK_EQ((int)f.blk.block_has_coeff, 0);
}

// a3c1 interior fractional-MV characterization (PASSES at HEAD: the adapter
// already reads block_mi.mv and the constants happen to be right here; kept as
// the oracle + mutation-checked anchor for the 3/11 round pair).
TEST_CASE("l19 inter coding loop: luma interior fractional MV (1,0) characterization") {
    pipeline::buildTxOrg();
    const std::vector<std::uint8_t> ref = makeLumaRef();
    const std::vector<std::uint8_t> expect = oracleConvolveX(ref, kLumaStride, 16, 16, 16, 16, 2);
    const int row0[16] = {161, 164, 167, 170, 173, 176, 179, 182, 185, 188, 191, 194, 197, 200, 203, 206};
    int sum = 0;
    for (int col = 0; col < 16; ++col) {
        CHECK_EQ((int)expect[col], row0[col]);
        CHECK_EQ((int)expect[16 + col], row0[col] + 7);
    }
    for (int i = 0; i < 256; ++i) sum += expect[i];
    CHECK_EQ(sum, 39021);

    LumaLoopFixture f(1, 0, expect);
    cl::performInterCodingLoop(f.c);

    checkLumaBlockAndSentinel(f, expect);
    CHECK_EQ((int)f.blk.y_has_coeff, 0);
    CHECK_EQ((int)f.blk.eob.y[0], 0);
}

TEST_CASE("l19 inter coding loop: luma interior fractional MV (3,-2) characterization") {
    pipeline::buildTxOrg();
    const std::vector<std::uint8_t> ref = makeLumaRef();
    const std::vector<std::uint8_t> expect = oracleConvolve2d(ref, kLumaStride, 16, 15, 16, 16, 6, 12);
    const int row0[16] = {160, 163, 166, 169, 172, 175, 178, 181, 184, 187, 190, 193, 196, 199, 202, 205};
    int sum = 0;
    for (int col = 0; col < 16; ++col) {
        CHECK_EQ((int)expect[col], row0[col]);
        CHECK_EQ((int)expect[16 + col], row0[col] + 7);
    }
    for (int i = 0; i < 256; ++i) sum += expect[i];
    CHECK_EQ(sum, 39159);

    LumaLoopFixture f(3, -2, expect);
    cl::performInterCodingLoop(f.c);

    checkLumaBlockAndSentinel(f, expect);
    CHECK_EQ((int)f.blk.y_has_coeff, 0);
    CHECK_EQ((int)f.blk.eob.y[0], 0);
}
