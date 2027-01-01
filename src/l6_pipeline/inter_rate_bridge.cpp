// l6_pipeline P2-10 - the frame-start inter rate-table bridge (see header).
#include <cstdint>
#include <cstring>
#include <memory>

#include <entropy.h>
#include <inter_symbols.h>

// rate_est.h redefines macro names the l7 headers expose as enumerators /
// macros with the same values (SWITCHABLE_FILTERS, SINGLE_REFS, ...). The
// collision is benign under the l7-first include order; silence C4005 so the
// /W4 /WX build of the bridge TU stays clean.
#pragma warning(push)
#pragma warning(disable : 4005)
#include "inter_rate_bridge.h"
#include "md_inject.h"
#include "rate_est.h"
#pragma warning(pop)

namespace pipeline {
namespace {

using l16_rdo::AomCdfProb;

// P3-7: the l7 InterFc families and the l16_rdo syntax carriers must have
// identical byte layouts for the copyFamily copies below.
static_assert(sizeof(((entropy::InterFc*)nullptr)->txfm_partition_cdf) ==
                  sizeof(((l16_rdo::FcSyntaxCdfs*)nullptr)->txfm_partition_cdf),
              "txfm_partition_cdf layout mismatch (l7 vs l16_rdo)");
static_assert(sizeof(((entropy::InterFc*)nullptr)->tx_size_cdf) ==
                  sizeof(((l16_rdo::FcSyntaxCdfs*)nullptr)->tx_size_cdf),
              "tx_size_cdf layout mismatch (l7 vs l16_rdo)");

// Uniform row (nsymbs coded symbols + terminator), the test_md_inject
// fillUniformCdf fixture formula.
void fillUniformRow(AomCdfProb* cdf, int nsymbs) {
    for (int i = 0; i < nsymbs; ++i) {
        cdf[i] = (AomCdfProb)(CDF_PROB_TOP - (CDF_PROB_TOP * (i + 1)) / (nsymbs + 1));
    }
    cdf[nsymbs] = (AomCdfProb)AOM_ICDF(CDF_PROB_TOP);
}

template <typename Dst, typename Src>
void copyFamily(Dst& dst, const Src& src) {
    std::memcpy(&dst, &src, sizeof(dst));
}

}  // namespace

void buildDefaultInterRateTables(InterRateTables* out, std::int32_t qindex, std::uint8_t allowHighPrecisionMv) {
    if (out == nullptr) return;
    // P4-12r: zero the (large) table in place. `*out = InterRateTables{}`
    // materializes an ~850 KB temporary on the stack; the HBD re-rank chain
    // (lowDelayPEncodeFrame10 -> chooseInterHbdCandidate -> here) tripped the
    // Release 1 MB stack with it. out is a heap InterRateTables.
    std::memset(out, 0, sizeof(*out));

    // P2-12b: these three CDF aggregate locals total ~32 KB; they live on the
    // heap so the decision-driver call chain keeps a healthy stack margin
    // (the P2-11 artifact-B grid path runs the decision behind a ~24 KB
    // InterGridDecision local in l19; the on-stack form tripped the 1 MB
    // stack with the grown InterDecisionTrace).
    auto ec = std::make_unique<entropy::EcFrameContext>();
    entropy::initDefaultEcFrameContext(ec.get(), qindex);
    auto ifc = std::make_unique<entropy::InterFc>();
    entropy::initDefaultInterFrameContext(ifc.get());

    auto syn = std::make_unique<l16_rdo::FcSyntaxCdfs>();
    std::memset(syn.get(), 0, sizeof(*syn));

    // --- families carried by the l7 keyframe/coefficient owner (EcFrameContext)
    copyFamily(syn->partition_cdf, ec->partition_cdf);
    copyFamily(syn->skip_cdfs, ec->skip_cdfs);
    copyFamily(syn->kf_y_cdf, ec->kf_y_cdf);
    copyFamily(syn->uv_mode_cdf, ec->uv_mode_cdf);
    copyFamily(syn->intra_ext_tx_cdf, ec->intra_ext_tx_cdf);
    copyFamily(syn->inter_ext_tx_cdf, ec->inter_ext_tx_cdf);
    copyFamily(syn->angle_delta_cdf, ec->angle_delta_cdf);
    copyFamily(syn->filter_intra_cdfs, ec->filter_intra_cdfs);
    copyFamily(syn->filter_intra_mode_cdf, ec->filter_intra_mode_cdf);
    copyFamily(syn->palette_y_size_cdf, ec->palette_y_size_cdf);
    copyFamily(syn->palette_uv_size_cdf, ec->palette_uv_size_cdf);
    copyFamily(syn->palette_y_color_index_cdf, ec->palette_y_color_index_cdf);
    copyFamily(syn->palette_uv_color_index_cdf, ec->palette_uv_color_index_cdf);
    copyFamily(syn->palette_y_mode_cdf, ec->palette_y_mode_cdf);
    copyFamily(syn->palette_uv_mode_cdf, ec->palette_uv_mode_cdf);

    // --- families carried by the l7 inter owner (InterFc)
    copyFamily(syn->skip_mode_cdfs, ifc->skip_mode_cdfs);
    copyFamily(syn->intra_inter_cdf, ifc->intra_inter_cdf);
    copyFamily(syn->switchable_interp_cdf, ifc->switchable_interp_cdf);
    copyFamily(syn->comp_inter_cdf, ifc->comp_inter_cdf);
    copyFamily(syn->single_ref_cdf, ifc->single_ref_cdf);
    copyFamily(syn->comp_ref_type_cdf, ifc->comp_ref_type_cdf);
    copyFamily(syn->uni_comp_ref_cdf, ifc->uni_comp_ref_cdf);
    copyFamily(syn->comp_ref_cdf, ifc->comp_ref_cdf);
    copyFamily(syn->comp_bwdref_cdf, ifc->comp_bwdref_cdf);
    copyFamily(syn->inter_compound_mode_cdf, ifc->inter_compound_mode_cdf);
    // P2-12a: the compound-mode rate path reads compound_type_cdf /
    // wedge_idx_cdf (get_compound_mode_rate); l7 now carries the real
    // defaults (inter_compound_type_cdfs_default.inc /
    // inter_wedge_idx_cdfs_default.inc), so the uniform-row placeholder for
    // these two families is replaced by the default extract.
    copyFamily(syn->compound_type_cdf, ifc->compound_type_cdf);
    copyFamily(syn->wedge_idx_cdf, ifc->wedge_idx_cdf);
    // P2-15b: the inter-intra rate families (inter_intra_fac_bits,
    // inter_intra_mode_fac_bits, wedge_inter_intra_fac_bits and the wedge_idx
    // family above) now come from the real l7 default extract; the pre-P2-15b
    // uniform-row placeholders are gone.
    copyFamily(syn->interintra_cdf, ifc->interintra_cdf);
    copyFamily(syn->interintra_mode_cdf, ifc->interintra_mode_cdf);
    copyFamily(syn->wedge_interintra_cdf, ifc->wedge_interintra_cdf);
    copyFamily(syn->motion_mode_cdf, ifc->motion_mode_cdf);
    copyFamily(syn->obmc_cdf, ifc->obmc_cdf);
    copyFamily(syn->compound_index_cdf, ifc->compound_index_cdf);
    copyFamily(syn->comp_group_idx_cdf, ifc->comp_group_idx_cdf);
    copyFamily(syn->newmv_cdf, ifc->newmv_cdf);
    copyFamily(syn->zeromv_cdf, ifc->zeromv_cdf);
    copyFamily(syn->refmv_cdf, ifc->refmv_cdf);
    copyFamily(syn->drl_cdf, ifc->drl_cdf);
    // P3-7: the real transform-size / transform-partition defaults (l7
    // InterFc, mechanical extract of cabac_context_model.c:587-592,666-671);
    // replaces the P3-1 uniform-row placeholders. initFrameRateTables derives
    // txSizeFacBits / txfmPartitionFacBits from these via
    // svt_aom_get_syntax_rate_from_cdf, matching
    // md_rate_estimation.c:228-236.
    copyFamily(syn->tx_size_cdf, ifc->tx_size_cdf);
    copyFamily(syn->txfm_partition_cdf, ifc->txfm_partition_cdf);

    l16_rdo::NmvContext nmvc;
    std::memcpy(&nmvc, &ifc->nmvc, sizeof(nmvc));
    l16_rdo::NmvContext ndvc;
    std::memcpy(&ndvc, &ifc->nmvc, sizeof(ndvc));

    // --- families outside the inter surface: uniform rows (the intra
    // prediction/coefficient side; unused by the inter fast cost paths).
    for (int i = 0; i < 4 /* BlockSize_GROUPS */; ++i) {
        fillUniformRow(syn->y_mode_cdf[i], 13 /* INTRA_MODES */);
    }
    fillUniformRow(syn->cfl_sign_cdf, 8 /* CFL_JOINT_SIGNS */);
    for (int i = 0; i < 6 /* CFL_ALPHA_CONTEXTS */; ++i) {
        fillUniformRow(syn->cfl_alpha_cdf[i], 16 /* CFL_ALPHABET_SIZE */);
    }
    // P3-7: tx_size_cdf / txfm_partition_cdf are copied from the l7 InterFc
    // defaults above (the P3-1 uniform-row placeholders are gone).
    fillUniformRow(syn->switchable_restore_cdf, 3 /* RESTORE_SWITCHABLE_TYPES */);
    fillUniformRow(syn->wiener_restore_cdf, 2);
    fillUniformRow(syn->sgrproj_restore_cdf, 2);
    fillUniformRow(syn->intrabc_cdf, 2);
    l16_rdo::FcTokenCdfs token;
    std::memset(&token, 0, sizeof(token));
    // P3-10: the full-RD chain's coefficient-bit estimation reads the real
    // default coefficient token CDFs (the same EcFrameContext fields the
    // P3-2b/P3-6 coefficient oracle builds its tables from). P2's fast cost
    // never read them, so the bridge left estimateCoefficients false; the
    // full loop needs coefficient-rate tables.
    std::memcpy(token.eobFlagCdf16, ec->eob_flag_cdf16, sizeof(token.eobFlagCdf16));
    std::memcpy(token.eobFlagCdf32, ec->eob_flag_cdf32, sizeof(token.eobFlagCdf32));
    std::memcpy(token.eobFlagCdf64, ec->eob_flag_cdf64, sizeof(token.eobFlagCdf64));
    std::memcpy(token.eobFlagCdf128, ec->eob_flag_cdf128, sizeof(token.eobFlagCdf128));
    std::memcpy(token.eobFlagCdf256, ec->eob_flag_cdf256, sizeof(token.eobFlagCdf256));
    std::memcpy(token.eobFlagCdf512, ec->eob_flag_cdf512, sizeof(token.eobFlagCdf512));
    std::memcpy(token.eobFlagCdf1024, ec->eob_flag_cdf1024, sizeof(token.eobFlagCdf1024));
    std::memcpy(token.txbSkipCdf, ec->txb_skip_cdf, sizeof(token.txbSkipCdf));
    std::memcpy(token.coeffBaseEobCdf, ec->coeff_base_eob_cdf, sizeof(token.coeffBaseEobCdf));
    std::memcpy(token.coeffBaseCdf, ec->coeff_base_cdf, sizeof(token.coeffBaseCdf));
    std::memcpy(token.eobExtraCdf, ec->eob_extra_cdf, sizeof(token.eobExtraCdf));
    std::memcpy(token.dcSignCdf, ec->dc_sign_cdf, sizeof(token.dcSignCdf));
    std::memcpy(token.coeffBrCdf, ec->coeff_br_cdf, sizeof(token.coeffBrCdf));

    l16_rdo::FrameRateTableIn in{};
    in.isISlice = false;
    in.filterIntraLevel = 0;
    in.allowScreenContentTools = 0;
    in.enableRestoration = 0;
    in.allowIntrabc = 0;
    in.approxInterRate = false;
    in.allowHighPrecisionMv = allowHighPrecisionMv != 0;
    in.estimateCoefficients = true;
    l16_rdo::initFrameRateTables(in, &out->me, syn.get(), &token, &out->mvRate, &nmvc, &ndvc);
}

}  // namespace pipeline
