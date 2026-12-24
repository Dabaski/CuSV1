// P3-7c Slice 4a: the get_pred_cdf_* CDF accessors (entropy_coding.c:1642-2067,
// verbatim). Each wrapper returns the per-context CDF row for the context the
// landed inter_ctx context fn resolves, at the CDF sub-index the reference code
// selects. The independent oracle transcribes the reference dispatch (which
// sub-index each accessor returns); the context fns themselves are the landed,
// separately-tested inter_ctx surface.
#include <doctest.h>
#include <cstdint>
#include <cstring>

#include "inter_ctx.h"
#include "rate_est.h"

namespace {

using l16_rdo::AomCdfProb;
using l16_rdo::FcSyntaxCdfs;
using l16_rdo::InterBlockMi;
using l16_rdo::InterCtxXd;

// The inter-inter wedge-adjacent states: above/left blocks carrying the modes
// the context fns route (NEW_NEARESTMV / GLOBAL_GLOBALMV / etc.). Keep it simple:
// an above block with a compound ref and a left block single-ref.
InterCtxXd makeXd(const InterBlockMi& above, const InterBlockMi& left) {
    InterCtxXd xd;
    std::memset(&xd, 0, sizeof(xd));
    xd.mi = nullptr;
    xd.miStride = 0;
    xd.above_mbmi = &above;
    xd.left_mbmi = &left;
    xd.upAvailable = 1;
    xd.leftAvailable = 1;
    return xd;
}

InterBlockMi makeMi(l16_rdo::PredictionMode mode, std::uint8_t ref0, std::uint8_t ref1,
                    std::uint8_t compGroupIdx, std::uint8_t compoundIdx) {
    InterBlockMi mi;
    std::memset(&mi, 0, sizeof(mi));
    mi.mode = mode;
    mi.refFrame[0] = (l16_rdo::MvReferenceFrame)ref0;
    mi.refFrame[1] = (l16_rdo::MvReferenceFrame)ref1;
    mi.compGroupIdx = compGroupIdx;
    mi.compoundIdx = compoundIdx;
    return mi;
}

}  // namespace

TEST_CASE("P3-7c Slice 4a: the 16 get_pred_cdf_* accessors dispatch to the right rows") {
    // Below/left blocks: intra-ish (single ref) + compound (second ref).
    InterBlockMi above = makeMi(l16_rdo::NEWMV, 1, 1, 0, 0);   // single ref, NEWMV
    InterBlockMi left = makeMi(l16_rdo::NEAREST_NEARESTMV, 1, 5, 1, 1);  // compound
    InterCtxXd xd = makeXd(above, left);

    FcSyntaxCdfs fc{};
    std::memset(&fc, 0x66, sizeof(fc));

    // getReferenceModeCdf: comp_inter_cdf[getReferenceModeContext(xd)][0].
    CHECK(l16_rdo::getReferenceModeCdf(&xd, &fc) ==
          &fc.comp_inter_cdf[l16_rdo::getReferenceModeContext(&xd)][0]);
    // getCompReferenceTypeCdf.
    CHECK(l16_rdo::getCompReferenceTypeCdf(&xd, &fc) ==
          &fc.comp_ref_type_cdf[l16_rdo::getCompReferenceTypeContext(&xd)][0]);
    // getPredCdfUniCompRefP/P1/P2: uni_comp_ref_cdf[ctx][0..2].
    CHECK(l16_rdo::getPredCdfUniCompRefP(&xd, &fc) ==
          &fc.uni_comp_ref_cdf[l16_rdo::getPredContextUniCompRefP(&xd)][0][0]);
    CHECK(l16_rdo::getPredCdfUniCompRefP1(&xd, &fc) ==
          &fc.uni_comp_ref_cdf[l16_rdo::getPredContextUniCompRefP1(&xd)][1][0]);
    CHECK(l16_rdo::getPredCdfUniCompRefP2(&xd, &fc) ==
          &fc.uni_comp_ref_cdf[l16_rdo::getPredContextUniCompRefP2(&xd)][2][0]);
    // getPredCdfCompRefP/P1/P2: comp_ref_cdf[ctx][0..2].
    CHECK(l16_rdo::getPredCdfCompRefP(&xd, &fc) ==
          &fc.comp_ref_cdf[l16_rdo::getPredContextCompRefP(&xd)][0][0]);
    CHECK(l16_rdo::getPredCdfCompRefP1(&xd, &fc) ==
          &fc.comp_ref_cdf[l16_rdo::getPredContextCompRefP1(&xd)][1][0]);
    CHECK(l16_rdo::getPredCdfCompRefP2(&xd, &fc) ==
          &fc.comp_ref_cdf[l16_rdo::getPredContextCompRefP2(&xd)][2][0]);
    // getPredCdfCompBwdrefP/P1: comp_bwdref_cdf[ctx][0..1].
    CHECK(l16_rdo::getPredCdfCompBwdrefP(&xd, &fc) ==
          &fc.comp_bwdref_cdf[l16_rdo::getPredContextCompBwdrefP(&xd)][0][0]);
    CHECK(l16_rdo::getPredCdfCompBwdrefP1(&xd, &fc) ==
          &fc.comp_bwdref_cdf[l16_rdo::getPredContextCompBwdrefP1(&xd)][1][0]);
    // getPredCdfSingleRefP1..P6: single_ref_cdf[ctx][0..5].
    CHECK(l16_rdo::getPredCdfSingleRefP1(&xd, &fc) ==
          &fc.single_ref_cdf[l16_rdo::getPredContextSingleRefP1(&xd)][0][0]);
    CHECK(l16_rdo::getPredCdfSingleRefP2(&xd, &fc) ==
          &fc.single_ref_cdf[l16_rdo::getPredContextSingleRefP2(&xd)][1][0]);
    CHECK(l16_rdo::getPredCdfSingleRefP3(&xd, &fc) ==
          &fc.single_ref_cdf[l16_rdo::getPredContextSingleRefP3(&xd)][2][0]);
    CHECK(l16_rdo::getPredCdfSingleRefP4(&xd, &fc) ==
          &fc.single_ref_cdf[l16_rdo::getPredContextSingleRefP4(&xd)][3][0]);
    CHECK(l16_rdo::getPredCdfSingleRefP5(&xd, &fc) ==
          &fc.single_ref_cdf[l16_rdo::getPredContextSingleRefP5(&xd)][4][0]);
    CHECK(l16_rdo::getPredCdfSingleRefP6(&xd, &fc) ==
          &fc.single_ref_cdf[l16_rdo::getPredContextSingleRefP6(&xd)][5][0]);
}

