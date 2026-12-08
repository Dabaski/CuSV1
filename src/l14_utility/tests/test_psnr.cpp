#include <doctest.h>
#include <psnr.h>

// Independent flat oracle: the straightforward SSE over w x h.
namespace {
std::uint32_t flatSse(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride, int w, int h) {
    std::uint32_t sse = 0;
    for (int i = 0; i < h; ++i) {
        for (int j = 0; j < w; ++j) {
            const int d = (int)a[i * aStride + j] - (int)b[i * bStride + j];
            sse += (std::uint32_t)(d * d);
        }
    }
    return sse;
}
}  // namespace

TEST_CASE("variance accumulates the strided SSE") {
    std::uint8_t a[5 * 3];
    std::uint8_t b[5 * 3];
    for (int i = 0; i < 15; ++i) {
        a[i] = (std::uint8_t)(i * 7);
        b[i] = (std::uint8_t)(i * 5 + 1);
    }
    const std::uint32_t expected = flatSse(a, 5, b, 5, 4, 3);
    CHECK(l14_utility::variance(a, 5, b, 5, 4, 3) == expected);
}

TEST_CASE("mse16x16 is the 16x16 variance") {
    std::uint8_t a[18 * 16];
    std::uint8_t b[18 * 16];
    for (int i = 0; i < 18 * 16; ++i) {
        a[i] = (std::uint8_t)(i * 13);
        b[i] = (std::uint8_t)(i * 11 + 3);
    }
    const std::uint32_t expected = flatSse(a, 18, b, 18, 16, 16);
    CHECK(l14_utility::mse16x16(a, 18, b, 18) == expected);
}

// The strip decomposition: dw column strip (full height) + dh row strip
// (cols 0..width-dw) + the 16x16 grid tile the image exactly, so
// get_sse == the flat oracle for every dim. The sweep hits the
// aligned / 1-off / prime / padded-stride boundaries.
TEST_CASE("getSse equals the flat oracle across the dim sweep") {
    const int astr = 48, bstr = 44;
    static std::uint8_t a[48 * 35], b[44 * 35];
    for (int i = 0; i < astr * 35; ++i) {
        a[i] = (std::uint8_t)(i * 17 + i / astr);
    }
    for (int i = 0; i < bstr * 35; ++i) {
        b[i] = (std::uint8_t)(i * 5 + i / bstr);
    }
    const int dims[][2] = {{40, 35}, {32, 32}, {16, 16}, {17, 33}, {1, 1}, {15, 16}, {16, 15},
                           {31, 31}, {33, 17}, {40, 16}, {40, 1},  {1, 35}, {39, 19}};
    for (const auto& d : dims) {
        CHECK(l14_utility::getSse(a, astr, b, bstr, d[0], d[1]) == (int64_t)flatSse(a, astr, b, bstr, d[0], d[1]));
    }
}

// ---- W20/A13 S7: the sse_part carrier surface ----
// Independent flat oracle for the hbd path: the straightforward SSE over
// w x h in uint16 element space. The port carries plain pointers (the
// reference's half-encoded byte-pointer staging is folded internally, the
// S6 convolve_hbd.h precedent), so the oracle indexes elements directly.
namespace {
std::uint32_t flatSse16(const std::uint16_t* a, int aStride, const std::uint16_t* b, int bStride, int w, int h) {
    std::uint64_t sse = 0;
    for (int i = 0; i < h; ++i) {
        for (int j = 0; j < w; ++j) {
            const int d = (int)a[i * aStride + j] - (int)b[i * bStride + j];
            sse += (std::uint32_t)(d * d);
        }
    }
    return (std::uint32_t)sse;
}
}  // namespace

TEST_CASE("highbdVariance hand-computed pin") {
    // a = {100, 200, 300, 400}, b = {50, 250, 150, 350}: diffs {50, -50,
    // 150, 50} -> SSE = 2500 + 2500 + 22500 + 2500 = 30000 (svt_psnr.c:78-91).
    std::uint16_t ua[4] = {100, 200, 300, 400};
    std::uint16_t ub[4] = {50, 250, 150, 350};
    const std::uint8_t* a = reinterpret_cast<const std::uint8_t*>(ua);
    const std::uint8_t* b = reinterpret_cast<const std::uint8_t*>(ub);
    CHECK(l14_utility::highbdVariance(a, 4, b, 4, 4, 1) == 30000);
}

