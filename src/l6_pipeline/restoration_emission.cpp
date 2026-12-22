#include "restoration_wiring.h"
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

entropy::RestorationUnitInfo convertRestorationUnitInfo(const l10_filters::restoration::RestorationUnitInfo& src) {
    entropy::RestorationUnitInfo dst{};
    dst.restoration_type = static_cast<entropy::HdRestorationType>(src.restoration_type);
    for (int i = 0; i < 8; ++i) {
        dst.wiener_info.vfilter[i] = src.wiener_info.vfilter[i];
        dst.wiener_info.hfilter[i] = src.wiener_info.hfilter[i];
    }
    dst.sgrproj_info.ep = src.sgrproj_info.ep;
    dst.sgrproj_info.xqd[0] = src.sgrproj_info.xqd[0];
    dst.sgrproj_info.xqd[1] = src.sgrproj_info.xqd[1];
    return dst;
}

void buildKeyframeRestorationState(const l10_filters::restoration::RestorationInfo rsi[3],
    const l10_filters::restoration::RestorationUnitInfo srcUnitInfo[3], entropy::RestorationUnitInfo dstUnitInfo[3],
    const entropy::RestorationUnitInfo** unitInfoPtrs, const l10_filters::restoration::SaverCm* cm,
    entropy::RestorationRunningRefs* refs, l10_filters::restoration::MiSizeFn mi_size, KeyframeRestorationState* out) {
    for (int p = 0; p < 3; ++p) {
        if (rsi[p].frameRestorationType != l10_filters::restoration::RESTORE_NONE) {
            dstUnitInfo[p] = convertRestorationUnitInfo(srcUnitInfo[p]);
            unitInfoPtrs[p] = &dstUnitInfo[p];
        } else {
            unitInfoPtrs[p] = nullptr;
        }
    }
    out->cm = cm;
    out->rsi = rsi;
    out->unit_info = unitInfoPtrs;
    out->refs = refs;
    out->mi_size = mi_size;
}

// CDEF-4c-4c: the keyframe-walk entry point (entropy_coding.c:5440-:5463 loops
// planes 0..MAX_PLANES-1 inside svt_aom_write_modes_sb). Each plane delegates
// to writeLoopRestorationSbPlane, which no-ops on a RESTORE_NONE plane - so a
// monochrome or per-plane-NONE frame emits nothing for the skipped planes.
// rst == nullptr skips the whole SB.
void emitKeyframeRestorationSb(const KeyframeRestorationState* rst, entropy::EcFrameContext* fc, int mi_row, int mi_col,
                               int bsize, int sb_size, entropy::AomWriter* w) {
    if (rst == nullptr) return;
    for (int plane = 0; plane < entropy::HD_MAX_PLANES; ++plane) {
        writeLoopRestorationSbPlane(rst->rsi[plane], *rst->cm, fc, rst->refs, rst->unit_info[plane], plane, mi_row,
                                    mi_col, bsize, sb_size, rst->mi_size, w);
    }
}

} // namespace pipeline
