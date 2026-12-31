// P5 CDEF-1: the CDEF-application glue smoke test. The l10 driver
// (pickCdefFromQp / cdefFrame) is oracle-tested in l10; this pins the
// encode-loop wiring: the recon is filtered in place, deterministically, and
// the QP strength pick is handed back for the frame header. The real-decoder
// content gate (decoder recon == filtered encoder recon) is the P5 conformance
// rule and lands with the session wiring (CDEF-1b), not here.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "cdef_apply.h"

namespace {

// A deterministic 4:2:0 8-bit keyframe recon pattern (the l6 grid-fixture
// formula family: structured, not constant, so CDEF has edges to filter).
void fillRecon(int w, int h, std::vector<std::uint8_t>* y, std::vector<std::uint8_t>* u,
               std::vector<std::uint8_t>* v) {
    y->assign(static_cast<std::size_t>(w) * h, 0);
    u->assign(static_cast<std::size_t>(w / 2) * (h / 2), 0);
    v->resize(u->size());
    // Deterministic LCG noise on top of the gradient (real content is not a
    // clean ramp; CDEF at low strength denoises rather than smoothing a ramp).
    std::uint32_t s = 987654321u;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            s = s * 1664525u + 1013904223u;
            const int base = (c * 3 + r * 5 + 11) & 0xff;
            (*y)[static_cast<std::size_t>(r) * w + c] =
                static_cast<std::uint8_t>((base + static_cast<int>((s >> 16) & 0x7)) & 0xff);
        }
    for (int r = 0; r < h / 2; ++r)
        for (int c = 0; c < w / 2; ++c) {
            const std::size_t i = static_cast<std::size_t>(r) * (w / 2) + c;
            (*u)[i] = static_cast<std::uint8_t>((c * 7 + r * 3 + 29) & 0xff);
            (*v)[i] = static_cast<std::uint8_t>(255 - (*u)[i]);
        }
}

}  // namespace

TEST_CASE("P5 CDEF-1: applyCdefToRecon8 filters the recon deterministically") {
    const int w = 128, h = 128;
    std::vector<std::uint8_t> y, u, v;
    fillRecon(w, h, &y, &u, &v);
    const std::vector<std::uint8_t> y0 = y, u0 = u, v0 = v;

    // q100 (the encoder default): the intra QP pick gives strength 4, which
    // denoises the (noisy) recon. On a clean ramp strength 4 is identity -
    // CDEF removes compression noise, it does not smooth a noiseless gradient.
    std::int32_t strength[2] = {-1, -1};
    REQUIRE(pipeline::applyCdefToRecon8(y.data(), u.data(), v.data(), w, h, w, w / 2, 100, strength));
    CHECK(strength[0] >= 0);
    CHECK(strength[1] >= 0);
    std::size_t yDiff = 0;
    for (std::size_t i = 0; i < y.size(); ++i)
        if (y[i] != y0[i]) ++yDiff;
    CHECK(yDiff > 0);

    // Deterministic: a fresh copy gives the same filtered output + strength.
    std::vector<std::uint8_t> y2 = y0, u2 = u0, v2 = v0;
    std::int32_t strength2[2] = {-1, -1};
    REQUIRE(pipeline::applyCdefToRecon8(y2.data(), u2.data(), v2.data(), w, h, w, w / 2, 100, strength2));
    CHECK(y == y2);
    CHECK(u == u2);
    CHECK(v == v2);
    CHECK(strength[0] == strength2[0]);
    CHECK(strength[1] == strength2[1]);
}

