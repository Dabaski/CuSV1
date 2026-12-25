#include "corner_detect.h"

#include <cstring>
#include <cstdlib>

#include <fast9_detect.h>

namespace l10_filters {
namespace corner_detect {

// svt_av1_fast_corner_detect (corner_detect.c:20-:31). The reference calls
// svt_aom_fast9_detect_nonmax and free() directly; the port threads both
// as callbacks (named deviation). When the wall is unset (the default path)
// the real port (fast9_detect::svtAomFast9DetectNonmax) is used with
// std::free, matching the reference's direct call and free() (corner_detect.c:22/:26/:29).
// The zero-count and null-result paths still run the free exactly once (:26/:29).
int fastCornerDetect(const std::uint8_t* buf, int width, int height, int stride, int* points, int maxPoints,
                     Fast9DetectFn detect, FreeFn freeFn) {
    if (detect == nullptr) {
        detect = &l10_filters::fast9_detect::svtAomFast9DetectNonmax;
    }
    if (freeFn == nullptr) {
        freeFn = &std::free;
    }
    int numPoints;                                                                             // :21
    Xy* const frmCornersXy = detect(buf, width, height, stride, fastBarrier, &numPoints);    // :22
    numPoints = (numPoints <= maxPoints ? numPoints : maxPoints);                           // :23
    if (numPoints > 0 && frmCornersXy) {                                                    // :24
        std::memcpy(points, frmCornersXy, sizeof(*frmCornersXy) * numPoints);               // :25
        freeFn(frmCornersXy);                                                               // :26
        return numPoints;                                                                   // :27
    }
    freeFn(frmCornersXy);                                                                   // :29
    return 0;                                                                               // :30
}

} // namespace corner_detect
} // namespace l10_filters