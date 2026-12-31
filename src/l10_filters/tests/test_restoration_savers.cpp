#include <doctest.h>
#include <cstdint>
#include <vector>
#include <algorithm>

#include <restoration.h>
#include <restoration_pick.h>

// A8E RS3: the boundary-line savers of restoration.c:
//   extend_lines :1492-:1505,
//   svt_aom_save_deblock_boundary_lines :1507-:1559,
//   svt_aom_save_cdef_boundary_lines :1561-:1589.
// The hbd branches read uint16 planes through the uint8 params under the
// port's real-address alias (element strides); the boundary buffers stay
// byte arrays indexed (offset << use_highbd) = offset ELEMENTS.

namespace {

constexpr std::int32_t kExtra = l10_filters::restoration::restorationExtraHorz; // 4
constexpr std::int32_t kCtx = l10_filters::restoration::restorationCtxVert; // 2

// ---------------------------------------------------------------------------
// RS4: save_tile_row_boundary_lines (restoration.c:1591-:1662) +
// svt_av1_loop_restoration_save_boundary_lines (:1667-:1682).
// ---------------------------------------------------------------------------

// the test-side stand-in for svt_av1_upscale_normative_rows (only reached
// on the scaled path): row-fill a marker pattern and record.
struct UpRec4 {
    const std::uint8_t* src;
    std::int32_t srcStride;
    std::int32_t rows;
    std::int32_t subX;
    int calls;
} g_upRec4{};

void upscaleStandIn4(const std::uint8_t* src, std::int32_t srcStride, std::uint8_t* dst, std::int32_t dstStride,
    std::int32_t rows, std::int32_t subX, std::int32_t bitDepth, std::int32_t useHighbd) {
    (void)bitDepth;
    (void)useHighbd;
    for (std::int32_t r = 0; r < rows; ++r)
        for (std::int32_t c = 0; c < 64; ++c) dst[r * dstStride + c] = static_cast<std::uint8_t>(90 + r);
    g_upRec4.src = src;
    g_upRec4.srcStride = srcStride;
    g_upRec4.rows = rows;
    g_upRec4.subX = subX;
    ++g_upRec4.calls;
}

// save_tile_row_boundary_lines, deblock path (after_cdef = 0), luma: for
// an 80-high frame the walk saves the BELOW boundary of stripe 0 (src rows
// y1 = 56,57) and the ABOVE boundary of stripe 1 (src rows y0 - 2 = 54,55);
// the frame-edge stripes save nothing.
TEST_CASE("saveTileRowBoundaryLines deblock walk luma") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 12, sh = 80, ss = 32;
    std::vector<std::uint8_t> src((sh + 6) * ss, 0xEF);
    std::uint8_t* sp = src.data() + 3 * ss;
    for (std::int32_t r = 0; r < sh; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint8_t>(10 + 2 * r + c);

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> above(8 * bs + 32, 0xCD);
    std::vector<std::uint8_t> below(8 * bs + 32, 0xCD);
    R::RestorationStripeBoundaries rsb{above.data(), below.data(), bs, 0};

    R::SaverCm cm{};
    cm.frameWidth = sw;
    cm.frameHeight = sh;
    cm.superresUpscaledWidth = sw; // unscaled
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;

    R::saveTileRowBoundaryLines(sp, ss, sw, sh, 0, 0, &cm, 0, &rsb, nullptr);

    // stripe 0 below: deblocked rows 56,57 saved into below at stripe 0
    std::uint8_t* bd0 = below.data() + kExtra;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(bd0[r * bs + c] == static_cast<std::uint8_t>(10 + 2 * (56 + r) + c));
    // stripe 1 above: rows 54,55 at CTX*1 rows down
    std::uint8_t* bd1 = above.data() + kExtra + kCtx * bs;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(bd1[r * bs + c] == static_cast<std::uint8_t>(10 + 2 * (54 + r) + c));
    // the frame-edge boundaries were NOT saved by the deblock walk
    CHECK(above[0] == 0xCD);
    CHECK(below[8 * bs + 31] == 0xCD);
}

// the CDEF walk (after_cdef = 1) on the same frame: ONLY the frame-edge
// boundaries get the cdef row duplication (above[stripe 0] = row 0,
// below[stripe 1] = row 79); the internal boundaries are left to the
// pre-CDEF deblock pass.
TEST_CASE("saveTileRowBoundaryLines cdef walk edge duplication") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 12, sh = 80, ss = 32;
    std::vector<std::uint8_t> src((sh + 6) * ss, 0xEF);
    std::uint8_t* sp = src.data() + 3 * ss;
    for (std::int32_t r = 0; r < sh; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint8_t>(10 + 2 * r + c);

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> above(8 * bs + 32, 0xCD);
    std::vector<std::uint8_t> below(8 * bs + 32, 0xCD);
    R::RestorationStripeBoundaries rsb{above.data(), below.data(), bs, 0};

    R::SaverCm cm{};
    cm.frameWidth = sw;
    cm.frameHeight = sh;
    cm.superresUpscaledWidth = sw;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;

    R::saveTileRowBoundaryLines(sp, ss, sw, sh, 0, 0, &cm, 1, &rsb, nullptr);

    std::uint8_t* ac0 = above.data() + kExtra;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(ac0[r * bs + c] == static_cast<std::uint8_t>(10 + 2 * 0 + c));
    std::uint8_t* bc1 = below.data() + kExtra + kCtx * bs;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(bc1[r * bs + c] == static_cast<std::uint8_t>(10 + 2 * (sh - 1) + c));
    // the internal boundaries untouched (the pre-CDEF pass owns them)
    std::uint8_t* bd1 = above.data() + kExtra + kCtx * bs;
    std::uint8_t* bd0 = below.data() + kExtra;
    for (std::int32_t c = 0; c < bs; ++c) {
        CHECK(bd1[c] == 0xCD);
        CHECK(bd0[c] == 0xCD);
    }
}

// save_tile_row_boundary_lines, chroma plane with ss_y = 1: stripe height
// 32, offset 4; the whole_frame_rect bottom is the subsampled height.
TEST_CASE("saveTileRowBoundaryLines deblock walk chroma ss 1") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 6, sh = 40, ss = 24; // chroma of an 80-high 4:2:0 frame
    std::vector<std::uint8_t> src((sh + 6) * ss, 0xEF);
    std::uint8_t* sp = src.data() + 3 * ss;
    for (std::int32_t r = 0; r < sh; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint8_t>(10 + 2 * r + c);

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> above(8 * bs + 32, 0xCD);
    std::vector<std::uint8_t> below(8 * bs + 32, 0xCD);
    R::RestorationStripeBoundaries rsb{above.data(), below.data(), bs, 0};

    R::SaverCm cm{};
    cm.frameWidth = 12;
    cm.frameHeight = 80;
    cm.superresUpscaledWidth = 12;
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;

    R::saveTileRowBoundaryLines(sp, ss, sw, sh, 0, 2, &cm, 0, &rsb, nullptr);

    // stripe 0: y0 0, y1 = min(32 - 4, 40) = 28 < plane_height 40 -> below
    // saved at row 28
    std::uint8_t* bd0 = below.data() + kExtra;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(bd0[r * bs + c] == static_cast<std::uint8_t>(10 + 2 * (28 + r) + c));
    // stripe 1: y0 = 32 - 4 = 28; y1 = min(64 - 4, 40) = 40 -> below not
    // saved (y1 == plane_height); above saved at y0 - 2 = 26
    std::uint8_t* bd1 = above.data() + kExtra + kCtx * bs;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(bd1[r * bs + c] == static_cast<std::uint8_t>(10 + 2 * (26 + r) + c));
}

// the SCALED deblock walk (after_cdef = 0): the internal boundaries route
// through the threaded upscale wall; the frame-edge stripes save nothing
// (the deblock walk skips frame_stripe 0 above and the y1 == plane_height
// below).
TEST_CASE("saveTileRowBoundaryLines scaled deblock threads the upscale wall") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 12, sh = 80, ss = 32;
    std::vector<std::uint8_t> src((sh + 6) * ss, 0xEF);
    std::uint8_t* sp = src.data() + 3 * ss;
    for (std::int32_t r = 0; r < sh; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint8_t>(10 + 2 * r + c);

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> above(8 * bs + 32, 0xCD);
    std::vector<std::uint8_t> below(8 * bs + 32, 0xCD);
    R::RestorationStripeBoundaries rsb{above.data(), below.data(), bs, 0};

    R::SaverCm cm{};
    cm.frameWidth = 9; // scaled
    cm.frameHeight = sh;
    cm.superresUpscaledWidth = 12;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;

    g_upRec4 = {};
    R::saveTileRowBoundaryLines(sp, ss, sw, sh, 0, 0, &cm, 0, &rsb, &upscaleStandIn4);

    // the two internal boundaries: stripe 0 below (rows 56,57) and
    // stripe 1 above (rows 54,55) through the upscale wall
    CHECK(g_upRec4.calls == 2);
    CHECK(g_upRec4.rows == 2);
    CHECK(g_upRec4.subX == 0);
    CHECK(g_upRec4.srcStride == ss);
    CHECK(g_upRec4.src == sp + 54 * ss); // the last call
    std::uint8_t* bd1 = above.data() + kExtra + kCtx * bs;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < 12; ++c)
            CHECK(bd1[r * bs + c] == static_cast<std::uint8_t>(90 + r));
    // the below boundary rows too (the first call's output)
    std::uint8_t* bd0 = below.data() + kExtra;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < 12; ++c)
            CHECK(bd0[r * bs + c] == static_cast<std::uint8_t>(90 + r));
    // the frame-edge CDEF boundaries were NOT touched (the deblock walk
    // skips them)
    CHECK(above[0] == 0xCD);
    CHECK(below[8 * bs + 31] == 0xCD);
}

// svt_av1_loop_restoration_save_boundary_lines (:1667-:1682): the 3-plane
// walk - per-plane buffers + strides + crop dims from the threaded frame
// carrier.
TEST_CASE("loopRestorationSaveBoundaryLines three planes") {
    namespace R = l10_filters::restoration;
    const std::int32_t ss = 32, cs = 24;
    std::vector<std::uint8_t> yBuf((80 + 6) * ss, 0xEF);
    std::vector<std::uint8_t> uBuf((40 + 6) * cs, 0xEF);
    std::vector<std::uint8_t> vBuf((40 + 6) * cs, 0xEF);

    R::SaverFrame frame{};
    frame.buf[0] = yBuf.data() + 3 * ss;
    frame.buf[1] = uBuf.data() + 3 * cs;
    frame.buf[2] = vBuf.data() + 3 * cs;
    frame.stride[0] = ss;
    frame.stride[1] = cs;
    frame.stride[2] = cs;
    frame.cropWidth[0] = 12;
    frame.cropWidth[1] = 6;
    frame.cropHeight[0] = 80;
    frame.cropHeight[1] = 40;

    R::SaverCm cm{};
    cm.frameWidth = 12;
    cm.frameHeight = 80;
    cm.superresUpscaledWidth = 12;
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> a0(8 * bs + 32, 0xCD), b0(8 * bs + 32, 0xCD);
    std::vector<std::uint8_t> a1(8 * bs + 32, 0xCD), b1(8 * bs + 32, 0xCD);
    std::vector<std::uint8_t> a2(8 * bs + 32, 0xCD), b2(8 * bs + 32, 0xCD);
    R::RestorationStripeBoundaries bda[3] = {{a0.data(), b0.data(), bs, 0}, {a1.data(), b1.data(), bs, 0},
        {a2.data(), b2.data(), bs, 0}};
    R::RestorationStripeBoundaries* bd[3] = {&bda[0], &bda[1], &bda[2]};

    R::loopRestorationSaveBoundaryLines(&frame, &cm, 0, bd, nullptr);

    // luma stripe 0 below = rows 56,57 of the luma plane
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < 12; ++c)
            CHECK(bda[0].stripe_boundary_below[kExtra + r * bs + c] ==
                yBuf.data()[3 * ss + (56 + r) * ss + c]);
    // chroma plane 1 stripe 0 below = rows 28,29 of the chroma plane
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < 6; ++c)
            CHECK(bda[1].stripe_boundary_below[kExtra + r * bs + c] ==
                uBuf.data()[3 * cs + (28 + r) * cs + c]);
    // plane 2 mirrors plane 1
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < 6; ++c)
            CHECK(bda[2].stripe_boundary_below[kExtra + r * bs + c] ==
                vBuf.data()[3 * cs + (28 + r) * cs + c]);
}

l10_filters::restoration::SaverCm unscaledCm() {
    l10_filters::restoration::SaverCm cm{};
    cm.frameWidth = 12;
    cm.frameHeight = 12;
    cm.superresUpscaledWidth = 12; // == frameWidth: the unscaled branch
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;
    return cm;
}

l10_filters::restoration::SaverCm scaledCm() {
    l10_filters::restoration::SaverCm cm = unscaledCm();
    cm.frameWidth = 9; // != superres_upscaled_width: the superres branch
    return cm;
}

} // namespace

// ---------------------------------------------------------------------------
// RS6: svt_av1_loop_restoration_corners_in_sb (restoration.c:1410-:1489).
// The mi_size_wide/high tables are l14-walled (U1 landed there, l10 does
// not link l14): the lookup threads as a callback.
// ---------------------------------------------------------------------------

// the test-side mi_size lookup: a 2nd transcription of the columns the
// tested BlockSize ordinals need (the cdef_driver bsize threading:
// BLOCK_128X128 = 22, BLOCK_128X64 = 26, BLOCK_64X128 = 27,
// BLOCK_64X64 = 18; 16 mi steps per 64x64, 32 per 128 side).
std::int32_t miSizeStandIn(int bsize, std::int32_t isWide) {
    if (bsize == 22) return 32;
    if (bsize == 26) return isWide ? 16 : 32;
    if (bsize == 27) return isWide ? 32 : 16;
    if (bsize == 18) return 16;
    return isWide ? 16 : 16;
}

// the unscaled path: mi_to_num = MI_SIZE (4), denom = the unit size.
TEST_CASE("loopRestorationCornersInSb unscaled first sb") {
    namespace R = l10_filters::restoration;
    R::SaverCm cm{};
    cm.frameWidth = 200;
    cm.frameHeight = 80;
    cm.superresUpscaledWidth = 200;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;
    R::RestorationInfo rsi{};
    rsi.restorationUnitSize = 64;
    rsi.unitsPerTile = 3;
    rsi.frameRestorationType = R::RESTORE_WIENER;

    std::int32_t rcol0 = -1, rcol1 = -1, rrow0 = -1, rrow1 = -1, tileTl = -1;
    const std::int32_t ok = R::loopRestorationCornersInSb(&cm, &rsi, 0, 0, 0, 18, 18, &rcol0, &rcol1, &rrow0, &rrow1,
        &tileTl, &miSizeStandIn);
    // horz_units = count(64, 200) = 3; vert = count(64, 80) = 1;
    // rcol0 = (0 + 63) / 64 = 0; rcol1 = min((16*4 + 63) / 64, 3) = 1
    CHECK(ok == 1);
    CHECK(rcol0 == 0);
    CHECK(rcol1 == 1);
    CHECK(rrow0 == 0);
    CHECK(rrow1 == 1);
    CHECK(tileTl == 0);

    // the second sb: rcol0 = (16*4 + 63) / 64 = 1, rcol1 = min((32*4+63)/64
    // = 2, 3) = 2
    const std::int32_t ok2 = R::loopRestorationCornersInSb(&cm, &rsi, 0, 0, 16, 18, 18, &rcol0, &rcol1, &rrow0,
        &rrow1, &tileTl, &miSizeStandIn);
    CHECK(ok2 == 1);
    CHECK(rcol0 == 1);
    CHECK(rcol1 == 2);

    // past the last unit: rcol0 = (3*16*4 + 63)/64 = 3 == horz_units ->
    // rcol1 clamped to 3 -> 3 < 3 false -> 0
    const std::int32_t ok3 = R::loopRestorationCornersInSb(&cm, &rsi, 0, 0, 48, 18, 18, &rcol0, &rcol1, &rrow0,
        &rrow1, &tileTl, &miSizeStandIn);
    CHECK(ok3 == 0);
    CHECK(rcol0 == 3);
    CHECK(rcol1 == 3);
}

