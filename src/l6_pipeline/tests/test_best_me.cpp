// A4: get_enable_use_best_me (product_coding_loop.c:9229-:9260), the RA-frame
// best-me-references gate, ported 1:1 as mdc::getEnableUseBestMe.
//
// The 1-arm (me_8x8_distortion, use_best_references == 1) is self-contained:
// b64_x/b64_y from blk_org_x/y, the pic_width_in_b64 arithmetic from the
// aligned width + b64_size, the b64_idx bound, the me_8x8_dist read, the
// > 45000 gate. The 3-arm (use_best_references == 3) is the always-on arm.
// The 2-arm (use_best_references == 2) is threaded through a caller-provided
// seam for get_sb_tpl_inter_stats (the RA-warp callback): when tpl is enabled
// and the seam is set, the seam is called and only a zero/zero triple enables
// the path; when the seam is unset the 2-arm returns the default-false.
//
// Fixture: 64x64 block, use_best_references == 1, temporal_layer_index > 0,
// blk_org_x/y == 0, one row of me_8x8_distortion, aligned_width == 64*4,
// b64_size == 64, tpl NOT enabled (the 2-arm is exercised only via the seam).
#include <doctest.h>

#include <cstdint>
#include <cstring>

#include "md_core.h"

namespace {

namespace mdc = pipeline::mdc;
using pipeline::mdc::FlCtx;

// The 1 row of me_8x8_distortion the fixture reads (b64_total_count == 1).
static std::uint32_t gMe8x8[1] = {0};

// The base fixture: 64x64 block, blk at (0,0), one row of distortion, tpl off.
static FlCtx baseFlFixture(std::uint8_t use_best_references, std::uint8_t temporal_layer_index,
                           std::uint32_t me_8x8_dist) {
    FlCtx ctx{};
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.alignedWidth = 64 * 4;   // 256
    ctx.b64Size = 64;
    ctx.b64TotalCount = 1;
    gMe8x8[0] = me_8x8_dist;
    ctx.me8x8Distortion = gMe8x8;
    ctx.use_best_references = use_best_references;
    ctx.temporal_layer_index = temporal_layer_index;
    ctx.tplEnable = 0;
    return ctx;
}

// The 2-arm seam stubs (the caller-provided get_sb_tpl_inter_stats).
static int gSeamCalls;
static bool gSeamResult;
static std::uint8_t gSeamMax0;
static std::uint8_t gSeamMax1;

static bool seamReturns(const FlCtx& ctx, std::uint8_t* sb_inter_selection,
                        std::uint8_t* sb_max_list0_ref_idx,
                        std::uint8_t* sb_max_list1_ref_idx) {
    (void)ctx;
    gSeamCalls++;
    if (gSeamResult) {
        *sb_inter_selection = 50;
        *sb_max_list0_ref_idx = gSeamMax0;
        *sb_max_list1_ref_idx = gSeamMax1;
    }
    return gSeamResult;
}

}  // namespace

TEST_CASE("getEnableUseBestMe: me_8x8_distortion gate (1-arm)") {
    // (a) me_8x8_dist > 45000 -> true
    {
        FlCtx ctx = baseFlFixture(1, 1, 45001);
        CHECK(mdc::getEnableUseBestMe(ctx, nullptr) == true);
    }
    // (b) me_8x8_dist <= 45000 -> false
    {
        FlCtx ctx = baseFlFixture(1, 1, 45000);
        CHECK(mdc::getEnableUseBestMe(ctx, nullptr) == false);
    }
    // (c) temporal_layer_index == 0 -> false
    {
        FlCtx ctx = baseFlFixture(1, 0, 45001);
        CHECK(mdc::getEnableUseBestMe(ctx, nullptr) == false);
    }
    // (d) use_best_references == 0 -> false
    {
        FlCtx ctx = baseFlFixture(0, 1, 45001);
        CHECK(mdc::getEnableUseBestMe(ctx, nullptr) == false);
    }
    // (e) use_best_references == 3 -> true
    {
        FlCtx ctx = baseFlFixture(3, 1, 0);
        CHECK(mdc::getEnableUseBestMe(ctx, nullptr) == true);
    }
}

TEST_CASE("getEnableUseBestMe: 2-arm threads the tpl seam") {
    // tpl disabled: the seam is never called, default-false.
    {
        FlCtx ctx = baseFlFixture(2, 1, 0);
        ctx.tplEnable = 0;
        gSeamCalls = 0;
        CHECK(mdc::getEnableUseBestMe(ctx, seamReturns) == false);
        CHECK(gSeamCalls == 0);
    }
    // tpl enabled, seam unset: default-false, seam must not be called.
    {
        FlCtx ctx = baseFlFixture(2, 1, 0);
        ctx.tplEnable = 1;
        CHECK(mdc::getEnableUseBestMe(ctx, nullptr) == false);
    }
    // tpl enabled, seam set, inter stats agree: zero/zero refs -> true.
    {
        FlCtx ctx = baseFlFixture(2, 1, 0);
        ctx.tplEnable = 1;
        gSeamCalls = 0;
        gSeamResult = true;
        gSeamMax0 = 0;
        gSeamMax1 = 0;
        CHECK(mdc::getEnableUseBestMe(ctx, seamReturns) == true);
        CHECK(gSeamCalls == 1);
    }
    // tpl enabled, seam set, non-zero max refs -> false.
    {
        FlCtx ctx = baseFlFixture(2, 1, 0);
        ctx.tplEnable = 1;
        gSeamCalls = 0;
        gSeamResult = true;
        gSeamMax0 = 1;
        gSeamMax1 = 0;
        CHECK(mdc::getEnableUseBestMe(ctx, seamReturns) == false);
        CHECK(gSeamCalls == 1);
    }
    // tpl enabled, seam set, stats unavailable -> false.
    {
        FlCtx ctx = baseFlFixture(2, 1, 0);
        ctx.tplEnable = 1;
        gSeamCalls = 0;
        gSeamResult = false;
        CHECK(mdc::getEnableUseBestMe(ctx, seamReturns) == false);
        CHECK(gSeamCalls == 1);
    }
}
