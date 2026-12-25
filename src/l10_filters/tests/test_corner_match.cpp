#include <doctest.h>

#include <corner_detect.h>
#include <corner_match.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

// W23/A8 (coverage-only): the corner_match.c + corner_detect.c surface.
// 1:1 port of third_party/SVT-AV1/Source/Lib/Codec/:
//   corner_match.c:
//     compute_variance :23-:40 (static in the reference),
//     svt_av1_compute_cross_correlation_c :46-:74,
//     is_eligible_point :76-:81 (static INLINE in the reference),
//     is_eligible_distance :83-:87 (static INLINE in the reference),
//     improve_correspondence :89-:165 (static in the reference),
//     svt_av1_determine_correspondence :167-:230;
//   corner_detect.c:
//     svt_av1_fast_corner_detect :20-:31.
// The four static reference functions are exposed for direct range
// enumeration (the grain.h:90-:97 initScalingLuts precedent - named
// deviation). The fast9 wall (svt_aom_fast9_detect_nonmax,
// third_party/SVT-AV1/third_party/fastfeat/fast.c:6, fast.h:5) and the
// free are threaded as callbacks. The svt_aom_compute_cross_byte_mask
// table (corner_match.h:26) is consumed only by the SIMD twins
// (corner_match_avx2.c:28, corner_match_sse4.c:45), not by the ported
// C span - not ported, manifest note.
// Named deviation: the reference image parameters are unsigned char*;
// the port takes const std::uint8_t* (the images are never written).

namespace cm = l10_filters::corner_match;
namespace cd = l10_filters::corner_detect;

// ---------------------------------------------------------------------------
// Test-side oracles: independent transcriptions of the reference bodies.
// ---------------------------------------------------------------------------

static int oracleComputeVariance(const std::uint8_t* im, int stride, int x, int y, std::uint8_t matchSz) {
    // :24-:25: BOTH match_sz_by2 and match_sz_sq are uint8 - the square
    // truncates mod 256 for match_sz >= 16 (the reference's own arithmetic;
    // the port reproduces it 1:1).
    const std::uint8_t matchSzBy2 = ((matchSz - 1) / 2);
    const std::uint8_t matchSzSq = (std::uint8_t)(matchSz * matchSz);
    int sum = 0;
    int sumsq = 0;
    for (int i = 0; i < matchSz; ++i) {
        for (int j = 0; j < matchSz; ++j) {
            int v = im[(i + y - matchSzBy2) * stride + (j + x - matchSzBy2)];
            sum += v;
            sumsq += v * v;
        }
    }
    return sumsq * matchSzSq - sum * sum;
}

static double oracleComputeCrossCorrelation(const std::uint8_t* im1, int stride1, int x1, int y1,
                                            const std::uint8_t* im2, int stride2, int x2, int y2,
                                            std::uint8_t matchSz) {
    const std::uint8_t matchSzBy2 = ((matchSz - 1) / 2);
    const std::uint8_t matchSzSq = (std::uint8_t)(matchSz * matchSz);
    int sum1 = 0;
    int sum2 = 0;
    int sumsq2 = 0;
    int cross = 0;
    for (int i = 0; i < matchSz; ++i) {
        for (int j = 0; j < matchSz; ++j) {
            int v1 = im1[(i + y1 - matchSzBy2) * stride1 + (j + x1 - matchSzBy2)];
            int v2 = im2[(i + y2 - matchSzBy2) * stride2 + (j + x2 - matchSzBy2)];
            sum1 += v1;
            sum2 += v2;
            sumsq2 += v2 * v2;
            cross += v1 * v2;
        }
    }
    int var2 = sumsq2 * matchSzSq - sum2 * sum2;
    int cov = cross * matchSzSq - sum1 * sum2;
    if (cov < 0) {
        return 0;
    }
    return ((double)cov * cov) / ((double)var2);
}