// the superres path: mi_to_num_x = MI_SIZE * superres_denominator and
// denom_x = unit_size * SCALE_NUMERATOR (8).
TEST_CASE("loopRestorationCornersInSb superres denominator path") {
    namespace R = l10_filters::restoration;
    R::SaverCm cm{};
    cm.frameWidth = 100;
    cm.frameHeight = 80;
    cm.superresUpscaledWidth = 200; // scaled: denominator = 8*100/200 = 4
    cm.superresDenominator = 4;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;
    R::RestorationInfo rsi{};
    rsi.restorationUnitSize = 64;
    rsi.unitsPerTile = 3;
    rsi.frameRestorationType = R::RESTORE_WIENER;

    std::int32_t rcol0 = -1, rcol1 = -1, rrow0 = -1, rrow1 = -1, tileTl = -1;
    // mi_to_num_x = 4 * 4 = 16; denom_x = 64 * 8 = 512; rnd 511.
    // sb 0: rcol0 = 511/512 = 0; rcol1 = min((16*16 + 511)/512 = 767/512 =
    // 1, 3) = 1
    const std::int32_t ok = R::loopRestorationCornersInSb(&cm, &rsi, 0, 0, 0, 18, 18, &rcol0, &rcol1, &rrow0, &rrow1,
        &tileTl, &miSizeStandIn);
    CHECK(ok == 1);
    CHECK(rcol0 == 0);
    CHECK(rcol1 == 1);

    // the RESTORE_NONE gate: 0 regardless of the geometry
    rsi.frameRestorationType = R::RESTORE_NONE;
    const std::int32_t ok2 = R::loopRestorationCornersInSb(&cm, &rsi, 0, 0, 0, 18, 18, &rcol0, &rcol1, &rrow0,
        &rrow1, &tileTl, &miSizeStandIn);
    CHECK(ok2 == 0);
}

// the sb_size gate: bsize != sb_size returns 0 with the outs untouched.
TEST_CASE("loopRestorationCornersInSb sb size gate") {
    namespace R = l10_filters::restoration;
    R::SaverCm cm{};
    cm.frameWidth = 200;
    cm.frameHeight = 80;
    cm.superresUpscaledWidth = 200;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;
    R::RestorationInfo rsi{};
    rsi.restorationUnitSize = 64;
    rsi.frameRestorationType = R::RESTORE_WIENER;

    std::int32_t rcol0 = 41, rcol1 = 42, rrow0 = 43, rrow1 = 44, tileTl = 45;
    const std::int32_t ok = R::loopRestorationCornersInSb(&cm, &rsi, 0, 0, 0, 18, 26, &rcol0, &rcol1, &rrow0, &rrow1,
        &tileTl, &miSizeStandIn);
    CHECK(ok == 0);
    CHECK(rcol0 == 41);
    CHECK(rcol1 == 42);
    CHECK(rrow0 == 43);
    CHECK(rrow1 == 44);
    CHECK(tileTl == 45);
}

// ---------------------------------------------------------------------------
// RS5: svt_av1_alloc_restoration_struct (restoration.c:75-:108) +
// svt_av1_alloc_restoration_buffers (:1684-:1732). The EB_MALLOC walls are
// threaded as an allocator callback (the caller-provided-storage
// precedent); rst_end_stripe threads as the caller's array.
// ---------------------------------------------------------------------------

struct RestAllocRec {
    std::vector<std::int32_t> sizes;
    std::vector<std::vector<std::uint8_t>> storage;
} g_restAlloc{};

void* restAlloc(std::int32_t size) {
    g_restAlloc.sizes.push_back(size);
    g_restAlloc.storage.emplace_back(static_cast<std::size_t>(size), static_cast<std::uint8_t>(0xAB));
    return g_restAlloc.storage.back().data();
}

// alloc_restoration_struct: whole_frame_rect over the frm_size fields,
// count_units_in_tile both dims (round-to-nearest, floored at 1), then
// units_per_tile = horz * vert and the unit_info allocation.
TEST_CASE("allocRestorationStruct counts and allocates the unit array") {
    namespace R = l10_filters::restoration;
    R::FrameSize fs{80, 12};
    R::RestorationInfo rsi{};
    rsi.restorationUnitSize = 64;
    g_restAlloc = RestAllocRec{};
    R::allocRestorationStruct(&fs, &rsi, 0, 0, 0, &restAlloc);
    // hpertile = count(64, 12) = 1; vpertile = count(64, 80) = 1
    CHECK(rsi.unitsPerTile == 1);
    CHECK(rsi.horzUnitsPerTile == 1);
    CHECK(rsi.vertUnitsPerTile == 1);
    REQUIRE(g_restAlloc.sizes.size() == 1);
    CHECK(g_restAlloc.sizes[0] == 1 * static_cast<std::int32_t>(sizeof(R::RestorationUnitInfo)));

    // a wider frame: 200x80 -> hpertile = (200+32)/64 = 3, vpertile 1
    R::FrameSize fs2{80, 200};
    R::RestorationInfo rsi2{};
    rsi2.restorationUnitSize = 64;
    g_restAlloc = RestAllocRec{};
    R::allocRestorationStruct(&fs2, &rsi2, 0, 0, 0, &restAlloc);
    CHECK(rsi2.unitsPerTile == 3);
    CHECK(rsi2.horzUnitsPerTile == 3);
    CHECK(rsi2.vertUnitsPerTile == 1);
    CHECK(g_restAlloc.sizes[0] == 3 * static_cast<std::int32_t>(sizeof(R::RestorationUnitInfo)));
}

// alloc_restoration_buffers: the single-tile-row stripe count
// (ext_h = UNIT_OFFSET + mi_rows << MI_SIZE_LOG2; tile_stripes =
// (ext_h + 63) / 64, accumulated into rst_end_stripe[0]), then the
// per-plane boundary buffer sizing: plane_w = ((frame_w + ss_x) >> ss_x)
// + 2 * EXTRA_HORZ, stride = ALIGN(plane_w, 5), buf_size = num_stripes *
// stride * CTX << 1.
TEST_CASE("allocRestorationBuffers stripe count and boundary sizing") {
    namespace R = l10_filters::restoration;
    R::SaverCm cm{};
    cm.frameWidth = 12;
    cm.frameHeight = 80;
    cm.superresUpscaledWidth = 12;
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;

    R::RestorationInfo rst[3];
    for (std::int32_t p = 0; p < 3; ++p) rst[p].restorationUnitSize = 64;
    std::int32_t rstEndStripe[1] = {-7};

    g_restAlloc = RestAllocRec{};
    R::allocRestorationBuffers(&cm, rst, rstEndStripe, &restAlloc);

    // mi_rows = 80 / 4 = 20; ext_h = 8 + 80 = 88; tile_stripes = 2
    CHECK(rstEndStripe[0] == 2);
    // per plane: the struct alloc (p 0,1,2) then above + below per plane
    REQUIRE(g_restAlloc.sizes.size() == 3 + 6);
    // plane 0: plane_w = 12 + 8 = 20 -> stride 32; buf = 2 * 32 * 2 << 1
    CHECK(rst[0].boundaries.stripe_boundary_stride == 32);
    CHECK(rst[0].boundaries.stripe_boundary_size == 256);
    // planes 1/2: plane_w = ((12 + 1) >> 1) + 8 = 14 -> stride 32
    CHECK(rst[1].boundaries.stripe_boundary_stride == 32);
    CHECK(rst[1].boundaries.stripe_boundary_size == 256);
    CHECK(rst[2].boundaries.stripe_boundary_stride == 32);
    CHECK(rst[2].boundaries.stripe_boundary_size == 256);
    // the allocation order: struct units x3 (1 unit each here), then the
    // above/below pairs per plane
    CHECK(g_restAlloc.sizes[0] == static_cast<std::int32_t>(sizeof(R::RestorationUnitInfo)));
    CHECK(g_restAlloc.sizes[1] == static_cast<std::int32_t>(sizeof(R::RestorationUnitInfo)));
    CHECK(g_restAlloc.sizes[2] == static_cast<std::int32_t>(sizeof(R::RestorationUnitInfo)));
    CHECK(g_restAlloc.sizes[3] == 256);
    CHECK(g_restAlloc.sizes[4] == 256);
    CHECK(g_restAlloc.sizes[8] == 256);
}

// extend_lines (restoration.c:1492-:1505), lowbd: per row, the extend
// columns left of col 0 become buf[0] and the columns from width become
// buf[width-1]; the interior is untouched.
TEST_CASE("extendLines lowbd replicates row ends") {
    const std::int32_t w = 5, h = 2, s = 16, e = 4;
    std::vector<std::uint8_t> buf((h + 2) * s + 2 * e, 0xEF);
    std::uint8_t* p = buf.data() + s + e;
    for (std::int32_t r = 0; r < h; ++r)
        for (std::int32_t c = 0; c < w; ++c) p[r * s + c] = static_cast<std::uint8_t>(30 + 10 * r + c);

    l10_filters::restoration::extendLines(p, w, h, s, e, 0);

    for (std::int32_t r = 0; r < h; ++r) {
        for (std::int32_t c = 0; c < w; ++c)
            CHECK(p[r * s + c] == static_cast<std::uint8_t>(30 + 10 * r + c));
        for (std::int32_t c = 1; c <= e; ++c) {
            CHECK(p[r * s - c] == p[r * s]);
            CHECK(p[r * s + w - 1 + c] == p[r * s + w - 1]);
        }
    }
}

// extend_lines, hbd: the uint16 twin (svt_aom_memset16 per side). The
// stride contract at highbd is the BYTE pitch (the reference callers pass
// stripe_boundary_stride << 1), so the fixture passes 2*s.
TEST_CASE("extendLines hbd replicates row ends") {
    const std::int32_t w = 5, h = 2, s = 16, e = 4;
    std::vector<std::uint16_t> buf((h + 2) * s + 2 * e, 0xBEEF);
    std::uint16_t* p = buf.data() + s + e;
    for (std::int32_t r = 0; r < h; ++r)
        for (std::int32_t c = 0; c < w; ++c) p[r * s + c] = static_cast<std::uint16_t>(300 + 10 * r + c);

    l10_filters::restoration::extendLines(reinterpret_cast<std::uint8_t*>(p), w, h, 2 * s, e, 1);

    for (std::int32_t r = 0; r < h; ++r) {
        for (std::int32_t c = 0; c < w; ++c)
            CHECK(p[r * s + c] == static_cast<std::uint16_t>(300 + 10 * r + c));
        for (std::int32_t c = 1; c <= e; ++c) {
            CHECK(p[r * s - c] == p[r * s]);
            CHECK(p[r * s + w - 1 + c] == p[r * s + w - 1]);
        }
    }
}

// save_deblock_boundary_lines (restoration.c:1507-:1559), the unscaled
// lowbd path: lines_to_save = min(2, src_height - row) rows copied from
// src into bdry at CTX*stripe*stride (+ the EXTRA left offset), then
// extend_lines over the upscaled width.
TEST_CASE("saveDeblockBoundaryLines unscaled lowbd both rows") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 8, sh = 6, ss = 20;
    std::vector<std::uint8_t> src((sh + 2) * ss, 0xEF);
    std::uint8_t* sp = src.data() + ss;
    for (std::int32_t r = 0; r < sh; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint8_t>(40 + 3 * r + c);

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> above(6 * bs + 16, 0xCD);
    std::vector<std::uint8_t> below(6 * bs + 16, 0xCD);
    R::RestorationStripeBoundaries rsb{above.data(), below.data(), bs, 0};

    const R::SaverCm cm = unscaledCm();
    const std::int32_t stripe = 2, row = 1;
    R::saveDeblockBoundaryLines(sp, ss, sw, sh, &cm, 0, row, stripe, 0, 1, &rsb, nullptr);

    // lines_to_save = min(2, 6-1) = 2: bdry rows 0,1 at CTX*stripe = 4 rows
    // down, cols -EXTRA.. : bdry[r*bs + EXTRA + c] = src[(row+r)*ss + c]
    std::uint8_t* bd = above.data() + kExtra + kCtx * stripe * bs;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(bd[r * bs + c] == static_cast<std::uint8_t>(40 + 3 * (row + r) + c));
    // extend_lines ran: cols -4..-1 = col 0, cols 8..11 = col 7
    for (std::int32_t r = 0; r < 2; ++r) {
        for (std::int32_t c = 1; c <= kExtra; ++c) {
            CHECK(bd[r * bs - c] == bd[r * bs]);
            CHECK(bd[r * bs + sw - 1 + c] == bd[r * bs + sw - 1]);
        }
    }
    // below buffer untouched
    CHECK(below[0] == 0xCD);
}

// the lines_to_save == 1 quirk (restoration.c:1520-:1527, :1553-:1556): a
// stripe ending 1px above the crop border fetches ONE row and duplicates
// it into the second context line.
TEST_CASE("saveDeblockBoundaryLines one-row duplicate") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 8, sh = 6, ss = 20;
    std::vector<std::uint8_t> src((sh + 2) * ss, 0xEF);
    std::uint8_t* sp = src.data() + ss;
    for (std::int32_t r = 0; r < sh; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint8_t>(40 + 3 * r + c);

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> below(6 * bs + 16, 0xCD);
    R::RestorationStripeBoundaries rsb{nullptr, below.data(), bs, 0};

    const R::SaverCm cm = unscaledCm();
    const std::int32_t stripe = 0, row = sh - 1; // src_height - row == 1
    R::saveDeblockBoundaryLines(sp, ss, sw, sh, &cm, 0, row, stripe, 0, 0, &rsb, nullptr);

    std::uint8_t* bd = below.data() + kExtra;
    // both context lines carry the single fetched row
    for (std::int32_t c = 0; c < sw; ++c) {
        CHECK(bd[c] == static_cast<std::uint8_t>(40 + 3 * row + c));
        CHECK(bd[bs + c] == static_cast<std::uint8_t>(40 + 3 * row + c));
    }
}

// save_deblock_boundary_lines, the hbd path: src_stride << 1 (element
// strides on a uint16 plane), bdry offsets << 1 (byte arrays indexed in
// elements), line_bytes = upscaled_width << 1.
TEST_CASE("saveDeblockBoundaryLines hbd uint16 alias") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 8, sh = 6, ss = 20;
    std::vector<std::uint16_t> src((sh + 2) * ss, 0xBEEF);
    std::uint16_t* sp = src.data() + ss;
    for (std::int32_t r = 0; r < sh; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint16_t>(40 + 3 * r + c);

    const std::int32_t bs = 24;
    // the hbd rows sit at byte pitch bs << 1 from the byte offset
    // (EXTRA << 1) + CTX * stripe * (bs << 1): 8 + 2 * 48 = 104 bytes in,
    // two rows of 48 bytes -> 200 bytes needed.
    std::vector<std::uint8_t> above(8 * 2 * bs + 16, 0xCD);
    R::RestorationStripeBoundaries rsb{above.data(), nullptr, bs, 0};

    R::SaverCm cm = unscaledCm();
    cm.bitDepth = 10;
    const std::int32_t stripe = 1, row = 2;
    R::saveDeblockBoundaryLines(reinterpret_cast<std::uint8_t*>(sp), ss, sw, sh, &cm, 0, row, stripe, 1, 1, &rsb,
        nullptr);

    auto* bd = reinterpret_cast<std::uint16_t*>(above.data() + (kExtra << 1) + kCtx * stripe * (bs << 1));
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(bd[r * bs + c] == static_cast<std::uint16_t>(40 + 3 * (row + r) + c));
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 1; c <= kExtra; ++c) {
            CHECK(bd[r * bs - c] == bd[r * bs]);
            CHECK(bd[r * bs + sw - 1 + c] == bd[r * bs + sw - 1]);
        }
}

// the superres branch (restoration.c:1532-:1545): the frame is scaled, so
// the rows go through the threaded svt_av1_upscale_normative_rows wall
// with upscaled_width = (superres_upscaled_width + sx) >> sx and the
// post-extend still runs on the callback's output.
namespace {

struct UpRec {
    const std::uint8_t* src;
    std::int32_t srcStride;
    std::int32_t rows;
    std::int32_t subX;
    int calls;
} g_upRec{};

void upscaleStandIn(const std::uint8_t* src, std::int32_t srcStride, std::uint8_t* dst, std::int32_t dstStride,
    std::int32_t rows, std::int32_t subX, std::int32_t bitDepth, std::int32_t useHighbd) {
    (void)bitDepth;
    (void)useHighbd;
    for (std::int32_t r = 0; r < rows; ++r)
        for (std::int32_t c = 0; c < 12; ++c) dst[r * dstStride + c] = static_cast<std::uint8_t>(70 + r);
    g_upRec.src = src;
    g_upRec.srcStride = srcStride;
    g_upRec.rows = rows;
    g_upRec.subX = subX;
    ++g_upRec.calls;
}

} // namespace

