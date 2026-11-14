#include <pd_pred_struct.h>

namespace pipeline {
namespace pd {

// pred_structure.c:77-:462 the six steady-state tables, transcribed
// verbatim (the entry comments carry the GOP-index provenance).
namespace {

constexpr PredStructEntry kFlatPredStruct[1] = {{
    0,  // GOP Index 0 - Temporal Layer
    0   // GOP Index 0 - Decode Order
}};

constexpr PredStructEntry kTwoLevelHierarchicalPredStruct[2] = {
    {
        0,  // GOP Index 0 - Temporal Layer
        0   // GOP Index 0 - Decode Order
    },
    {
        1,  // GOP Index 1 - Temporal Layer
        1   // GOP Index 1 - Decode Order
    }
};

constexpr PredStructEntry kThreeLevelHierarchicalPredStruct[4] = {
    {
        0,  // GOP Index 0 - Temporal Layer
        0   // GOP Index 0 - Decode Order
    },
    {
        2,  // GOP Index 1 - Temporal Layer
        2   // GOP Index 1 - Decode Order
    },
    {
        1,  // GOP Index 2 - Temporal Layer
        1   // GOP Index 2 - Decode Order
    },
    {
        2,  // GOP Index 3 - Temporal Layer
        3   // GOP Index 3 - Decode Order
    }
};

constexpr PredStructEntry kFourLevelHierarchicalPredStruct[8] = {
    {
        0,  // GOP Index 0 - Temporal Layer
        0   // GOP Index 0 - Decode Order
    },
    {
        3,  // GOP Index 1 - Temporal Layer
        3   // GOP Index 1 - Decode Order
    },
    {
        2,  // GOP Index 2 - Temporal Layer
        2   // GOP Index 2 - Decode Order
    },
    {
        3,  // GOP Index 3 - Temporal Layer
        4   // GOP Index 3 - Decode Order
    },
    {
        1,  // GOP Index 4 - Temporal Layer
        1   // GOP Index 4 - Decode Order
    },
    {
        3,  // GOP Index 5 - Temporal Layer
        6   // GOP Index 5 - Decode Order
    },
    {
        2,  // GOP Index 6 - Temporal Layer
        5   // GOP Index 6 - Decode Order
    },
    {
        3,  // GOP Index 7 - Temporal Layer
        7   // GOP Index 7 - Decode Order
    }
};

constexpr PredStructEntry kFiveLevelHierarchicalPredStruct[16] = {
    {
        0,  // GOP Index 0 - Temporal Layer
        0   // GOP Index 0 - Decode Order
    },
    {
        4,  // GOP Index 1 - Temporal Layer
        4   // GOP Index 1 - Decode Order
    },
    {
        3,  // GOP Index 2 - Temporal Layer
        3   // GOP Index 2 - Decode Order
    },
    {
        4,  // GOP Index 3 - Temporal Layer
        5   // GOP Index 3 - Decode Order
    },
    {
        2,  // GOP Index 4 - Temporal Layer
        2   // GOP Index 4 - Decode Order
    },
    {
        4,  // GOP Index 5 - Temporal Layer
        7   // GOP Index 5 - Decode Order
    },
    {
        3,  // GOP Index 6 - Temporal Layer
        6   // GOP Index 6 - Decode Order
    },
    {
        4,  // GOP Index 7 - Temporal Layer
        8   // GOP Index 7 - Decode Order
    },
    {
        1,  // GOP Index 8 - Temporal Layer
        1   // GOP Index 8 - Decode Order
    },
    {
        4,  // GOP Index 9 - Temporal Layer
        11  // GOP Index 9 - Decode Order
    },
    {
        3,  // GOP Index 10 - Temporal Layer
        10  // GOP Index 10 - Decode Order
    },
    {
        4,  // GOP Index 11 - Temporal Layer
        12  // GOP Index 11 - Decode Order
    },
    {
        2,  // GOP Index 12 - Temporal Layer
        9   // GOP Index 12 - Decode Order
    },
    {
        4,  // GOP Index 13 - Temporal Layer
        14  // GOP Index 13 - Decode Order
    },
    {
        3,  // GOP Index 14 - Temporal Layer
        13  // GOP Index 14 - Decode Order
    },
    {
        4,  // GOP Index 15 - Temporal Layer
        15  // GOP Index 15 - Decode Order
    }
};

constexpr PredStructEntry kSixLevelHierarchicalPredStruct[32] = {
    {
        0,  // GOP Index 0 - Temporal Layer
        0   // GOP Index 0 - Decode Order
    },
    {
        5,  // GOP Index 1 - Temporal Layer
        5   // GOP Index 1 - Decode Order
    },
    {
        4,  // GOP Index 2 - Temporal Layer
        4   // GOP Index 2 - Decode Order
    },
    {
        5,  // GOP Index 3 - Temporal Layer
        6   // GOP Index 3 - Decode Order
    },
    {
        3,  // GOP Index 4 - Temporal Layer
        3   // GOP Index 4 - Decode Order
    },
    {
        5,  // GOP Index 5 - Temporal Layer
        8   // GOP Index 5 - Decode Order
    },
    {
        4,  // GOP Index 6 - Temporal Layer
        7   // GOP Index 6 - Decode Order
    },
    {
        5,  // GOP Index 7 - Temporal Layer
        9   // GOP Index 7 - Decode Order
    },
    {
        2,  // GOP Index 8 - Temporal Layer
        2   // GOP Index 8 - Decode Order
    },
    {
        5,  // GOP Index 9 - Temporal Layer
        12  // GOP Index 9 - Decode Order
    },
    {
        4,  // GOP Index 10 - Temporal Layer
        11  // GOP Index 10 - Decode Order
    },
    {
        5,  // GOP Index 11 - Temporal Layer
        13  // GOP Index 11 - Decode Order
    },
    {
        3,  // GOP Index 12 - Temporal Layer
        10  // GOP Index 12 - Decode Order
    },
    {
        5,  // GOP Index 13 - Temporal Layer
        15  // GOP Index 13 - Decode Order
    },
    {
        4,  // GOP Index 14 - Temporal Layer
        14  // GOP Index 14 - Decode Order
    },
    {
        5,  // GOP Index 15 - Temporal Layer
        16  // GOP Index 15 - Decode Order
    },
    {
        1,  // GOP Index 16 - Temporal Layer
        1   // GOP Index 16 - Decode Order
    },
    {
        5,  // GOP Index 17 - Temporal Layer
        20  // GOP Index 17 - Decode Order
    },
    {
        4,  // GOP Index 18 - Temporal Layer
        19  // GOP Index 18 - Decode Order
    },
    {
        5,  // GOP Index 19 - Temporal Layer
        21  // GOP Index 19 - Decode Order
    },
    {
        3,  // GOP Index 20 - Temporal Layer
        18  // GOP Index 20 - Decode Order
    },
    {
        5,  // GOP Index 21 - Temporal Layer
        23  // GOP Index 21 - Decode Order
    },
    {
        4,  // GOP Index 22 - Temporal Layer
        22  // GOP Index 22 - Decode Order
    },
    {
        5,  // GOP Index 23 - Temporal Layer
        24  // GOP Index 23 - Decode Order
    },
    {
        2,  // GOP Index 24 - Temporal Layer
        17  // GOP Index 24 - Decode Order
    },
    {
        5,  // GOP Index 25 - Temporal Layer
        27  // GOP Index 25 - Decode Order
    },
    {
        4,  // GOP Index 26 - Temporal Layer
        26  // GOP Index 26 - Decode Order
    },
    {
        5,  // GOP Index 27 - Temporal Layer
        28  // GOP Index 27 - Decode Order
    },
    {
        3,  // GOP Index 28 - Temporal Layer
        25  // GOP Index 28 - Decode Order
    },
    {
        5,  // GOP Index 29 - Temporal Layer
        30  // GOP Index 29 - Decode Order
    },
    {
        4,  // GOP Index 30 - Temporal Layer
        29  // GOP Index 30 - Decode Order
    },
    {
        5,  // GOP Index 31 - Temporal Layer
        31  // GOP Index 31 - Decode Order
    }
};

// pred_structure.c:464-:473 the config array (the terminating entry is
// the array bound here).
struct PredStructConfig {
    std::uint32_t entry_count;
    const PredStructEntry* entry_array;
};

constexpr PredStructConfig kPredictionStructureConfigArray[6] = {
    {1, kFlatPredStruct},
    {2, kTwoLevelHierarchicalPredStruct},
    {4, kThreeLevelHierarchicalPredStruct},
    {8, kFourLevelHierarchicalPredStruct},
    {16, kFiveLevelHierarchicalPredStruct},
    {32, kSixLevelHierarchicalPredStruct},
};

// The eagerly-constructed group (the EB_NEW wall flattened): 18
// structures, each entry array the RA table or the identity-ordered
// twin per the ctor rule.
struct PredStructGroup {
    PredStructEntry entries[kMaxTemporalLayers * kPredTotalCount][32];
    PredStructure structs[kMaxTemporalLayers * kPredTotalCount];