static int oracleIsEligiblePoint(int pointx, int pointy, int width, int height, std::uint8_t matchSz) {
    const std::uint8_t matchSzBy2 = ((matchSz - 1) / 2);
    return (pointx >= matchSzBy2 && pointy >= matchSzBy2 && pointx + matchSzBy2 < width &&
            pointy + matchSzBy2 < height);
}

static int oracleIsEligibleDistance(int point1x, int point1y, int point2x, int point2y, int threshSqr) {
    const int xdist = point1x - point2x;
    const int ydist = point1y - point2y;
    return (xdist * xdist + ydist * ydist) <= threshSqr;
}

static void oracleImproveCorrespondence(const std::uint8_t* frm, const std::uint8_t* ref, int width, int height,
                                        int frmStride, int refStride, cm::Correspondence* correspondences,
                                        int numCorrespondences, std::uint8_t matchSz) {
    const int thresh = (width < height ? height : width) >> 4;
    const int threshSqr = thresh * thresh;
    for (int i = 0; i < numCorrespondences; ++i) {
        int bestX = 0, bestY = 0;
        double bestMatchNcc = 0.0;
        for (int y = -4; y <= 4; ++y) { // SEARCH_SZ_BY2 (:16)
            for (int x = -4; x <= 4; ++x) {
                if (!oracleIsEligiblePoint(correspondences[i].rx + x, correspondences[i].ry + y, width, height,
                                           matchSz)) {
                    continue;
                }
                if (!oracleIsEligibleDistance(correspondences[i].x, correspondences[i].y,
                                              correspondences[i].rx + x, correspondences[i].ry + y, threshSqr)) {
                    continue;
                }
                double matchNcc = oracleComputeCrossCorrelation(frm, frmStride, correspondences[i].x,
                                                                correspondences[i].y, ref, refStride,
                                                                correspondences[i].rx + x, correspondences[i].ry + y,
                                                                matchSz);
                if (matchNcc > bestMatchNcc) {
                    bestMatchNcc = matchNcc;
                    bestY = y;
                    bestX = x;
                }
            }
        }
        correspondences[i].rx += bestX;
        correspondences[i].ry += bestY;
    }
    for (int i = 0; i < numCorrespondences; ++i) {
        int bestX = 0, bestY = 0;
        double bestMatchNcc = 0.0;
        for (int y = -4; y <= 4; ++y) {
            for (int x = -4; x <= 4; ++x) {
                if (!oracleIsEligiblePoint(correspondences[i].x + x, correspondences[i].y + y, width, height,
                                           matchSz)) {
                    continue;
                }
                if (!oracleIsEligibleDistance(correspondences[i].x + x, correspondences[i].y + y,
                                              correspondences[i].rx, correspondences[i].ry, threshSqr)) {
                    continue;
                }
                double matchNcc = oracleComputeCrossCorrelation(ref, refStride, correspondences[i].rx,
                                                                correspondences[i].ry, frm, frmStride,
                                                                correspondences[i].x + x, correspondences[i].y + y,
                                                                matchSz);
                if (matchNcc > bestMatchNcc) {
                    bestMatchNcc = matchNcc;
                    bestY = y;
                    bestX = x;
                }
            }
        }
        correspondences[i].x += bestX;
        correspondences[i].y += bestY;
    }
}

