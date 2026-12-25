#include <doctest.h>

#include <fast9_detect.h>

#include <cstdlib>
#include <cstdint>
#include <vector>

// RED/GREEN pin for the fast9 detector span (src/l10_filters/fast9_detect.cpp,
// the 1:1 port of the vendored fastfeat span).
//
// The reference behavior (fast.c / fast_9.c / nonmax.c) is pinned against a
// genuine compiled run of the vendored reference (compiled with cl.exe from
// third_party/SVT-AV1/third_party/fastfeat/{fast.c,fast_9.c,nonmax.c}):
//   a 16x16 gradient+noise image -> exactly one corner at (11, 10).
// The image construction replicates the reference harness byte-for-byte;
// the pinned (x, y) and count come from that compiled run, not from the
// port's self-report.
//
// Named deviation: the reference's returned buffer is caller-owned malloc;
// the test frees it exactly as the reference caller would (fast.c:20).

namespace fz = l10_filters::fast9_detect;

// Deterministic noise (the pin construction's exact formula; integer-only,
// unsigned well-defined). Mirrors the reference harness.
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
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            img[(std::size_t)y * w + x] = pinPixel(x, y);
        }
    }
    return img;
}

TEST_CASE("fast9_detect_nonmax: gradient+noise 16x16 -> exactly one corner at (11, 10)") {
    const int w = 16, h = 16;
    const std::vector<std::uint8_t> img = pinImage(w, h);

    int numCorners = 0;
    l10_filters::corner_detect::Xy* corners = fz::svtAomFast9DetectNonmax(img.data(), w, h, w, 18, &numCorners);
    REQUIRE(numCorners == 1);
    REQUIRE(corners != nullptr);
    REQUIRE(corners[0].x == 11);
    REQUIRE(corners[0].y == 10);
    std::free(corners);
}

TEST_CASE("fast9_detect/score: gradient+noise 16x16 -> one candidate at (11, 10) with score 199") {
    const int w = 16, h = 16;
    const std::vector<std::uint8_t> img = pinImage(w, h);

    int numCandidates = 0;
    l10_filters::corner_detect::Xy* cand = fz::svtAomFast9Detect(img.data(), w, h, w, 18, &numCandidates);
    REQUIRE(numCandidates == 1);
    REQUIRE(cand != nullptr);
    REQUIRE(cand[0].x == 11);
    REQUIRE(cand[0].y == 10);

    int* scores = fz::svtAomFast9Score(img.data(), w, cand, numCandidates, 18);
    REQUIRE(scores != nullptr);
    REQUIRE(scores[0] == 199);

    std::free(scores);
    std::free(cand);
}

TEST_CASE("fastCornerDetect: wall unset -> default real port returns the pinned corner") {
    const int w = 16, h = 16;
    const std::vector<std::uint8_t> img = pinImage(w, h);

    // fastCornerDetect with the wall unset (the default path) - the
    // real port is used, and std::free is used for the returned buffer.
    int points[8];
    const int n = l10_filters::corner_detect::fastCornerDetect(img.data(), w, h, w, points, 8);

    REQUIRE(n == 1);
    // The callback-free path still calls fastCornerDetect's copy path; the
    // Xy struct is copied by value into points[], keeping the (x,y) order.
    REQUIRE(points[0] == 11);  // x
    REQUIRE(points[1] == 10);  // y
}

TEST_CASE("fastCornerDetect: FAST_BARRIER default matches the reference 18") {
    // The wall path is kept as opt-in; the default path uses the real port
    // (already covered above). This test pins the fastBarrier constant.
    REQUIRE(l10_filters::corner_detect::fastBarrier == 18);
}