TEST_CASE("P5 CDEF-1: applyCdefToRecon8 accepts partial-edge / 64x64 and refuses null") {
    const int w = 128, h = 128;
    std::vector<std::uint8_t> y(static_cast<std::size_t>(w) * h, 7),
        u(static_cast<std::size_t>(w / 2) * (h / 2), 7), v(static_cast<std::size_t>(w / 2) * (h / 2), 7);
    std::int32_t strength[2] = {0, 0};
    // Partial-edge 176x144 (64x64 roots plus 16x16 leaves and a clipped 64x64
    // leaf) is accepted: the glue builds the keyframe-tree mi-grid and the
    // CDEF driver clamps the filter blocks at the frame edge.
    std::vector<std::uint8_t> y176(static_cast<std::size_t>(176) * 144, 7),
        u176(static_cast<std::size_t>(88) * 72, 7), v176(static_cast<std::size_t>(88) * 72, 7);
    CHECK(pipeline::applyCdefToRecon8(y176.data(), u176.data(), v176.data(), 176, 144, 176, 88,
                                      100, strength));
    CHECK_FALSE(pipeline::applyCdefToRecon8(nullptr, u.data(), v.data(), w, h, w, w / 2, 100, strength));
    CHECK_FALSE(pipeline::applyCdefToRecon8(y.data(), u.data(), v.data(), w, h, w, w / 2, 100, nullptr));
    // A valid 64x64 frame is accepted.
    std::vector<std::uint8_t> y64(64 * 64, 7), u64(32 * 32, 7), v64(32 * 32, 7);
    CHECK(pipeline::applyCdefToRecon8(y64.data(), u64.data(), v64.data(), 64, 64, 64, 32, 100, strength));
}

// P5 CDEF-1c: the CDEF damping is the reference's CDEF_DAMPING_FROM_QP
// (enc_cdef.c:895: 3 + (base_q_idx >> 6)), NOT a fixed 3. CDEF-1a/1b hardcoded
// 3 - self-consistent (the decode gate passed) but not bit-exact with the
// reference at qindex >= 64 (q100 -> damping 4). Enumerated across the qindex
// range the formula admits (AGENTS.md R-series): 0..63 -> 3, 64..127 -> 4,
// 128..191 -> 5, 192..255 -> 6.
TEST_CASE("P5 CDEF-1c: cdefDampingForQp matches CDEF_DAMPING_FROM_QP boundaries") {
    CHECK_EQ(pipeline::cdefDampingForQp(0), 3);
    CHECK_EQ(pipeline::cdefDampingForQp(63), 3);
    CHECK_EQ(pipeline::cdefDampingForQp(64), 4);
    CHECK_EQ(pipeline::cdefDampingForQp(100), 4);
    CHECK_EQ(pipeline::cdefDampingForQp(127), 4);
    CHECK_EQ(pipeline::cdefDampingForQp(128), 5);
    CHECK_EQ(pipeline::cdefDampingForQp(191), 5);
    CHECK_EQ(pipeline::cdefDampingForQp(192), 6);
    CHECK_EQ(pipeline::cdefDampingForQp(255), 6);
}

// P5 CDEF-1d: AV1 CDEF omits 8x8 units whose four mi cells are all skip
// (computeCdefList / svt_sb_compute_cdef_list). A decoder therefore leaves a
// skipped 64x64 block untouched, so the encoder-side apply must exclude it
// too: blockSkip is the per-64x64-block skip flag in tile order.
TEST_CASE("P5 CDEF-1d: applyCdefToRecon8 excludes skipped 64x64 blocks from the CDEF list") {
    const int w = 128, h = 128;
    std::vector<std::uint8_t> y, u, v;
    fillRecon(w, h, &y, &u, &v);
    const std::vector<std::uint8_t> y0 = y, u0 = u;
    std::vector<std::uint8_t> blockSkip = {1, 0, 0, 0};
    std::int32_t strength[2] = {-1, -1};
    REQUIRE(pipeline::applyCdefToRecon8(y.data(), u.data(), v.data(), w, h, w, w / 2, 100, strength,
                                        false, false, false, true, blockSkip.data()));
    std::size_t skippedY = 0, keptY = 0, skippedU = 0;
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c)
            if (y[(std::size_t)r * w + c] != y0[(std::size_t)r * w + c]) ++skippedY;
    for (int r = 0; r < 64; ++r)
        for (int c = 64; c < 128; ++c)
            if (y[(std::size_t)r * w + c] != y0[(std::size_t)r * w + c]) ++keptY;
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c)
            if (u[(std::size_t)r * (w / 2) + c] != u0[(std::size_t)r * (w / 2) + c]) ++skippedU;
    CHECK(skippedY == 0);
    CHECK(keptY > 0);
    CHECK(skippedU == 0);
}