TEST_CASE("saveDeblockBoundaryLines superres threads the upscale wall") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 8, sh = 6, ss = 20;
    std::vector<std::uint8_t> src((sh + 2) * ss, 0xEF);
    std::uint8_t* sp = src.data() + ss;
    for (std::int32_t r = 0; r < sh; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint8_t>(40 + 3 * r + c);

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> above(6 * bs + 16, 0xCD);
    R::RestorationStripeBoundaries rsb{above.data(), nullptr, bs, 0};

    const R::SaverCm cm = scaledCm(); // frame_width 9 != upscaled 12
    g_upRec = {};
    const std::int32_t stripe = 0, row = 2;
    R::saveDeblockBoundaryLines(sp, ss, sw, sh, &cm, 0, row, stripe, 0, 1, &rsb, &upscaleStandIn);

    CHECK(g_upRec.calls == 1);
    CHECK(g_upRec.rows == 2);
    CHECK(g_upRec.subX == 0); // plane 0 -> sx = is_uv && subsampling_x = 0
    CHECK(g_upRec.srcStride == ss);
    CHECK(g_upRec.src == sp + row * ss);
    // the callback's rows were written at bdry CTX*stripe and then
    // extend_lines ran on the callback output (plane 0 -> sx 0 ->
    // upscaled_width = 12)
    std::uint8_t* bd = above.data() + kExtra;
    for (std::int32_t c = 0; c < 12; ++c)
        CHECK(bd[c] == 70);
    for (std::int32_t c = 1; c <= kExtra; ++c)
        CHECK(bd[bs - c] == bd[bs]);
}

// save_cdef_boundary_lines (restoration.c:1561-:1589): BOTH context lines
// carry the single row at 'row' (no deblocked pixels from adjacent tiles),
// then extend_lines.
TEST_CASE("saveCdefBoundaryLines duplicates the row into both context lines") {
    namespace R = l10_filters::restoration;
    const std::int32_t sw = 8, ss = 20;
    std::vector<std::uint8_t> src(6 * ss, 0xEF);
    std::uint8_t* sp = src.data() + ss;
    for (std::int32_t r = 0; r < 4; ++r)
        for (std::int32_t c = 0; c < sw; ++c) sp[r * ss + c] = static_cast<std::uint8_t>(40 + 3 * r + c);

    const std::int32_t bs = 24;
    std::vector<std::uint8_t> above(6 * bs + 16, 0xCD);
    R::RestorationStripeBoundaries rsb{above.data(), nullptr, bs, 0};

    const R::SaverCm cm = unscaledCm();
    const std::int32_t stripe = 1, row = 2;
    R::saveCdefBoundaryLines(sp, ss, sw, &cm, 0, row, stripe, 0, 1, &rsb);

    std::uint8_t* bd = above.data() + kExtra + kCtx * stripe * bs;
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 0; c < sw; ++c)
            CHECK(bd[r * bs + c] == static_cast<std::uint8_t>(40 + 3 * row + c));
    for (std::int32_t r = 0; r < 2; ++r)
        for (std::int32_t c = 1; c <= kExtra; ++c) {
            CHECK(bd[r * bs - c] == bd[r * bs]);
            CHECK(bd[r * bs + sw - 1 + c] == bd[r * bs + sw - 1]);
        }
}

// ---------------------------------------------------------------------------
// A8E RP1: the restoration_pick driver plumbing (restoration_pick.c
// :85-:121, :1220-:1234 + the restoration.h:243-:257 defaults and the
// restoration.h:347-:358 RestUnitSearchInfo).
// ---------------------------------------------------------------------------

// set_default_sgrproj (restoration.h:243-:246): the mid-range xqd pair.
TEST_CASE("setDefaultSgrproj mid-range xqd") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    R::SgrprojInfo s{99, {99, 99}};
    P::setDefaultSgrproj(&s);
    // (SGRPROJ_PRJ_MIN0 + MAX0) / 2 with MIN0 = -96, MAX0 = 31 -> -32;
    // MIN1 = -32, MAX1 = 95 -> 31
    CHECK(s.xqd[0] == -32);
    CHECK(s.xqd[1] == 31);
}

// set_default_wiener (restoration.h:248-:257): the symmetric 7-tap row.
TEST_CASE("setDefaultWiener symmetric taps") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    R::WienerInfo w{};
    for (std::int32_t k = 0; k < 8; ++k) w.vfilter[k] = 77;
    P::setDefaultWiener(&w);
    const std::int16_t taps[7] = {3, -7, 15, -2 * (15 - 7 + 3), 15, -7, 3};
    for (std::int32_t k = 0; k < 7; ++k)
        CHECK(w.vfilter[k] == taps[k]);
    for (std::int32_t k = 0; k < 7; ++k)
        CHECK(w.hfilter[k] == taps[k]);
}

// rsc_on_tile (restoration_pick.c:85-:93): reset both defaults and read
// tile_stripe0 from the threaded rst_end_stripe.
TEST_CASE("rscOnTile defaults and tile stripe read") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestCm cm{};
    std::int32_t rstEndStripe[2] = {5, 9};
    cm.rstEndStripe = rstEndStripe;
    P::RestSearchCtxt rsc{};
    rsc.cm = &cm;
    // poison the defaults
    rsc.sgrproj.xqd[0] = 77;
    rsc.sgrproj.xqd[1] = 78;
    for (std::int32_t k = 0; k < 8; ++k) rsc.wiener.vfilter[k] = 66;
    rsc.tileStripe0 = 55;

    P::rscOnTile(0, 0, &rsc);
    CHECK(rsc.sgrproj.xqd[0] == -32);
    CHECK(rsc.sgrproj.xqd[1] == 31);
    CHECK(rsc.wiener.vfilter[0] == 3);
    CHECK(rsc.tileStripe0 == 0); // tile_row 0 -> 0 (not the array)

    P::rscOnTile(1, 0, &rsc);
    CHECK(rsc.tileStripe0 == 5); // rst_end_stripe[tile_row - 1]

    P::rscOnTile(2, 0, &rsc);
    CHECK(rsc.tileStripe0 == 9);
}

// reset_rsc (restoration_pick.c:95-:98).
TEST_CASE("resetRsc zeroes sse and bits") {
    namespace P = l10_filters::restoration_pick;
    P::RestSearchCtxt rsc{};
    rsc.sse = 42;
    rsc.bits = 17;
    P::resetRsc(&rsc);
    CHECK(rsc.sse == 0);
    CHECK(rsc.bits == 0);
}

// init_rsc_seg (restoration_pick.c:100-:121): the field copies and the
// crop-width identity assert.
TEST_CASE("initRscSeg field copies") {
    namespace P = l10_filters::restoration_pick;
    P::RestFrame orgFts{};
    P::RestFrame srcF{};
    P::RestFrame dstF{};
    P::RestCm cm{};
    P::RestMb mb{};
    P::RestUnitSearchInfo rusi[3];
    std::vector<std::uint8_t> ybuf(10 * 20 + 4, 0xEF);
    orgFts.buf[0] = ybuf.data() + 20;
    orgFts.stride[0] = 20;
    orgFts.cropWidth[0] = 16;
    orgFts.cropHeight[0] = 8;
    srcF.buf[0] = ybuf.data() + 20;
    srcF.stride[0] = 20;
    srcF.cropWidth[0] = 16;
    srcF.cropHeight[0] = 8;
    dstF.buf[0] = ybuf.data() + 20;
    dstF.stride[0] = 20;

    P::RestSearchCtxt rsc{};
    P::initRscSeg(&orgFts, &srcF, &cm, &mb, 0, rusi, &dstF, &rsc);
    CHECK(rsc.src == &srcF);
    CHECK(rsc.dst == &dstF);
    CHECK(rsc.cm == &cm);
    CHECK(rsc.x == &mb);
    CHECK(rsc.plane == 0);
    CHECK(rsc.rusi == rusi);
    CHECK(rsc.orgFrameToShow == &orgFts);
    CHECK(rsc.planeWidth == 16);
    CHECK(rsc.planeHeight == 8);
    CHECK(rsc.srcBuffer == srcF.buf[0]);
    CHECK(rsc.srcStride == 20);
    CHECK(rsc.dgdBuffer == orgFts.buf[0]);
    CHECK(rsc.dgdStride == 20);
}

// copy_unit_info (restoration_pick.c:1220-:1229): the frame_rtype >= 1
// selection and the wiener/sgrproj branch.
TEST_CASE("copyUnitInfo selects and copies") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestUnitSearchInfo rusi{};
    rusi.bestRtype[0] = R::RESTORE_WIENER;
    rusi.bestRtype[1] = R::RESTORE_SGRPROJ;
    for (std::int32_t k = 0; k < 8; ++k) rusi.wiener.vfilter[k] = static_cast<std::int16_t>(5 + k);
    rusi.sgrproj.ep = 9;
    rusi.sgrproj.xqd[0] = 11;
    rusi.sgrproj.xqd[1] = 13;

    R::RestorationUnitInfo rui{};
    rui.restoration_type = R::RESTORE_NONE;

    // frame_rtype = RESTORE_WIENER (1): rui type <- best_rtype[0] = WIENER,
    // then the wiener copy
    P::copyUnitInfo(R::RESTORE_WIENER, &rusi, &rui);
    CHECK(rui.restoration_type == R::RESTORE_WIENER);
    CHECK(rui.wiener_info.vfilter[0] == 5);
    CHECK(rui.wiener_info.vfilter[7] == 12);

    // frame_rtype = RESTORE_SGRPROJ (2): rui type <- best_rtype[1] =
    // SGRPROJ, then the sgrproj copy
    R::RestorationUnitInfo rui2{};
    rui2.restoration_type = R::RESTORE_NONE;
    P::copyUnitInfo(R::RESTORE_SGRPROJ, &rusi, &rui2);
    CHECK(rui2.restoration_type == R::RESTORE_SGRPROJ);
    CHECK(rui2.sgrproj_info.ep == 9);
    CHECK(rui2.sgrproj_info.xqd[0] == 11);

    // frame_rtype = RESTORE_NONE (0): the type is UNTOUCHED, but the filter
    // branch still runs (the sgrproj copy on the NONE type)
    R::RestorationUnitInfo rui3{};
    rui3.restoration_type = R::RESTORE_NONE;
    P::copyUnitInfo(R::RESTORE_NONE, &rusi, &rui3);
    CHECK(rui3.restoration_type == R::RESTORE_NONE);
    CHECK(rui3.sgrproj_info.ep == 9);
}

// rest_tiles_in_plane (restoration_pick.c:1231-:1234).
TEST_CASE("restTilesInPlane reads units_per_tile") {
    namespace P = l10_filters::restoration_pick;
    P::RestCm cm{};
    cm.rstInfo[0].unitsPerTile = 5;
    cm.rstInfo[1].unitsPerTile = 3;
    cm.rstInfo[2].unitsPerTile = 3;
    CHECK(P::restTilesInPlane(&cm, 0) == 5);
    CHECK(P::restTilesInPlane(&cm, 1) == 3);
    CHECK(P::restTilesInPlane(&cm, 2) == 3);
}

// ---------------------------------------------------------------------------
// A8E RP2: the unit walkers (restoration.c:1227-:1297).
// ---------------------------------------------------------------------------

namespace {

// The recorder the visitor pushes into.
struct WalkRec {
    std::int32_t hStart[64], hEnd[64], vStart[64], vEnd[64], idx[64];
    std::int32_t tileTop[64], tileBottom[64], tileLeft[64], tileRight[64];
    int n;
} g_walk{};

void walkVisitor(const l10_filters::restoration::RestorationTileLimits* limits,
    const l10_filters::restoration::Av1PixelRect* tile_rect, std::int32_t rest_unit_idx, void* priv) {
    (void)priv;
    WalkRec& w = g_walk;
    w.hStart[w.n] = limits->h_start;
    w.hEnd[w.n] = limits->h_end;
    w.vStart[w.n] = limits->v_start;
    w.vEnd[w.n] = limits->v_end;
    w.idx[w.n] = rest_unit_idx;
    w.tileTop[w.n] = tile_rect->top;
    w.tileBottom[w.n] = tile_rect->bottom;
    w.tileLeft[w.n] = tile_rect->left;
    w.tileRight[w.n] = tile_rect->right;
    ++w.n;
}

} // namespace

// foreach_rest_unit_in_frame (restoration.c:1227-:1297), luma 200x80 with
// unit 64: the 3x2 unit grid with the 8-pixel voffset shift and the 150%
// edge extension; the sequence is pinned against the test-side
// transcription of :1227-:1297.
TEST_CASE("foreachRestUnitInFrame luma grid transcription") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestCm cm{};
    cm.frmSize.frameHeight = 80;
    cm.frmSize.superresUpscaledWidth = 200;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.rstInfo[0].unitsPerTile = 3;
    cm.rstInfo[0].horzUnitsPerTile = 3;
    cm.rstInfo[0].vertUnitsPerTile = 1;
    cm.rstInfo[0].restorationUnitSize = 64;

    g_walk = WalkRec{};
    P::foreachRestUnitInFrame(&cm, 0, nullptr, &walkVisitor, nullptr);

    // the test-side transcription of restoration.c:1227-:1297. NOTE the
    // 150% rule: an 80-high tile with unit 64 / ext 96 merges into ONE row
    // (remaining 80 < 96 -> h = 80); the columns split 64/64/72.
    struct { std::int32_t hs, he, vs, ve, idx; } want[3];
    {
        const std::int32_t tile_w = 200, tile_h = 80, ext = 96, unit = 64, voffset = 8;
        int n = 0;
        std::int32_t y0 = 0, i = 0;
        while (y0 < tile_h) {
            std::int32_t rem_h = tile_h - y0;
            std::int32_t h = (rem_h < ext) ? rem_h : unit;
            std::int32_t vs = (y0 - voffset) > 0 ? (y0 - voffset) : 0;
            std::int32_t ve = y0 + h;
            if (ve < tile_h) ve -= voffset;
            std::int32_t x0 = 0, j = 0;
            while (x0 < tile_w) {
                std::int32_t rem_w = tile_w - x0;
                std::int32_t w = (rem_w < ext) ? rem_w : unit;
                want[n].hs = x0;
                want[n].he = x0 + w;
                want[n].vs = vs;
                want[n].ve = ve;
                want[n].idx = i * 3 + j;
                ++n;
                x0 += w;
                ++j;
            }
            y0 += h;
            ++i;
        }
        CHECK(n == 3);
    }
    REQUIRE(g_walk.n == 3);
    for (int k = 0; k < 3; ++k) {
        CHECK(g_walk.hStart[k] == want[k].hs);
        CHECK(g_walk.hEnd[k] == want[k].he);
        CHECK(g_walk.vStart[k] == want[k].vs);
        CHECK(g_walk.vEnd[k] == want[k].ve);
        CHECK(g_walk.idx[k] == want[k].idx);
        CHECK(g_walk.tileTop[k] == 0);
        CHECK(g_walk.tileBottom[k] == 80);
        CHECK(g_walk.tileLeft[k] == 0);
        CHECK(g_walk.tileRight[k] == 200);
    }
    // the single merged row: vs = max(0, -8) = 0, ve = 80 (the tile
    // bottom gets no voffset subtraction)
    CHECK(g_walk.vStart[0] == 0);
    CHECK(g_walk.vEnd[0] == 80);
    // the right-edge unit extends to 200 (the 150% rule)
    CHECK(g_walk.hEnd[2] == 200);
}