static int oracleDetermineCorrespondence(const std::uint8_t* frm, const int* frmCorners, int numFrmCorners,
                                         const std::uint8_t* ref, const int* refCorners, int numRefCorners, int width,
                                         int height, int frmStride, int refStride,
                                         cm::Correspondence* correspondences, std::uint8_t matchSz) {
    int numCorrespondences = 0;
    const int thresh = (width < height ? height : width) >> 4;
    const int threshSqr = thresh * thresh;
    for (int i = 0; i < numFrmCorners; ++i) {
        double bestMatchNcc = 0.0;
        int bestMatchJ = -1;
        if (!oracleIsEligiblePoint(frmCorners[2 * i], frmCorners[2 * i + 1], width, height, matchSz)) {
            continue;
        }
        for (int j = 0; j < numRefCorners; ++j) {
            if (!oracleIsEligiblePoint(refCorners[2 * j], refCorners[2 * j + 1], width, height, matchSz)) {
                continue;
            }
            if (!oracleIsEligibleDistance(frmCorners[2 * i], frmCorners[2 * i + 1], refCorners[2 * j],
                                          refCorners[2 * j + 1], threshSqr)) {
                continue;
            }
            double matchNcc = oracleComputeCrossCorrelation(frm, frmStride, frmCorners[2 * i], frmCorners[2 * i + 1],
                                                            ref, refStride, refCorners[2 * j], refCorners[2 * j + 1],
                                                            matchSz);
            if (matchNcc > bestMatchNcc) {
                bestMatchNcc = matchNcc;
                bestMatchJ = j;
            }
        }
        int templateNorm =
            oracleComputeVariance(frm, frmStride, frmCorners[2 * i], frmCorners[2 * i + 1], matchSz);
        if (bestMatchNcc > (templateNorm * 0.75 * 0.75)) { // THRESHOLD_NCC (:18)
            correspondences[numCorrespondences].x = frmCorners[2 * i];
            correspondences[numCorrespondences].y = frmCorners[2 * i + 1];
            correspondences[numCorrespondences].rx = refCorners[2 * bestMatchJ];
            correspondences[numCorrespondences].ry = refCorners[2 * bestMatchJ + 1];
            numCorrespondences++;
        }
    }
    oracleImproveCorrespondence(frm, ref, width, height, frmStride, refStride, correspondences, numCorrespondences,
                                matchSz);
    return numCorrespondences;
}

// IEEE comparison: the reference's :73 division yields 0.0/0.0 = NaN for a
// constant im2 window (cov is then exactly 0); the port reproduces the same
// expression, so NaN == NaN must hold for the enumeration to be meaningful.
static bool sameDouble(double a, double b) {
    return a == b || (std::isnan(a) && std::isnan(b));
}

// Deterministic image fills (no rand()).
static std::uint8_t fillByte(int i) { return (std::uint8_t)((i * 137 + 41) & 0xFF); }

// ---------------------------------------------------------------------------
// compute_variance (corner_match.c:23-:40)
// ---------------------------------------------------------------------------

TEST_CASE("computeVariance: match_sz parity + uint8 square truncation") {
    // match_sz 16 truncates match_sz_sq to 0 (:25, uint8); 17 -> 33. The
    // enumeration covers both parities and the truncating sizes.
    const int width = 64;
    const int height = 64;
    const int stride = width + 8;
    std::vector<std::uint8_t> im((std::size_t)height * stride);
    for (std::size_t i = 0; i < im.size(); ++i) im[i] = fillByte((int)i);
    // Flat window case: a constant region gives sumsq*msq - sum*sum == 0
    // before truncation, and the truncated product keeps it 0.
    for (int y = 20; y < 24; ++y) {
        for (int x = 20; x < 24; ++x) {
            im[(std::size_t)y * stride + x] = 128;
        }
    }
    const std::uint8_t matchSzs[] = {1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17};
    for (std::uint8_t matchSz : matchSzs) {
        const int by2 = (matchSz - 1) / 2;
        for (int y = by2 + 1; y + by2 < height - 1; y += 5) {
            for (int x = by2 + 1; x + by2 < width - 1; x += 7) {
                CHECK(cm::computeVariance(im.data(), stride, x, y, matchSz) ==
                      oracleComputeVariance(im.data(), stride, x, y, matchSz));
            }
        }
    }
}

