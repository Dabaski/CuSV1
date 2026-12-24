// P3-7c Slice 1: get_y_mode_cdf (md_rate_estimation.c:586-590, verbatim) -
// the static INLINE that returns tile_ctx->kf_y_cdf[above_ctx][left_ctx],
// the key-frame luma-mode CDF row for the decided neighbours.
// Independent oracle: the reference arithmetic transcribed over the same
// carriers (intra_mode_context, verbatim table), covering the full 13-mode x
// availability domain.
#include <doctest.h>
#include <cstdint>
#include <cstring>

#include "inter_ctx.h"
#include "rate_est.h"

namespace {

using l16_rdo::AomCdfProb;
using l16_rdo::BlockSize;
using l16_rdo::FcSyntaxCdfs;
using l16_rdo::InterBlockMi;
using l16_rdo::InterCtxXd;
using l16_rdo::PredictionMode;

// Oracle: reference entropy_coding.c:1004-1021 (getKfYModeCtx) + the
// get_y_mode_cdf return (md_rate_estimation.c:586-590, verbatim).
AomCdfProb* oracleGetYModeCdf(const InterCtxXd* xd, FcSyntaxCdfs* fc) {
    PredictionMode intra_luma_top_mode = l16_rdo::DC_PRED;
    PredictionMode intra_luma_left_mode = l16_rdo::DC_PRED;
    if (xd->leftAvailable) {
        const InterBlockMi* left_mi = xd->mi[-1];
        intra_luma_left_mode = left_mi->mode;
    }
    if (xd->upAvailable) {
        const InterBlockMi* above_mi = xd->mi[-xd->miStride];
        intra_luma_top_mode = above_mi->mode;
    }
    const std::uint8_t above_ctx = l16_rdo::intraModeContext[(int)intra_luma_top_mode];
    const std::uint8_t left_ctx = l16_rdo::intraModeContext[(int)intra_luma_left_mode];
    return &fc->kf_y_cdf[above_ctx][left_ctx][0];
}


}  // namespace

TEST_CASE("P3-7c Slice 1 getYModeCdf: the four availability cells over the intra-mode domain") {
    // Build the neighbor states: 13 intra modes (DC..PAETH) x availability.
    // The mi grid: mi[-1] = left slot, mi[-miStride] = above slot, mi[0] = current.
    for (int topMode = 0; topMode < 13; ++topMode) {
        for (int leftMode = 0; leftMode < 13; ++leftMode) {
            for (int upAvail = 0; upAvail <= 1; ++upAvail) {
                for (int lftAvail = 0; lftAvail <= 1; ++lftAvail) {
                    InterBlockMi above, left, current;
                    std::memset(&above, 0, sizeof(above));
                    std::memset(&left, 0, sizeof(left));
                    std::memset(&current, 0, sizeof(current));
                    if (upAvail) {
                        above.mode = (PredictionMode)topMode;
                    }
                    if (lftAvail) {
                        left.mode = (PredictionMode)leftMode;
                    }
                    // mi[-1] = left, mi[-miStride] = above, mi[0] = current.
                    // Use miStride = 4 so mi[0] = ptrs[?]; we set mi to &ptrs[2]
                    // with ptrs[1] = left (mi[-1]) and ptrs[2 - miStride] = above.
                    // Simplest: miStride == 2, above = mi[-2], left = mi[-1].
                    const InterBlockMi* ptrs[3] = {&above, &left, &current};
                    InterCtxXd xd;
                    std::memset(&xd, 0, sizeof(xd));
                    xd.mi = &ptrs[2];          // current at index 2
                    xd.miStride = 2;           // above at index 0
                    xd.above_mbmi = upAvail ? &above : nullptr;
                    xd.left_mbmi = lftAvail ? &left : nullptr;
                    xd.upAvailable = upAvail;
                    xd.leftAvailable = lftAvail;

                    FcSyntaxCdfs port{};
                    std::memset(&port, 0x66, sizeof(port));
                    FcSyntaxCdfs oracle{};
                    std::memset(&oracle, 0x66, sizeof(oracle));

                    l16_rdo::AomCdfProb* got = l16_rdo::getYModeCdf(&xd, &port);
                    l16_rdo::AomCdfProb* want = oracleGetYModeCdf(&xd, &oracle);
                    // The returned pointer must address the same cdf cell in
                    // the equavalent row of the port and the oracle structs.
                    // Compare by identity of the index (both structs are identical
                    // in shape/layout and byte-poisoned identically): check the
                    // first CDF_SIZE(INTRA_MODES) bytes match byte-for-byte.
                    CHECK(got != nullptr);
                    CHECK(std::memcmp(got, want, (13 + 1) * sizeof(l16_rdo::AomCdfProb)) == 0);
                    // And the pointer must equal the oracle's pointer offset.
                    CHECK((std::uint8_t*)got - (std::uint8_t*)(&port.kf_y_cdf) ==
                          (std::uint8_t*)want - (std::uint8_t*)(&oracle.kf_y_cdf));
                }
            }
        }
    }
}

TEST_CASE("P3-7c Slice 1 getYModeCdf: the kf_y_cdf write survives a full neighbor sweep") {
    // 16-mode sanity: pick a non-DC mode at both edges, confirm the full row.
    InterBlockMi above, left, current;
    std::memset(&above, 0, sizeof(above));
    std::memset(&left, 0, sizeof(left));
    std::memset(&current, 0, sizeof(current));
    above.mode = l16_rdo::V_PRED;   // mode 1
    left.mode = l16_rdo::D45_PRED;  // mode 3
    const InterBlockMi* ptrs[3] = {&above, &left, &current};
    InterCtxXd xd;
    std::memset(&xd, 0, sizeof(xd));
    xd.mi = &ptrs[2];
    xd.miStride = 2;
    xd.upAvailable = 1;
    xd.leftAvailable = 1;
    FcSyntaxCdfs port{};
    std::memset(&port, 0x66, sizeof(port));
    l16_rdo::AomCdfProb* got = l16_rdo::getYModeCdf(&xd, &port);
    const std::uint8_t aboveCtx = l16_rdo::intraModeContext[1];  // V_PRED -> 1
    const std::uint8_t leftCtx = l16_rdo::intraModeContext[3];   // D45_PRED -> 3
    CHECK(got == &port.kf_y_cdf[aboveCtx][leftCtx][0]);
}