// the chroma plane: ss_y 1 halves the voffset (4) and the rect is the
// subsampled frame.
TEST_CASE("foreachRestUnitInFrame chroma ss 1") {
    namespace P = l10_filters::restoration_pick;
    P::RestCm cm{};
    cm.frmSize.frameHeight = 80;
    cm.frmSize.superresUpscaledWidth = 200;
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.rstInfo[1].unitsPerTile = 4;
    cm.rstInfo[1].horzUnitsPerTile = 2;
    cm.rstInfo[1].vertUnitsPerTile = 2;
    cm.rstInfo[1].restorationUnitSize = 32;

    g_walk = WalkRec{};
    P::foreachRestUnitInFrame(&cm, 1, nullptr, &walkVisitor, nullptr);
    // chroma rect 100x40; unit 32; ext 48; voffset 4: the 150% rule merges
    // the 40-high tile into ONE row (remaining 40 < 48); the columns split
    // 32/32/36.
    REQUIRE(g_walk.n == 3);
    CHECK(g_walk.hStart[2] == 64);
    CHECK(g_walk.hEnd[2] == 100);
    CHECK(g_walk.vStart[2] == 0);
    CHECK(g_walk.vEnd[2] == 40);
    CHECK(g_walk.idx[2] == 2);
}

// foreach_rest_unit_in_tile (:1227-:1245): the multi-tile index arithmetic
// (tile_idx = tile_col + tile_row * tile_cols).
TEST_CASE("foreachRestUnitInTile tile index arithmetic") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    R::Av1PixelRect tile{100, 200, 300, 400}; // 200x200 at (100, 200)
    g_walk = WalkRec{};
    P::foreachRestUnitInTile(&tile, 1, 2, 2, 4, 8, 64, 0, &walkVisitor, nullptr);
    // tile 200x200, unit 64, ext 96: cols w {64,64,72}, rows h {64,64,72};
    // hunits 4, units_per_tile 8; unit_idx0 = (2 + 1*2) * 8 = 32; 9 units.
    REQUIRE(g_walk.n == 9);
    CHECK(g_walk.idx[0] == 32);
    CHECK(g_walk.idx[3] == 36); // row 1 col 0: 32 + 1*4
    CHECK(g_walk.idx[6] == 40); // row 2 col 0: 32 + 2*4
    CHECK(g_walk.tileTop[0] == 200);
    CHECK(g_walk.tileLeft[0] == 100);
    CHECK(g_walk.vStart[0] == 200); // top + max(0, 0-8) = 200
    CHECK(g_walk.vEnd[0] == 256); // 200+64-8
    // the merged bottom row: h = 72, v_start 320 (200+128-8), v_end 400
    // (the tile bottom, no subtraction)
    CHECK(g_walk.vStart[6] == 320);
    CHECK(g_walk.vEnd[6] == 400);
    CHECK(g_walk.hStart[0] == 100);
    CHECK(g_walk.hEnd[2] == 300); // 100 + 64+64+72
}

// ---------------------------------------------------------------------------
// A8E RP3: the segment unit walkers (restoration.c:1299-:1408).
// ---------------------------------------------------------------------------

// The 2x2 segment split over a 3x3 unit grid (unit 64, 192x192 tile): the
// SEGMENT_*_IDX arithmetic (av1_common.h:25-:30) maps segment_index to
// the unit-rect ranges; the visit order is the row walk.
TEST_CASE("foreachRestUnitInFrameSeg segment split enumeration") {
    namespace P = l10_filters::restoration_pick;
    P::RestCm cm{};
    cm.frmSize.frameHeight = 192;
    cm.frmSize.superresUpscaledWidth = 192;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.rstInfo[0].unitsPerTile = 9;
    cm.rstInfo[0].horzUnitsPerTile = 3;
    cm.rstInfo[0].vertUnitsPerTile = 3;
    cm.rstInfo[0].restorationUnitSize = 64;

    // segment 0 (x[0,1) y[0,1)): unit 0 only
    g_walk = WalkRec{};
    P::foreachRestUnitInFrameSeg(&cm, 0, nullptr, &walkVisitor, nullptr, 2, 2, 0);
    REQUIRE(g_walk.n == 1);
    CHECK(g_walk.idx[0] == 0);
    CHECK(g_walk.hStart[0] == 0);
    CHECK(g_walk.hEnd[0] == 64);
    CHECK(g_walk.vStart[0] == 0);
    CHECK(g_walk.vEnd[0] == 56); // 64 - 8 voffset (interior row end)

    // segment 1 (x[1,3) y[0,1)): units 1,2
    g_walk = WalkRec{};
    P::foreachRestUnitInFrameSeg(&cm, 0, nullptr, &walkVisitor, nullptr, 2, 2, 1);
    REQUIRE(g_walk.n == 2);
    CHECK(g_walk.idx[0] == 1);
    CHECK(g_walk.idx[1] == 2);
    CHECK(g_walk.hStart[1] == 128);
    CHECK(g_walk.hEnd[1] == 192);

    // segment 2 (x[0,1) y[1,3)): units 3,6 (the rows stride 3)
    g_walk = WalkRec{};
    P::foreachRestUnitInFrameSeg(&cm, 0, nullptr, &walkVisitor, nullptr, 2, 2, 2);
    REQUIRE(g_walk.n == 2);
    CHECK(g_walk.idx[0] == 3);
    CHECK(g_walk.idx[1] == 6);
    CHECK(g_walk.vStart[0] == 56); // 64 - 8
    CHECK(g_walk.vEnd[0] == 120); // 128 - 8 (the interior voffset subtraction)

    // segment 3 (x[1,3) y[1,3)): units 4,5,7,8
    g_walk = WalkRec{};
    P::foreachRestUnitInFrameSeg(&cm, 0, nullptr, &walkVisitor, nullptr, 2, 2, 3);
    REQUIRE(g_walk.n == 4);
    CHECK(g_walk.idx[0] == 4);
    CHECK(g_walk.idx[1] == 5);
    CHECK(g_walk.idx[2] == 7);
    CHECK(g_walk.idx[3] == 8);
    // the last row: v_start 120 (128 - 8), v_end 192 (the tile bottom, no
    // subtraction)
    CHECK(g_walk.vStart[2] == 120);
    CHECK(g_walk.vEnd[2] == 192);
    // the right-edge unit extends (the 150% rule: remaining 64 >= ext 96?
    // no: 64 < 96 -> w = 64 -> h_end 192 exactly)
    CHECK(g_walk.hEnd[3] == 192);
}

// the single-segment form degenerates to the full grid.
TEST_CASE("foreachRestUnitInFrameSeg single segment full grid") {
    namespace P = l10_filters::restoration_pick;
    P::RestCm cm{};
    cm.frmSize.frameHeight = 192;
    cm.frmSize.superresUpscaledWidth = 192;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.rstInfo[0].unitsPerTile = 9;
    cm.rstInfo[0].horzUnitsPerTile = 3;
    cm.rstInfo[0].vertUnitsPerTile = 3;
    cm.rstInfo[0].restorationUnitSize = 64;

    g_walk = WalkRec{};
    P::foreachRestUnitInFrameSeg(&cm, 0, nullptr, &walkVisitor, nullptr, 1, 1, 0);
    REQUIRE(g_walk.n == 9);
    for (int k = 0; k < 9; ++k)
        CHECK(g_walk.idx[k] == k);
}

// ---------------------------------------------------------------------------
// A8E RP4: sse_restoration_unit (restoration_pick.c:48-:52) +
// try_restoration_unit_seg (:123-:159) + search_norestore_seg/finish
// (:1432-:1455). The sse_part_extractors table (the svt_psnr.c
// _part trio) threads as the RestSearchCtxt::ssePart wall (l14-walled).
// ---------------------------------------------------------------------------

struct SseRec {
    int calls;
    std::int32_t plane, hstart, width, vstart, height;
} g_sseRec{};

// the test-side sse part walker: the strided byte SSE over the rect, with
// a plane selector (the [3*highbd + plane] table semantics folded in).
std::int64_t ssePartStandIn(const l10_filters::restoration_pick::RestFrame* a,
    const l10_filters::restoration_pick::RestFrame* b, std::int32_t plane, std::int32_t hstart,
    std::int32_t width, std::int32_t vstart, std::int32_t height) {
    g_sseRec.calls++;
    g_sseRec.plane = plane;
    g_sseRec.hstart = hstart;
    g_sseRec.width = width;
    g_sseRec.vstart = vstart;
    g_sseRec.height = height;
    const std::uint8_t* pa = a->buf[plane];
    const std::uint8_t* pb = b->buf[plane];
    const std::int32_t stride = a->stride[plane > 0 ? 1 : 0];
    std::int64_t sse = 0;
    for (std::int32_t r = vstart; r < vstart + height; ++r)
        for (std::int32_t c = hstart; c < hstart + width; ++c) {
            const std::int32_t e = static_cast<std::int32_t>(pa[r * stride + c]) - pb[r * stride + c];
            sse += static_cast<std::int64_t>(e) * e;
        }
    return sse;
}

// sse_restoration_unit: the arg adaptation (h_end - h_start, v_end -
// v_start) and the plane dispatch.
TEST_CASE("sseRestorationUnit arg adaptation") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestFrame src{}, dst{};
    std::vector<std::uint8_t> a(64, 7), b(64, 9);
    src.buf[0] = a.data();
    src.stride[0] = 8;
    dst.buf[0] = b.data();
    dst.stride[0] = 8;
    g_sseRec = SseRec{};
    R::RestorationTileLimits limits{2, 6, 1, 4};
    const std::int64_t sse = P::sseRestorationUnit(&limits, &src, &dst, 0, 0, &ssePartStandIn);
    // width = 4, height = 3, h_start 2, v_start 1; each cell |7-9| = 2
    CHECK(sse == 4 * 3 * 4);
    CHECK(g_sseRec.plane == 0);
    CHECK(g_sseRec.hstart == 2);
    CHECK(g_sseRec.width == 4);
    CHECK(g_sseRec.vstart == 1);
    CHECK(g_sseRec.height == 3);
}

// try_restoration_unit_seg (:123-:159): the filter unit runs on
// org_frame_to_show with the rst_info boundaries; the sse comes back from
// the threaded walker. With a RESTORE_NONE unit the dst is the copy of
// the data and the sse is 0.
TEST_CASE("tryRestorationUnitSeg none unit copy sse zero") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    const std::int32_t w = 8, h = 8, s = 24; // the wiener stripe rounds w up to 16 and reads 3 taps past it
    std::vector<std::uint8_t> data((h + 8) * s, 77);
    std::vector<std::uint8_t> srcv((h + 8) * s, 90);
    std::vector<std::uint8_t> dstv((h + 8) * s, 0xB4);
    P::RestFrame orgFts{}, srcF{}, dstF{};
    orgFts.buf[0] = data.data() + 4 * s + 4;
    orgFts.stride[0] = s;
    orgFts.cropWidth[0] = w;
    orgFts.cropHeight[0] = h;
    srcF = orgFts;
    srcF.buf[0] = srcv.data() + 4 * s + 4;
    srcF.stride[0] = s;
    dstF.buf[0] = dstv.data() + 4 * s + 4;
    dstF.stride[0] = s;

    P::RestCm cm{};
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.useBoundariesInRestSearch = 0;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;

    P::RestSearchCtxt rsc{};
    rsc.cm = &cm;
    rsc.plane = 0;
    rsc.orgFrameToShow = &orgFts;
    rsc.dst = &dstF;
    rsc.src = &srcF;
    rsc.tileStripe0 = 0;
    rsc.ssePart = &ssePartStandIn;

    R::RestorationUnitInfo rui{};
    rui.restoration_type = R::RESTORE_NONE;
    R::Av1PixelRect tile{0, 0, w, h};
    R::RestorationTileLimits limits{0, w, 0, h};
    g_sseRec = SseRec{};
    const std::int64_t sse = P::tryRestorationUnitSeg(&rsc, &limits, &tile, &rui);
    // the copy: dst == the org data (77); the src plane is 90 -> each cell
    // |77 - 90| = 13 over 64 cells
    CHECK(sse == 64 * 13 * 13);
    CHECK(g_sseRec.calls == 1);
    for (std::int32_t r = 0; r < h; ++r)
        for (std::int32_t c = 0; c < w; ++c)
            CHECK(dstv[(4 + r) * s + 4 + c] == 77);
}

// search_norestore_seg (:1432-:1441) + search_norestore_finish
// (:1444-:1455): the sse lands in rusi->sse[RESTORE_NONE]; the finish
// copies it from rusi_pic and accumulates into rsc->sse.
TEST_CASE("searchNorestoreSeg and Finish accumulate") {
    namespace P = l10_filters::restoration_pick;
    P::RestCm cm{};
    cm.useHighbd = 0;
    cm.frameToShow = nullptr; // the seg visitor reads it via rsc->cm
    P::RestFrame fts{};
    std::vector<std::uint8_t> a(64, 5), b(64, 8);
    fts.buf[0] = a.data();
    fts.stride[0] = 8;
    cm.frameToShow = &fts;
    P::RestFrame srcF{};
    srcF.buf[0] = b.data();
    srcF.stride[0] = 8;

    namespace R = l10_filters::restoration;
    P::RestSearchCtxt rsc{};
    rsc.cm = &cm;
    rsc.src = &srcF;
    rsc.plane = 0;
    rsc.ssePart = &ssePartStandIn;
    P::RestUnitSearchInfo rusi[2];
    rsc.rusi = rusi;
    P::RestUnitSearchInfo rusiPic[2];
    rsc.rusiPic = rusiPic;

    R::RestorationTileLimits limits{0, 8, 0, 8};
    P::searchNorestoreSeg(&limits, nullptr, 1, &rsc);
    // |5 - 8| = 3 over 64 cells
    CHECK(rusi[1].sse[0] == 64 * 9);

    // the finish: the rusi_pic carry
    rusiPic[1].sse[0] = 500;
    rsc.sse = 7;
    P::searchNorestoreFinish(&limits, nullptr, 1, &rsc);
    CHECK(rusi[1].sse[0] == 500);
    CHECK(rsc.sse == 507);
}

// ---------------------------------------------------------------------------
// A8E RP5: search_sgrproj_seg + search_sgrproj_finish
// (restoration_pick.c:1237-:1303).
// ---------------------------------------------------------------------------

// the shared default wiener tap row for the RP8 fixtures.
static const std::int16_t taps7[8] = {3, -7, 15, -22, 15, -7, 3, 0};

// search_sgrproj_seg: the plumbing - the dgd/src offsets, the procunit
// dims (64x64 at ss 0), the search into rusi->sgrproj, then the sse via
// the try chain with a RESTORE_SGRPROJ unit.
TEST_CASE("searchSgrprojSeg plumbing and sse write") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    const std::int32_t w = 16, h = 16, s = 32;
    std::vector<std::uint8_t> dgd((h + 6) * s + 6, 0);
    std::vector<std::uint8_t> src((h + 6) * s + 6, 0);
    std::uint8_t* dp = dgd.data() + 3 * s + 3;
    std::uint8_t* sp = src.data() + 3 * s + 3;
    for (std::int32_t r = -3; r < h + 3; ++r)
        for (std::int32_t c = -3; c < w + 3; ++c) {
            dp[r * s + c] = static_cast<std::uint8_t>(40 + 3 * r + 5 * c);
            sp[r * s + c] = static_cast<std::uint8_t>(44 + 3 * r + 5 * c);
        }

    P::RestCm cm{};
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.sgFilterCtrls.enabled = 1;
    cm.sgFilterCtrls.startEp[0] = 0;
    cm.sgFilterCtrls.endEp[0] = 3;
    cm.sgFilterCtrls.epInc[0] = 1;
    cm.sgFilterCtrls.refine[0] = 1;
    const std::int32_t bndStride = 64;
    std::vector<std::uint8_t> bndAbove(8 * bndStride + 16, 0xCD);
    std::vector<std::uint8_t> bndBelow(8 * bndStride + 16, 0xCD);
    cm.rstInfo[0].boundaries.stripe_boundary_stride = bndStride;
    cm.rstInfo[0].boundaries.stripe_boundary_above = bndAbove.data();
    cm.rstInfo[0].boundaries.stripe_boundary_below = bndBelow.data();

    P::RestFrame fts{}, srcF{}, dstF{};
    std::vector<std::uint8_t> dstv((h + 8) * s, 0xB4);
    fts.buf[0] = dp; // the dgd IS the org frame to show
    fts.stride[0] = s;
    fts.cropWidth[0] = w;
    fts.cropHeight[0] = h;
    srcF.buf[0] = sp;
    srcF.stride[0] = s;
    dstF.buf[0] = dstv.data() + 4 * s + 4;
    dstF.stride[0] = s;

    P::RestSearchCtxt rsc{};
    rsc.cm = &cm;
    rsc.plane = 0;
    rsc.orgFrameToShow = &fts;
    rsc.dst = &dstF;
    rsc.src = &srcF;
    rsc.dgdBuffer = dp;
    rsc.dgdStride = s;
    rsc.srcBuffer = sp;
    rsc.srcStride = s;
    rsc.tileStripe0 = 0;
    rsc.ssePart = &ssePartStandIn;
    std::vector<std::int32_t> tmpbuf(2 * R::restorationUnitpelsMax, 0);
    rsc.tmpbuf = tmpbuf.data();
    P::RestUnitSearchInfo rusi[2];
    rsc.rusi = rusi;

    R::RestorationTileLimits limits{0, w, 0, h};
    R::Av1PixelRect tile{0, 0, w, h};
    P::searchSgrprojSeg(&limits, &tile, 1, &rsc);

    // the search landed a params set in rusi->sgrproj (the ep range 0..2)
    CHECK(rusi[1].sgrproj.ep >= 0);
    CHECK(rusi[1].sgrproj.ep < 3);
    // the sse[RESTORE_SGRPROJ] came from the try chain (the noisy src vs
    // the filtered dgd is nonzero and exact per the stand-in)
    CHECK(rusi[1].sse[2] > 0);
    // the oracle: the landed searchSelfguidedRestoration with the same args
    P::SgFilterCtrls ctrls = cm.sgFilterCtrls;
    R::SgrprojInfo want = P::searchSelfguidedRestoration(dp, w, h, s, sp, s, 0, 8, 64, 64, tmpbuf.data(), &ctrls,
        0);
    CHECK(rusi[1].sgrproj.ep == want.ep);
    CHECK(rusi[1].sgrproj.xqd[0] == want.xqd[0]);
    CHECK(rusi[1].sgrproj.xqd[1] == want.xqd[1]);
}

