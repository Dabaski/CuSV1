// l11_resize - A11F: the resize.c superres decision surface.
// The 1:1 reference is third_party/SVT-AV1
// (commit fd116158a00986d923db8a1fdddd0dbd5fd0e240).

#include <superres.h>

namespace resize {

// 1:1 port of svt_aom_get_denom_idx (resize.c:1444-:1447).
std::uint8_t getDenomIdx(std::uint8_t scale_denom) {
    std::uint8_t denom_idx = (std::uint8_t)(scale_denom - kScaleNumerator);
    return denom_idx;
}

// 1:1 port of coded_to_superres_mi (resize.h:71-73).
std::int32_t codedToSuperresMi(std::int32_t mi_col, std::int32_t denom) {
    return (mi_col * denom + kScaleNumerator / 2) / kScaleNumerator;
}

} // namespace resize
