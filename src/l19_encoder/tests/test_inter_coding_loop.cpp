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