TEST_CASE("computeVariance: extremes 0/255 and the flat window") {
    const int width = 32;
    const int height = 32;
    const int stride = width;
    std::vector<std::uint8_t> im((std::size_t)height * stride);
    // Checkerboard of 0/255.
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            im[(std::size_t)y * stride + x] = ((x / 4) + (y / 4)) % 2 ? 255 : 0;
        }
    }
    const std::uint8_t matchSzs[] = {3, 5, 8, 16};
    for (std::uint8_t matchSz : matchSzs) {
        const int by2 = (matchSz - 1) / 2;
        // The computeVariance window reads [x-by2, x+by2] and the same in y.
        // matchSz 16 has by2 = 7, so starting at 6 read one row/column before
        // the 32x32 allocation (ASan heap-buffer-overflow, 2026-12-25). Start
        // at by2+1 and stop before the right/bottom edge, as the other
        // computeVariance range cases already do.
        for (int y = by2 + 1; y + by2 < height - 1; y += 4) {
            for (int x = by2 + 1; x + by2 < width - 1; x += 4) {
                CHECK(cm::computeVariance(im.data(), stride, x, y, matchSz) ==
                      oracleComputeVariance(im.data(), stride, x, y, matchSz));
            }
        }
    }
    // Flat window: variance 0 for the untruncated sizes.
    std::vector<std::uint8_t> flat((std::size_t)height * stride, 77);
    CHECK(cm::computeVariance(flat.data(), stride, 16, 16, 5) == 0);
}

// ---------------------------------------------------------------------------
// svt_av1_compute_cross_correlation_c (corner_match.c:46-:74)
// ---------------------------------------------------------------------------

TEST_CASE("computeCrossCorrelation: identical/shifted/anti images") {
    const int width = 48;
    const int height = 48;
    const int stride = width + 4;
    std::vector<std::uint8_t> im1((std::size_t)height * stride);
    for (std::size_t i = 0; i < im1.size(); ++i) im1[i] = fillByte((int)i);
    // im2 = im1 shifted by (3, 2): matching windows give cov > 0.
    std::vector<std::uint8_t> im2((std::size_t)height * stride, 0);
    for (int y = 0; y < height - 2; ++y) {
        for (int x = 0; x < width - 3; ++x) {
            im2[(std::size_t)(y + 2) * stride + (x + 3)] = im1[(std::size_t)y * stride + x];
        }
    }
    // im3 = inverted im1: cov < 0 -> the :70-:72 zero return.
    std::vector<std::uint8_t> im3((std::size_t)height * stride);
    for (std::size_t i = 0; i < im3.size(); ++i) im3[i] = (std::uint8_t)(255 - im1[i]);
    const std::uint8_t matchSzs[] = {1, 3, 5, 9, 16};
    for (std::uint8_t matchSz : matchSzs) {
        for (int y = 8; y < 40; y += 8) {
            for (int x = 8; x < 40; x += 8) {
                double a = cm::computeCrossCorrelation(im1.data(), stride, x, y, im1.data(), stride, x, y, matchSz);
                double b = oracleComputeCrossCorrelation(im1.data(), stride, x, y, im1.data(), stride, x, y, matchSz);
                REQUIRE(sameDouble(a, b));
                CHECK(sameDouble(cm::computeCrossCorrelation(im1.data(), stride, x, y, im2.data(), stride, x + 3, y + 2, matchSz),
                                 oracleComputeCrossCorrelation(im1.data(), stride, x, y, im2.data(), stride, x + 3, y + 2, matchSz)));
                CHECK(sameDouble(cm::computeCrossCorrelation(im1.data(), stride, x, y, im3.data(), stride, x, y, matchSz),
                                 oracleComputeCrossCorrelation(im1.data(), stride, x, y, im3.data(), stride, x, y, matchSz)));
            }
        }
    }
}

