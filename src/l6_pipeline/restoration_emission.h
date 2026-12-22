#pragma once

// CDEF-4c-4b: the l6 restoration-emission composer header.
//
// Mirrors the restoration block of svt_aom_write_modes_sb
// (entropy_coding.c:5440-:5463): for one plane + one top-level superblock it
// computes the overlapping restoration units and dispatches the l7 per-unit
// coefficient writers.
//
// The include order below is load-bearing (cross-layer constant collisions,
// the inter_rate_bridge.cpp precedent):
//  - restoration.h MUST precede header_symbols.h: entropy.h (pulled by
//    header_symbols.h) #defines RESTORE_SWITCHABLE_TYPES, which would corrupt
//    restoration.h's RestorationType enumerator of the same name.
//  - This TU must NOT pull pipeline.h / rate_est.h: rate_est.h #defines
//    SWITCHABLE_FILTERS / UNIDIR_COMP_REFS / MOTION_MODES, which collide with
//    inter_symbols.h's enumerators.
#include <restoration.h>
#include <header_symbols.h>

namespace pipeline {

// CDEF-4c-4b: mirrors the restoration block of svt_aom_write_modes_sb
// (entropy_coding.c:5440-:5463) for ONE plane. Computes the overlapping
// restoration units via l10 loopRestorationCornersInSb, reads rstride from
// rst_info.horzUnitsPerTile, casts the frame restoration type, and delegates
// the per-unit iteration + dispatch to l7 writeLoopRestorationSbUnits (4c-4a).
// Emits nothing when the corners are empty (RESTORE_NONE frame, bsize !=
// sb_size, or past the last unit).
void writeLoopRestorationSbPlane(const l10_filters::restoration::RestorationInfo& rsi,
    const l10_filters::restoration::SaverCm& cm, entropy::EcFrameContext* frame_context,
    entropy::RestorationRunningRefs* refs, const entropy::RestorationUnitInfo* unit_info, int plane, int mi_row,
    int mi_col, int bsize, int sb_size, l10_filters::restoration::MiSizeFn mi_size, entropy::AomWriter* w);

} // namespace pipeline
