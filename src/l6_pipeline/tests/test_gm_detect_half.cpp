// gm_pre_processor detection half (global_me.c:62-135).
//
// The control-field fill (global_me.c:48-60) is the landed slice 1. This
// file pins the detection half: the input detection-image selection at the
// requested downsample_level, the fast corner detection on the input image
// (svt_av1_fast_corner_detect; now landed in src/l10_filters/fast9_detect),
// and the per-ref compute_global_motion loop (ref_idx 0,1; skip NULL/self)
// driving gmComputeCorrespondence + determineGmParams (the landed estimation
// helpers). The GM_DOWN16/GM_DOWN downsample-image arms are parked (the
// quarter/sixteenth downsampled sample buffers are not threaded through the
// port); GM_FULL is the testable arm.
#include <doctest.h>

#include <cstdint>
#include <cstring>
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

// 64x64 deterministic texture with a (dx, dy) translation baked into the ref
// (edge-clamped), used for the MV_8x8 non-identity detection test.
static std::vector<std::uint8_t> hashImage(int w, int h) {
    std::vector<std::uint8_t> img((std::size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            img[(std::size_t)y * w + x] =
                (std::uint8_t)((x * 17 + y * 31 + ((x * y * 7) % 200)) & 0xFF);
    return img;
}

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

// A stub single-b64 ME view: PU slots 21..84 (8x8-PU indexing), one candidate
// each, ref0List 0, refIdxL0 0, MV (1, 1).
struct StubMeView {
    std::uint8_t totalMeCnt[85] = {0};
    motion::MeCandidate cand[85] = {};
    motion::Mv mv[85] = {};

    pipeline::GmMeView view() const {
        pipeline::GmMeView v{};
        v.totalMeCandidateIndex = totalMeCnt;
        v.meCandidateArray = cand;
        v.meMvArray = mv;
        v.rcMeAllowGm = nullptr;
        v.maxCand = 1;
        v.maxRefs = 1;
        v.maxL0 = 1;
        v.b64Size = 64;
        v.alignedWidth = 64;
        v.alignedHeight = 64;
        v.b64TotalCount = 1;
        return v;
    }
};

static void fillStub(StubMeView& s, std::int16_t dx, std::int16_t dy) {
    for (int n = 0; n < 85; ++n) {
        s.totalMeCnt[n] = 1;
        s.cand[n].direction = 0;
        s.cand[n].ref0List = 0;
        s.cand[n].refIdxL0 = 0;
        s.mv[n].x = dx;
        s.mv[n].y = dy;
    }
}

static pipeline::GmControls mv8x8Controls() {
    pipeline::GmControls c{};
    c.enabled = 1;
    c.identityExit = 0;
    c.searchStartModel = 1;   // TRANSLATION
    c.searchEndModel = 2;     // ROTZOOM
    c.skipIdentity = 0;
    c.bypassBasedOnMe = 0;
    c.paramsRefinementSteps = 2;
    c.downsampleLevel = 0;    // GM_FULL
    c.corners = 2;
    c.chessRfn = 1;
    c.matchSz = 7;
    c.injPsqGlb = 0;
    c.rfnEarlyExit = 1;
    c.correspondenceMethod = 3;   // MV_8x8
    c.allowHighPrecisionMv = 0;
    return c;
}

}  // namespace

TEST_CASE("gmPreProcessorDetection (GM_FULL): selects the input image and computes frm_corners") {
    // GM_FULL: the input detection image is the input_padded_pic (the
    // detection-image selection arm, global_me.c:73-82). The corners are
    // computed on that image (global_me.c:84-90).
    const int w = 16, h = 16;
    const std::vector<std::uint8_t> img = pinImage(w, h);
    pipeline::GmControls controls = mv8x8Controls();
    controls.downsampleLevel = 0;   // GM_FULL

    StubMeView stub;
    const auto view = stub.view();

    pipeline::GmPreProcessorDetectionInput in{};
    in.inputY = img.data();
    in.inputWidth = w;
    in.inputHeight = h;
    in.inputStride = w;
    in.refY[0] = nullptr;   // no refs: the loop is empty, no detection
    in.refY[1] = nullptr;
    in.refIsSelf[0] = false;
    in.refIsSelf[1] = false;
    in.controls = controls;
    in.me = view;

    std::vector<int> corners(2 * 4096, 0);
    int numCorners = -1;
    const bool detected = pipeline::gmPreProcessorDetection(in, corners.data(), &numCorners);

    CHECK(numCorners > 0);   // the pinned fast9 corner
    CHECK(corners[0] == 11);  // x
    CHECK(corners[1] == 10);  // y
    CHECK(detected == false);  // no refs -> no detection
}

TEST_CASE("gmPreProcessorDetection (GM_DOWN/GM_DOWN16): parked - no corners, no detection") {
    // The quarter/sixteenth downsampled buffers are not threaded through the
    // port: the GM_DOWN and GM_DOWN16 arms are parked honestly. The function
    // returns without doing the detection work (no corners, no detection).
    const int w = 16, h = 16;
    const std::vector<std::uint8_t> img = pinImage(w, h);

    StubMeView stub;
    const auto view = stub.view();

    for (int level : {1 /* GM_DOWN */, 2 /* GM_DOWN16 */}) {
        pipeline::GmControls controls = mv8x8Controls();
        controls.downsampleLevel = level;

        pipeline::GmPreProcessorDetectionInput in{};
        in.inputY = img.data();
        in.inputWidth = w;
        in.inputHeight = h;
        in.inputStride = w;
        in.refY[0] = nullptr;
        in.refY[1] = nullptr;
        in.refIsSelf[0] = false;
        in.refIsSelf[1] = false;
        in.controls = controls;
        in.me = view;

        std::vector<int> corners(2 * 4096, 0);
        int numCorners = -1;
        const bool detected = pipeline::gmPreProcessorDetection(in, corners.data(), &numCorners);
        CHECK(numCorners == 0);     // parked: no corner detection
        CHECK(detected == false);   // parked: no detection
    }
}

TEST_CASE("gmPreProcessorDetection (GM_FULL): per-ref loop skips NULL and self refs") {
    // ref_idx 0 is NULL (skipped), ref_idx 1 is a valid shifted ref (runs):
    // the null ref must not be processed (no crash, no detection from it).
    const int w = 64, h = 64;
    const std::vector<std::uint8_t> img = hashImage(w, h);
    const std::vector<std::uint8_t> ref = shiftedImage(img, w, h, 1, 1);

    StubMeView stub;
    fillStub(stub, 1, 1);
    const auto view = stub.view();

    pipeline::GmControls controls = mv8x8Controls();

    pipeline::GmPreProcessorDetectionInput in{};
    in.inputY = img.data();
    in.inputWidth = w;
    in.inputHeight = h;
    in.inputStride = w;
    in.refY[0] = nullptr;                              // null: skipped
    in.refWidth[0] = 0; in.refHeight[0] = 0; in.refStride[0] = 0; in.refIsSelf[0] = false;
    in.refY[1] = ref.data();                            // valid: runs
    in.refWidth[1] = w; in.refHeight[1] = h; in.refStride[1] = w; in.refIsSelf[1] = false;
    in.controls = controls;
    in.me = view;

    std::vector<int> corners(2 * 4096, 0);
    int numCorners = -1;
    const bool detected = pipeline::gmPreProcessorDetection(in, corners.data(), &numCorners);

    CHECK(numCorners > 0);
    CHECK(detected == true);  // the valid ref detected GM
}

TEST_CASE("gmPreProcessorDetection (GM_FULL): skips a self ref (ref == current pcs)") {
    // ref_idx 0 is the current frame itself (ref_pcs_list[0] == pcs): skipped.
    // ref_idx 1 is a valid shifted ref (runs).
    const int w = 64, h = 64;
    const std::vector<std::uint8_t> img = hashImage(w, h);
    const std::vector<std::uint8_t> ref = shiftedImage(img, w, h, 1, 1);

    StubMeView stub;
    fillStub(stub, 1, 1);
    const auto view = stub.view();

    pipeline::GmControls controls = mv8x8Controls();

    pipeline::GmPreProcessorDetectionInput in{};
    in.inputY = img.data();
    in.inputWidth = w;
    in.inputHeight = h;
    in.inputStride = w;
    in.refY[0] = img.data();                             // self: skipped
    in.refWidth[0] = w; in.refHeight[0] = h; in.refStride[0] = w; in.refIsSelf[0] = true;
    in.refY[1] = ref.data();                             // valid: runs
    in.refWidth[1] = w; in.refHeight[1] = h; in.refStride[1] = w; in.refIsSelf[1] = false;
    in.controls = controls;
    in.me = view;

    std::vector<int> corners(2 * 4096, 0);
    int numCorners = -1;
    const bool detected = pipeline::gmPreProcessorDetection(in, corners.data(), &numCorners);

    CHECK(numCorners > 0);
    CHECK(detected == true);  // the valid ref detected GM
}

TEST_CASE("gmPreProcessorDetection (GM_FULL): MV_8x8 translation detected via the per-ref loop") {
    // The landed estimation path end to end: the per-ref loop drives
    // gmComputeCorrespondence (MV_8x8) + determineGmParams (ransac) over the
    // input/ref detection images and detects the (1, 1) translation.
    const int w = 64, h = 64;
    const std::vector<std::uint8_t> img = hashImage(w, h);
    const std::vector<std::uint8_t> ref = shiftedImage(img, w, h, 1, 1);

    StubMeView stub;
    fillStub(stub, 1, 1);
    const auto view = stub.view();

    pipeline::GmControls controls = mv8x8Controls();

    pipeline::GmPreProcessorDetectionInput in{};
    in.inputY = img.data();
    in.inputWidth = w;
    in.inputHeight = h;
    in.inputStride = w;
    in.refY[0] = ref.data();
    in.refWidth[0] = w; in.refHeight[0] = h; in.refStride[0] = w; in.refIsSelf[0] = false;
    in.refY[1] = nullptr;
    in.refWidth[1] = 0; in.refHeight[1] = 0; in.refStride[1] = 0; in.refIsSelf[1] = false;
    in.controls = controls;
    in.me = view;

    std::vector<int> corners(2 * 4096, 0);
    int numCorners = -1;
    const bool detected = pipeline::gmPreProcessorDetection(in, corners.data(), &numCorners);

    CHECK(numCorners > 0);
    CHECK(detected == true);
}