// The hbd strip decomposition mirrors the lowbd one: dw column strip (full
// height) + dh row strip (cols 0..width-dw) + the 16x16 grid tile the
// region exactly. The same dim sweep as the PS1 getSse case: aligned /
// 1-off / prime / padded-stride boundaries over every branch combination.
TEST_CASE("highbdGetSse equals the flat uint16 oracle across the dim sweep") {
    const int astr = 48, bstr = 44;
    static std::uint16_t ua[48 * 35], ub[44 * 35];
    for (int i = 0; i < astr * 35; ++i) {
        ua[i] = (std::uint16_t)((i * 17 + i / astr) & 1023);
    }
    for (int i = 0; i < bstr * 35; ++i) {
        ub[i] = (std::uint16_t)((i * 5 + i / bstr) & 1023);
    }
    const std::uint8_t* a = reinterpret_cast<const std::uint8_t*>(ua);
    const std::uint8_t* b = reinterpret_cast<const std::uint8_t*>(ub);
    const int dims[][2] = {{40, 35}, {32, 32}, {16, 16}, {17, 33}, {1, 1}, {15, 16}, {16, 15},
                           {31, 31}, {33, 17}, {40, 16}, {40, 1},  {1, 35}, {39, 19}};
    for (const auto& d : dims) {
        CHECK(l14_utility::highbdGetSse(a, astr, b, bstr, d[0], d[1]) ==
              (std::int64_t)flatSse16(ua, astr, ub, bstr, d[0], d[1]));
    }
}

TEST_CASE("getSsePartY hand-computed pin") {
    // y plane 8 wide, region (hstart=2, vstart=1, w=3, h=2), b all zero:
    // the region reads a[10..12] = {10,11,12} and a[18..20] = {18,19,20}
    // (svt_psnr.c:189-197): SSE = (100+121+144) + (324+361+400) = 1450.
    std::uint8_t ya[24], yb[24] = {};
    for (int i = 0; i < 24; ++i) {
        ya[i] = (std::uint8_t)i;
    }
    l14_utility::SSEPlanes a{ya, 8, nullptr, nullptr, 8};
    l14_utility::SSEPlanes b{yb, 8, nullptr, nullptr, 8};
    CHECK(l14_utility::getSsePartY(a, b, 2, 3, 1, 2) == 1450);
}

// The lowbd trio is the reference's pointer-offset shell over getSse
// (svt_psnr.c:189-217): y uses y_buffer/y_stride, u/v the shared uv_stride.
// The per-plane buffers differ so a wrong plane or stride fails; the
// combos are enumerated (range rule) and every read stays in bounds.
TEST_CASE("getSsePartY/U/V thread the plane offsets over getSse") {
    const int ystr = 40, uvstr = 24;
    static std::uint8_t ya[ystr * 20], yb[ystr * 20];
    static std::uint8_t ua[uvstr * 18], ub[uvstr * 18];
    static std::uint8_t va[uvstr * 18], vb[uvstr * 18];
    for (int i = 0; i < ystr * 20; ++i) {
        ya[i] = (std::uint8_t)(i * 7 + 1);
        yb[i] = (std::uint8_t)(i * 3 + 2);
    }
    for (int i = 0; i < uvstr * 18; ++i) {
        ua[i] = (std::uint8_t)(i * 11 + 3);
        ub[i] = (std::uint8_t)(i * 13 + 5);
        va[i] = (std::uint8_t)(i * 17 + 7);
        vb[i] = (std::uint8_t)(i * 19 + 9);
    }
    l14_utility::SSEPlanes a{ya, ystr, ua, va, uvstr};
    l14_utility::SSEPlanes b{yb, ystr, ub, vb, uvstr};
    // {hstart, vstart, width, height} - every extent fits the buffers.
    const int combos[][4] = {{0, 0, 16, 16}, {3, 5, 7, 4},  {1, 0, 32, 17}, {0, 2, 8, 8}, {9, 6, 5, 3}, {15, 1, 9, 15}};
    for (const auto& c : combos) {
        const int hs = c[0], vs = c[1], w = c[2], h = c[3];
        CHECK(l14_utility::getSsePartY(a, b, hs, w, vs, h) ==
              l14_utility::getSse(ya + vs * ystr + hs, ystr, yb + vs * ystr + hs, ystr, w, h));
        CHECK(l14_utility::getSsePartU(a, b, hs, w, vs, h) ==
              l14_utility::getSse(ua + vs * uvstr + hs, uvstr, ub + vs * uvstr + hs, uvstr, w, h));
        CHECK(l14_utility::getSsePartV(a, b, hs, w, vs, h) ==
              l14_utility::getSse(va + vs * uvstr + hs, uvstr, vb + vs * uvstr + hs, uvstr, w, h));
    }
}

