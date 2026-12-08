#ifndef L10_FILTERS_CORNER_DETECT_H
#define L10_FILTERS_CORNER_DETECT_H

#include <cstdint>

// W23/A8 (coverage-only): 1:1 port of third_party/SVT-AV1/Source/Lib/Codec/corner_detect.c.
// The fast9 wall (svt_aom_fast9_detect_nonmax, third_party/SVT-AV1/
// third_party/fastfeat/fast.c:6, declared fast.h:12) and the free are
// threaded as callbacks (named deviation: the reference calls them
// directly and frees with free()).

namespace l10_filters {
namespace corner_detect {

// xy (third_party/SVT-AV1/third_party/fastfeat/fast.h:5).
struct Xy {
    int x, y;
};

// FAST_BARRIER (corner_detect.c:18).
constexpr int fastBarrier = 18;

// Fast9DetectFn wall: mirrors svt_aom_fast9_detect_nonmax (fast.h:12).
using Fast9DetectFn = Xy* (*)(const std::uint8_t* im, int xsize, int ysize, int stride, int barrier,
                              int* retNumCorners);
// FreeFn wall: the reference frees with free() (corner_detect.c:26/:29).
using FreeFn = void (*)(void*);

// svt_av1_fast_corner_detect (corner_detect.c:20-:31).
int fastCornerDetect(const std::uint8_t* buf, int width, int height, int stride, int* points, int maxPoints,
                     Fast9DetectFn detect, FreeFn freeFn);

} // namespace corner_detect
} // namespace l10_filters

#endif // L10_FILTERS_CORNER_DETECT_H