TEST_CASE("computeCrossCorrelation: constant im2 window yields the NaN path") {
    // :68-:73: var2 == 0 forces cov == 0, so the return is 0.0/0.0 = NaN.
    // The port reproduces the same expression; both sides must be NaN.
    const int width = 32;
    const int height = 32;
    const int stride = width;
    std::vector<std::uint8_t> im1((std::size_t)height * stride);
    std::vector<std::uint8_t> im2((std::size_t)height * stride, 99);
    for (std::size_t i = 0; i < im1.size(); ++i) im1[i] = fillByte((int)i);
    const std::uint8_t matchSzs[] = {3, 5, 9};
    for (std::uint8_t matchSz : matchSzs) {
        double a = cm::computeCrossCorrelation(im1.data(), stride, 16, 16, im2.data(), stride, 16, 16, matchSz);
        double b = oracleComputeCrossCorrelation(im1.data(), stride, 16, 16, im2.data(), stride, 16, 16, matchSz);
        REQUIRE(std::isnan(a));
        CHECK(sameDouble(a, b));
    }
}

// ---------------------------------------------------------------------------
// is_eligible_point / is_eligible_distance (corner_match.c:76-:87)
// ---------------------------------------------------------------------------

TEST_CASE("isEligiblePoint: boundary matrix") {
    // The four comparison boundaries, exact and +-1.
    const std::uint8_t matchSzs[] = {1, 2, 3, 5, 9};
    for (std::uint8_t matchSz : matchSzs) {
        const int by2 = (matchSz - 1) / 2;
        const int width = 20;
        const int height = 20;
        for (int px = by2 - 1; px <= by2 + 1; ++px) {
            for (int py = by2 - 1; py <= by2 + 1; ++py) {
                CHECK(cm::isEligiblePoint(px, py, width, height, matchSz) ==
                      oracleIsEligiblePoint(px, py, width, height, matchSz));
            }
        }
        // Right/bottom edges: point + by2 vs width/height.
        for (int px = width - by2 - 1; px <= width - by2 + 1; ++px) {
            CHECK(cm::isEligiblePoint(px, by2 + 1, width, height, matchSz) ==
                  oracleIsEligiblePoint(px, by2 + 1, width, height, matchSz));
            CHECK(cm::isEligiblePoint(by2 + 1, px, width, height, matchSz) ==
                  oracleIsEligiblePoint(by2 + 1, px, width, height, matchSz));
        }
        // Negative coordinates.
        for (int px = -2; px <= 2; ++px) {
            for (int py = -2; py <= 2; ++py) {
                CHECK(cm::isEligiblePoint(px, py, width, height, matchSz) ==
                      oracleIsEligiblePoint(px, py, width, height, matchSz));
            }
        }
    }
}

TEST_CASE("isEligibleDistance: squared-distance boundary") {
    // dist^2 == threshSqr exactly is eligible (:86, <=).
    for (int threshSqr : {0, 1, 4, 8, 9, 16, 17}) {
        for (int d1 = -3; d1 <= 3; ++d1) {
            for (int d2 = -3; d2 <= 3; ++d2) {
                CHECK(cm::isEligibleDistance(0, 0, d1, d2, threshSqr) ==
                      oracleIsEligibleDistance(0, 0, d1, d2, threshSqr));
            }
        }
    }
}

// ---------------------------------------------------------------------------
// improve_correspondence (corner_match.c:89-:165)
// ---------------------------------------------------------------------------

TEST_CASE("improveCorrespondence: shifted-pair recovery + no-move cases") {
    // 64x64: thresh = 4, threshSqr = 16 - the search window +-4 with the
    // distance gate admits offsets up to dist^2 <= 16.
    const int width = 64;
    const int height = 64;
    const int stride = width;
    std::vector<std::uint8_t> frm((std::size_t)height * stride);
    for (std::size_t i = 0; i < frm.size(); ++i) frm[i] = fillByte((int)i);
    // ref = frm shifted by (2, -1): the improve pass should walk (rx,ry)
    // toward the matching position.
    std::vector<std::uint8_t> ref((std::size_t)height * stride, 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int sy = y + 1;
            int sx = x - 2;
            if (sy >= 0 && sy < height && sx >= 0 && sx < width) {
                ref[(std::size_t)y * stride + x] = frm[(std::size_t)sy * stride + sx];
            }
        }
    }
    cm::Correspondence got[3];
    cm::Correspondence want[3];
    // Case A: ref point at the true match (no move expected in loop 1,
    // loop 2 may still adjust the frm point).
    // Case B: ref point offset by (1, 1) from the match.
    // Case C: frm point near the left edge (eligibility gates fire).
    got[0] = {20, 30, 22, 31};
    got[1] = {20, 30, 21, 31};
    got[2] = {2, 30, 4, 30};
    want[0] = got[0];
    want[1] = got[1];
    want[2] = got[2];
    oracleImproveCorrespondence(frm.data(), ref.data(), width, height, stride, stride, want, 3, 5);
    cm::improveCorrespondence(frm.data(), ref.data(), width, height, stride, stride, got, 3, 5);
    for (int i = 0; i < 3; ++i) {
        CHECK(got[i].x == want[i].x);
        CHECK(got[i].y == want[i].y);
        CHECK(got[i].rx == want[i].rx);
        CHECK(got[i].ry == want[i].ry);
    }
}