TEST_CASE("P3-7c Slice 4a: the accessors resolve distinct rows for distinct neighbor states") {
    // Two distinct neighborsRefCounts states must give two distinct resolved offsets
    // (the seeded counts drive frf_count vs brf_count for the uni_comp_ref ctx).
    InterBlockMi above1 = makeMi(l16_rdo::NEWMV, 1, 1, 0, 0);
    InterBlockMi left1 = makeMi(l16_rdo::NEWMV, 1, 1, 0, 0);
    InterCtxXd xd1 = makeXd(above1, left1);
    xd1.neighborsRefCounts[0] = 0; xd1.neighborsRefCounts[1] = 2; xd1.neighborsRefCounts[2] = 0;
    xd1.neighborsRefCounts[3] = 0; xd1.neighborsRefCounts[4] = 0; xd1.neighborsRefCounts[5] = 0;
    xd1.neighborsRefCounts[6] = 0; xd1.neighborsRefCounts[7] = 0;
    InterBlockMi above2 = makeMi(l16_rdo::GLOBAL_GLOBALMV, 1, 5, 0, 0);
    InterBlockMi left2 = makeMi(l16_rdo::GLOBAL_GLOBALMV, 1, 5, 0, 0);
    InterCtxXd xd2 = makeXd(above2, left2);
    xd2.neighborsRefCounts[0] = 0; xd2.neighborsRefCounts[1] = 0; xd2.neighborsRefCounts[2] = 0;
    xd2.neighborsRefCounts[3] = 0; xd2.neighborsRefCounts[4] = 0; xd2.neighborsRefCounts[5] = 2;
    xd2.neighborsRefCounts[6] = 0; xd2.neighborsRefCounts[7] = 0;

    FcSyntaxCdfs fc1{};
    std::memset(&fc1, 0x66, sizeof(fc1));
    FcSyntaxCdfs fc2{};
    std::memset(&fc2, 0x66, sizeof(fc2));

    AomCdfProb* p1 = l16_rdo::getPredCdfUniCompRefP(&xd1, &fc1);
    AomCdfProb* p2 = l16_rdo::getPredCdfUniCompRefP(&xd2, &fc2);
    // Both states are compound-ish; the resolved offset is relative to each
    // struct, so compare offsets (not pointers).
    const std::size_t o1 = (std::size_t)((const std::uint8_t*)p1 - (const std::uint8_t*)&fc1.uni_comp_ref_cdf);
    const std::size_t o2 = (std::size_t)((const std::uint8_t*)p2 - (const std::uint8_t*)&fc2.uni_comp_ref_cdf);
    CHECK(o1 != o2);  // the two resolve differently
    // and the single-ref accessors must land inside the same struct bounds.
    CHECK((std::size_t)((const std::uint8_t*)l16_rdo::getPredCdfSingleRefP1(&xd1, &fc1) - (const std::uint8_t*)&fc1.single_ref_cdf) < sizeof(fc1.single_ref_cdf));
    CHECK((std::size_t)((const std::uint8_t*)l16_rdo::getPredCdfSingleRefP6(&xd1, &fc1) - (const std::uint8_t*)&fc1.single_ref_cdf) < sizeof(fc1.single_ref_cdf));
}