// The hbd trio (svt_psnr.c:219-249): the same offset-shell check on the hbd
// path. The port folds the half-encoded staging to uint16 element space
// (named deviation), so the expected side offsets the uint16 plane and
// hands highbdGetSse the folded pointer (identity round-trip).
TEST_CASE("highbdGetSsePartY/U/V thread the plane offsets over highbdGetSse") {
    const int ystr = 40, uvstr = 24;
    static std::uint16_t ya[ystr * 20], yb[ystr * 20];
    static std::uint16_t ua[uvstr * 18], ub[uvstr * 18];
    static std::uint16_t va[uvstr * 18], vb[uvstr * 18];
    for (int i = 0; i < ystr * 20; ++i) {
        ya[i] = (std::uint16_t)((i * 7 + 1) & 1023);
        yb[i] = (std::uint16_t)((i * 3 + 2) & 1023);
    }
    for (int i = 0; i < uvstr * 18; ++i) {
        ua[i] = (std::uint16_t)((i * 11 + 3) & 1023);
        ub[i] = (std::uint16_t)((i * 13 + 5) & 1023);
        va[i] = (std::uint16_t)((i * 17 + 7) & 1023);
        vb[i] = (std::uint16_t)((i * 19 + 9) & 1023);
    }
    l14_utility::SSEPlanes a{reinterpret_cast<const std::uint8_t*>(ya), ystr, reinterpret_cast<const std::uint8_t*>(ua),
                             reinterpret_cast<const std::uint8_t*>(va), uvstr};
    l14_utility::SSEPlanes b{reinterpret_cast<const std::uint8_t*>(yb), ystr, reinterpret_cast<const std::uint8_t*>(ub),
                             reinterpret_cast<const std::uint8_t*>(vb), uvstr};
    const int combos[][4] = {{0, 0, 16, 16}, {3, 5, 7, 4},  {1, 0, 32, 17}, {0, 2, 8, 8}, {9, 6, 5, 3}, {15, 1, 9, 15}};
    for (const auto& c : combos) {
        const int hs = c[0], vs = c[1], w = c[2], h = c[3];
        const std::uint8_t* yaOff = reinterpret_cast<const std::uint8_t*>(ya + vs * ystr + hs);
        const std::uint8_t* ybOff = reinterpret_cast<const std::uint8_t*>(yb + vs * ystr + hs);
        CHECK(l14_utility::highbdGetSsePartY(a, b, hs, w, vs, h) ==
              l14_utility::highbdGetSse(yaOff, ystr, ybOff, ystr, w, h));
        const std::uint8_t* uaOff = reinterpret_cast<const std::uint8_t*>(ua + vs * uvstr + hs);
        const std::uint8_t* ubOff = reinterpret_cast<const std::uint8_t*>(ub + vs * uvstr + hs);
        CHECK(l14_utility::highbdGetSsePartU(a, b, hs, w, vs, h) ==
              l14_utility::highbdGetSse(uaOff, uvstr, ubOff, uvstr, w, h));
        const std::uint8_t* vaOff = reinterpret_cast<const std::uint8_t*>(va + vs * uvstr + hs);
        const std::uint8_t* vbOff = reinterpret_cast<const std::uint8_t*>(vb + vs * uvstr + hs);
        CHECK(l14_utility::highbdGetSsePartV(a, b, hs, w, vs, h) ==
              l14_utility::highbdGetSse(vaOff, uvstr, vbOff, uvstr, w, h));
    }
}
