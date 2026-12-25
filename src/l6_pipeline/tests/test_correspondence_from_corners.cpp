// Correspondence-from-corners extraction (global_motion.c:213-237, the
// CORNERS-method arm, global_me.c:341-361 gm_compute_correspondence ->
// correspondence_from_corners).
//
// 1:1 port: svt_av1_fast_corner_detect(ref, ...) -> num_ref_corners scaled
// by gm_ctrls->corners / 4 (global_motion.c:218-224), frm_corners scaled the
// same way, then svt_av1_determine_correspondence (corner_match.c:167-230).
// The frm_corners are the caller's input (computed by the detection half,
// global_me.c:84-90); the port passes them through (global_motion.c:225).
//
// RED: the landed P2-14a gmComputeCorrespondence returns 0 for method 4
// (CORNERS) -- matching the committed limitation. This test asserts the
// ported path returns a non-zero correspondence count with valid pairs.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "global_me.h"

namespace {

// Deterministic gradient+noise 16x16 image (mirrors the compiled-SVT fast9
// pin in test_fast9.cpp): exactly one corner at (11, 10).
static std::uint8_t pinNoise(int x, int y, int scale) {
    unsigned int h = (unsigned int)x * 131u ^ (unsigned int)y * 261u ^ 0x9E3779B1u;
    h = (h >> 13) ^ h;
    h *= 0xdeadbeefu;
    h ^= h >> 16;
    return (std::uint8_t)(h % (unsigned int)scale);
}

static std::uint8_t pinPixel(int x, int y) {
    return (std::uint8_t)((x * 14 + y * 9 + pinNoise(x, y, 18)) & 0xFF);
}

static std::vector<std::uint8_t> pinImage(int w, int h) {
    std::vector<std::uint8_t> img((std::size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            img[(std::size_t)y * w + x] = pinPixel(x, y);
    return img;
}

// 16x16 reference image = the pin image translated by (dx, dy) (edge-clamped).
static std::vector<std::uint8_t> shiftedImage(const std::vector<std::uint8_t>& src, int w, int h,
                                              int dx, int dy) {
    std::vector<std::uint8_t> out((std::size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int rx = x >= dx ? x - dx : 0;
            const int ry = y >= dy ? y - dy : 0;
            out[(std::size_t)y * w + x] = src[(std::size_t)ry * w + rx];
        }
    return out;
}

}  // namespace

// The ported correspondenceFromCorners (direct call) over the proven 16x16
// pin image and a translated reference. The pin guarantees exactly one frm
// corner at (11, 10); the wired path must recover a valid correspondence.
TEST_CASE("correspondenceFromCorners: pin 16x16 image + translated ref -> non-zero, valid pairs") {
    const int w = 16, h = 16;
    const std::vector<std::uint8_t> frmImg = pinImage(w, h);
    const std::vector<std::uint8_t> refImg = shiftedImage(frmImg, w, h, 1, 0);

    // The detection half's frm_corners: exactly one corner at (11, 10).
    int frmCorners[4];   // 2 ints * 1 corner
    frmCorners[0] = 11;
    frmCorners[1] = 10;
    const int numFrmCorners = 1;

    pipeline::GmControls controls{};
    controls.enabled = 1;
    controls.corners = 4;   // 4:all
    controls.matchSz = 7;  // odd, the gm_pre_processor default (global_me.c:57)

    l17_inter::Correspondence out[4];
    const int n = pipeline::correspondenceFromCorners(
        &controls, const_cast<std::uint8_t*>(frmImg.data()), w, h, w,
        frmCorners, numFrmCorners, const_cast<std::uint8_t*>(refImg.data()), w,
        out);

    CHECK(n > 0);
    CHECK(n <= numFrmCorners);
    for (int i = 0; i < n; ++i) {
        CHECK(out[i].x >= 0); CHECK(out[i].x < w);
        CHECK(out[i].y >= 0); CHECK(out[i].y < h);
        CHECK(out[i].rx >= 0); CHECK(out[i].rx < w);
        CHECK(out[i].ry >= 0); CHECK(out[i].ry < h);
    }
}

// The same setup through the wired path: gmComputeCorrespondence(method 4)
// must route to correspondenceFromCorners via the CORNERS arm.
TEST_CASE("gmComputeCorrespondence (CORNERS) wired path: returns non-zero, valid pairs") {
    const int w = 16, h = 16;
    const std::vector<std::uint8_t> frmImg = pinImage(w, h);
    const std::vector<std::uint8_t> refImg = shiftedImage(frmImg, w, h, 1, 0);

    int frmCorners[4];
    frmCorners[0] = 11;
    frmCorners[1] = 10;
    const int numFrmCorners = 1;

    pipeline::GmControls controls{};
    controls.enabled = 1;
    controls.corners = 4;
    controls.matchSz = 7;

    pipeline::GmMeView me{};

    l17_inter::Correspondence out[4];
    const int n = pipeline::gmComputeCorrespondence(/* method */ 4 /* CORNERS */,
                                                    me, out, &controls,
                                                    const_cast<std::uint8_t*>(frmImg.data()), w, h, w,
                                                    frmCorners, numFrmCorners,
                                                    const_cast<std::uint8_t*>(refImg.data()), w);

    CHECK(n > 0);
    CHECK(n <= numFrmCorners);
    for (int i = 0; i < n; ++i) {
        CHECK(out[i].x >= 0); CHECK(out[i].x < w);
        CHECK(out[i].y >= 0); CHECK(out[i].y < h);
        CHECK(out[i].rx >= 0); CHECK(out[i].rx < w);
        CHECK(out[i].ry >= 0); CHECK(out[i].ry < h);
    }
}