TEST_CASE("improveCorrespondence: flat images move nothing") {
    // All windows constant -> every ncc is 0 or NaN; best stays 0,0.
    const int width = 32;
    const int height = 32;
    const int stride = width;
    std::vector<std::uint8_t> flat((std::size_t)height * stride, 55);
    cm::Correspondence c = {16, 16, 18, 17};
    cm::Correspondence w = c;
    oracleImproveCorrespondence(flat.data(), flat.data(), width, height, stride, stride, &w, 1, 3);
    cm::improveCorrespondence(flat.data(), flat.data(), width, height, stride, stride, &c, 1, 3);
    CHECK(c.x == w.x);
    CHECK(c.y == w.y);
    CHECK(c.rx == w.rx);
    CHECK(c.ry == w.ry);
}

// ---------------------------------------------------------------------------
// svt_av1_determine_correspondence (corner_match.c:167-:230)
// ---------------------------------------------------------------------------

TEST_CASE("determineCorrespondence: empty and all-ineligible inputs") {
    const int width = 32;
    const int height = 32;
    const int stride = width;
    std::vector<std::uint8_t> frm((std::size_t)height * stride);
    for (std::size_t i = 0; i < frm.size(); ++i) frm[i] = fillByte((int)i);
    std::vector<std::uint8_t> ref = frm;
    cm::Correspondence out[8];
    // No corners at all.
    CHECK(cm::determineCorrespondence(frm.data(), nullptr, 0, ref.data(), nullptr, 0, width, height, stride, stride,
                                      out, 3) == 0);
    // Corners too close to the edge (match_sz 5 -> by2 = 2): ineligible.
    const int bad[4] = {0, 0, 1, 1};
    CHECK(cm::determineCorrespondence(frm.data(), bad, 2, ref.data(), bad, 2, width, height, stride, stride, out, 5) ==
          0);
}

TEST_CASE("determineCorrespondence: best-j selection + threshold gate") {
    // 64x64: thresh 4. frm corner at (30, 30); two ref corners: one at the
    // exact image match (32, 29) [distance^2 = 5 <= 16], one far away
    // (10, 10) [distance^2 = 800 > 16, gated out]. The exact match wins.
    const int width = 64;
    const int height = 64;
    const int stride = width;
    std::vector<std::uint8_t> frm((std::size_t)height * stride);
    for (std::size_t i = 0; i < frm.size(); ++i) frm[i] = fillByte((int)i);
    std::vector<std::uint8_t> ref((std::size_t)height * stride, 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int sy = y + 1;
            int sx = x - 2;
            if (sy >= 0 && sy < height && sx >= 0 && sx < width) {
                ref[(std::size_t)y * stride + x] = frm[(std::size_t)sy * stride + sx];
            }
        }
    }
    const int frmCorners[2] = {30, 30};
    const int refCorners[4] = {32, 29, 10, 10};
    cm::Correspondence got[4];
    cm::Correspondence want[4];
    int g = cm::determineCorrespondence(frm.data(), frmCorners, 1, ref.data(), refCorners, 2, width, height, stride,
                                        stride, got, 5);
    int w = oracleDetermineCorrespondence(frm.data(), frmCorners, 1, ref.data(), refCorners, 2, width, height, stride,
                                          stride, want, 5);
    REQUIRE(g == w);
    for (int i = 0; i < g; ++i) {
        CHECK(got[i].x == want[i].x);
        CHECK(got[i].y == want[i].y);
        CHECK(got[i].rx == want[i].rx);
        CHECK(got[i].ry == want[i].ry);
    }
    // Flat frm window: template_norm 0 -> the :212 gate never fires.
    std::vector<std::uint8_t> flat((std::size_t)height * stride, 42);
    const int flatCorners[2] = {30, 30};
    cm::Correspondence fout[4];
    CHECK(cm::determineCorrespondence(flat.data(), flatCorners, 1, ref.data(), refCorners, 2, width, height, stride,
                                      stride, fout, 5) == 0);
}

