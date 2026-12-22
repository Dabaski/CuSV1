#include "restoration_emission.h"

namespace pipeline {

void writeLoopRestorationSbPlane(const l10_filters::restoration::RestorationInfo& rsi,
    const l10_filters::restoration::SaverCm& cm, entropy::EcFrameContext* frame_context,
    entropy::RestorationRunningRefs* refs, const entropy::RestorationUnitInfo* unit_info, int plane, int mi_row,
    int mi_col, int bsize, int sb_size, l10_filters::restoration::MiSizeFn mi_size, entropy::AomWriter* w) {
    std::int32_t rcol0 = 0, rcol1 = 0, rrow0 = 0, rrow1 = 0, tile_tl_idx = 0;
    // entropy_coding.c:5440-:5447: the corners gate. A 0 result (RESTORE_NONE
    // frame, bsize != sb_size, or past the last unit) emits nothing.
    if (!l10_filters::restoration::loopRestorationCornersInSb(&cm, &rsi, plane, mi_row, mi_col, sb_size, bsize,
            &rcol0, &rcol1, &rrow0, &rrow1, &tile_tl_idx, mi_size)) {
        return;
    }
    // entropy_coding.c:5449-:5461: rstride = the plane's horz_units_per_tile;
    // the frame restoration type is cast 1:1 (RestorationType and
    // HdRestorationType share NONE=0/WIENER=1/SGRPROJ=2/SWITCHABLE=3).
    const std::int32_t rstride = rsi.horzUnitsPerTile;
    const entropy::HdRestorationType frame_rtype = static_cast<entropy::HdRestorationType>(rsi.frameRestorationType);
    entropy::writeLoopRestorationSbUnits(frame_rtype, frame_context, refs, unit_info, rstride, tile_tl_idx, rcol0,
        rcol1, rrow0, rrow1, w, plane);
}

} // namespace pipeline