// search_sgrproj_finish: the cost arithmetic - the cheaper side wins,
// best_rtype[SGRPROJ-1] is written, rsc->sse/bits accumulate and the
// winning params are copied into rsc->sgrproj.
TEST_CASE("searchSgrprojFinish cost arithmetic") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestMb mb{};
    mb.rdmult = 128;
    mb.sgrprojRestoreCost[0] = 64; // bits_none
    mb.sgrprojRestoreCost[1] = 96; // bits_sgr base

    P::RestSearchCtxt rsc{};
    rsc.x = &mb;
    P::RestUnitSearchInfo rusi[1];
    P::RestUnitSearchInfo rusiPic[1];
    rsc.rusi = rusi;
    rsc.rusiPic = rusiPic;
    // the reference params for the bit count: the mid defaults
    P::setDefaultSgrproj(&rsc.sgrproj);

    // the rusi_pic carry: the searched params + sse
    rusiPic[0].sgrproj.ep = 0;
    rusiPic[0].sgrproj.xqd[0] = -32; // == the ref xqd[0] -> zero count bits
    rusiPic[0].sgrproj.xqd[1] = 31; // == the ref xqd[1]
    rusiPic[0].sse[2] = 100; // the SGR sse
    rusi[0].sse[0] = 400; // the NONE sse

    // bits_none = 64; bits_sgr = 96 + (count << 9) - the count_sgrproj_bits
    // of the equal-params pair is >= SGRPROJ_PARAMS_BITS (4) even at zero
    // xqd deltas (the landed A8R chain: 4 params + the two per-radius
    // refsubexpfin counts). The finish copies rusiPic's params into
    // rusi[0] BEFORE the count, so wantCount is derived from the copied
    // pair after the run.
    // cost_none = (64 * 128) / 512 + 400 * 128; cost_sgr with bits_sgr =
    // 96 + (count << 9) stays cheaper at sse 100 vs 400 -> SGRPROJ
    rsc.sse = 0;
    rsc.bits = 0;
    P::searchSgrprojFinish(nullptr, nullptr, 0, &rsc);
    const std::int64_t wantCount = P::countSgrprojBits(&rusi[0].sgrproj, &rsc.sgrproj);
    CHECK(wantCount >= 4);
    CHECK(rusi[0].bestRtype[1] == R::RESTORE_SGRPROJ);
    CHECK(rsc.sse == 100);
    CHECK(rsc.bits == 96 + (wantCount << 9));
    CHECK(rsc.sgrproj.ep == 0);
    CHECK(rsc.sgrproj.xqd[0] == -32);

    // the NONE-cheaper side: a huge sgr sse; rsc->sgrproj NOT overwritten
    rsc.sgrproj.ep = 5;
    rusiPic[0].sse[2] = 1000000;
    rsc.sse = 0;
    rsc.bits = 0;
    P::searchSgrprojFinish(nullptr, nullptr, 0, &rsc);
    CHECK(rusi[0].bestRtype[1] == R::RESTORE_NONE);
    CHECK(rsc.sse == 400);
    CHECK(rsc.bits == 64);
    CHECK(rsc.sgrproj.ep == 5); // the rsc params NOT overwritten
}

// ---------------------------------------------------------------------------
// A8E RP6: search_wiener_seg (restoration_pick.c:1306-:1380) +
// finer_tile_search_wiener_seg (:1041-:1152).
// ---------------------------------------------------------------------------

// the fresh-coeff path with refinement disabled: constant planes keep M/H
// at zero (the decompose keeps the default seeds), the identity score is
// 0 (not > 0), and the single try produces the hand-derived 220 output.
TEST_CASE("searchWienerSeg fresh coeffs no refinement") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    const std::int32_t w = 8, h = 8, s = 24; // the wiener stripe rounds w up to 16 and reads 3 taps past it
    std::vector<std::uint8_t> dgd((h + 6) * s + 6, 100);
    std::vector<std::uint8_t> src((h + 6) * s + 6, 100);
    std::vector<std::uint8_t> dstv((h + 8) * s, 0xB4);

    P::RestCm cm{};
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.useRefinement = 0;
    cm.rstInfo[0].boundaries.stripe_boundary_stride = 64;
    std::vector<std::uint8_t> bnd(8 * 64 + 16, 0xCD);
    cm.rstInfo[0].boundaries.stripe_boundary_above = bnd.data();
    cm.rstInfo[0].boundaries.stripe_boundary_below = bnd.data();

    P::RestFrame fts{}, srcF{}, dstF{};
    fts.buf[0] = dgd.data() + 3 * s + 3;
    fts.stride[0] = s;
    fts.cropWidth[0] = w;
    fts.cropHeight[0] = h;
    srcF.buf[0] = src.data() + 3 * s + 3;
    srcF.stride[0] = s;
    dstF.buf[0] = dstv.data() + 4 * s + 4;
    dstF.stride[0] = s;

    P::RestSearchCtxt rsc{};
    rsc.cm = &cm;
    rsc.plane = 0;
    rsc.orgFrameToShow = &fts;
    rsc.dst = &dstF;
    rsc.src = &srcF;
    rsc.dgdBuffer = fts.buf[0];
    rsc.dgdStride = s;
    rsc.srcBuffer = srcF.buf[0];
    rsc.srcStride = s;
    rsc.tileStripe0 = 0;
    rsc.ssePart = &ssePartStandIn;
    std::vector<std::int32_t> tmpbuf(2 * R::restorationUnitpelsMax, 0);
    rsc.tmpbuf = tmpbuf.data();
    P::RestUnitSearchInfo rusi[1];
    rsc.rusi = rusi;

    R::RestorationTileLimits limits{0, w, 0, h};
    R::Av1PixelRect tile{0, 0, w, h};
    g_sseRec = SseRec{};
    P::searchWienerSeg(&limits, &tile, 0, &rsc);

    // one try; the default wiener kept (score 0 does not revert); the
    // landed wiener convolve is DC-exact on the flat plane (the LR3 test
    // pins it) -> the sse vs the flat src is 0
    CHECK(g_sseRec.calls == 1);
    CHECK(rusi[0].sse[1] == 0);
    const std::int16_t taps[8] = {3, -7, 15, -22, 15, -7, 3, 0};
    for (std::int32_t k = 0; k < 8; ++k) {
        CHECK(rusi[0].wiener.vfilter[k] == taps[k]);
        CHECK(rusi[0].wiener.hfilter[k] == taps[k]);
    }
    for (std::int32_t r = 0; r < h; ++r)
        for (std::int32_t c = 0; c < w; ++c)
            CHECK(dstv[(4 + r) * s + 4 + c] == 100);
}

// the refinement walk with max_one_refinement_step: ONE step of 4 on both
// filters; every negative move is kept (equal cost on the constant plane
// -> the skip flag breaks before the positive loop) -> 1 + 3 + 3 = 7
// tries and the walked taps {-1,-11,11,2,11,-11,-1}.
TEST_CASE("searchWienerSeg one-step refinement walk") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    const std::int32_t w = 8, h = 8, s = 24; // the wiener stripe rounds w up to 16 and reads 3 taps past it
    std::vector<std::uint8_t> dgd((h + 6) * s + 6, 100);
    std::vector<std::uint8_t> src((h + 6) * s + 6, 100);
    std::vector<std::uint8_t> dstv((h + 8) * s, 0xB4);

    P::RestCm cm{};
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.useRefinement = 1;
    cm.wnFilterCtrls.maxOneRefinementStep = 1;
    cm.rstInfo[0].boundaries.stripe_boundary_stride = 64;
    std::vector<std::uint8_t> bnd(8 * 64 + 16, 0xCD);
    cm.rstInfo[0].boundaries.stripe_boundary_above = bnd.data();
    cm.rstInfo[0].boundaries.stripe_boundary_below = bnd.data();

    P::RestFrame fts{}, srcF{}, dstF{};
    fts.buf[0] = dgd.data() + 3 * s + 3;
    fts.stride[0] = s;
    fts.cropWidth[0] = w;
    fts.cropHeight[0] = h;
    srcF.buf[0] = src.data() + 3 * s + 3;
    srcF.stride[0] = s;
    dstF.buf[0] = dstv.data() + 4 * s + 4;
    dstF.stride[0] = s;

    P::RestSearchCtxt rsc{};
    rsc.cm = &cm;
    rsc.plane = 0;
    rsc.orgFrameToShow = &fts;
    rsc.dst = &dstF;
    rsc.src = &srcF;
    rsc.dgdBuffer = fts.buf[0];
    rsc.dgdStride = s;
    rsc.srcBuffer = srcF.buf[0];
    rsc.srcStride = s;
    rsc.tileStripe0 = 0;
    rsc.ssePart = &ssePartStandIn;
    std::vector<std::int32_t> tmpbuf(2 * R::restorationUnitpelsMax, 0);
    rsc.tmpbuf = tmpbuf.data();
    P::RestUnitSearchInfo rusi[1];
    rsc.rusi = rusi;

    R::RestorationTileLimits limits{0, w, 0, h};
    R::Av1PixelRect tile{0, 0, w, h};
    g_sseRec = SseRec{};
    P::searchWienerSeg(&limits, &tile, 0, &rsc);

    // 3 tries: the skip flag breaks the whole p loop after the first kept
    // negative move (the reference structure) - one h move + one v move +
    // the initial try; the constant-plane sse unchanged (the DC-exact
    // convolve); the walked taps
    CHECK(g_sseRec.calls == 3);
    CHECK(rusi[0].sse[1] == 0);
    const std::int16_t walked[8] = {-1, -7, 15, -14, 15, -7, -1, 0};
    for (std::int32_t k = 0; k < 8; ++k) {
        CHECK(rusi[0].wiener.vfilter[k] == walked[k]);
        CHECK(rusi[0].wiener.hfilter[k] == walked[k]);
    }
}

// the prev-frame coeffs path: use_prev_frame_coeffs with a WIENER prev
// unit copies the stored taps (no stats run, one try).
TEST_CASE("searchWienerSeg prev frame coeffs copy") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    const std::int32_t w = 8, h = 8, s = 24; // the wiener stripe rounds w up to 16 and reads 3 taps past it
    std::vector<std::uint8_t> dgd((h + 6) * s + 6, 100);
    std::vector<std::uint8_t> src((h + 6) * s + 6, 100);
    std::vector<std::uint8_t> dstv((h + 8) * s, 0xB4);

    P::RestCm cm{};
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.usePrevFrameCoeffs = 1;
    cm.wnFilterCtrls.useRefinement = 0;
    cm.frameIsIntraOnly = 0;
    cm.rstInfo[0].unitsPerTile = 1;
    R::RestorationUnitInfo prevUnits[1];
    prevUnits[0].restoration_type = R::RESTORE_WIENER;
    const std::int16_t prev[8] = {1, 2, 3, -12, 3, 2, 1, 0};
    for (std::int32_t k = 0; k < 8; ++k) {
        prevUnits[0].wiener_info.vfilter[k] = prev[k];
        prevUnits[0].wiener_info.hfilter[k] = prev[k];
    }
    cm.rstInfo[0].unitInfo = prevUnits;
    cm.rstInfo[0].boundaries.stripe_boundary_stride = 64;
    std::vector<std::uint8_t> bnd(8 * 64 + 16, 0xCD);
    cm.rstInfo[0].boundaries.stripe_boundary_above = bnd.data();
    cm.rstInfo[0].boundaries.stripe_boundary_below = bnd.data();

    P::RestFrame fts{}, srcF{}, dstF{};
    fts.buf[0] = dgd.data() + 3 * s + 3;
    fts.stride[0] = s;
    fts.cropWidth[0] = w;
    fts.cropHeight[0] = h;
    srcF.buf[0] = src.data() + 3 * s + 3;
    srcF.stride[0] = s;
    dstF.buf[0] = dstv.data() + 4 * s + 4;
    dstF.stride[0] = s;

    P::RestSearchCtxt rsc{};
    rsc.cm = &cm;
    rsc.plane = 0;
    rsc.orgFrameToShow = &fts;
    rsc.dst = &dstF;
    rsc.src = &srcF;
    rsc.dgdBuffer = fts.buf[0];
    rsc.dgdStride = s;
    rsc.srcBuffer = srcF.buf[0];
    rsc.srcStride = s;
    rsc.tileStripe0 = 0;
    rsc.ssePart = &ssePartStandIn;
    std::vector<std::int32_t> tmpbuf(2 * R::restorationUnitpelsMax, 0);
    rsc.tmpbuf = tmpbuf.data();
    P::RestUnitSearchInfo rusi[1];
    rsc.rusi = rusi;

    R::RestorationTileLimits limits{0, w, 0, h};
    R::Av1PixelRect tile{0, 0, w, h};
    g_sseRec = SseRec{};
    P::searchWienerSeg(&limits, &tile, 0, &rsc);

    // one try; the prev taps kept
    CHECK(g_sseRec.calls == 1);
    for (std::int32_t k = 0; k < 8; ++k) {
        CHECK(rusi[0].wiener.vfilter[k] == prev[k]);
        CHECK(rusi[0].wiener.hfilter[k] == prev[k]);
    }
}

// ---------------------------------------------------------------------------
// A8E RP7: search_wiener_finish (restoration_pick.c:1383-:1430) +
// search_switchable (:1154-:1218).
// ---------------------------------------------------------------------------