TEST_CASE("determineCorrespondence: multiple corners, order preserved") {
    const int width = 64;
    const int height = 64;
    const int stride = width;
    std::vector<std::uint8_t> frm((std::size_t)height * stride);
    for (std::size_t i = 0; i < frm.size(); ++i) frm[i] = fillByte((int)i * 3);
    std::vector<std::uint8_t> ref((std::size_t)height * stride, 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int sy = y + 1;
            int sx = x - 2;
            if (sy >= 0 && sy < height && sx >= 0 && sx < width) {
                ref[(std::size_t)y * stride + x] = frm[(std::size_t)sy * stride + sx];
            }
        }
    }
    const int frmCorners[6] = {10, 10, 30, 30, 50, 50};
    const int refCorners[6] = {12, 9, 32, 29, 52, 49};
    cm::Correspondence got[8];
    cm::Correspondence want[8];
    int g = cm::determineCorrespondence(frm.data(), frmCorners, 3, ref.data(), refCorners, 3, width, height, stride,
                                        stride, got, 5);
    int w = oracleDetermineCorrespondence(frm.data(), frmCorners, 3, ref.data(), refCorners, 3, width, height, stride,
                                          stride, want, 5);
    REQUIRE(g == w);
    for (int i = 0; i < g; ++i) {
        CHECK(got[i].x == want[i].x);
        CHECK(got[i].y == want[i].y);
        CHECK(got[i].rx == want[i].rx);
        CHECK(got[i].ry == want[i].ry);
    }
}

// ---------------------------------------------------------------------------
// svt_av1_fast_corner_detect (corner_detect.c:20-:31)
// ---------------------------------------------------------------------------

namespace {

// Test-side fast9 wall stand-in. The allocation shape mirrors the
// reference: the wall mallocs the corner array, the wrapper frees it
// (corner_detect.c:22/:27/:30). The shim mallocs so the port's free path
// is exercised for real.
struct Fast9Ctx {
    std::vector<cd::Xy> corners;
    int freeCount = 0;
    int lastBarrier = -1;
    int forcedNum = -1; // >= 0 overrides the returned count
    bool returnNull = false;
    void reset() {
        corners.clear();
        freeCount = 0;
        lastBarrier = -1;
        forcedNum = -1;
        returnNull = false;
    }
};

Fast9Ctx gFast9Ctx;

cd::Xy* fast9Shim(const std::uint8_t*, int, int, int, int barrier, int* retNumCorners) {
    gFast9Ctx.lastBarrier = barrier;
    if (gFast9Ctx.returnNull) {
        *retNumCorners = 0;
        return nullptr;
    }
    int n = gFast9Ctx.forcedNum >= 0 ? gFast9Ctx.forcedNum : (int)gFast9Ctx.corners.size();
    *retNumCorners = n;
    if (n == 0) {
        // Non-null even at zero count: the reference still frees it (:30).
        return (cd::Xy*)std::malloc(1);
    }
    cd::Xy* p = (cd::Xy*)std::malloc(sizeof(cd::Xy) * (std::size_t)n);
    for (int i = 0; i < n; ++i) {
        p[i] = gFast9Ctx.corners[(std::size_t)i];
    }
    return p;
}

void freeShim(void* p) {
    gFast9Ctx.freeCount++;
    std::free(p);
}

} // namespace