    PredStructGroup() {
        for (std::uint32_t levels = 0; levels < kMaxTemporalLayers; ++levels) {
            const PredStructConfig& cfg = kPredictionStructureConfigArray[levels];
            for (std::uint8_t pred_type = 0; pred_type < kPredTotalCount; ++pred_type) {
                const std::uint32_t idx = predStructIndex(levels, pred_type);
                for (std::uint32_t e = 0; e < cfg.entry_count; ++e) {
                    entries[idx][e].temporal_layer_index = cfg.entry_array[e].temporal_layer_index;
                    // Set the Decode Order (the ctor rule :689-:692).
                    entries[idx][e].decode_order =
                        (pred_type == kPredRandomAccess) ? cfg.entry_array[e].decode_order : e;
                }
                structs[idx].pred_struct_entry_count = cfg.entry_count;
                structs[idx].pred_struct_entry_ptr_array = entries[idx];
                structs[idx].pred_type = pred_type;
                structs[idx].init_pic_index = 0;
            }
        }
    }
};

const PredStructGroup& thePredStructGroup() {
    static const PredStructGroup group;
    return group;
}

}  // namespace

const PredStructure* predictionStructureGroup() {
    return thePredStructGroup().structs;
}

// svt_aom_get_prediction_structure (pred_structure.c:477-:483).
const PredStructure* getPredictionStructure(const PredStructure* pred_struct_group_ptr,
                                            std::uint8_t pred_structure, std::uint32_t levels_of_hierarchy) {
    // Determine the Index value
    const std::uint32_t pred_struct_index = predStructIndex(levels_of_hierarchy, pred_structure);

    return &pred_struct_group_ptr[pred_struct_index];
}

// get_pred_struct_for_all_frames (pd_process.c:944-:990), verbatim over
// the carrier span; the pred_struct_ptr dereference flattens to the
// four consumed fields + the group index.
void getPredStructForAllFrames(PdCtx* ctx, const GetPredStructScs& scs, PredStructPcs* pre_assignment_buffer,
                               std::uint32_t pre_assignment_buffer_count) {
    (void)pre_assignment_buffer_count;
    const PredStructure* group = predictionStructureGroup();
    // Loop over all mini GOPs
    for (std::uint32_t mini_gop_index = 0; mini_gop_index < ctx->total_number_of_mini_gops; ++mini_gop_index) {
        // Loop over picture within the mini GOP
        for (std::uint32_t pic_idx = ctx->mini_gop_start_index[mini_gop_index];
             pic_idx <= ctx->mini_gop_end_index[mini_gop_index]; pic_idx++) {
            PredStructPcs& pcs = pre_assignment_buffer[pic_idx];
            pcs.pred_structure = scs.pred_structure;
            pcs.hierarchical_levels = pcs.idr_flag ? static_cast<std::uint8_t>(scs.hierarchical_levels)
                                                   : static_cast<std::uint8_t>(ctx->mini_gop_hierarchical_levels[mini_gop_index]);
            const PredStructure* ps =
                getPredictionStructure(group, pcs.pred_structure, pcs.hierarchical_levels);
            pcs.pred_struct_index = predStructIndex(pcs.hierarchical_levels, pcs.pred_structure);
            pcs.pred_type = ps->pred_type;
            pcs.pred_struct_entry_count = ps->pred_struct_entry_count;

            if (scs.startup_mg_size != 0) {
                if (pcs.idr_flag || pcs.cra_flag) {
                    ctx->enable_startup_mg = true;
                } else if (ctx->enable_startup_mg) {
                    ctx->enable_startup_mg = false;
                }
            }
            if (pcs.idr_flag && pcs.picture_number == 0) {
                ctx->is_startup_gop = true;
            } else if (pcs.idr_flag || pcs.cra_flag) {
                ctx->is_startup_gop = false;
            }
            pcs.is_startup_gop = ctx->is_startup_gop ? 1 : 0;
        }
    }
}

}  // namespace pd
}  // namespace pipeline