// P5 CDEF-1e: the reference strength pick is frame-type dependent:
// svt_pick_cdef_from_qp (enc_cdef.c:835) takes the intra formulas only for
// KEY_FRAME / INTRA_ONLY_FRAME and the inter formulas for a P frame. At
// qindex 100 the intra pick packs (y, uv) = (4, 4) while the inter pick packs
// (4, 0) (chroma strength 0).
TEST_CASE("P5 CDEF-1e: applyCdefToRecon8 uses the inter strength pick for P frames") {
    const int w = 128, h = 128;
    std::vector<std::uint8_t> y, u, v;
    fillRecon(w, h, &y, &u, &v);
    std::int32_t key[2] = {-1, -1};
    REQUIRE(pipeline::applyCdefToRecon8(y.data(), u.data(), v.data(), w, h, w, w / 2, 100, key));
    CHECK_EQ(key[0], 4);
    CHECK_EQ(key[1], 4);
    std::vector<std::uint8_t> y2, u2, v2;
    fillRecon(w, h, &y2, &u2, &v2);
    std::int32_t p[2] = {-1, -1};
    REQUIRE(pipeline::applyCdefToRecon8(y2.data(), u2.data(), v2.data(), w, h, w, w / 2, 100, p,
                                        false, false, false, false));
    CHECK_EQ(p[0], 4);
    CHECK_EQ(p[1], 0);
}

// The 10-bit twin: a skipped 64x64 block stays unfiltered (the HBD low-delay P
// leaf emits skip=1 blocks once the HBD skip decision selects them), while a
// non-skipped block is filtered.
TEST_CASE("P5 CDEF-1d: applyCdefToRecon10 excludes skipped 64x64 blocks from the CDEF list") {
    const int w = 128, h = 128;
    std::vector<std::uint16_t> y(static_cast<std::size_t>(w) * h, 0), u(64 * 64, 0), v(64 * 64, 0);
    std::uint32_t s = 987654321u;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            s = s * 1664525u + 1013904223u;
            const int base = (c * 3 + r * 5 + 11) & 0x3ff;
            y[static_cast<std::size_t>(r) * w + c] =
                static_cast<std::uint16_t>((base + static_cast<int>((s >> 16) & 0x7)) & 0x3ff);
        }
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) {
            const std::size_t i = static_cast<std::size_t>(r) * 64 + c;
            u[i] = static_cast<std::uint16_t>((c * 7 + r * 3 + 29) & 0x3ff);
            v[i] = static_cast<std::uint16_t>(1023 - u[i]);
        }
    const std::vector<std::uint16_t> y0 = y, u0 = u;
    std::vector<std::uint8_t> blockSkip = {1, 0, 0, 0};
    std::int32_t strength[2] = {-1, -1};
    REQUIRE(pipeline::applyCdefToRecon10(y.data(), u.data(), v.data(), w, h, w, w / 2, 220, strength,
                                         false, false, false, 10, true, blockSkip.data()));
    std::size_t skippedY = 0, keptY = 0, skippedU = 0;
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c)
            if (y[static_cast<std::size_t>(r) * w + c] != y0[static_cast<std::size_t>(r) * w + c])
                ++skippedY;
    for (int r = 0; r < 64; ++r)
        for (int c = 64; c < 128; ++c)
            if (y[static_cast<std::size_t>(r) * w + c] != y0[static_cast<std::size_t>(r) * w + c])
                ++keptY;
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c)
            if (u[static_cast<std::size_t>(r) * 64 + c] != u0[static_cast<std::size_t>(r) * 64 + c])
                ++skippedU;
    CHECK(skippedY == 0);
    CHECK(keptY > 0);
    CHECK(skippedU == 0);
}

TEST_CASE("P5 CDEF-1e: applyCdefToRecon10 picks inter strengths for P frames") {
    const int w = 64, h = 64;
    std::vector<std::uint16_t> y((std::size_t)w * h, 0), u(32 * 32, 0), v(32 * 32, 0);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            y[(std::size_t)r * w + c] =
                static_cast<std::uint16_t>((c * 3 + r * 5 + ((r * 131 + c * 977 + 17) >> 8 & 7) + 64) & 1023);
    std::int32_t key[2] = {-1, -1}, p[2] = {-1, -1};
    REQUIRE(pipeline::applyCdefToRecon10(y.data(), u.data(), v.data(), w, h, w, w / 2, 220, key));
    CHECK_EQ(key[0], 43);
    CHECK_EQ(key[1], 7);
    REQUIRE(pipeline::applyCdefToRecon10(y.data(), u.data(), v.data(), w, h, w, w / 2, 220, p,
                                         false, false, false, 10, false));
    CHECK_EQ(p[0], 17);
    CHECK_EQ(p[1], 13);
}
