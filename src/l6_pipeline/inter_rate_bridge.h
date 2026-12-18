// l6_pipeline P2-10 - the frame-start inter rate-table bridge.
//
// The reference's init_frame_rate_tables (md_config_process.c:297-331)
// derives pcs->md_rate_est_ctx from the frame's FRAME_CONTEXT. In the port the
// frame context is split across the l7 owners (entropy::EcFrameContext +
// entropy::InterFc; the default init is initDefaultEcFrameContext /
// initDefaultInterFrameContext), while the l16_rdo rate estimators read the
// FcSyntaxCdfs / FcTokenCdfs / NmvContext carries. This bridge fills the l16
// carries from the l7 default objects and runs the landed
// initFrameRateTables over them - the frame-1 (primary_ref NONE) tables of
// the P2 cell.
//
// The bridge TU is the one place that includes both l7's inter_symbols.h and
// l16_rdo's rate_est.h: the l7 InterpFilter enum and rate_est.h's
// SWITCHABLE_FILTERS macro collide, so inter_rate_bridge.cpp includes
// inter_symbols.h first and suppresses the C4005 macro-redefinition warnings
// around the rate_est.h include (same values, verified by the compile).
//
// Scope (P2-10 single-ref cell + P2-12a compound + P3-7 tx CDFs): the inter
// CDF families + intra_inter + switchable_interp + the NMV context come from
// the l7 defaults. P2-12a also copies the real compound_type_cdf /
// wedge_idx_cdf defaults now carried by l7 (inter_compound_type_cdfs_default.inc
// / inter_wedge_idx_cdfs_default.inc) so get_compound_mode_rate matches the
// compiled-SVT G2 cmp rows; P2-15b copies the real interintra families. P3-7
// copies the real tx_size_cdf / txfm_partition_cdf defaults (mechanical
// extract of cabac_context_model.c:587-592,:666-671) into the l16
// FcSyntaxCdfs, so initFrameRateTables derives the real txSizeFacBits /
// txfmPartitionFacBits (md_rate_estimation.c:228-236). Families the l7 split
// still does not carry (y_mode / cfl_* / restore / intrabc) are filled with
// uniform rows; they do not enter any single-ref or compound-avg/masked fast
// cost (named deviation; the same families are uniform in the port's
// pipeline.cpp rdlite bridge).
#pragma once

#include <cstdint>

#include "md_inject.h"
#include "rate_est.h"

namespace pipeline {

// The frame-level rate tables the inter fast cost / decision read.
struct InterRateTables {
    l16_rdo::MdRateEstimationContext me;
    l16_rdo::NmvRateCtx mvRate;
};

// Fill out with the default (primary_ref NONE) inter rate tables for the P2
// frame: is_i_slice = false, approx_inter_rate = 0, allow_intrabc = 0, no
// coefficient tables (estimateCoefficients = false). qindex selects the
// default EcFrameContext's coefficient bucket (unused by the fast cost but
// part of the frame-context init); allowHighPrecisionMv selects the NMV cost
// table (the frame-1 header's allow_high_precision_mv).
void buildDefaultInterRateTables(InterRateTables* out, std::int32_t qindex, std::uint8_t allowHighPrecisionMv);

}  // namespace pipeline
