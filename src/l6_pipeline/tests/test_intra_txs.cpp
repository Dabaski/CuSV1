// P3-6b: the intra-TXS / neighbor-array family (product_coding_loop.c
// :3960-:4246) - av1_intra_luma_prediction / tx_search_update_recon_sample_neighbor_array /
// tx_initialize_neighbor_arrays / tx_update_neighbor_arrays /
// tx_reset_neighbor_arrays / copy_txt_data.
//
// Oracle: an independent transcription from the reference source
// (product_coding_loop.c:3960-:4246 + neighbor_arrays.h), not the port's own
// output. The reference functions are static/file-local, so the tests call
// the ported free functions directly with explicit fixtures.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include <entropy.h>
#include <transform.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "md_core.h"
#include "full_loop.h"
#include "rd_cost.h"
#pragma warning(pop)

namespace {

namespace cl = pipeline;
namespace mdc = pipeline::mdc;
using namespace l16_rdo;

// The sample-grained NA fixture (unit_size=1, granularity 1 -> log2 0),
// mirroring the reference's SAMPLE_NEIGHBOR_ARRAY_GRANULARITY recon NA.
struct SampleNaFixture {
    std::vector<std::uint8_t> left;
    std::vector<std::uint8_t> top;
    std::vector<std::uint8_t> top_left;
    cl::NeighborArrayUnit na;
    std::uint8_t fill;
    explicit SampleNaFixture(std::uint32_t max_w, std::uint32_t max_h, std::uint8_t fill_byte = 0xAA)
        : fill(fill_byte) {
        cl::neighborArrayUnitCtor(&na, max_w, max_h, 1, 1, cl::kNaFullMask);
        left.assign(na.left_array_size, fill_byte);
        top.assign(na.top_array_size, fill_byte);
        top_left.assign(na.top_left_array_size, fill_byte);
        na.left_array = left.data();
        na.top_array = top.data();
        na.top_left_array = top_left.data();
    }
};

// 16-bit NA fixture (unit_size=2, the HBD recon twin).
struct SampleNa16Fixture {
    std::vector<std::uint8_t> left;
    std::vector<std::uint8_t> top;
    std::vector<std::uint8_t> top_left;
    cl::NeighborArrayUnit na;
    explicit SampleNa16Fixture(std::uint32_t max_w, std::uint32_t max_h, std::uint8_t fill_byte = 0xAA) {
        cl::neighborArrayUnitCtor(&na, max_w, max_h, 2, 1, cl::kNaFullMask);
        left.assign(na.left_array_size * 2, fill_byte);
        top.assign(na.top_array_size * 2, fill_byte);
        top_left.assign(na.top_left_array_size * 2, fill_byte);
        na.left_array = left.data();
        na.top_array = top.data();
        na.top_left_array = top_left.data();
    }
};

// 8-bit: the reference writes top/left/topleft from the recon block
// (bottom row + right column, both directions of the topleft).
TEST_CASE("intra TXS: tx_search_update_recon_sample_neighbor_array (8-bit)") {
    SampleNaFixture fx(16, 16);
    constexpr std::uint32_t kWidth = 8, kHeight = 8, kStride = 8;
    std::vector<std::uint8_t> recon(kWidth * kHeight, 0);
    for (std::uint32_t r = 0; r < kHeight; ++r)
        for (std::uint32_t c = 0; c < kWidth; ++c)
            recon[r * kStride + c] = static_cast<std::uint8_t>(r * 32 + c);

    const std::uint32_t txb_origin_x = 2, txb_origin_y = 3;
    const std::uint32_t input_origin_x = 4, input_origin_y = 5;

    mdc::txSearchUpdateReconSampleNeighborArray(&fx.na, recon.data(), kStride, txb_origin_x, txb_origin_y,
                                                input_origin_x, input_origin_y, 4, 4, false);

    // top: the bottom row of the block (r = txb_origin_y + 3 = 6), at
    // pic_origin_x = 4.
    for (std::uint32_t i = 0; i < 4; ++i)
        CHECK(fx.top[input_origin_x + i] == recon[(txb_origin_y + 3) * kStride + txb_origin_x + i]);
    // left: the right column of the block (c = txb_origin_x + 3 = 5), at
    // pic_origin_y = 5.
    for (std::uint32_t i = 0; i < 4; ++i)
        CHECK(fx.left[input_origin_y + i] == recon[(txb_origin_y + i) * kStride + txb_origin_x + 3]);
    // topleft: the bottom row, dst at left_array_size + pic_origin_x - (pic_origin_y + 3).
    const std::uint32_t bot_off = fx.na.left_array_size + input_origin_x - (input_origin_y + 3);
    for (std::uint32_t i = 0; i < 4; ++i)
        CHECK(fx.top_left[bot_off + i] == recon[(txb_origin_y + 3) * kStride + txb_origin_x + i]);
    // topleft: the right column going up, dst at left_array_size + (pic_origin_x + 3) - pic_origin_y.
    const std::uint32_t right_off = fx.na.left_array_size + (input_origin_x + 3) - input_origin_y;
    for (std::uint32_t i = 0; i < 4; ++i)
        CHECK(fx.top_left[right_off - i] == recon[(txb_origin_y + i) * kStride + txb_origin_x + 3]);
}

// 16-bit twin: the same arithmetic, uint16 elements.
TEST_CASE("intra TXS: tx_search_update_recon_sample_neighbor_array (16-bit)") {
    SampleNa16Fixture fx(16, 16);
    constexpr std::uint32_t kWidth = 8, kHeight = 8, kStride = 8;
    std::vector<std::uint16_t> recon(kWidth * kHeight, 0);
    for (std::uint32_t r = 0; r < kHeight; ++r)
        for (std::uint32_t c = 0; c < kWidth; ++c)
            recon[r * kStride + c] = static_cast<std::uint16_t>(1000 + r * 32 + c);

    const std::uint32_t txb_origin_x = 2, txb_origin_y = 3;
    const std::uint32_t input_origin_x = 4, input_origin_y = 5;

    mdc::txSearchUpdateReconSampleNeighborArray(&fx.na, reinterpret_cast<const std::uint8_t*>(recon.data()),
                                                kStride, txb_origin_x, txb_origin_y,
                                                input_origin_x, input_origin_y, 4, 4, true);

    std::uint16_t* top16 = reinterpret_cast<std::uint16_t*>(fx.top.data());
    std::uint16_t* left16 = reinterpret_cast<std::uint16_t*>(fx.left.data());
    std::uint16_t* topleft16 = reinterpret_cast<std::uint16_t*>(fx.top_left.data());

    for (std::uint32_t i = 0; i < 4; ++i)
        CHECK(top16[input_origin_x + i] == recon[(txb_origin_y + 3) * kStride + txb_origin_x + i]);
    for (std::uint32_t i = 0; i < 4; ++i)
        CHECK(left16[input_origin_y + i] == recon[(txb_origin_y + i) * kStride + txb_origin_x + 3]);
    const std::uint32_t bot_off = fx.na.left_array_size + input_origin_x - (input_origin_y + 3);
    for (std::uint32_t i = 0; i < 4; ++i)
        CHECK(topleft16[bot_off + i] == recon[(txb_origin_y + 3) * kStride + txb_origin_x + i]);
    const std::uint32_t right_off = fx.na.left_array_size + (input_origin_x + 3) - input_origin_y;
    for (std::uint32_t i = 0; i < 4; ++i)
        CHECK(topleft16[right_off - i] == recon[(txb_origin_y + i) * kStride + txb_origin_x + 3]);
}

// 8-bit / 16-bit recon NA selection + the dc-sign NA pick.
TEST_CASE("intra TXS: tx_initialize_neighbor_arrays selects the recon NA by tx_depth/hbd/is_inter") {
    cl::NeighborArrayUnit depth0{}, depth1{}, depth2{};
    cl::NeighborArrayUnit depth0_16{}, depth1_16{}, depth2_16{};
    cl::NeighborArrayUnit y_dcs{}, dc_sign{};
    mdc::TxsPcsNas nas;
    nas.md_luma_recon_na = &depth0;
    nas.md_tx_depth_1_luma_recon_na = &depth1;
    nas.md_tx_depth_2_luma_recon_na = &depth2;
    nas.md_luma_recon_na_16bit = &depth0_16;
    nas.md_tx_depth_1_luma_recon_na_16bit = &depth1_16;
    nas.md_tx_depth_2_luma_recon_na_16bit = &depth2_16;
    nas.md_y_dcs_na = &y_dcs;
    nas.md_tx_depth_1_luma_dc_sign_level_coeff_na = &dc_sign;

    mdc::FlCtx ctx{};
    ctx.tx_depth = 0;
    ctx.hbd_md = 0;
    ctx.txSearchReconNa = nullptr;
    ctx.txSearchReconNa16bit = nullptr;
    ctx.fullLoopLumaDcSignNa = nullptr;
    mdc::txInitializeNeighborArrays(nas, &ctx, false);
    CHECK(ctx.txSearchReconNa == &depth0);
    CHECK(ctx.txSearchReconNa16bit == nullptr);
    CHECK(ctx.fullLoopLumaDcSignNa == &y_dcs);

    ctx = mdc::FlCtx{};
    ctx.tx_depth = 1;
    ctx.hbd_md = 0;
    ctx.txSearchReconNa = nullptr;
    ctx.txSearchReconNa16bit = nullptr;
    ctx.fullLoopLumaDcSignNa = nullptr;
    mdc::txInitializeNeighborArrays(nas, &ctx, false);
    CHECK(ctx.txSearchReconNa == &depth1);
    CHECK(ctx.fullLoopLumaDcSignNa == &dc_sign);

    ctx = mdc::FlCtx{};
    ctx.tx_depth = 2;
    ctx.hbd_md = 1;
    ctx.txSearchReconNa = nullptr;
    ctx.txSearchReconNa16bit = nullptr;
    ctx.fullLoopLumaDcSignNa = nullptr;
    mdc::txInitializeNeighborArrays(nas, &ctx, false);
    CHECK(ctx.txSearchReconNa == nullptr);
    CHECK(ctx.txSearchReconNa16bit == &depth2_16);
    CHECK(ctx.fullLoopLumaDcSignNa == &dc_sign);

    // inter: the recon NA is not set (the reference only sets it for intra);
    // the dc-sign NA is still set.
    ctx = mdc::FlCtx{};
    ctx.tx_depth = 1;
    ctx.hbd_md = 0;
    ctx.txSearchReconNa = &depth2;  // a sentinel, must remain untouched
    ctx.txSearchReconNa16bit = nullptr;
    ctx.fullLoopLumaDcSignNa = nullptr;
    mdc::txInitializeNeighborArrays(nas, &ctx, true);
    CHECK(ctx.txSearchReconNa == &depth2);
    CHECK(ctx.fullLoopLumaDcSignNa == &dc_sign);
}

// tx_update_neighbor_arrays: the intra-TXS recon NA write + the dc-sign
// mode-write (PU-granularity, TOP_AND_LEFT_ONLY).
TEST_CASE("intra TXS: tx_update_neighbor_arrays writes the recon NA and the dc-sign NA") {
    cl::buildTxOrg();

    // A sample-grained recon NA (FULL mask) + a PU-grained dc-sign NA
    // (TOP_AND_LEFT_ONLY).
    SampleNaFixture reconFx(64, 64);
    cl::NeighborArrayUnit dcSign{};
    cl::neighborArrayUnitCtor(&dcSign, 64, 64, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> dcLeft(dcSign.left_array_size, 0xAA);
    std::vector<std::uint8_t> dcTop(dcSign.top_array_size, 0xAA);
    dcSign.left_array = dcLeft.data();
    dcSign.top_array = dcTop.data();
    dcSign.top_left_array = nullptr;

    // A 64x64 recon buffer with a known pattern.
    constexpr std::uint32_t kStride = 64;
    std::vector<std::uint8_t> recon(kStride * 64, 0);
    for (std::uint32_t r = 0; r < 64; ++r)
        for (std::uint32_t c = 0; c < 64; ++c)
            recon[r * kStride + c] = static_cast<std::uint8_t>(100 + (r & 7) * 8 + (c & 7));

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.hbd_md = 0;
    ctx.tx_depth = 1;
    ctx.txb_itr = 0;
    ctx.txSearchReconNa = &reconFx.na;
    mdc::TxsPcsNas nas; nas.md_tx_depth_1_luma_dc_sign_level_coeff_na = &dcSign;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.recon.buf = recon.data();
    bf.recon.stride = kStride;
    bf.quant_dc_y[0] = 0xAB;

    const entropy::TxSize tx_size = entropy::txDepthToTxSize[1][entropy::BLOCK_64X64];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    const auto& tx_org = cl::txOrg[entropy::BLOCK_64X64][0][1][0];

    mdc::txUpdateNeighborArrays(nas, &ctx, &bf, false);

    // The recon NA: top row at input_origin_x = blk_org_x + tx_org.x.
    const std::uint32_t input_origin_x = ctx.blk_org_x + tx_org.x;
    const std::uint32_t input_origin_y = ctx.blk_org_y + tx_org.y;
    for (int i = 0; i < tx_width; ++i)
        CHECK(reconFx.top[input_origin_x + i] ==
              recon[(tx_org.y + tx_height - 1) * kStride + tx_org.x + i]);
    for (int i = 0; i < tx_height; ++i)
        CHECK(reconFx.left[input_origin_y + i] ==
              recon[(tx_org.y + i) * kStride + tx_org.x + tx_width - 1]);

    // The dc-sign NA: PU-granularity write of the dc_sign byte at
    // input_origin_x/y (top_and_left_only, so no topleft).
    for (int i = 0; i < (tx_width >> 2); ++i)
        CHECK(dcTop[(input_origin_x >> 2) + i] == 0xAB);
    for (int i = 0; i < (tx_height >> 2); ++i)
        CHECK(dcLeft[(input_origin_y >> 2) + i] == 0xAB);
}

// tx_update_neighbor_arrays (inter): the dc-sign write still lands; the
// recon NA write is skipped (the reference only writes it for intra).
TEST_CASE("intra TXS: tx_update_neighbor_arrays (inter) skips the recon write") {
    cl::buildTxOrg();

    SampleNaFixture reconFx(64, 64);
    cl::NeighborArrayUnit dcSign{};
    cl::neighborArrayUnitCtor(&dcSign, 64, 64, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> dcLeft(dcSign.left_array_size, 0xAA);
    std::vector<std::uint8_t> dcTop(dcSign.top_array_size, 0xAA);
    dcSign.left_array = dcLeft.data();
    dcSign.top_array = dcTop.data();
    dcSign.top_left_array = nullptr;

    constexpr std::uint32_t kStride = 64;
    std::vector<std::uint8_t> recon(kStride * 64, 0);

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.hbd_md = 0;
    ctx.tx_depth = 1;
    ctx.txb_itr = 0;
    ctx.txSearchReconNa = &reconFx.na;
    mdc::TxsPcsNas nas; nas.md_tx_depth_1_luma_dc_sign_level_coeff_na = &dcSign;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::GLOBALMV;  // inter mode
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.recon.buf = recon.data();
    bf.recon.stride = kStride;
    bf.quant_dc_y[0] = 0x77;

    const entropy::TxSize tx_size = entropy::txDepthToTxSize[1][entropy::BLOCK_64X64];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    const auto& tx_org = cl::txOrg[entropy::BLOCK_64X64][1][1][0];

    mdc::txUpdateNeighborArrays(nas, &ctx, &bf, true);

    // No recon NA writes (the inter arm).
    for (int i = 0; i < static_cast<int>(reconFx.na.top_array_size); ++i)
        CHECK(reconFx.top[i] == 0xAA);
    // The dc-sign write still lands (at the inter tx_org).
    const std::uint32_t input_origin_x = ctx.blk_org_x + tx_org.x;
    const std::uint32_t input_origin_y = ctx.blk_org_y + tx_org.y;
    for (int i = 0; i < (tx_width >> 2); ++i)
        CHECK(dcTop[(input_origin_x >> 2) + i] == 0x77);
    for (int i = 0; i < (tx_height >> 2); ++i)
        CHECK(dcLeft[(input_origin_y >> 2) + i] == 0x77);
}

// tx_update_neighbor_arrays (no-op): tx_depth == 0 does nothing.
TEST_CASE("intra TXS: tx_update_neighbor_arrays (tx_depth 0) is a no-op") {
    cl::buildTxOrg();
    SampleNaFixture reconFx(64, 64);
    cl::NeighborArrayUnit dcSign{};
    cl::neighborArrayUnitCtor(&dcSign, 64, 64, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> dcLeft(dcSign.left_array_size, 0xAA);
    std::vector<std::uint8_t> dcTop(dcSign.top_array_size, 0xAA);
    dcSign.left_array = dcLeft.data();
    dcSign.top_array = dcTop.data();
    dcSign.top_left_array = nullptr;

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.tx_depth = 0;
    ctx.txb_itr = 0;
    ctx.txSearchReconNa = &reconFx.na;
    mdc::TxsPcsNas nas; nas.md_tx_depth_1_luma_dc_sign_level_coeff_na = &dcSign;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.quant_dc_y[0] = 0xAB;

    mdc::txUpdateNeighborArrays(nas, &ctx, &bf, false);

    for (int i = 0; i < static_cast<int>(reconFx.na.top_array_size); ++i)
        CHECK(reconFx.top[i] == 0xAA);
    for (int i = 0; i < static_cast<int>(dcSign.top_array_size); ++i)
        CHECK(dcTop[i] == 0xAA);
}

// tx_reset_neighbor_arrays: the recon-NA reset copies (8-bit) + the
// y_dcs PU copy. The intra arm only; the y_dcs copy runs for inter too.
TEST_CASE("intra TXS: tx_reset_neighbor_arrays copies recon NA + y_dcs PU") {
    // A sample-grained recon NA (FULL mask) big enough for the bwidth*2 copy.
    cl::NeighborArrayUnit src{};
    cl::neighborArrayUnitCtor(&src, 256, 256, 1, 1, cl::kNaFullMask);
    std::vector<std::uint8_t> srcLeft(src.left_array_size, 0x11);
    std::vector<std::uint8_t> srcTop(src.top_array_size, 0x22);
    std::vector<std::uint8_t> srcTopleft(src.top_left_array_size, 0x33);
    src.left_array = srcLeft.data();
    src.top_array = srcTop.data();
    src.top_left_array = srcTopleft.data();

    cl::NeighborArrayUnit dst{};
    cl::neighborArrayUnitCtor(&dst, 256, 256, 1, 1, cl::kNaFullMask);
    std::vector<std::uint8_t> dstLeft(dst.left_array_size, 0xAA);
    std::vector<std::uint8_t> dstTop(dst.top_array_size, 0xAA);
    std::vector<std::uint8_t> dstTopleft(dst.top_left_array_size, 0xAA);
    dst.left_array = dstLeft.data();
    dst.top_array = dstTop.data();
    dst.top_left_array = dstTopleft.data();

    // The PU-grained y_dcs NA pair.
    cl::NeighborArrayUnit ySrc{};
    cl::neighborArrayUnitCtor(&ySrc, 256, 256, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> ySrcLeft(ySrc.left_array_size, 0x44);
    std::vector<std::uint8_t> ySrcTop(ySrc.top_array_size, 0x55);
    ySrc.left_array = ySrcLeft.data();
    ySrc.top_array = ySrcTop.data();
    ySrc.top_left_array = nullptr;

    cl::NeighborArrayUnit yDst{};
    cl::neighborArrayUnitCtor(&yDst, 256, 256, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> yDstLeft(yDst.left_array_size, 0xAA);
    std::vector<std::uint8_t> yDstTop(yDst.top_array_size, 0xAA);
    yDst.left_array = yDstLeft.data();
    yDst.top_array = yDstTop.data();
    yDst.top_left_array = nullptr;

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 32;
    ctx.sb_origin_y = 0;
    ctx.sbSizeLuma = 64;
    ctx.hbd_md = 0;
    ctx.tx_depth = 1;
    mdc::TxsPcsNas nas;
    nas.md_luma_recon_na = &src;
    nas.md_tx_depth_1_luma_recon_na = &dst;
    nas.md_tx_depth_2_luma_recon_na = &dst;
    nas.md_y_dcs_na = &ySrc;
    nas.md_tx_depth_1_luma_dc_sign_level_coeff_na = &yDst;

    mdc::txResetNeighborArrays(nas, &ctx, false, ctx.tx_depth);

    // Copy 1 (topleft mask): the topleft ring at org (0,32), bwidth=64, bheight=64.
    const std::uint32_t bot_off = src.left_array_size + 0 - (32 + 63);
    for (std::uint32_t i = 0; i < (64 + 64 - 1); ++i)
        CHECK(dstTopleft[bot_off + i] == srcTopleft[bot_off + i]);

    // Copy 2 (top_and_left_only): bwidth*2 = 128, bh = MIN(128, 64 - 32) = 32.
    for (std::uint32_t i = 0; i < 128; ++i)
        CHECK(dstTop[i] == srcTop[i]);
    for (std::uint32_t i = 0; i < 32; ++i)
        CHECK(dstLeft[32 + i] == srcLeft[32 + i]);

    // The y_dcs PU copy: top/left at (0,32), bwidth=64, bheight=64.
    for (std::uint32_t i = 0; i < 16; ++i)
        CHECK(yDstTop[i] == ySrcTop[i]);
    for (std::uint32_t i = 0; i < 16; ++i)
        CHECK(yDstLeft[8 + i] == ySrcLeft[8 + i]);
}

// tx_reset_neighbor_arrays (inter): the recon copies are skipped, the
// y_dcs PU copy still lands.
TEST_CASE("intra TXS: tx_reset_neighbor_arrays (inter) skips the recon copies") {
    cl::NeighborArrayUnit src{};
    cl::neighborArrayUnitCtor(&src, 256, 256, 1, 1, cl::kNaFullMask);
    std::vector<std::uint8_t> srcLeft(src.left_array_size, 0x11);
    std::vector<std::uint8_t> srcTop(src.top_array_size, 0x22);
    std::vector<std::uint8_t> srcTopleft(src.top_left_array_size, 0x33);
    src.left_array = srcLeft.data();
    src.top_array = srcTop.data();
    src.top_left_array = srcTopleft.data();

    cl::NeighborArrayUnit dst{};
    cl::neighborArrayUnitCtor(&dst, 256, 256, 1, 1, cl::kNaFullMask);
    std::vector<std::uint8_t> dstLeft(dst.left_array_size, 0xAA);
    std::vector<std::uint8_t> dstTop(dst.top_array_size, 0xAA);
    std::vector<std::uint8_t> dstTopleft(dst.top_left_array_size, 0xAA);
    dst.left_array = dstLeft.data();
    dst.top_array = dstTop.data();
    dst.top_left_array = dstTopleft.data();

    cl::NeighborArrayUnit ySrc{};
    cl::neighborArrayUnitCtor(&ySrc, 256, 256, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> ySrcLeft(ySrc.left_array_size, 0x44);
    std::vector<std::uint8_t> ySrcTop(ySrc.top_array_size, 0x55);
    ySrc.left_array = ySrcLeft.data();
    ySrc.top_array = ySrcTop.data();
    ySrc.top_left_array = nullptr;

    cl::NeighborArrayUnit yDst{};
    cl::neighborArrayUnitCtor(&yDst, 256, 256, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> yDstLeft(yDst.left_array_size, 0xAA);
    std::vector<std::uint8_t> yDstTop(yDst.top_array_size, 0xAA);
    yDst.left_array = yDstLeft.data();
    yDst.top_array = yDstTop.data();
    yDst.top_left_array = nullptr;

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.sb_origin_y = 0;
    ctx.sbSizeLuma = 64;
    ctx.hbd_md = 0;
    ctx.tx_depth = 1;
    mdc::TxsPcsNas nas;
    nas.md_luma_recon_na = &src;
    nas.md_tx_depth_1_luma_recon_na = &dst;
    nas.md_y_dcs_na = &ySrc;
    nas.md_tx_depth_1_luma_dc_sign_level_coeff_na = &yDst;

    mdc::txResetNeighborArrays(nas, &ctx, true, ctx.tx_depth);

    // The recon copies are skipped: dst stays 0xAA.
    for (std::uint32_t i = 0; i < dst.top_array_size; ++i)
        CHECK(dstTop[i] == 0xAA);
    for (std::uint32_t i = 0; i < dst.left_array_size; ++i)
        CHECK(dstLeft[i] == 0xAA);
    for (std::uint32_t i = 0; i < dst.top_left_array_size; ++i)
        CHECK(dstTopleft[i] == 0xAA);
    // The y_dcs PU copy still lands.
    for (std::uint32_t i = 0; i < 16; ++i)
        CHECK(yDstTop[i] == ySrcTop[i]);
    for (std::uint32_t i = 0; i < 16; ++i)
        CHECK(yDstLeft[i] == ySrcLeft[i]);
}

// tx_reset_neighbor_arrays (tx_depth 0): a no-op.
TEST_CASE("intra TXS: tx_reset_neighbor_arrays (tx_depth 0) is a no-op") {
    cl::NeighborArrayUnit src{};
    cl::neighborArrayUnitCtor(&src, 256, 256, 1, 1, cl::kNaFullMask);
    std::vector<std::uint8_t> srcLeft(src.left_array_size, 0x11);
    std::vector<std::uint8_t> srcTop(src.top_array_size, 0x22);
    std::vector<std::uint8_t> srcTopleft(src.top_left_array_size, 0x33);
    src.left_array = srcLeft.data();
    src.top_array = srcTop.data();
    src.top_left_array = srcTopleft.data();

    cl::NeighborArrayUnit dst{};
    cl::neighborArrayUnitCtor(&dst, 256, 256, 1, 1, cl::kNaFullMask);
    std::vector<std::uint8_t> dstLeft(dst.left_array_size, 0xAA);
    std::vector<std::uint8_t> dstTop(dst.top_array_size, 0xAA);
    std::vector<std::uint8_t> dstTopleft(dst.top_left_array_size, 0xAA);
    dst.left_array = dstLeft.data();
    dst.top_array = dstTop.data();
    dst.top_left_array = dstTopleft.data();

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.sb_origin_y = 0;
    ctx.sbSizeLuma = 64;
    ctx.hbd_md = 0;
    ctx.tx_depth = 0;
    mdc::TxsPcsNas nas;
    nas.md_luma_recon_na = &src;
    nas.md_tx_depth_1_luma_recon_na = &dst;
    nas.md_y_dcs_na = &src;
    nas.md_tx_depth_1_luma_dc_sign_level_coeff_na = &dst;

    mdc::txResetNeighborArrays(nas, &ctx, false, ctx.tx_depth);

    for (std::uint32_t i = 0; i < dst.top_array_size; ++i)
        CHECK(dstTop[i] == 0xAA);
}

// copy_txt_data: the winning tx-type's rec_coeff / quant / recon scratch
// planes copied back onto the base candidate buffer.
TEST_CASE("intra TXS: copy_txt_data copies the three scratch planes") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.tx_depth = 1;
    ctx.txb_1d_offset = 4;
    ctx.hbd_md = 0;

    const entropy::TxSize tx_size = entropy::txDepthToTxSize[1][entropy::BLOCK_64X64];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    const std::uint32_t n = static_cast<std::uint32_t>(tx_width * tx_height);

    std::vector<std::int32_t> candRecCoeff(n + 4, 0xCCCC);
    std::vector<std::int32_t> candQuant(n + 4, 0xCCCC);
    std::vector<std::int32_t> scratchRecCoeff(n + 4, 0);
    std::vector<std::int32_t> scratchQuant(n + 4, 0);
    for (std::uint32_t i = 0; i < n + 4; ++i) {
        scratchRecCoeff[i] = static_cast<std::int32_t>(1000 + i);
        scratchQuant[i] = static_cast<std::int32_t>(2000 + i);
    }

    constexpr std::uint32_t kStride = 64;
    constexpr std::uint32_t kReconSize = kStride * 64;
    std::vector<std::uint8_t> candRecon(kReconSize, 0xCC);
    std::vector<std::uint8_t> scratchRecon(kReconSize, 0);
    for (std::uint32_t i = 0; i < kReconSize; ++i)
        scratchRecon[i] = static_cast<std::uint8_t>(i & 0xFF);

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.rec_coeff.buf = reinterpret_cast<std::uint8_t*>(candRecCoeff.data());
    bf.quant.buf = reinterpret_cast<std::uint8_t*>(candQuant.data());
    bf.recon.buf = candRecon.data();
    bf.recon.stride = kStride;

    mdc::PicBuf txtScratchRecCoeff[16], txtScratchQuant[16], txtScratchRecon[16];
    txtScratchRecCoeff[3].buf = reinterpret_cast<std::uint8_t*>(scratchRecCoeff.data());
    txtScratchQuant[3].buf = reinterpret_cast<std::uint8_t*>(scratchQuant.data());
    txtScratchRecon[3].buf = scratchRecon.data();
    txtScratchRecon[3].stride = kStride;

    const std::uint32_t txb_origin_index = 17;

    mdc::copyTxtData(&ctx, &bf, txb_origin_index, 3 /* ADST_DCT */, txtScratchRecCoeff,
                     txtScratchQuant, txtScratchRecon);

    // rec_coeff + quant copies (int32 at txb_1d_offset).
    for (std::uint32_t i = 0; i < n; ++i) {
        CHECK(candRecCoeff[ctx.txb_1d_offset + i] == scratchRecCoeff[ctx.txb_1d_offset + i]);
        CHECK(candQuant[ctx.txb_1d_offset + i] == scratchQuant[ctx.txb_1d_offset + i]);
    }
    // recon copy (8-bit, cand_bf recon stride for src and dst).
    for (std::int32_t j = 0; j < tx_height; ++j)
        for (int c = 0; c < tx_width; ++c)
            CHECK(candRecon[txb_origin_index + j * kStride + c] ==
                  scratchRecon[txb_origin_index + j * kStride + c]);
}

// copy_txt_data (16-bit): the recon copy casts to uint16 elements.
TEST_CASE("intra TXS: copy_txt_data (16-bit) copies the recon planes") {
    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.tx_depth = 1;
    ctx.txb_1d_offset = 2;
    ctx.hbd_md = 1;

    const entropy::TxSize tx_size = entropy::txDepthToTxSize[1][entropy::BLOCK_64X64];
    const int tx_width = entropy::txSizeWide[tx_size];
    const int tx_height = entropy::txSizeHigh[tx_size];
    const std::uint32_t n = static_cast<std::uint32_t>(tx_width * tx_height);

    std::vector<std::int32_t> candRecCoeff(n + 2, 0xCCCC);
    std::vector<std::int32_t> candQuant(n + 2, 0xCCCC);
    std::vector<std::int32_t> scratchRecCoeff(n + 2, 0);
    std::vector<std::int32_t> scratchQuant(n + 2, 0);
    for (std::uint32_t i = 0; i < n + 2; ++i) {
        scratchRecCoeff[i] = static_cast<std::int32_t>(3000 + i);
        scratchQuant[i] = static_cast<std::int32_t>(4000 + i);
    }

    constexpr std::uint32_t kStride = 32;  // uint16 elements
    constexpr std::uint32_t kReconSize = kStride * 64;
    std::vector<std::uint16_t> candRecon(kReconSize, 0xCCCC);
    std::vector<std::uint16_t> scratchRecon(kReconSize, 0);
    for (std::uint32_t i = 0; i < kReconSize; ++i)
        scratchRecon[i] = static_cast<std::uint16_t>(5000 + i);

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.rec_coeff.buf = reinterpret_cast<std::uint8_t*>(candRecCoeff.data());
    bf.quant.buf = reinterpret_cast<std::uint8_t*>(candQuant.data());
    bf.recon.buf = reinterpret_cast<std::uint8_t*>(candRecon.data());
    bf.recon.stride = kStride;

    mdc::PicBuf txtScratchRecCoeff[16], txtScratchQuant[16], txtScratchRecon[16];
    txtScratchRecCoeff[3].buf = reinterpret_cast<std::uint8_t*>(scratchRecCoeff.data());
    txtScratchQuant[3].buf = reinterpret_cast<std::uint8_t*>(scratchQuant.data());
    txtScratchRecon[3].buf = reinterpret_cast<std::uint8_t*>(scratchRecon.data());
    txtScratchRecon[3].stride = kStride;

    const std::uint32_t txb_origin_index = 5;

    mdc::copyTxtData(&ctx, &bf, txb_origin_index, 3 /* ADST_DCT */, txtScratchRecCoeff,
                     txtScratchQuant, txtScratchRecon);

    for (std::uint32_t i = 0; i < n; ++i) {
        CHECK(candRecCoeff[ctx.txb_1d_offset + i] == scratchRecCoeff[ctx.txb_1d_offset + i]);
        CHECK(candQuant[ctx.txb_1d_offset + i] == scratchQuant[ctx.txb_1d_offset + i]);
    }
    const std::uint16_t* cand16 = reinterpret_cast<const std::uint16_t*>(bf.recon.buf);
    const std::uint16_t* scratch16 = reinterpret_cast<const std::uint16_t*>(txtScratchRecon[3].buf);
    for (std::int32_t j = 0; j < tx_height; ++j)
        for (int c = 0; c < tx_width; ++c)
            CHECK(cand16[txb_origin_index + j * kStride + c] == scratch16[txb_origin_index + j * kStride + c]);
}

// av1_intra_luma_prediction: the intra sub-TU neighbor-array assembly + the
// prediction seam call. The seam records the corner-removed arrays (exactly
// what the reference passes to svt_av1_predict_intra_block) + the corner byte
// + the scalar args.
namespace {
struct RecordedIntraLumaPrediction {
    mdc::IntraLumaPredictionArgs args;
    std::vector<std::uint8_t> top;
    std::vector<std::uint8_t> left;
};
RecordedIntraLumaPrediction gRec;
void recordingIntraLumaPrediction(const mdc::FlCtx& ctx, mdc::MdCandBf& cand_bf,
                                 const mdc::IntraLumaPredictionArgs& args) {
    (void)ctx;
    (void)cand_bf;
    gRec.args = args;
    gRec.top.assign(args.top_neigh, args.top_neigh + args.top_neigh_bytes);
    gRec.left.assign(args.left_neigh, args.left_neigh + args.left_neigh_bytes);
}
}  // namespace

TEST_CASE("intra TXS: av1_intra_luma_prediction assembles the top/left arrays + the corner") {
    cl::buildTxOrg();

    SampleNaFixture reconFx(64, 64);
    // Fill the recon NA's top/left/topleft with known values.
    for (std::uint32_t i = 0; i < reconFx.na.top_array_size; ++i)
        reconFx.top[i] = static_cast<std::uint8_t>(0x21 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconFx.na.left_array_size; ++i)
        reconFx.left[i] = static_cast<std::uint8_t>(0x22 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconFx.na.top_left_array_size; ++i)
        reconFx.top_left[i] = static_cast<std::uint8_t>(0x23 + (i & 0x0F));

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.blk_org_x = 8;
    ctx.blk_org_y = 8;
    ctx.hbd_md = 0;
    ctx.shape = 0;
    ctx.sbSizeLuma = 64;
    ctx.tx_depth = 1;
    ctx.txb_itr = 0;
    ctx.txSearchReconNa = &reconFx.na;
    ctx.intraLumaPredictionFn = recordingIntraLumaPrediction;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 5;  // FILTER_INTRA_MODES
    cand.palette_colors = nullptr;
    cand.palette_size[0] = 0;

    mdc::PicBuf predBuf{};
    std::vector<std::uint8_t> predData(64 * 64, 0xEE);
    predBuf.buf = predData.data();
    predBuf.stride = 64;

    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predBuf;

    gRec = RecordedIntraLumaPrediction{};
    mdc::av1IntraLumaPrediction(&ctx, &bf);

    // The seam must have fired exactly once.
    CHECK(gRec.args.bsize == entropy::BLOCK_64X64);
    CHECK(gRec.args.tx_size == entropy::TX_32X32);
    CHECK(gRec.args.mode == l16_rdo::DC_PRED);
    CHECK(gRec.args.angle_delta == 0);
    CHECK(gRec.args.use_palette == 0);
    CHECK(gRec.args.filter_intra_mode == 5);
    CHECK(gRec.args.dstOffsetX == 0);
    CHECK(gRec.args.dstOffsetY == 0);
    CHECK(gRec.args.shape == 0);
    CHECK(gRec.args.txbOriginX == 0);
    CHECK(gRec.args.txbOriginY == 0);
    CHECK(gRec.args.bitDepth == 8);
    CHECK(gRec.args.pred == predData.data());
    CHECK(gRec.args.predStride == 64);

    // tx_depth=1, bsize=64X64 -> tx_size = TX_32X32 -> tx_width/height = 32.
    // intra_size = {1,1} (DC_PRED) -> top count = 32, left count = 32.
    CHECK(gRec.args.top_neigh_bytes == 32);
    CHECK(gRec.args.left_neigh_bytes == 32);
    CHECK(gRec.top.size() == 32);
    CHECK(gRec.left.size() == 32);

    // The top row: recon NA top_array + 8 (txb_origin_x), 32 bytes.
    for (std::uint32_t i = 0; i < 32; ++i)
        CHECK(gRec.top[i] == reconFx.top[8 + i]);
    // The left column: recon NA left_array + 8 (txb_origin_y), 32 bytes.
    for (std::uint32_t i = 0; i < 32; ++i)
        CHECK(gRec.left[i] == reconFx.left[8 + i]);
    // The corner: the topleft offset = left_array_size + 8 - 8 = left_array_size.
    const std::uint32_t tl_offset = reconFx.na.left_array_size + 8 - 8;
    CHECK(gRec.args.cornerByte == reconFx.top_left[tl_offset]);
}

// av1_intra_luma_prediction (16-bit): the hbd twin.
TEST_CASE("intra TXS: av1_intra_luma_prediction (16-bit)") {
    cl::buildTxOrg();

    SampleNa16Fixture reconFx(64, 64);
    std::uint16_t* top16 = reinterpret_cast<std::uint16_t*>(reconFx.top.data());
    std::uint16_t* left16 = reinterpret_cast<std::uint16_t*>(reconFx.left.data());
    std::uint16_t* topleft16 = reinterpret_cast<std::uint16_t*>(reconFx.top_left.data());
    for (std::uint32_t i = 0; i < reconFx.na.top_array_size; ++i)
        top16[i] = static_cast<std::uint16_t>(0x21 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconFx.na.left_array_size; ++i)
        left16[i] = static_cast<std::uint16_t>(0x22 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconFx.na.top_left_array_size; ++i)
        topleft16[i] = static_cast<std::uint16_t>(0x23 + (i & 0x0F));

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.blk_org_x = 8;
    ctx.blk_org_y = 8;
    ctx.hbd_md = 1;
    ctx.shape = 0;
    ctx.sbSizeLuma = 64;
    ctx.tx_depth = 1;
    ctx.txb_itr = 0;
    ctx.txSearchReconNa16bit = &reconFx.na;
    ctx.intraLumaPredictionFn = recordingIntraLumaPrediction;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 5;
    cand.palette_colors = nullptr;
    cand.palette_size[0] = 0;

    mdc::PicBuf predBuf{};
    std::vector<std::uint8_t> predData(64 * 64 * 2, 0xEE);
    predBuf.buf = predData.data();
    predBuf.stride = 64;

    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predBuf;

    gRec = RecordedIntraLumaPrediction{};
    mdc::av1IntraLumaPrediction(&ctx, &bf);

    CHECK(gRec.args.bitDepth == 10);
    CHECK(gRec.args.top_neigh_bytes == 64);  // (32 * 1) << 1
    CHECK(gRec.args.left_neigh_bytes == 64);
    CHECK(gRec.top.size() == 64);
    CHECK(gRec.left.size() == 64);
    // The top row: recon NA top_array (uint16) + 8 elements = byte offset 16.
    for (std::uint32_t i = 0; i < 32; ++i)
        CHECK(gRec.top[i * 2] == static_cast<std::uint8_t>(top16[8 + i] & 0xFF));
    // The left column.
    for (std::uint32_t i = 0; i < 32; ++i)
        CHECK(gRec.left[i * 2] == static_cast<std::uint8_t>(left16[8 + i] & 0xFF));
    // The corner: topleft offset = left_array_size + 8 - 8.
    const std::uint32_t tl_offset = reconFx.na.left_array_size + 8 - 8;
    CHECK(gRec.args.cornerByte == topleft16[tl_offset]);
}

// av1_intra_luma_prediction (directional): the intra_size table selects
// {2,1} for D45_PRED (top=2, left=1).
TEST_CASE("intra TXS: av1_intra_luma_prediction (directional D45_PRED)") {
    cl::buildTxOrg();

    // D45 uses the {2,1} intra unit, reading 64 top bytes from blk origin 8;
    // the full-mask NA must cover blk origin + tx extent (8 + 64 = 72).
    SampleNaFixture reconFx(72, 72);
    for (std::uint32_t i = 0; i < reconFx.na.top_array_size; ++i)
        reconFx.top[i] = static_cast<std::uint8_t>(0x31 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconFx.na.left_array_size; ++i)
        reconFx.left[i] = static_cast<std::uint8_t>(0x32 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconFx.na.top_left_array_size; ++i)
        reconFx.top_left[i] = static_cast<std::uint8_t>(0x33 + (i & 0x0F));

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.blk_org_x = 8;
    ctx.blk_org_y = 8;
    ctx.hbd_md = 0;
    ctx.shape = 0;
    ctx.sbSizeLuma = 64;
    ctx.tx_depth = 1;
    ctx.txb_itr = 0;
    ctx.txSearchReconNa = &reconFx.na;
    ctx.intraLumaPredictionFn = recordingIntraLumaPrediction;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::D45_PRED;
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 5;
    cand.palette_colors = nullptr;
    cand.palette_size[0] = 0;

    mdc::PicBuf predBuf{};
    std::vector<std::uint8_t> predData(64 * 64, 0xEE);
    predBuf.buf = predData.data();
    predBuf.stride = 64;

    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predBuf;

    gRec = RecordedIntraLumaPrediction{};
    mdc::av1IntraLumaPrediction(&ctx, &bf);

    // D45_PRED -> intra_size = {2,1}: top = 32*2 = 64 bytes, left = 32*1 = 32 bytes.
    CHECK(gRec.args.top_neigh_bytes == 64);
    CHECK(gRec.args.left_neigh_bytes == 32);
    CHECK(gRec.top.size() == 64);
    CHECK(gRec.left.size() == 32);
    for (std::uint32_t i = 0; i < 64; ++i)
        CHECK(gRec.top[i] == reconFx.top[8 + i]);
    for (std::uint32_t i = 0; i < 32; ++i)
        CHECK(gRec.left[i] == reconFx.left[8 + i]);
}

// av1_intra_luma_prediction (angle_delta != 0): the intra_size falls back
// to {2,2} (top=2, left=2).
TEST_CASE("intra TXS: av1_intra_luma_prediction (angle_delta != 0 -> {2,2})") {
    cl::buildTxOrg();

    // angle_delta != 0 uses {2,2}, reading 64 top bytes from blk origin 8;
    // the full-mask NA must cover blk origin + tx extent (8 + 64 = 72).
    SampleNaFixture reconFx(72, 72);
    for (std::uint32_t i = 0; i < reconFx.na.top_array_size; ++i)
        reconFx.top[i] = static_cast<std::uint8_t>(0x41 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconFx.na.left_array_size; ++i)
        reconFx.left[i] = static_cast<std::uint8_t>(0x42 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconFx.na.top_left_array_size; ++i)
        reconFx.top_left[i] = static_cast<std::uint8_t>(0x43 + (i & 0x0F));

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_64X64;
    ctx.geom.bwidth = 64;
    ctx.geom.bheight = 64;
    ctx.blk_org_x = 8;
    ctx.blk_org_y = 8;
    ctx.hbd_md = 0;
    ctx.shape = 0;
    ctx.sbSizeLuma = 64;
    ctx.tx_depth = 1;
    ctx.txb_itr = 0;
    ctx.txSearchReconNa = &reconFx.na;
    ctx.intraLumaPredictionFn = recordingIntraLumaPrediction;

    mdc::MdCand cand{};
    cand.mode = l16_rdo::D45_PRED;
    cand.angle_delta_y = 2;  // angle_delta != 0 -> {2,2}
    cand.filter_intra_mode = 5;
    cand.palette_colors = nullptr;
    cand.palette_size[0] = 0;

    mdc::PicBuf predBuf{};
    std::vector<std::uint8_t> predData(64 * 64, 0xEE);
    predBuf.buf = predData.data();
    predBuf.stride = 64;

    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predBuf;

    gRec = RecordedIntraLumaPrediction{};
    mdc::av1IntraLumaPrediction(&ctx, &bf);

    // angle_delta != 0 -> intra_size = {2,2}: top = 32*2 = 64 bytes.
    // left: multipler = (8 % 64 + 32*2) > 64 -> 8+64=72 > 64 -> 1 -> 32*1 = 32 bytes.
    CHECK(gRec.args.top_neigh_bytes == 64);
    CHECK(gRec.args.left_neigh_bytes == 32);
    CHECK(gRec.top.size() == 64);
    CHECK(gRec.left.size() == 32);
    for (std::uint32_t i = 0; i < 64; ++i)
        CHECK(gRec.top[i] == reconFx.top[8 + i]);
    for (std::uint32_t i = 0; i < 32; ++i)
        CHECK(gRec.left[i] == reconFx.left[8 + i]);
}

// -----------------------------------------------------------------------------
// The wiring test: performTxPartitioning with TXS on + an intra row.
// -----------------------------------------------------------------------------
namespace {

// Fixture prediction leaves: the full-loop prediction seams (the intra path
// fills the pred plane; the inter path is not exercised here).
void testPredIntra(mdc::FlCtx& ctx, mdc::MdCandBf& bf) {
    const int bw = static_cast<int>(ctx.geom.bwidth), bh = static_cast<int>(ctx.geom.bheight);
    for (int r = 0; r < bh; ++r)
        for (int c = 0; c < bw; ++c)
            bf.pred.buf[r * bf.pred.stride + c] = static_cast<std::uint8_t>(128);
}
void testPredInter(mdc::FlCtx& ctx, mdc::MdCandBf& bf) {
    (void)ctx; (void)bf;
}

// Fixture leaves: identical to the P3-6/P3-4 fixture leaves (Section 11
// formulas).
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

}  // namespace

TEST_CASE("intra TXS wiring: performTxPartitioning wires the intra-TXS gates") {
    cl::buildTxOrg();

    // -- NA fixtures --
    SampleNaFixture reconNa(64, 64);
    for (std::uint32_t i = 0; i < reconNa.na.top_array_size; ++i)
        reconNa.top[i] = static_cast<std::uint8_t>(0x50 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconNa.na.left_array_size; ++i)
        reconNa.left[i] = static_cast<std::uint8_t>(0x60 + (i & 0x0F));
    for (std::uint32_t i = 0; i < reconNa.na.top_left_array_size; ++i)
        reconNa.top_left[i] = static_cast<std::uint8_t>(0x70 + (i & 0x0F));

    cl::NeighborArrayUnit y_dcs{};
    cl::neighborArrayUnitCtor(&y_dcs, 64, 64, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> y_dcs_left(y_dcs.left_array_size, 0xAA);
    std::vector<std::uint8_t> y_dcs_top(y_dcs.top_array_size, 0xAA);
    y_dcs.left_array = y_dcs_left.data();
    y_dcs.top_array = y_dcs_top.data();

    cl::NeighborArrayUnit dc_sign_dst{};
    cl::neighborArrayUnitCtor(&dc_sign_dst, 64, 64, 1, 4, cl::kNaTopAndLeftOnlyMask);
    std::vector<std::uint8_t> dc_sign_left(dc_sign_dst.left_array_size, 0xAA);
    std::vector<std::uint8_t> dc_sign_top(dc_sign_dst.top_array_size, 0xAA);
    dc_sign_dst.left_array = dc_sign_left.data();
    dc_sign_dst.top_array = dc_sign_top.data();

    cl::NeighborArrayUnit td1_recon{};
    cl::neighborArrayUnitCtor(&td1_recon, 64, 64, 1, 1, cl::kNaFullMask);
    std::vector<std::uint8_t> td1_left(td1_recon.left_array_size, 0xAA);
    std::vector<std::uint8_t> td1_top(td1_recon.top_array_size, 0xAA);
    std::vector<std::uint8_t> td1_topleft(td1_recon.top_left_array_size, 0xAA);
    td1_recon.left_array = td1_left.data();
    td1_recon.top_array = td1_top.data();
    td1_recon.top_left_array = td1_topleft.data();

    mdc::TxsPcsNas nas;
    nas.md_luma_recon_na = &reconNa.na;
    nas.md_tx_depth_1_luma_recon_na = &td1_recon;
    nas.md_y_dcs_na = &y_dcs;
    nas.md_tx_depth_1_luma_dc_sign_level_coeff_na = &dc_sign_dst;

    // -- Buffers --
    constexpr std::uint32_t kStride = 32;
    std::vector<std::uint8_t> srcY(64 * 64, 0);
    for (std::uint32_t r = 0; r < 64; ++r)
        for (std::uint32_t c = 0; c < 64; ++c)
            srcY[r * 64 + c] = static_cast<std::uint8_t>(128 + (((r * 13 + c * 7 + 3) % 45) - 22));
    std::vector<std::uint8_t> predY(kStride * 32, 0);
    std::vector<std::uint8_t> resY(kStride * 32 * 2, 0);
    std::vector<std::uint8_t> recY(kStride * 32, 0x5A);
    std::vector<std::uint8_t> quantY(kStride * 32 * 4, 0x5A);
    std::vector<std::uint8_t> recCoeffY(kStride * 32 * 4, 0x5A);
    std::vector<std::uint8_t> txCoeffY(kStride * 32 * 4, 0x5A);

    mdc::PicBuf srcBuf{};
    srcBuf.buf = srcY.data();
    srcBuf.stride = 64;

    mdc::PicBuf predBuf{};
    predBuf.buf = predY.data();
    predBuf.stride = kStride;

    mdc::PicBuf resBuf{};
    resBuf.buf = resY.data();
    resBuf.stride = kStride;

    mdc::PicBuf recBuf{};
    recBuf.buf = recY.data();
    recBuf.stride = kStride;

    mdc::PicBuf quantBuf{};
    quantBuf.buf = quantY.data();
    quantBuf.stride = kStride;

    mdc::PicBuf recCoeffBuf{};
    recCoeffBuf.buf = recCoeffY.data();
    recCoeffBuf.stride = kStride;

    mdc::PicBuf txCoeffBuf{};
    txCoeffBuf.buf = txCoeffY.data();
    txCoeffBuf.stride = kStride;

    // -- The depth-1 scratch candidate buffer (initTxCandBf needs it) --
    mdc::MdCand cand_d1{};
    cand_d1.mode = l16_rdo::DC_PRED;
    cand_d1.use_intrabc = 0;
    mdc::MdCandBf bf_d1{};
    bf_d1.cand = &cand_d1;
    bf_d1.pred = predBuf;
    bf_d1.residual = resBuf;
    bf_d1.recon = recBuf;
    bf_d1.quant = quantBuf;
    bf_d1.rec_coeff = recCoeffBuf;

    // -- The base candidate buffer --
    mdc::MdCand cand{};
    cand.mode = l16_rdo::DC_PRED;
    cand.use_intrabc = 0;
    cand.angle_delta_y = 0;
    cand.filter_intra_mode = 5;
    cand.palette_colors = nullptr;
    cand.palette_size[0] = 0;
    cand.tx_depth = 0;

    mdc::MdCandBf bf{};
    bf.cand = &cand;
    bf.pred = predBuf;
    bf.residual = resBuf;
    bf.recon = recBuf;
    bf.quant = quantBuf;
    bf.rec_coeff = recCoeffBuf;
    bf.full_cost = nullptr;
    bf.full_cost_ssim = nullptr;
    bf.valid_luma_pred = 1;

    mdc::FlCtx ctx{};
    ctx.geom.bsize = entropy::BLOCK_32X32;
    ctx.geom.bwidth = 32;
    ctx.geom.bheight = 32;
    ctx.geom.bwidth_uv = 16;
    ctx.geom.bheight_uv = 16;
    ctx.geom.sq_size = 32;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.sb_origin_y = 0;
    ctx.sbSizeLuma = 64;
    ctx.hbd_md = 0;
    ctx.shape = 0;
    ctx.txsEnabled = 1;
    ctx.mds_do_txs = 1;
    ctx.txsIntraClassMaxDepthSq = 1;
    ctx.txsIntraClassMaxDepthNsq = 1;
    ctx.performMds1 = 1;
    ctx.mdStage = 3;
    ctx.qp_index = 100;
    ctx.full_lambda_md[0] = 33847;
    ctx.full_lambda_md[1] = 33847;
    ctx.txShortcutBypassTxTh = 0;
    ctx.txShortcutApplyPfOnCoeffs = 0;
    ctx.useTxShortcutsMds3 = 0;
    ctx.coeffRateEstLvl = 0;   // the simple 6000 + eob*1000 arm (no rate tables)
    ctx.mds_do_spatial_sse = 1;
    ctx.mds_do_chroma = 0;
    ctx.mds_do_ifs = 0;
    ctx.updateSkipCtxDcSignCtx = 0;
    ctx.mds_subres_step = 0;
    ctx.alignedWidth = 64;
    ctx.alignedHeight = 64;
    ctx.acBias = 0.0;
    ctx.acBiasIsISlice = 0;
    ctx.acBiasTemporalLayerIndex = 0;
    ctx.tuneSsimLevel = 0;
    ctx.cflEnabled = 0;
    ctx.pfShape = 0;
    ctx.skipCoeffCtx = 0;
    ctx.skipModeCtx = 0;
    ctx.blkSkipDecision = 0;
    ctx.txMode = 0;
    ctx.reducedTxSet = 0;
    ctx.segmentId = 0;
    ctx.segQpOffset = 0;
    ctx.lumaTxbSkipContext = 0;
    ctx.lumaDcSignContext = 0;
    ctx.threeQuadEnergy = 0;
    ctx.txsPrevDepthCoeffExitTh = 0;
    ctx.txsQuadrantThSf = 0;
    ctx.needHbdCompMds3 = 0;
    ctx.isSubresSafe = 0;
    ctx.mimicOnlyTx4x4 = 0;
    ctx.cflCplxTh = 0;
    ctx.cflComplexity = 0;
    ctx.chromaComplexity = 0;
    ctx.fullLoopLeafUser = nullptr;
    ctx.fullLoopLeaves = pipeline::mdc::FullLoopLeaves{};
    ctx.fullLoopLeaves.estimateTransformFn = &fixtureEstimate;
    ctx.fullLoopLeaves.quantizeInvQuantizeFn = &fixtureQuantize;
    ctx.fullLoopLeaves.invTransformReconFn = &fixtureInvRecon;
    ctx.predTable[0] = &testPredIntra;
    ctx.predTable[1] = &testPredInter;
    ctx.txsNas = &nas;
    ctx.intraLumaPredictionFn = recordingIntraLumaPrediction;
    ctx.mdRateEstCtx = nullptr;
    ctx.mdLevelsBuf = nullptr;
    ctx.mdCoeffContexts = nullptr;
    ctx.txCoeffs = txCoeffBuf;
    ctx.tx_depth = 0;
    ctx.txb_itr = 0;
    ctx.txb_1d_offset = 0;

    // The depth-1 candidate buffer (initTxCandBf needs it).
    ctx.cand_bf_tx_depth_1 = &bf_d1;
    ctx.cand_bf_tx_depth_2 = nullptr;

    gRec = RecordedIntraLumaPrediction{};
    gRec.top.clear();
    gRec.left.clear();

    // The wired full loop: TXS on, intra (DC_PRED), end = 1 (txsIntraClassMaxDepthSq = 1).
    std::uint8_t start = 0xAA, end = 0xAA;
    pipeline::mdc::getStartEndTxDepth(&ctx, &bf, &start, &end);
    REQUIRE(start == 0);
    REQUIRE(end == 1);

    std::uint64_t y_coeff_bits = 0;
    std::uint64_t y_full_distortion[2][2] = {};
    pipeline::mdc::performTxPartitioning(&ctx, &bf, srcBuf, start, end, 100, &y_coeff_bits, y_full_distortion);

    // -- The wiring fired --
    // 1. The intra prediction seam fired (the intra-TXS gate was wired).
    CHECK(gRec.args.bsize == entropy::BLOCK_32X32);
    CHECK(gRec.args.mode == l16_rdo::DC_PRED);
    // 2. txInitializeNeighborArrays set the recon NA + the dc-sign NA (the
    //    depth-1 trial is the last initialize call).
    CHECK(ctx.txSearchReconNa == &td1_recon);
    CHECK(ctx.fullLoopLumaDcSignNa == &dc_sign_dst);
    // 3. txResetNeighborArrays copied the depth-0 NA into the depth-1 NA. The
    //    depth-1 TU loop overwrites the top region [0..32) with the TU
    //    values (4 TUs of 16px at depth 1, 32x32 block) - the reset copy is
    //    still observable in [32..64).
    for (std::uint32_t i = 32; i < td1_recon.top_array_size; ++i)
        CHECK(td1_top[i] == reconNa.top[i]);
    // 4. txUpdateNeighborArrays wrote the dc-sign NA (the dc-sign byte = 0,
    //    not the sentinel 0xAA).
    CHECK(dc_sign_top[0] == 0);
    // 5. The residual kernel computed the residual (input - pred).
    const std::int16_t* residual16 = reinterpret_cast<const std::int16_t*>(resBuf.buf);
    bool residual_changed = false;
    for (std::uint32_t i = 0; i < 32 * 32; ++i) {
        if (residual16[i] != 0) { residual_changed = true; break; }
    }
    CHECK(residual_changed);
}

}  // namespace