TEST_CASE("fastCornerDetect: FAST_BARRIER 18 + copy path") {
    // :18: #define FAST_BARRIER 18 - the wrapper passes it through.
    gFast9Ctx.reset();
    CHECK(cd::fastBarrier == 18);
    gFast9Ctx.corners = {{10, 20}, {30, 40}, {50, 60}};
    std::vector<std::uint8_t> buf(64 * 64, 0);
    int points[8];
    std::memset(points, 0, sizeof(points));
    int n = cd::fastCornerDetect(buf.data(), 64, 64, 64, points, 5, fast9Shim, freeShim);
    CHECK(n == 3);
    CHECK(gFast9Ctx.lastBarrier == 18);
    CHECK(gFast9Ctx.freeCount == 1);
    // The xy pairs land in the int buffer as {x, y} per corner (:26 memcpy).
    const int expect[6] = {10, 20, 30, 40, 50, 60};
    for (int i = 0; i < 6; ++i) {
        CHECK(points[i] == expect[i]);
    }
}

TEST_CASE("fastCornerDetect: count clamped to max_points") {
    // :23: num_points = (num_points <= max_points ? num_points : max_points)
    gFast9Ctx.reset();
    gFast9Ctx.forcedNum = 7;
    gFast9Ctx.corners.resize(7, cd::Xy{1, 2});
    std::vector<std::uint8_t> buf(32 * 32, 0);
    int points[6]; // 3 corners x 2 ints (the reference memcpy is sizeof(xy)*num_points)
    int n = cd::fastCornerDetect(buf.data(), 32, 32, 32, points, 3, fast9Shim, freeShim);
    CHECK(n == 3);
    CHECK(gFast9Ctx.freeCount == 1);
    // All 7 corners are {1, 2}; the clamp keeps the first 3 pairs.
    for (int i = 0; i < 3; ++i) {
        CHECK(points[2 * i] == 1);
        CHECK(points[2 * i + 1] == 2);
    }
}

TEST_CASE("fastCornerDetect: zero count still frees") {
    // :24-:31: num_points 0 -> the copy branch is skipped but free runs.
    gFast9Ctx.reset();
    gFast9Ctx.forcedNum = 0;
    std::vector<std::uint8_t> buf(32 * 32, 0);
    int points[4];
    std::memset(points, 0x5A, sizeof(points));
    int n = cd::fastCornerDetect(buf.data(), 32, 32, 32, points, 4, fast9Shim, freeShim);
    CHECK(n == 0);
    CHECK(gFast9Ctx.freeCount == 1);
    for (int i = 0; i < 4; ++i) {
        CHECK(points[i] == 0x5A5A5A5A); // untouched
    }
}

TEST_CASE("fastCornerDetect: null wall result returns 0") {
    // :24: frm_corners_xy null -> the guard fails, free(NULL) runs, 0.
    gFast9Ctx.reset();
    gFast9Ctx.returnNull = true;
    std::vector<std::uint8_t> buf(32 * 32, 0);
    int points[4];
    int n = cd::fastCornerDetect(buf.data(), 32, 32, 32, points, 4, fast9Shim, freeShim);
    CHECK(n == 0);
    CHECK(gFast9Ctx.freeCount == 1);
}

TEST_CASE("fastCornerDetect: max_points 0 clamps to the zero path") {
    gFast9Ctx.reset();
    gFast9Ctx.corners = {{5, 6}};
    std::vector<std::uint8_t> buf(32 * 32, 0);
    int points[2];
    int n = cd::fastCornerDetect(buf.data(), 32, 32, 32, points, 0, fast9Shim, freeShim);
    CHECK(n == 0);
    CHECK(gFast9Ctx.freeCount == 1);
}
