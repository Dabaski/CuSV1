#include "corner_match.h"

namespace l10_filters {
namespace corner_match {

// compute_variance (corner_match.c:23-:40). :24-:25: BOTH match_sz_by2 and
// match_sz_sq are uint8 - the square truncates mod 256 for match_sz >= 16
// (the reference's own arithmetic; the port reproduces it 1:1). The
// explicit (std::uint8_t) casts are /WX-forced syntax, identical values.
int computeVariance(const std::uint8_t* im, int stride, int x, int y, std::uint8_t matchSz) {
    const std::uint8_t matchSzBy2 = (std::uint8_t)((matchSz - 1) / 2); // :24
    const std::uint8_t matchSzSq = (std::uint8_t)(matchSz * matchSz); // :25
    int sum = 0;                                                      // :26
    int sumsq = 0;                                                    // :27
    for (int i = 0; i < matchSz; ++i) {
        for (int j = 0; j < matchSz; ++j) {
            sum += im[(i + y - matchSzBy2) * stride + (j + x - matchSzBy2)]; // :32
            sumsq += im[(i + y - matchSzBy2) * stride + (j + x - matchSzBy2)] *
                     im[(i + y - matchSzBy2) * stride + (j + x - matchSzBy2)]; // :33-:34
        }
    }
    int var = sumsq * matchSzSq - sum * sum; // :37
    return var;                              // :39
}

// svt_av1_compute_cross_correlation_c (corner_match.c:46-:74). :48-:49:
// the same uint8 truncation as compute_variance.
double computeCrossCorrelation(const std::uint8_t* im1, int stride1, int x1, int y1, const std::uint8_t* im2,
                               int stride2, int x2, int y2, std::uint8_t matchSz) {
    const std::uint8_t matchSzBy2 = (std::uint8_t)((matchSz - 1) / 2); // :48
    const std::uint8_t matchSzSq = (std::uint8_t)(matchSz * matchSz); // :49
    int v1, v2;                                                       // :51
    int sum1 = 0;                                                     // :52
    int sum2 = 0;                                                     // :53
    int sumsq2 = 0;                                                   // :54
    int cross = 0;                                                    // :55
    for (int i = 0; i < matchSz; ++i) {
        for (int j = 0; j < matchSz; ++j) {
            v1 = im1[(i + y1 - matchSzBy2) * stride1 + (j + x1 - matchSzBy2)]; // :60
            v2 = im2[(i + y2 - matchSzBy2) * stride2 + (j + x2 - matchSzBy2)]; // :61
            sum1 += v1;                                                        // :62
            sum2 += v2;                                                        // :63
            sumsq2 += v2 * v2;                                                 // :64
            cross += v1 * v2;                                                  // :65
        }
    }
    int var2 = sumsq2 * matchSzSq - sum2 * sum2; // :68
    int cov = cross * matchSzSq - sum1 * sum2;   // :69
    if (cov < 0) {                               // :70
        return 0;                                // :71
    }
    return ((double)cov * cov) / ((double)var2); // :73
}

// is_eligible_point (corner_match.c:76-:81).
int isEligiblePoint(int pointx, int pointy, int width, int height, std::uint8_t matchSz) {
    const std::uint8_t matchSzBy2 = (std::uint8_t)((matchSz - 1) / 2); // :77
    return (pointx >= matchSzBy2 && pointy >= matchSzBy2 && pointx + matchSzBy2 < width &&
            pointy + matchSzBy2 < height); // :79-:80
}

// is_eligible_distance (corner_match.c:83-:87).
int isEligibleDistance(int point1x, int point1y, int point2x, int point2y, int threshSqr) {
    const int xdist = point1x - point2x;                       // :84
    const int ydist = point1y - point2y;                       // :85
    return (xdist * xdist + ydist * ydist) <= threshSqr;       // :86
}

// improve_correspondence (corner_match.c:89-:165). Two passes; the first
// moves (rx, ry) toward frm, the second moves (x, y) toward ref. The
// reference's svt_av1_compute_cross_correlation rtcd call routes to the C
// twin on this path; the port calls computeCrossCorrelation directly
// (function-identity deviation, arithmetic 1:1). A NaN matchNcc never
// passes the `> bestMatchNcc` gate (NaN comparisons are false), so an
// all-NaN or all-ineligible window leaves bestX/bestY at 0.
void improveCorrespondence(const std::uint8_t* frm, const std::uint8_t* ref, int width, int height, int frmStride,
                           int refStride, Correspondence* correspondences, int numCorrespondences,
                           std::uint8_t matchSz) {
    const int thresh = (width < height ? height : width) >> 4; // :93
    const int threshSqr = thresh * thresh;                     // :94
    for (int i = 0; i < numCorrespondences; ++i) {
        int bestX = 0, bestY = 0; // :96
        double bestMatchNcc = 0.0; // :97
        for (int y = -searchSzBy2; y <= searchSzBy2; ++y) { // :98
            for (int x = -searchSzBy2; x <= searchSzBy2; ++x) { // :99
                if (!isEligiblePoint(correspondences[i].rx + x, correspondences[i].ry + y, width, height,
                                     matchSz)) { // :101
                    continue;
                }
                if (!isEligibleDistance(correspondences[i].x, correspondences[i].y, correspondences[i].rx + x,
                                        correspondences[i].ry + y, threshSqr)) { // :104-:108
                    continue;
                }
                double matchNcc = computeCrossCorrelation(frm, frmStride, correspondences[i].x, correspondences[i].y,
                                                          ref, refStride, correspondences[i].rx + x,
                                                          correspondences[i].ry + y, matchSz); // :111-:119
                if (matchNcc > bestMatchNcc) { // :120
                    bestMatchNcc = matchNcc;
                    bestY = y;
                    bestX = x;
                }
            }
        }
        correspondences[i].rx += bestX; // :127
        correspondences[i].ry += bestY; // :128
    }
    for (int i = 0; i < numCorrespondences; ++i) {
        int bestX = 0, bestY = 0; // :131
        double bestMatchNcc = 0.0; // :132
        for (int y = -searchSzBy2; y <= searchSzBy2; ++y) { // :133
            for (int x = -searchSzBy2; x <= searchSzBy2; ++x) { // :134
                if (!isEligiblePoint(correspondences[i].x + x, correspondences[i].y + y, width, height,
                                     matchSz)) { // :136
                    continue;
                }
                if (!isEligibleDistance(correspondences[i].x + x, correspondences[i].y + y, correspondences[i].rx,
                                        correspondences[i].ry, threshSqr)) { // :139-:143
                    continue;
                }
                double matchNcc = computeCrossCorrelation(ref, refStride, correspondences[i].rx, correspondences[i].ry,
                                                          frm, frmStride, correspondences[i].x + x,
                                                          correspondences[i].y + y, matchSz); // :146-:154
                if (matchNcc > bestMatchNcc) { // :155
                    bestMatchNcc = matchNcc;
                    bestY = y;
                    bestX = x;
                }
            }
        }
        correspondences[i].x += bestX; // :162
        correspondences[i].y += bestY; // :163
    }
}

// svt_av1_determine_correspondence (corner_match.c:167-:230). The gate at
// :212 compares best_match_ncc against template_norm * 0.75 * 0.75; for
// match_sz < 16 the uint8 match_sz_sq is exact, Cauchy-Schwarz forces
// template_norm >= 0, so best_match_j == -1 (best_match_ncc still 0.0)
// never passes. The reference's rtcd compute_cross_correlation call routes
// to the C twin; the port calls computeCrossCorrelation directly (named
// deviation).
int determineCorrespondence(const std::uint8_t* frm, const int* frmCorners, int numFrmCorners,
                            const std::uint8_t* ref, const int* refCorners, int numRefCorners, int width, int height,
                            int frmStride, int refStride, Correspondence* correspondences, std::uint8_t matchSz) {
    int numCorrespondences = 0; // :171
    const int thresh = (width < height ? height : width) >> 4; // :172
    const int threshSqr = thresh * thresh;                     // :173
    for (int i = 0; i < numFrmCorners; ++i) {
        double bestMatchNcc = 0.0; // :175
        int bestMatchJ = -1;       // :177
        if (!isEligiblePoint(frmCorners[2 * i], frmCorners[2 * i + 1], width, height, matchSz)) { // :178
            continue;
        }
        for (int j = 0; j < numRefCorners; ++j) {
            if (!isEligiblePoint(refCorners[2 * j], refCorners[2 * j + 1], width, height, matchSz)) { // :183
                continue;
            }
            if (!isEligibleDistance(frmCorners[2 * i], frmCorners[2 * i + 1], refCorners[2 * j],
                                    refCorners[2 * j + 1], threshSqr)) { // :186-:190
                continue;
            }
            double matchNcc = computeCrossCorrelation(frm, frmStride, frmCorners[2 * i], frmCorners[2 * i + 1], ref,
                                                      refStride, refCorners[2 * j], refCorners[2 * j + 1],
                                                      matchSz); // :193-:201
            if (matchNcc > bestMatchNcc) { // :202
                bestMatchNcc = matchNcc;
                bestMatchJ = j;
            }
        }
        // :207-:209: the gate accounts for the normalization.
        int templateNorm = computeVariance(frm, frmStride, frmCorners[2 * i], frmCorners[2 * i + 1],
                                           matchSz); // :210
        if (bestMatchNcc > (templateNorm * thresholdNcc * thresholdNcc)) { // :212
            correspondences[numCorrespondences].x = frmCorners[2 * i];     // :213
            correspondences[numCorrespondences].y = frmCorners[2 * i + 1]; // :214
            correspondences[numCorrespondences].rx = refCorners[2 * bestMatchJ];     // :215
            correspondences[numCorrespondences].ry = refCorners[2 * bestMatchJ + 1]; // :216
            numCorrespondences++;                                                  // :224
        }
    }
    improveCorrespondence(frm, ref, width, height, frmStride, refStride, correspondences, numCorrespondences,
                          matchSz); // :227-:228
    return numCorrespondences;     // :229
}

} // namespace corner_match
} // namespace l10_filters