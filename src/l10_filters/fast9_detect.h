#ifndef L10_FILTERS_FAST9_DETECT_H
#define L10_FILTERS_FAST9_DETECT_H

#include <cstdint>

#include <corner_detect.h>

// 1:1 port of the fastfeat fast9 detector span (the corner-detection stage
// that svt_av1_fast_corner_detect and the correspondence/gm_pre_processor
// callers depend on):
//   fast.c          svt_aom_fast9_detect_nonmax  :6-:21  (the entry)
//   nonmax.c        svt_aom_nonmax_suppression   :8-:119
//   fast_9.c        aom_fast9_corner_score (static) :8-:2937
//   fast_9.c        make_offsets (static)         :2939-:2957
//   fast_9.c        svt_aom_fast9_score            :2961-:2973
//   fast_9.c        svt_aom_fast9_detect           :2976-:5915
// Reference: third_party/SVT-AV1/third_party/fastfeat/{fast.c,nonmax.c,fast_9.c}
// (the vendored pin: commit fd116158a00986d923db8a1fdddd0dbd5fd0e240).
// The two reference statics (aom_fast9_corner_score, make_offsets) are
// exported for direct enumeration (the grain.h:90-:97 initScalingLuts
// precedent - named deviation). Named deviation: the reference allocates
// with malloc/free/realloc; the port keeps the same allocation calls with
// cycloped free() semantics, so the returned xy* buffer is caller-freed
// exactly as in the reference (corner_detect.c:26/:29). Named deviation:
// the reference image parameters are unsigned char*; the port takes
// const std::uint8_t* (the images are never written).

namespace l10_filters {
namespace fast9_detect {

// The xy struct lives in corner_detect.h (the shared xy type, fast.h:5).
using l10_filters::corner_detect::Xy;
// svt_aom_fast9_detect_nonmax (fast.c:6-:21) - the entry point. Returns the
// non-maximum-suppressed corners (caller-freed, malloc'ed in the reference);
// *retNumCorners is set to the returned count.
Xy* svtAomFast9DetectNonmax(const std::uint8_t* im, int xsize, int ysize, int stride, int b, int* retNumCorners);

// svt_aom_fast9_detect (fast_9.c:2976-:5915) - the corner-candidate scan.
// Returns the (un-scored, un-suppressed) candidate corner list (caller-freed);
// *retNumCorners is set to the candidate count.
Xy* svtAomFast9Detect(const std::uint8_t* im, int xsize, int ysize, int stride, int b, int* retNumCorners);

// svt_aom_fast9_score (fast_9.c:2961-:2973) - rates each candidate. Returns
// an int* (caller-freed), one entry per corner.
int* svtAomFast9Score(const std::uint8_t* i, int stride, Xy* corners, int numCorners, int b);

// aom_fast9_corner_score (fast_9.c:8-:2937) - the binary-search scoring loop.
// Static in the reference; exported for enumeration (named deviation).
int aomFast9CornerScore(const std::uint8_t* p, const int* pixel, int bstart);

// make_offsets (fast_9.c:2939-:2957) - the 4x4/2x2 patch-offset table.
// Static in the reference; exported for enumeration (named deviation).
void makeOffsets(int* pixel, int rowStride);

// svt_aom_nonmax_suppression (nonmax.c:8-:119) - de-duplicates the corners.
// Returns the suppressed corner list (caller-freed); *retNumNonmax is set to
// the suppressed count.
Xy* svtAomNonmaxSuppression(const Xy* corners, const int* scores, int numCorners, int* retNumNonmax);

} // namespace fast9_detect
} // namespace l10_filters

#endif // L10_FILTERS_FAST9_DETECT_H