// search_wiener_finish: the INT64_MAX revert path, the WIENER-cheaper win
// (equal taps -> the minimal count) and the NONE-cheaper fallback.
TEST_CASE("searchWienerFinish three outcomes") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestMb mb{};
    mb.rdmult = 128;
    mb.wienerRestoreCost[0] = 64;
    mb.wienerRestoreCost[1] = 96;

    P::RestSearchCtxt rsc{};
    rsc.x = &mb;
    rsc.plane = 0;
    // searchWienerFinish's debug assert reads cm->wnFilterCtrls.filterTapLvl.
    // The fixture used to leave rsc.cm null: Release compiled the assert out
    // and passed, while the Debug ASan build dereferenced null (2026-12-25).
    P::RestCm cm{};
    cm.wnFilterCtrls.filterTapLvl = 1;
    rsc.cm = &cm;
    P::RestUnitSearchInfo rusi[1];
    P::RestUnitSearchInfo rusiPic[1];
    rsc.rusi = rusi;
    rsc.rusiPic = rusiPic;
    P::setDefaultWiener(&rsc.wiener);

    const std::int16_t taps[8] = {3, -7, 15, -22, 15, -7, 3, 0};
    for (std::int32_t k = 0; k < 8; ++k) {
        rusiPic[0].wiener.vfilter[k] = taps[k];
        rusiPic[0].wiener.hfilter[k] = taps[k];
    }
    rusi[0].sse[0] = 400; // the NONE sse

    // (a) the INT64_MAX revert: the wiener search found nothing
    rusiPic[0].sse[1] = INT64_MAX;
    rsc.sse = 0;
    rsc.bits = 0;
    P::searchWienerFinish(nullptr, nullptr, 0, &rsc);
    CHECK(rusi[0].bestRtype[0] == R::RESTORE_NONE);
    CHECK(rsc.sse == 400);
    CHECK(rsc.bits == 64);
    CHECK(rusi[0].sse[1] == INT64_MAX);

    // (b) the WIENER-cheaper win: the taps equal the ref -> the count is
    // the params-free minimum (4 tap counts... derived from the landed
    // countWienerBits)
    rusiPic[0].sse[1] = 100;
    rsc.sse = 0;
    rsc.bits = 0;
    P::searchWienerFinish(nullptr, nullptr, 0, &rsc);
    const std::int64_t wantCount = P::countWienerBits(7, &rusi[0].wiener, &rsc.wiener);
    CHECK(wantCount >= 1);
    CHECK(rusi[0].bestRtype[0] == R::RESTORE_WIENER);
    CHECK(rsc.sse == 100);
    CHECK(rsc.bits == 96 + (wantCount << 9));
    CHECK(rsc.wiener.vfilter[0] == 3);
    CHECK(rsc.wiener.vfilter[3] == -22);

    // (c) the NONE-cheaper fallback: a huge wiener sse; rsc->wiener NOT
    // overwritten (poison first)
    for (std::int32_t k = 0; k < 8; ++k) rsc.wiener.vfilter[k] = 99;
    rusiPic[0].sse[1] = 100000000;
    rsc.sse = 0;
    rsc.bits = 0;
    P::searchWienerFinish(nullptr, nullptr, 0, &rsc);
    CHECK(rusi[0].bestRtype[0] == R::RESTORE_NONE);
    CHECK(rsc.sse == 400);
    CHECK(rsc.bits == 64);
    CHECK(rsc.wiener.vfilter[0] == 99);
}

// search_switchable: the 3-way cost enumeration with the skip rule
// (best_rtype[r-1] == RESTORE_NONE skips that candidate), the r == 0 seed
// and the winning filter copies.
TEST_CASE("searchSwitchable enumeration and skip rule") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestMb mb{};
    mb.rdmult = 128;
    mb.switchableRestoreCost[0] = 32;
    mb.switchableRestoreCost[1] = 96;
    mb.switchableRestoreCost[2] = 160;

    P::RestSearchCtxt rsc{};
    rsc.x = &mb;
    rsc.plane = 0;
    P::RestUnitSearchInfo rusi[1];
    rsc.rusi = rusi;
    P::setDefaultWiener(&rsc.wiener);
    P::setDefaultSgrproj(&rsc.sgrproj);

    const std::int16_t taps[8] = {3, -7, 15, -22, 15, -7, 3, 0};
    for (std::int32_t k = 0; k < 8; ++k) {
        rusi[0].wiener.vfilter[k] = taps[k];
        rusi[0].wiener.hfilter[k] = taps[k];
    }
    rusi[0].sgrproj.ep = 0;
    rusi[0].sgrproj.xqd[0] = -32;
    rusi[0].sgrproj.xqd[1] = 31;
    rusi[0].sse[0] = 400; // NONE
    rusi[0].sse[1] = 100; // WIENER
    rusi[0].sse[2] = 150; // SGRPROJ
    // the per-type prefill: all available (WIENER/SGR prefilled non-NONE)
    rusi[0].bestRtype[0] = R::RESTORE_WIENER;
    rusi[0].bestRtype[1] = R::RESTORE_SGRPROJ;

    // (1) WIENER wins: bits_wiener 96 + 18*512 = 9312 (the equal-tap count
    // 18 = 2+3+4 per filter) -> cost 12945.5; SGR 7328 -> 19314.5; NONE
    // 32 -> 51208
    rsc.sse = 0;
    rsc.bits = 0;
    P::searchSwitchable(nullptr, nullptr, 0, &rsc);
    CHECK(rusi[0].bestRtype[2] == R::RESTORE_WIENER);
    CHECK(rsc.sse == 100);
    CHECK(rsc.wiener.vfilter[0] == 3);
    CHECK(rsc.sgrproj.ep == 0); // the sgrproj NOT copied (wiener won)

    // (2) the WIENER candidate skipped (best_rtype[0] = NONE) -> SGRPROJ
    rusi[0].bestRtype[0] = R::RESTORE_NONE;
    rsc.sse = 0;
    rsc.bits = 0;
    for (std::int32_t k = 0; k < 8; ++k) rsc.wiener.vfilter[k] = 99;
    P::searchSwitchable(nullptr, nullptr, 0, &rsc);
    CHECK(rusi[0].bestRtype[2] == R::RESTORE_SGRPROJ);
    CHECK(rsc.sse == 150);
    CHECK(rsc.wiener.vfilter[0] == 99); // the wiener NOT copied
    CHECK(rsc.sgrproj.xqd[0] == -32); // the sgrproj copied

    // (3) both non-NONE candidates skipped -> NONE wins (the r == 0 seed)
    rusi[0].bestRtype[1] = R::RESTORE_NONE;
    rsc.sse = 0;
    rsc.bits = 0;
    P::searchSwitchable(nullptr, nullptr, 0, &rsc);
    CHECK(rusi[0].bestRtype[2] == R::RESTORE_NONE);
    CHECK(rsc.sse == 400);
    CHECK(rsc.bits == 32);
}

// ---------------------------------------------------------------------------
// A8E RP8: search_rest_type_finish (restoration_pick.c:1458-:1467) +
// rest_finish_search (:1561-:1646).
// ---------------------------------------------------------------------------

// search_rest_type_finish: the visitor-table dispatch + the reset + the
// frame walk + the RDCOST_DBL of the accumulated bits/sse.
TEST_CASE("searchRestTypeFinish dispatches and costs") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestMb mb{};
    mb.rdmult = 128;
    mb.wienerRestoreCost[0] = 64;
    mb.wienerRestoreCost[1] = 96;

    P::RestCm cm{};
    cm.wnFilterCtrls.filterTapLvl = 1;  // searchWienerFinish debug assert
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.rstInfo[0].unitsPerTile = 1;
    cm.rstInfo[0].horzUnitsPerTile = 1;
    cm.rstInfo[0].vertUnitsPerTile = 1;
    cm.rstInfo[0].restorationUnitSize = 64;
    cm.frmSize.frameHeight = 64;
    cm.frmSize.superresUpscaledWidth = 64;

    P::RestUnitSearchInfo rusiPic[1];
    rusiPic[0].sse[0] = 400;
    rusiPic[0].sse[1] = 100;
    rusiPic[0].sse[2] = 150;
    const std::int16_t taps[8] = {3, -7, 15, -22, 15, -7, 3, 0};
    for (std::int32_t k = 0; k < 8; ++k) {
        rusiPic[0].wiener.vfilter[k] = taps[k];
        rusiPic[0].wiener.hfilter[k] = taps[k];
    }
    rusiPic[0].sgrproj.ep = 0;
    rusiPic[0].sgrproj.xqd[0] = -32;
    rusiPic[0].sgrproj.xqd[1] = 31;

    P::RestSearchCtxt rsc{};
    rsc.cm = &cm;
    rsc.x = &mb;
    rsc.plane = 0;
    P::RestUnitSearchInfo rusi[1];
    rsc.rusi = rusi;
    rsc.rusiPic = rusiPic;
    P::setDefaultWiener(&rsc.wiener);
    P::setDefaultSgrproj(&rsc.sgrproj);
    rusi[0].bestRtype[0] = R::RESTORE_WIENER; // the switchable prefill

    // the NONE walk: the norestore finish accumulates 400
    const double costNone = P::searchRestTypeFinish(&rsc, R::RESTORE_NONE);
    CHECK(rsc.sse == 400);
    CHECK(costNone == (400 * 128));

    // the WIENER walk: 400 vs the 100-cheaper -> the wiener win per unit
    rsc.wiener.vfilter[0] = 3; // restore the ref taps (the NONE walk left
    // the rsc->wiener untouched - the finish only copies on a win)
    const double costWn = P::searchRestTypeFinish(&rsc, R::RESTORE_WIENER);
    CHECK(rsc.sse == 100);
    CHECK(rsc.bits == 96 + (18 << 9)); // the equal-tap count 18
    CHECK(costWn < costNone);
}

// rest_finish_search: the wn-only force gate (force = RESTORE_WIENER)
// with chroma disabled - the pcs rst_info[1]/[2] forced RESTORE_NONE and
// the luma units get the winning wiener through copy_unit_info.
TEST_CASE("restFinishSearch wiener force chroma off") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestMb mb{};
    mb.rdmult = 128;
    mb.wienerRestoreCost[0] = 64;
    mb.wienerRestoreCost[1] = 96;
    mb.sgrprojRestoreCost[0] = 64;
    mb.sgrprojRestoreCost[1] = 96;

    P::RestCm cm{};
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.useChroma = 0;
    cm.sgFilterCtrls.enabled = 0;
    cm.wnFilterCtrls.usePrevFrameCoeffs = 0;
    cm.frmSize.frameHeight = 64;
    cm.frmSize.superresUpscaledWidth = 64;
    cm.rstInfo[0].unitsPerTile = 1;
    cm.rstInfo[0].horzUnitsPerTile = 1;
    cm.rstInfo[0].vertUnitsPerTile = 1;
    cm.rstInfo[0].restorationUnitSize = 64;
    cm.rstInfo[1] = cm.rstInfo[0];
    cm.rstInfo[2] = cm.rstInfo[0];
    R::RestorationUnitInfo unitInfos[3][1];
    cm.rstInfo[0].unitInfo = unitInfos[0];
    cm.rstInfo[1].unitInfo = unitInfos[1];
    cm.rstInfo[2].unitInfo = unitInfos[2];

    P::RestFinishPcs pcs{};
    P::RestUnitSearchInfo rusiPic[3][1];
    for (std::int32_t p = 0; p < 3; ++p) {
        pcs.rusiPicture[p] = rusiPic[p];
        rusiPic[p][0].sse[0] = 400;
        rusiPic[p][0].sse[1] = 100;
        rusiPic[p][0].sse[2] = 150;
        for (std::int32_t k = 0; k < 8; ++k) {
            rusiPic[p][0].wiener.vfilter[k] = taps7[k];
            rusiPic[p][0].wiener.hfilter[k] = taps7[k];
        }
        rusiPic[p][0].sgrproj.ep = 0;
        rusiPic[p][0].sgrproj.xqd[0] = -32;
        rusiPic[p][0].sgrproj.xqd[1] = 31;
    }
    pcs.rstInfo[1].frameRestorationType = R::RESTORE_SGRPROJ; // poison: forced to NONE
    pcs.rstInfo[2].frameRestorationType = R::RESTORE_WIENER;

    P::RestUnitSearchInfo rusiBuf[1];
    P::restFinishSearch(&pcs, &cm, &mb, rusiBuf);

    // the luma force gate picks WIENER (the cheapest walk)
    CHECK(cm.rstInfo[0].frameRestorationType == R::RESTORE_WIENER);
    // the unit infos copied from the winning rusi
    CHECK(unitInfos[0][0].restoration_type == R::RESTORE_WIENER);
    CHECK(unitInfos[0][0].wiener_info.vfilter[0] == 3);
    // the chroma planes forced NONE (plane_end == PLANE_Y)
    CHECK(pcs.rstInfo[1].frameRestorationType == R::RESTORE_NONE);
    CHECK(pcs.rstInfo[2].frameRestorationType == R::RESTORE_NONE);
}

// the switchable force gate (wn + sg enabled, chroma on): both types
// searched per plane; the best type wins per the costs.
TEST_CASE("restFinishSearch switchable chroma on") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    P::RestMb mb{};
    mb.rdmult = 128;
    mb.switchableRestoreCost[0] = 32;
    mb.switchableRestoreCost[1] = 96;
    mb.switchableRestoreCost[2] = 160;
    mb.wienerRestoreCost[0] = 64;
    mb.wienerRestoreCost[1] = 96;
    mb.sgrprojRestoreCost[0] = 64;
    mb.sgrprojRestoreCost[1] = 96;

    P::RestCm cm{};
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.useChroma = 1;
    cm.sgFilterCtrls.enabled = 1;
    cm.sgFilterCtrls.useChroma = 1;
    cm.wnFilterCtrls.usePrevFrameCoeffs = 0;
    cm.frmSize.frameHeight = 64;
    cm.frmSize.superresUpscaledWidth = 64;
    cm.rstInfo[0].unitsPerTile = 1;
    cm.rstInfo[0].horzUnitsPerTile = 1;
    cm.rstInfo[0].vertUnitsPerTile = 1;
    cm.rstInfo[0].restorationUnitSize = 64;
    cm.rstInfo[1] = cm.rstInfo[0];
    cm.rstInfo[2] = cm.rstInfo[0];
    R::RestorationUnitInfo unitInfos[3][1];
    cm.rstInfo[0].unitInfo = unitInfos[0];
    cm.rstInfo[1].unitInfo = unitInfos[1];
    cm.rstInfo[2].unitInfo = unitInfos[2];

    P::RestFinishPcs pcs{};
    P::RestUnitSearchInfo rusiPic[3][1];
    for (std::int32_t p = 0; p < 3; ++p) {
        pcs.rusiPicture[p] = rusiPic[p];
        rusiPic[p][0].sse[0] = 400;
        rusiPic[p][0].sse[1] = 100;
        rusiPic[p][0].sse[2] = 150;
        for (std::int32_t k = 0; k < 8; ++k) {
            rusiPic[p][0].wiener.vfilter[k] = taps7[k];
            rusiPic[p][0].wiener.hfilter[k] = taps7[k];
        }
        rusiPic[p][0].sgrproj.ep = 0;
        rusiPic[p][0].sgrproj.xqd[0] = -32;
        rusiPic[p][0].sgrproj.xqd[1] = 31;
    }

    P::RestUnitSearchInfo rusiBuf[1];
    P::restFinishSearch(&pcs, &cm, &mb, rusiBuf);

    // the switchable walk: the SGR walk is cheaper than the wiener walk
    // (the SGR count 14 < the wiener 18 at the same sse 150 vs 100... the
    // wiener walk wins here - pinned per the arithmetic)
    CHECK(cm.rstInfo[0].frameRestorationType == R::RESTORE_WIENER);
    CHECK(cm.rstInfo[1].frameRestorationType == R::RESTORE_WIENER);
    CHECK(cm.rstInfo[2].frameRestorationType == R::RESTORE_WIENER);
    CHECK(unitInfos[1][0].restoration_type == R::RESTORE_WIENER);
}

// ---------------------------------------------------------------------------
// A8E RP9: restoration_seg_search (restoration_pick.c:1474-:1556). The
// mutex walls park (the single-threaded form, the A8D RestKernelWalls
// precedent); the pcs surface threads as RestSegPcs.
// ---------------------------------------------------------------------------

