#ifndef L10_FILTERS_CORNER_MATCH_H
#define L10_FILTERS_CORNER_MATCH_H

#include <cstdint>

// W23/A8 (coverage-only): 1:1 port of third_party/SVT-AV1/Source/Lib/Codec/corner_match.c.
// Every body carries its reference line citations. The four functions that
// are static in the reference (compute_variance, is_eligible_point,
// is_eligible_distance, improve_correspondence) are exposed for direct
// range enumeration (the grain.h:90-:97 initScalingLuts precedent - named
// deviation). The svt_aom_compute_cross_byte_mask table
// (corner_match.h:26) is consumed only by the SIMD twins
// (corner_match_avx2.c:28, corner_match_sse4.c:45), not by the ported C
// span - not ported, manifest note. Named deviation: the reference image
// parameters are unsigned char*; the port takes const std::uint8_t* (the
// images are never written).

namespace l10_filters {
namespace corner_match {

// SEARCH_SZ / SEARCH_SZ_BY2 (corner_match.c:15-:16).
constexpr int searchSz = 9;
constexpr int searchSzBy2 = (searchSz - 1) / 2;

// THRESHOLD_NCC (corner_match.c:18).
constexpr double thresholdNcc = 0.75;

// Correspondence (global_motion.h:26-:29).
struct Correspondence {
    int x, y;
    int rx, ry;
};

// compute_variance (corner_match.c:23-:40).
int computeVariance(const std::uint8_t* im, int stride, int x, int y, std::uint8_t matchSz);

// svt_av1_compute_cross_correlation_c (corner_match.c:46-:74).
double computeCrossCorrelation(const std::uint8_t* im1, int stride1, int x1, int y1, const std::uint8_t* im2,
                               int stride2, int x2, int y2, std::uint8_t matchSz);

// is_eligible_point (corner_match.c:76-:81).
int isEligiblePoint(int pointx, int pointy, int width, int height, std::uint8_t matchSz);

// is_eligible_distance (corner_match.c:83-:87).
int isEligibleDistance(int point1x, int point1y, int point2x, int point2y, int threshSqr);

// improve_correspondence (corner_match.c:89-:165).
void improveCorrespondence(const std::uint8_t* frm, const std::uint8_t* ref, int width, int height, int frmStride,
                           int refStride, Correspondence* correspondences, int numCorrespondences,
                           std::uint8_t matchSz);

// svt_av1_determine_correspondence (corner_match.c:167-:230).
int determineCorrespondence(const std::uint8_t* frm, const int* frmCorners, int numFrmCorners,
                            const std::uint8_t* ref, const int* refCorners, int numRefCorners, int width, int height,
                            int frmStride, int refStride, Correspondence* correspondences, std::uint8_t matchSz);

} // namespace corner_match
} // namespace l10_filters

#endif // L10_FILTERS_CORNER_MATCH_H