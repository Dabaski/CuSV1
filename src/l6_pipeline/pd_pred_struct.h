// l6_pipeline - the pred_structure.c surface (A6, PD10). Reference:
// third_party/SVT-AV1/Source/Lib/Codec/pred_structure.c - the six
// prediction-structure tables (:77-:462), the config array +
// svt_aom_get_prediction_structure (:464-:483), the ctor's
// decode-order rule (:668-:700) and the group ctor (:726-:743), with
// the EbPtr allocation wall flattened into a fixed eagerly-constructed
// group (the named deviation below).
#pragma once

#include <cstdint>

#include <pd_helpers.h>

namespace pipeline {
namespace pd {

// pred_structure.h:27-:30 PredictionStructureEntry, verbatim.
struct PredStructEntry {
    std::uint32_t temporal_layer_index;
    std::uint32_t decode_order;
};

// pred_structure.h:37-:44 PredictionStructure, struct-free: the entry
// array points at the config table view (RA) or the identity-ordered
// twin (non-RA); the dctor/EB_FREE_2D wall is gone with the fixed
// storage.
struct PredStructure {
    std::uint32_t pred_struct_entry_count;
    const PredStructEntry* pred_struct_entry_ptr_array;
    std::uint8_t pred_type;
    std::uint32_t init_pic_index;
};

// definitions.h:2030 MAX_TEMPORAL_LAYERS; EbSvtAv1Enc.h:134
// PRED_TOTAL_COUNT (the PredStructure enum tail).
constexpr std::uint32_t kMaxTemporalLayers = 6;
constexpr std::uint32_t kPredTotalCount = 3;

// pred_structure.c:21 PRED_STRUCT_INDEX, verbatim.
constexpr std::uint32_t predStructIndex(std::uint32_t hierarchical_level_count, std::uint8_t pred_type) {
    return hierarchical_level_count * kPredTotalCount + pred_type;
}

// The group ctor's product (pred_structure.c:726-:743): 6 levels x 3
// pred types, each ctor run (:668-:700) - pred_type recorded,
// entry_count from the config, init_pic_index = 0, decode_order =
// RA ? cfg : entry_idx.
const PredStructure* predictionStructureGroup();

// svt_aom_get_prediction_structure (pred_structure.c:477-:483).
const PredStructure* getPredictionStructure(const PredStructure* pred_struct_group_ptr,
                                            std::uint8_t pred_structure, std::uint32_t levels_of_hierarchy);

// The scs window get_pred_struct_for_all_frames (pd_process.c:944-:990)
// consumes: static_config.pred_structure / hierarchical_levels /
// startup_mg_size.
struct GetPredStructScs {
    std::uint8_t pred_structure;
    std::uint32_t hierarchical_levels;
    std::uint32_t startup_mg_size;
};

// The pcs window the driver writes (the pred_struct_ptr dereference
// flattened to the four consumed fields + the group index).
struct PredStructPcs {
    bool idr_flag;
    bool cra_flag;
    std::uint64_t picture_number;
    // outputs
    std::uint8_t pred_structure;
    std::uint8_t hierarchical_levels;
    std::uint32_t pred_struct_index;        // the group index
    std::uint8_t pred_type;                 // pred_struct_ptr->pred_type
    std::uint32_t pred_struct_entry_count;  // pred_struct_ptr->pred_struct_entry_count
    std::uint8_t is_startup_gop;
};

// get_pred_struct_for_all_frames (pd_process.c:944-:990): the MG walk
// assigning pred structures and the startup-mg flags. The
// DEBUG_STARTUP_MG_SIZE SVT_LOG block is dead in the reference (no
// define; grep-verified) and is not ported.
void getPredStructForAllFrames(PdCtx* ctx, const GetPredStructScs& scs, PredStructPcs* pre_assignment_buffer,
                               std::uint32_t pre_assignment_buffer_count);

}  // namespace pd
}  // namespace pipeline