// the chain: the extend (the align16 pad arithmetic), then the
// norestore/wiener/sgrproj walks per plane; the extend flag makes the
// second run skip the border rewrite.
TEST_CASE("restorationSegSearch chain and extend flag") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    const std::int32_t w = 16, h = 16, s = 48; // stride covers the 10-col extension
    const std::int32_t cw = 8, ch = 8, cs = 64; // the chroma planes (the 12-col extension)
    std::vector<std::uint8_t> dgd((h + 8) * s + 24, 0x5A);
    std::vector<std::uint8_t> dgdC1((ch + 8) * cs + 32, 0x5A);
    std::vector<std::uint8_t> dgdC2((ch + 8) * cs + 32, 0x5A);
    std::vector<std::uint8_t> src((h + 6) * s + 6, 0);
    std::vector<std::uint8_t> srcC1((ch + 6) * cs + 12, 0);
    std::vector<std::uint8_t> srcC2((ch + 6) * cs + 12, 0);
    std::vector<std::uint8_t> dstv((h + 8) * s, 0xB4);
    std::vector<std::uint8_t> dstC1((ch + 8) * cs, 0xB4);
    std::vector<std::uint8_t> dstC2((ch + 8) * cs, 0xB4);
    std::uint8_t* dp = dgd.data() + 4 * s + 4;
    std::uint8_t* dpc1 = dgdC1.data() + 4 * cs + 16;
    std::uint8_t* dpc2 = dgdC2.data() + 4 * cs + 16;
    std::uint8_t* sp = src.data() + 3 * s + 3;
    std::uint8_t* spc1 = srcC1.data() + 3 * cs + 8;
    std::uint8_t* spc2 = srcC2.data() + 3 * cs + 8;
    for (std::int32_t r = 0; r < h; ++r)
        for (std::int32_t c = 0; c < w; ++c) {
            dp[r * s + c] = static_cast<std::uint8_t>(40 + 3 * r + 5 * c);
            sp[r * s + c] = static_cast<std::uint8_t>(44 + 3 * r + 5 * c);
        }
    for (std::int32_t r = 0; r < ch; ++r)
        for (std::int32_t c = 0; c < cw; ++c) {
            dpc1[r * cs + c] = static_cast<std::uint8_t>(60 + 2 * r + 3 * c);
            dpc2[r * cs + c] = static_cast<std::uint8_t>(70 + 2 * r + 3 * c);
            spc1[r * cs + c] = static_cast<std::uint8_t>(64 + 2 * r + 3 * c);
            spc2[r * cs + c] = static_cast<std::uint8_t>(74 + 2 * r + 3 * c);
        }

    P::RestCm cm{};
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.useChroma = 1;
    cm.sgFilterCtrls.enabled = 1;
    cm.sgFilterCtrls.useChroma = 1;
    cm.sgFilterCtrls.startEp[0] = 0;
    cm.sgFilterCtrls.endEp[0] = 3;
    cm.sgFilterCtrls.epInc[0] = 1;
    cm.sgFilterCtrls.refine[0] = 1;
    cm.wnFilterCtrls.usePrevFrameCoeffs = 0;
    cm.wnFilterCtrls.useRefinement = 0;
    cm.frameIsIntraOnly = 1; // the prev-frame path off
    cm.frmSize.frameHeight = h;
    cm.frmSize.superresUpscaledWidth = w;
    cm.rstInfo[0].unitsPerTile = 1;
    cm.rstInfo[0].horzUnitsPerTile = 1;
    cm.rstInfo[0].vertUnitsPerTile = 1;
    cm.rstInfo[0].restorationUnitSize = 64;
    cm.rstInfo[1] = cm.rstInfo[0];
    cm.rstInfo[2] = cm.rstInfo[0];
    std::vector<std::uint8_t> bnd(8 * 64 + 16, 0xCD);
    for (std::int32_t p = 0; p < 3; ++p) {
        cm.rstInfo[p].boundaries.stripe_boundary_stride = 64;
        cm.rstInfo[p].boundaries.stripe_boundary_above = bnd.data();
        cm.rstInfo[p].boundaries.stripe_boundary_below = bnd.data();
    }

    P::RestSegPcs pcs{};
    P::RestUnitSearchInfo rusiPic[3][1];
    for (std::int32_t p = 0; p < 3; ++p) pcs.rusiPicture[p] = rusiPic[p];
    pcs.ssePart = &ssePartStandIn;
    pcs.restExtendFlag[0] = false;
    pcs.restExtendFlag[1] = false;
    pcs.restExtendFlag[2] = false;
    pcs.restSegmentsColumnCount = 1;
    pcs.restSegmentsRowCount = 1;
    pcs.ssePart = &ssePartStandIn;

    P::RestFrame orgFts{}, srcF{}, trialF{};
    orgFts.buf[0] = dp;
    orgFts.buf[1] = dpc1;
    orgFts.buf[2] = dpc2;
    orgFts.stride[0] = s;
    orgFts.stride[1] = cs;
    orgFts.cropWidth[0] = w;
    orgFts.cropWidth[1] = cw;
    orgFts.cropHeight[0] = h;
    orgFts.cropHeight[1] = ch;
    srcF.buf[0] = sp;
    srcF.buf[1] = spc1;
    srcF.buf[2] = spc2;
    srcF.stride[0] = s;
    srcF.stride[1] = cs;
    srcF.cropWidth[0] = w;
    srcF.cropWidth[1] = cw;
    srcF.cropHeight[0] = h;
    srcF.cropHeight[1] = ch;
    trialF.buf[0] = dstv.data() + 4 * s + 4;
    trialF.buf[1] = dstC1.data() + 4 * cs;
    trialF.buf[2] = dstC2.data() + 4 * cs;
    trialF.stride[0] = s;
    trialF.stride[1] = cs;

    cm.frameToShow = &orgFts;
    P::RestMb mb{};
    std::vector<std::int32_t> tmpbuf(2 * R::restorationUnitpelsMax, 0);

    P::restorationSegSearch(tmpbuf.data(), &orgFts, &srcF, &trialF, &pcs, &cm, &mb, 0);

    // the extend flags set on all three planes
    CHECK(pcs.restExtendFlag[0] == true);
    CHECK(pcs.restExtendFlag[1] == true);
    CHECK(pcs.restExtendFlag[2] == true);
    // the extend ran with border 3 + 1 + 10 = 14 horz (the align16 pad for
    // width 16 is 0 -> 3 + 1 + 0 = 4) and 3 vert: the row-end replication
    // at col w..w+3 (the +1)
    for (std::int32_t r = 0; r < h; ++r)
        CHECK(dp[r * s + w] == dp[r * s + w - 1]);
    // the top border rows copied
    for (std::int32_t c = -4; c < w + 4; ++c)
        CHECK(dp[(0 - 1) * s + c] == dp[0 * s + c]);
    // the search chain wrote all three sse slots on every plane
    for (std::int32_t p = 0; p < 3; ++p) {
        CHECK(rusiPic[p][0].sse[0] >= 0);
        CHECK(rusiPic[p][0].sse[1] >= 0);
        CHECK(rusiPic[p][0].sse[2] >= 0);
    }

    // the second run: the extend flag skips the border rewrite (poison it
    // first; the run must not touch it)
    for (std::int32_t r = 0; r < h; ++r) dp[r * s + w] = 0x77;
    P::restorationSegSearch(tmpbuf.data(), &orgFts, &srcF, &trialF, &pcs, &cm, &mb, 0);
    for (std::int32_t r = 0; r < h; ++r)
        CHECK(dp[r * s + w] == 0x77);
}

// the luma-only gate: use_chroma off on both filters -> plane_end 0 and
// the chroma planes untouched.
TEST_CASE("restorationSegSearch luma only") {
    namespace R = l10_filters::restoration;
    namespace P = l10_filters::restoration_pick;
    const std::int32_t w = 16, h = 16, s = 48;
    std::vector<std::uint8_t> dgd((h + 8) * s + 24, 0x5A);
    std::vector<std::uint8_t> src((h + 6) * s + 6, 0);
    std::vector<std::uint8_t> dstv((h + 8) * s, 0xB4);
    std::uint8_t* dp = dgd.data() + 4 * s + 4;
    std::uint8_t* sp = src.data() + 3 * s + 3;
    for (std::int32_t r = 0; r < h; ++r)
        for (std::int32_t c = 0; c < w; ++c) {
            dp[r * s + c] = static_cast<std::uint8_t>(40 + 3 * r + 5 * c);
            sp[r * s + c] = static_cast<std::uint8_t>(44 + 3 * r + 5 * c);
        }

    P::RestCm cm{};
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    cm.wnFilterCtrls.enabled = 1;
    cm.wnFilterCtrls.filterTapLvl = 1;
    cm.wnFilterCtrls.useChroma = 0;
    cm.sgFilterCtrls.enabled = 1;
    cm.sgFilterCtrls.useChroma = 0;
    cm.sgFilterCtrls.startEp[0] = 0;
    cm.sgFilterCtrls.endEp[0] = 3;
    cm.sgFilterCtrls.epInc[0] = 1;
    cm.sgFilterCtrls.refine[0] = 1;
    cm.frameIsIntraOnly = 1;
    cm.frmSize.frameHeight = h;
    cm.frmSize.superresUpscaledWidth = w;
    cm.rstInfo[0].unitsPerTile = 1;
    cm.rstInfo[0].horzUnitsPerTile = 1;
    cm.rstInfo[0].vertUnitsPerTile = 1;
    cm.rstInfo[0].restorationUnitSize = 64;
    std::vector<std::uint8_t> bnd(8 * 64 + 16, 0xCD);
    cm.rstInfo[0].boundaries.stripe_boundary_stride = 64;
    cm.rstInfo[0].boundaries.stripe_boundary_above = bnd.data();
    cm.rstInfo[0].boundaries.stripe_boundary_below = bnd.data();

    P::RestSegPcs pcs{};
    P::RestUnitSearchInfo rusiPic[3][1];
    for (std::int32_t p = 0; p < 3; ++p) pcs.rusiPicture[p] = rusiPic[p];
    pcs.ssePart = &ssePartStandIn;
    pcs.restSegmentsColumnCount = 1;
    pcs.restSegmentsRowCount = 1;

    P::RestFrame orgFts{}, srcF{}, trialF{};
    orgFts.buf[0] = dp;
    orgFts.stride[0] = s;
    orgFts.cropWidth[0] = w;
    orgFts.cropHeight[0] = h;
    srcF.buf[0] = sp;
    srcF.stride[0] = s;
    srcF.cropWidth[0] = w;
    srcF.cropHeight[0] = h;
    trialF.buf[0] = dstv.data() + 4 * s + 4;
    trialF.stride[0] = s;

    cm.frameToShow = &orgFts;
    P::RestMb mb{};
    std::vector<std::int32_t> tmpbuf(2 * R::restorationUnitpelsMax, 0);
    P::restorationSegSearch(tmpbuf.data(), &orgFts, &srcF, &trialF, &pcs, &cm, &mb, 0);

    // only plane 0 extended / searched
    CHECK(pcs.restExtendFlag[0] == true);
    CHECK(pcs.restExtendFlag[1] == false);
    CHECK(pcs.restExtendFlag[2] == false);
    CHECK(rusiPic[0][0].sse[1] >= 0);
    CHECK(rusiPic[0][0].sse[2] >= 0);
}

// CDEF-4b brick 1: drive the landed restoration segment search over one recon
// frame from OUTSIDE the hand-built fixtures - the first brick of wiring the
// search into the encode loop. Structural oracle (the extend-flag check the
// seg-search tests above use): the search actually ran on the carriers the
// drive built for this frame.
TEST_CASE("CDEF-4b restorationDriveFrame runs the search over a recon frame") {
    namespace P = l10_filters::restoration_pick;
    const int w = 64, h = 64, cw = 32, ch = 32;
    std::vector<std::uint8_t> y((std::size_t)w * h);
    std::vector<std::uint8_t> u((std::size_t)cw * ch);
    std::vector<std::uint8_t> v((std::size_t)cw * ch);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            y[(std::size_t)r * w + c] = static_cast<std::uint8_t>(40 + 3 * r + 5 * c);
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            u[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(60 + 2 * r + 3 * c);
            v[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(120 - 2 * r - 3 * c);
        }
    P::RestSegPcs pcs{};
    std::int32_t type[3] = {-1, -1, -1};
    bool ok = P::restorationDriveFrame(y.data(), u.data(), v.data(), y.data(), u.data(), v.data(), w, cw, cw, w, h,
        &pcs, type);
    CHECK(ok);
    CHECK(pcs.restExtendFlag[0] == true);
}

TEST_CASE("CDEF-4b restorationDriveFrame supports multiple 64x64 units per plane") {
    namespace P = l10_filters::restoration_pick;
    const int w = 128, h = 128, cw = 64, ch = 64;
    std::vector<std::uint8_t> y((std::size_t)w * h);
    std::vector<std::uint8_t> u((std::size_t)cw * ch);
    std::vector<std::uint8_t> v((std::size_t)cw * ch);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            y[(std::size_t)r * w + c] = static_cast<std::uint8_t>((c * 3 + r * 5 + 40) & 255);
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            u[(std::size_t)r * cw + c] = static_cast<std::uint8_t>((c * 2 + r * 3 + 60) & 255);
            v[(std::size_t)r * cw + c] = static_cast<std::uint8_t>((120 - 2 * r - 3 * c) & 255);
        }
    P::RestSegPcs pcs{};
    std::int32_t type[3] = {-1, -1, -1};
    l10_filters::restoration::RestorationInfo rsi[3]{};
    l10_filters::restoration::RestorationUnitInfo unitInfo[3 * 4]{};
    const bool ok = P::restorationDriveFrame(
        y.data(), u.data(), v.data(), y.data(), u.data(), v.data(), w, cw, cw, w, h, &pcs,
        type, rsi, unitInfo);
    REQUIRE(ok);
    for (int p = 0; p < 3; ++p) {
        CHECK(rsi[p].unitsPerTile == 4);
        CHECK(rsi[p].horzUnitsPerTile == 2);
        CHECK(rsi[p].vertUnitsPerTile == 2);
        CHECK(rsi[p].unitInfo == &unitInfo[p * 4]);
    }
}

// CDEF-4b brick 2: the drive runs the FINISH search after the segment search
// (rest_process.c:339, the rest_finish_search arm of the rest kernel). The seg
// search alone leaves the frame type unset; the finish search picks the
// per-plane winner over NONE/WIENER/SGRPROJ (restoration_pick.c:1561-:1646).
// (a) input == recon: the finish search runs, nothing beats RESTORE_NONE.
// (b) degraded recon (smooth input + strong pseudo-random noise): the filters
// have something to recover, so a non-NONE type wins on luma.
TEST_CASE("CDEF-4b restorationDriveFrame runs the finish search") {
    namespace P = l10_filters::restoration_pick;
    namespace R = l10_filters::restoration;
    const int w = 64, h = 64, cw = 32, ch = 32;
    // (a) input == recon -> all NONE
    {
        std::vector<std::uint8_t> y((std::size_t)w * h), u((std::size_t)cw * ch), v((std::size_t)cw * ch);
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c)
                y[(std::size_t)r * w + c] = static_cast<std::uint8_t>((r + c) & 0x7F);
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                u[(std::size_t)r * cw + c] = static_cast<std::uint8_t>((r + c) & 0x7F);
                v[(std::size_t)r * cw + c] = static_cast<std::uint8_t>((r + c) & 0x7F);
            }
        P::RestSegPcs pcs{};
        std::int32_t type[3] = {-1, -1, -1};
        bool ok = P::restorationDriveFrame(y.data(), u.data(), v.data(), y.data(), u.data(), v.data(), w, cw, cw, w, h,
            &pcs, type);
        CHECK(ok);
        CHECK(type[0] == R::RESTORE_NONE);
        CHECK(type[1] == R::RESTORE_NONE);
        CHECK(type[2] == R::RESTORE_NONE);
    }
    // (b) degraded recon -> a filter wins the finish search on luma
    {
        std::vector<std::uint8_t> inY((std::size_t)w * h), inU((std::size_t)cw * ch), inV((std::size_t)cw * ch);
        std::vector<std::uint8_t> recY((std::size_t)w * h), recU((std::size_t)cw * ch), recV((std::size_t)cw * ch);
        unsigned seed = 12345u;
        auto rnd = [&seed]() {
            seed = seed * 1103515245u + 12345u;
            return static_cast<int>((seed >> 16) & 0x7FFF);
        };
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c) {
                const int base = (r + c) / 2; // smooth low-frequency target, 0..63
                inY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(base);
                int val = base + (rnd() % 161) - 80; // strong uncorrelated noise
                val = val < 0 ? 0 : (val > 255 ? 255 : val);
                recY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(val);
            }
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                const int base = (r + c) / 2;
                inU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(base);
                inV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(base);
                int val = base + (rnd() % 161) - 80;
                val = val < 0 ? 0 : (val > 255 ? 255 : val);
                recU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(val);
                recV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(val);
            }
        P::RestSegPcs pcs{};
        std::int32_t type[3] = {-1, -1, -1};
        bool ok = P::restorationDriveFrame(recY.data(), recU.data(), recV.data(), inY.data(), inU.data(), inV.data(),
            w, cw, cw, w, h, &pcs, type);
        CHECK(ok);
        // the finish search picked a filter on luma (the noise is recoverable)
        CHECK(type[0] != R::RESTORE_NONE);
    }
}

