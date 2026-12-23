#include "leaf_symbols.h"

#include <cassert>

// A5 emission-driver leaf slice: the four self-contained leaves of
// third_party/SVT-AV1/Source/Lib/Codec/entropy_coding.c. See leaf_symbols.h
// for the per-leaf citations and deviations.

namespace entropy {

namespace {

// svt_log2f = get_msb (definitions.h:592, portable body :628-644): the
// floor of log2(n), n != 0. The port's entropy.cpp carries this helper;
// duplicated here like the l7-l13 duplication precedent (the leaf needs
// it without threading an extra export through the shared TUs).
static inline int getMsbLeaf(std::uint32_t n) {
    assert(n != 0);
    int log = 0;
    std::uint32_t value = n;
    for (int i = 4; i >= 0; --i) {
        const int shift = (1 << i);
        const std::uint32_t x = value >> shift;
        if (x != 0) {
            value = x;
            log += shift;
        }
    }
    return log;
}

// svt_av1_get_mv_joint (rd_cost.c:47-53) - the diff's joint routing. The
// port's l6 twin cannot be linked (l7-l13 duplication precedent).
static MvJointType getMvJoint(const Mv* mv) {
    if (mv->y == 0) {
        return mv->x == 0 ? MV_JOINT_ZERO : MV_JOINT_HNZVZ;
    }
    return mv->x == 0 ? MV_JOINT_HZVNZ : MV_JOINT_HNZVNZ;
}

// eb_size_group_lookup (common_utils.c:36-37, verbatim): bsize ->
// BlockSize_GROUPS (BlockSize_GROUPS = 4). l7's anon-namespace copy in
// inter_symbols.cpp is not reachable here (namespaces), so this leaf copy
// mirrors the same table.
const std::uint8_t ebSizeGroupLookup[BLOCK_SIZES_ALL] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3,
                                                         3, 3, 3, 3, 3, 0, 0, 1, 1, 2, 2};

}  // namespace

// av1_write_delta_q_index (entropy_coding.c:3962-3979)
void writeDeltaQIndex(AomWriter* w, EcFrameContext* fc, std::int32_t delta_qindex) {
    const std::int32_t sign = delta_qindex < 0;
    const std::int32_t abs = sign ? -delta_qindex : delta_qindex;
    const std::int32_t smallval = abs < DELTA_Q_SMALL ? 1 : 0;

    odEcWriteSymbol(w, AOMMIN(abs, DELTA_Q_SMALL), fc->delta_q_cdf, DELTA_Q_PROBS + 1);

    if (!smallval) {
        const std::int32_t rem_bits = getMsbLeaf(static_cast<std::uint32_t>(abs - 1));
        const std::int32_t thr = (1 << rem_bits) + 1;
        odEcWriteLiteralBits(w, static_cast<unsigned>(rem_bits - 1), 3);
        odEcWriteLiteralBits(w, static_cast<unsigned>(abs - thr), rem_bits);
    }
    if (abs > 0) {
        odEcWriteLiteralBit(w, sign, 0);
    }
}

// svt_av1_encode_dv (entropy_coding.c:4377-4395)
void encodeDv(AomWriter* w, const Mv* mv, const Mv* ref, NmvContext* mvctx) {
    // DV and ref DV should not have sub-pel.
    assert((mv->x & 7) == 0);
    assert((mv->y & 7) == 0);
    assert((ref->x & 7) == 0);
    assert((ref->y & 7) == 0);
    // The y-component (row component) of the MV is coded first
    Mv diff{ static_cast<std::int16_t>(mv->x - ref->x), static_cast<std::int16_t>(mv->y - ref->y) };
    const MvJointType j = getMvJoint(&diff);

    odEcWriteSymbol(w, j, mvctx->joints_cdf, MV_JOINTS);
    if (mvJointVertical(j)) {
        encodeMvComponent(w, diff.y, &mvctx->comps[0], MV_SUBPEL_NONE);
    }

    if (mvJointHorizontal(j)) {
        encodeMvComponent(w, diff.x, &mvctx->comps[1], MV_SUBPEL_NONE);
    }
}

// write_intrabc_info (entropy_coding.c:4401-4412)
void writeIntrabcInfo(AomWriter* w, AomCdfProb* intrabc_cdf, NmvContext* ndvc,
                      int use_intrabc, const Mv* dv_ref, const Mv* mv) {
    odEcWriteSymbol(w, use_intrabc, intrabc_cdf, 2);
    if (use_intrabc) {
        encodeDv(w, mv, dv_ref, ndvc);
    }
}

// encode_intra_luma_mode_nonkey_av1 (entropy_coding.c:1046-1058)
void writeIntraLumaModeNonkey(AomWriter* w, EcFrameContext* fc, BlockSize bsize,
                              PredictionMode mode, int angle_delta_y,
                              PredictionMode luma_mode) {
    odEcWriteSymbol(w, luma_mode, fc->y_mode_cdf[ebSizeGroupLookup[bsize]], INTRA_MODES);

    if (bsize >= BLOCK_8X8 && isDirectionalMode(mode)) {
        odEcWriteSymbol(w, angle_delta_y + MAX_ANGLE_DELTA,
                        fc->angle_delta_cdf[luma_mode - V_PRED], 2 * MAX_ANGLE_DELTA + 1);
    }
}

}  // namespace entropy
