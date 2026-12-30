#pragma once

// CDEF-4c-4c: the restoration wiring surface for the keyframe SB walk.
//
// This header is deliberately minimal: it forward-declares the l10/l7 types
// and holds KeyframeRestorationState as pointers plus a function pointer, so
// it pulls in NO restoration.h / header_symbols.h / rate_est.h. That keeps
// pipeline.h and pipeline.cpp free of the cross-layer macro/enum collisions
// (the inter_rate_bridge.cpp precedent); only restoration_emission.cpp, which
// already includes restoration.h + header_symbols.h, sees the full types.

#include <cstdint>

namespace l10_filters {
namespace restoration {
struct SaverCm;
struct RestorationInfo;
}  // namespace restoration
}  // namespace l10_filters

namespace entropy {
struct RestorationUnitInfo;
struct RestorationRunningRefs;
struct EcFrameContext;
struct AomWriter;
}  // namespace entropy

namespace pipeline {

// The per-frame restoration state threaded into the keyframe walk. rsi and
// unit_info are indexed by plane [0..2]; refs is the frame's running
// restoration references (updated by the emission); mi_size is the l14
// mi-size lookup wall (bsize, is_wide) -> mi step count.
struct KeyframeRestorationState {
    const l10_filters::restoration::SaverCm* cm;
    const l10_filters::restoration::RestorationInfo* rsi;  // [plane]
    const entropy::RestorationUnitInfo* const* unit_info;  // [plane]
    entropy::RestorationRunningRefs* refs;
    std::int32_t (*mi_size)(int, std::int32_t);
    std::int32_t miRow = 0;
    std::int32_t miCol = 0;
};

// Emit the loop-restoration coefficients for one top-level SB, mirroring the
// restoration block of svt_aom_write_modes_sb (entropy_coding.c:5440-:5463):
// loops planes 0..2, and for each calls the l6 composer
// writeLoopRestorationSbPlane (which no-ops on a RESTORE_NONE plane). Defined
// in restoration_emission.cpp.
void emitKeyframeRestorationSb(const KeyframeRestorationState* rst, entropy::EcFrameContext* fc, int mi_row,
                               int mi_col, int bsize, int sb_size, entropy::AomWriter* w);

}  // namespace pipeline