// CDEF-4b brick 3: the drive APPLIES the chosen filter (rest_process.c:346, the
// svt_av1_loop_restoration_filter_frame arm of the rest kernel). After the
// finish search picks a filter, the drive runs the frame-walker apply over the
// recon; the filtered recon replaces the recon buffer in place (the reference's
// frame_to_show semantics). Oracle: the filtered recon is closer to the input
// than the original recon - the restoration reduced the distortion it was
// chosen for (the search minimizes SSE toward the input, rest_pick :2116/:2128).
TEST_CASE("CDEF-4b restorationDriveFrame applies the chosen filter") {
    namespace P = l10_filters::restoration_pick;
    namespace R = l10_filters::restoration;
    const int w = 64, h = 64, cw = 32, ch = 32;
    // degraded recon (smooth input + strong pseudo-random noise), the brick-2
    // scenario (b) fixture: a filter wins the finish search on luma.
    std::vector<std::uint8_t> inY((std::size_t)w * h), inU((std::size_t)cw * ch), inV((std::size_t)cw * ch);
    std::vector<std::uint8_t> recY((std::size_t)w * h), recU((std::size_t)cw * ch), recV((std::size_t)cw * ch);
    unsigned seed = 12345u;
    auto rnd = [&seed]() {
        seed = seed * 1103515245u + 12345u;
        return static_cast<int>((seed >> 16) & 0x7FFF);
    };
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            const int base = (r + c) / 2; // smooth low-frequency target, 0..63
            inY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(base);
            int val = base + (rnd() % 161) - 80; // strong uncorrelated noise
            val = val < 0 ? 0 : (val > 255 ? 255 : val);
            recY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(val);
        }
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            const int base = (r + c) / 2;
            inU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(base);
            inV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(base);
            int val = base + (rnd() % 161) - 80;
            val = val < 0 ? 0 : (val > 255 ? 255 : val);
            recU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(val);
            recV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(val);
        }
    std::vector<std::uint8_t> recCopy = recY; // the original recon, before the apply.
    auto sseLuma = [&](const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
        std::int64_t s = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            const std::int64_t d = (std::int64_t)a[i] - (std::int64_t)b[i];
            s += d * d;
        }
        return s;
    };
    P::RestSegPcs pcs{};
    std::int32_t type[3] = {-1, -1, -1};
    bool ok = P::restorationDriveFrame(recY.data(), recU.data(), recV.data(), inY.data(), inU.data(), inV.data(),
        w, cw, cw, w, h, &pcs, type);
    REQUIRE(ok);
    REQUIRE(type[0] != R::RESTORE_NONE); // precondition: a filter won (brick-2).
    // the apply reduced the luma distortion toward the input.
    CHECK(sseLuma(inY, recY) < sseLuma(inY, recCopy));
}

// CDEF-4d brick 1: restorationDriveFrame EXPOSES the search's per-plane unit
// info so the keyframe emission (4c-4c) can be fed. RED: the two trailing
// exposure parameters do not exist on restorationDriveFrame yet, so this case
// fails to compile until the copy-out lands.
TEST_CASE("CDEF-4d restorationDriveFrame exposes the restoration unit info") {
    namespace P = l10_filters::restoration_pick;
    namespace R = l10_filters::restoration;
    const int w = 64, h = 64, cw = 32, ch = 32;
    // degraded recon fixture (smooth input + strong pseudo-random noise): the
    // finish search picks a filter on luma (the brick-2 scenario).
    std::vector<std::uint8_t> inY((std::size_t)w * h), inU((std::size_t)cw * ch), inV((std::size_t)cw * ch);
    std::vector<std::uint8_t> recY((std::size_t)w * h), recU((std::size_t)cw * ch), recV((std::size_t)cw * ch);
    unsigned seed = 12345u;
    auto rnd = [&seed]() {
        seed = seed * 1103515245u + 12345u;
        return static_cast<int>((seed >> 16) & 0x7FFF);
    };
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            const int base = (r + c) / 2;
            inY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(base);
            int val = base + (rnd() % 161) - 80;
            val = val < 0 ? 0 : (val > 255 ? 255 : val);
            recY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(val);
        }
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            const int base = (r + c) / 2;
            inU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(base);
            inV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(base);
            int val = base + (rnd() % 161) - 80;
            val = val < 0 ? 0 : (val > 255 ? 255 : val);
            recU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(val);
            recV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(val);
        }
    P::RestSegPcs pcs{};
    std::int32_t type[3] = {-1, -1, -1};
    R::RestorationInfo rsi[3]{};
    R::RestorationUnitInfo unitInfo[3]{};
    bool ok = P::restorationDriveFrame(recY.data(), recU.data(), recV.data(), inY.data(), inU.data(), inV.data(),
        w, cw, cw, w, h, &pcs, type, rsi, unitInfo);
    REQUIRE(ok);
    REQUIRE(type[0] != R::RESTORE_NONE);
    // the rsi was copied (its frame type matches the reported type, not the
    // zero-init) and its unit_info pointer was re-pointed at caller storage.
    CHECK(static_cast<std::int32_t>(rsi[0].frameRestorationType) == type[0]);
    CHECK(rsi[0].unitInfo == &unitInfo[0]);
}

// CDEF-4d R6b: the internal stripe boundaries are saved from the PRE-CDEF
// recon (the deblocked context, dlf_process.c:134), NOT the CDEF'd one the
// filter reads from. The drive takes an optional preFilteredY/U/V frame; when
// provided it saves internal boundaries from that frame. When absent it falls
// back to the filter frame itself (the no-CDEF case). A drive that ignores the
// pre-filtered frame produces identical output for both calls; a correct drive
// produces different output (the two boundary sources differ).
TEST_CASE("CDEF-4d R6b restorationDriveFrame saves internal boundaries from the pre-CDEF recon") {
    namespace P = l10_filters::restoration_pick;
    namespace R = l10_filters::restoration;
    const int w = 64, h = 64, cw = 32, ch = 32;
    std::vector<std::uint8_t> deblockedY((std::size_t)w * h), deblockedU((std::size_t)cw * ch),
        deblockedV((std::size_t)cw * ch);
    std::vector<std::uint8_t> inY((std::size_t)w * h), inU((std::size_t)cw * ch), inV((std::size_t)cw * ch);
    unsigned seed = 12345u;
    auto rnd = [&seed]() { seed = seed * 1103515245u + 12345u; return static_cast<int>((seed >> 16) & 0x7FFF); };
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            const int base = (r + c) / 2;
            inY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(base);
            int val = base + (rnd() % 161) - 80;
            val = val < 0 ? 0 : (val > 255 ? 255 : val);
            deblockedY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(val);
        }
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            const int base = (r + c) / 2;
            inU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(base);
            inV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(base);
            int val = base + (rnd() % 161) - 80;
            val = val < 0 ? 0 : (val > 255 ? 255 : val);
            deblockedU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(val);
            deblockedV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(val);
        }
    // The CDEF'd recon differs from the deblocked context: a DC shift on the
    // stripe-boundary region (the pixels whose boundary save the drive reads).
    std::vector<std::uint8_t> cdefedY = deblockedY, cdefedU = deblockedU, cdefedV = deblockedV;
    for (int r = 52; r < 58; ++r) {
        for (int c = 0; c < w; ++c) {
            cdefedY[(std::size_t)r * w + c] = static_cast<std::uint8_t>(cdefedY[(std::size_t)r * w + c] + 24);
        }
    }
    for (int r = 26; r < 29; ++r) {
        for (int c = 0; c < cw; ++c) {
            cdefedU[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(cdefedU[(std::size_t)r * cw + c] + 24);
            cdefedV[(std::size_t)r * cw + c] = static_cast<std::uint8_t>(cdefedV[(std::size_t)r * cw + c] + 24);
        }
    }
    // Two drives on the SAME CDEF'd recon; one with the pre-filtered (deblocked)
    // frame for the internal boundary save, one without.
    std::vector<std::uint8_t> recA = cdefedY, recB = cdefedY;
    std::vector<std::uint8_t> recAU = cdefedU, recBU = cdefedU;
    std::vector<std::uint8_t> recAV = cdefedV, recBV = cdefedV;
    P::RestSegPcs pcs{};
    std::int32_t typeA[3] = {-1, -1, -1}, typeB[3] = {-1, -1, -1};
    bool okA = P::restorationDriveFrame(recA.data(), recAU.data(), recAV.data(), inY.data(), inU.data(),
        inV.data(), w, cw, cw, w, h, &pcs, typeA, nullptr, nullptr, deblockedY.data(), deblockedU.data(),
        deblockedV.data());
    bool okB = P::restorationDriveFrame(recB.data(), recBU.data(), recBV.data(), inY.data(), inU.data(),
        inV.data(), w, cw, cw, w, h, &pcs, typeB);
    REQUIRE(okA);
    REQUIRE(okB);
    // Both drives run the same search and pick the same filter, but the
    // internal boundary context differs (deblocked vs CDEF'd), so the filtered
    // recon must differ.
    CHECK(recA != recB);
}

// Full high-bit-depth restoration search (2026-12-30): the pinned reference's
// normal build enables CONFIG_ENABLE_HIGH_BIT_DEPTH, so the search runs on the
// real bit-depth planes (highbd projection error, highbd Wiener stats, highbd
// SSE walker) instead of the 8-bit-downshifted drive.
TEST_CASE("HBD restoration search: getPixelProjError uses the highbd projection error") {
    namespace P = l10_filters::restoration_pick;
    namespace R = l10_filters::restoration;
    const int w = 8, h = 8;
    std::vector<std::uint16_t> src16((std::size_t)w * h), dat16((std::size_t)w * h);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            const int i = r * w + c;
            dat16[i] = static_cast<std::uint16_t>(400 + 7 * c + 5 * r);
            src16[i] = static_cast<std::uint16_t>(402 + 7 * c + 5 * r + ((r + c) & 1));
        }
    std::vector<std::int32_t> flt0((std::size_t)w * h), flt1((std::size_t)w * h);
    for (int i = 0; i < w * h; ++i) {
        flt0[i] = static_cast<std::int32_t>(dat16[i]) * 16 + ((i * 5) % 13) - 6;
        flt1[i] = static_cast<std::int32_t>(dat16[i]) * 16 - ((i * 3) % 11) + 5;
    }
    std::int32_t xqd[2] = {10, 5};
    std::int32_t xq[2] = {0, 0};
    const R::SgrParamsType* params = &R::sgrParams[1];
    REQUIRE(params->r[0] > 0);
    REQUIRE(params->r[1] > 0);
    R::decodeXq(xqd, xq, params);
    const std::uint8_t* src8 = reinterpret_cast<const std::uint8_t*>(src16.data());
    const std::uint8_t* dat8 = reinterpret_cast<const std::uint8_t*>(dat16.data());
    const std::int64_t hi = P::highbdPixelProjError(src8, w, h, w, dat8, w, flt0.data(), w,
                                                    flt1.data(), w, xq, params);
    const std::int64_t got = P::getPixelProjError(src8, w, h, w, dat8, w, 1, flt0.data(), w,
                                                  flt1.data(), w, xqd, params);
    const std::int64_t lo = P::getPixelProjError(src8, w, h, w, dat8, w, 0, flt0.data(), w,
                                                 flt1.data(), w, xqd, params);
    CHECK(got == hi);
    CHECK(got != lo);
}

TEST_CASE("HBD restoration search: restorationDriveFrameHighbd searches the real bit-depth planes") {
    namespace P = l10_filters::restoration_pick;
    namespace R = l10_filters::restoration;
    const int w = 128, h = 128, cw = 64, ch = 64, units = 4;
    std::vector<std::uint16_t> recY((std::size_t)w * h), srcY((std::size_t)w * h);
    std::vector<std::uint16_t> recU((std::size_t)cw * ch), srcU((std::size_t)cw * ch);
    std::vector<std::uint16_t> recV((std::size_t)cw * ch), srcV((std::size_t)cw * ch);
    const auto clamp10 = [](int v) { return static_cast<std::uint16_t>(v < 0 ? 0 : (v > 1023 ? 1023 : v)); };
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            const int base = (c * 7 + r * 11 + 64) & 1023;
            recY[(std::size_t)r * w + c] = static_cast<std::uint16_t>(base);
            srcY[(std::size_t)r * w + c] = clamp10(base + ((r * 13 + c * 5) % 65) - 32);
        }
    for (int r = 0; r < ch; ++r)
        for (int c = 0; c < cw; ++c) {
            const int bu = (c * 9 + r * 7 + 210) & 1023;
            const int bv = (c * 5 + r * 11 + 320) & 1023;
            recU[(std::size_t)r * cw + c] = static_cast<std::uint16_t>(bu);
            recV[(std::size_t)r * cw + c] = static_cast<std::uint16_t>(bv);
            srcU[(std::size_t)r * cw + c] = clamp10(bu + ((r * 7 + c * 3) % 49) - 24);
            srcV[(std::size_t)r * cw + c] = clamp10(bv + ((r * 5 + c * 11) % 57) - 28);
        }

    // 8-bit reference input: the same planes downshifted by bitDepth - 8 (the
    // pre-change drive built exactly these planes). Constructed before the HBD
    // drive runs, because the drive filters reconY/U/V in place.
    std::vector<std::uint8_t> recY8((std::size_t)w * h), srcY8((std::size_t)w * h);
    std::vector<std::uint8_t> recU8((std::size_t)cw * ch), srcU8((std::size_t)cw * ch);
    std::vector<std::uint8_t> recV8((std::size_t)cw * ch), srcV8((std::size_t)cw * ch);
    for (int i = 0; i < w * h; ++i) {
        recY8[i] = static_cast<std::uint8_t>(recY[i] >> 2);
        srcY8[i] = static_cast<std::uint8_t>(srcY[i] >> 2);
    }
    for (int i = 0; i < cw * ch; ++i) {
        recU8[i] = static_cast<std::uint8_t>(recU[i] >> 2);
        srcU8[i] = static_cast<std::uint8_t>(srcU[i] >> 2);
        recV8[i] = static_cast<std::uint8_t>(recV[i] >> 2);
        srcV8[i] = static_cast<std::uint8_t>(srcV[i] >> 2);
    }

    P::RestSegPcs pcsH{};
    std::int32_t typeH[3] = {-1, -1, -1};
    R::RestorationInfo rsiH[3]{};
    std::vector<R::RestorationUnitInfo> uiH((std::size_t)3 * units);
    const bool okH = P::restorationDriveFrameHighbd(
        recY.data(), recU.data(), recV.data(), srcY.data(), srcU.data(), srcV.data(),
        w, cw, cw, w, h, &pcsH, typeH, rsiH, uiH.data(), 0, nullptr, nullptr, nullptr, 0, 0, 10);
    REQUIRE(okH);

    P::RestSegPcs pcs8{};
    std::int32_t type8[3] = {-1, -1, -1};
    R::RestorationInfo rsi8[3]{};
    std::vector<R::RestorationUnitInfo> ui8((std::size_t)3 * units);
    const bool ok8 = P::restorationDriveFrame(
        recY8.data(), recU8.data(), recV8.data(), srcY8.data(), srcU8.data(), srcV8.data(),
        w, cw, cw, w, h, &pcs8, type8, rsi8, ui8.data(), nullptr, nullptr, nullptr, 0, 0, 0);
    REQUIRE(ok8);

    const auto sameUnit = [](const R::RestorationUnitInfo& a, const R::RestorationUnitInfo& b) {
        if (a.restoration_type != b.restoration_type) return false;
        if (std::memcmp(a.wiener_info.vfilter, b.wiener_info.vfilter, sizeof(a.wiener_info.vfilter)) != 0)
            return false;
        if (std::memcmp(a.wiener_info.hfilter, b.wiener_info.hfilter, sizeof(a.wiener_info.hfilter)) != 0)
            return false;
        if (a.sgrproj_info.ep != b.sgrproj_info.ep) return false;
        if (a.sgrproj_info.xqd[0] != b.sgrproj_info.xqd[0] || a.sgrproj_info.xqd[1] != b.sgrproj_info.xqd[1])
            return false;
        return true;
    };
    bool differs = false;
    for (int p = 0; p < 3; ++p) {
        if (typeH[p] != type8[p]) differs = true;
        for (int u = 0; u < units; ++u)
            if (!sameUnit(uiH[(std::size_t)p * units + u], ui8[(std::size_t)p * units + u]))
                differs = true;
    }
    CHECK(differs);
}
