#include "corner_detect.h"

#include <cstring>

namespace l10_filters {
namespace corner_detect {

// svt_av1_fast_corner_detect (corner_detect.c:20-:31). The reference calls
// svt_aom_fast9_detect_nonmax and free() directly; the port threads both
// as callbacks (named deviation). The zero-count and null-result paths
// still run the free exactly once (:26/:29).
int fastCornerDetect(const std::uint8_t* buf, int width, int height, int stride, int* points, int maxPoints,
                     Fast9DetectFn detect, FreeFn freeFn) {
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