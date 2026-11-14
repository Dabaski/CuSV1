#include <doctest.h>
#include <cstdint>
#include <vector>
#include <algorithm>

#include <restoration.h>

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
