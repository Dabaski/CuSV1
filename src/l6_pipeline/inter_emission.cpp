// l6_pipeline inter-emission seam (M1-a4b) - the only l6 TU that includes
// l7's inter_symbols.h (see inter_emission.h for why the wrapper exists).
#include "inter_emission.h"

#include <inter_symbols.h>

namespace pipeline {

void writeForcedInterLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc) {
    // 1. partition NONE at the 64x64 root. The SB root's partition context is
    // derived from fresh (INVALID) above/left bytes: single 64x64 frame, root
    // is the whole SB, has_rows = has_cols = 1 (aom decodeframe.c:1309-1310,
    // 1343-1345). writePartition computes the context internally.
    entropy::writePartition(w, fc, entropy::BLOCK_64X64, 1, 1, INVALID_NEIGHBOR_DATA,
                            INVALID_NEIGHBOR_DATA, entropy::PARTITION_NONE);
    // 2. skip = 0 at ctx 0: no above/left neighbors -> above_skip + left_skip
    // = 0 (entropy_coding.c:983-989).
    entropy::writeSkip(w, fc, 0, 0);

    // 3. the forced single-reference inter block: LAST, NEARESTMV, MV = (0,0),
    // EIGHTTAP_REGULAR, skip_mode = 0, SIMPLE_TRANSLATION. The forced decision
    // fills the block-mode carrier the same way the walk's prediction args do.
    entropy::InterMbMi mbmi{};
    mbmi.mode = entropy::NEARESTMV;
    mbmi.ref_frame[0] = LAST_FRAME;
    mbmi.ref_frame[1] = NONE_FRAME;
    mbmi.interp_filters = 0;  // EIGHTTAP_REGULAR packed y|(x<<16)
    mbmi.motion_mode = entropy::SIMPLE_TRANSLATION;
    mbmi.num_proj_ref = 0;
    mbmi.compound_idx = 0;
    mbmi.comp_group_idx = 0;
    mbmi.skip_mode = 0;
    mbmi.skip = 0;

    // The single-block neighbor state: no above, no left, zero ref counts.
    entropy::InterMbD xd{};
    xd.above_mi = nullptr;
    xd.left_mi = nullptr;
    xd.up_available = 0;
    xd.left_available = 0;
    xd.mi_stride = 16;  // 64x64 frame = 16x16 mi
    entropy::collectNeighborsRefCounts(&xd);

    // Frame 1 starts from the default inter CDFs: primary_ref_frame =
    // PRIMARY_REF_NONE and refresh_frame_context = DISABLED (design section 2.2
    // decoder invariants: aom decodeframe.c:5138, :5326).
    entropy::InterFc ifc;
    entropy::initDefaultInterFrameContext(&ifc);

    // 4. is_inter = 1 at ctx 0 (no above/left -> getIntraInterContext = 0).
    entropy::writeIsInter(w, &ifc, &xd, 1);
    // 5. reference frames: single LAST. reference_mode = SINGLE_REFERENCE emits
    // no block-level reference-mode symbol (writeRefFrames :2104-2187 only
    // writes it for REFERENCE_MODE_SELECT); the single-ref tree then writes
    // p1 = 0 (not BWDREF..ALTREF), p3 = 0 (not LAST3/GOLDEN), p4 = 0 (LAST).
    // Each context getter takes its equality branch on the zero neighbor
    // counts -> ctx 1 for all three (entropy_coding.c:2032-2089).
    entropy::writeRefFrames(w, &ifc, &xd, &mbmi, entropy::BLOCK_64X64,
                            entropy::SINGLE_REFERENCE);
    // 6. inter mode NEARESTMV at mode_ctx 0: write_inter_mode writes
    // (mode != NEWMV)=1, (mode != GLOBALMV)=1, (mode != NEARESTMV)=0 through
    // newmv_cdf[0], zeromv_cdf[0], refmv_cdf[0] (entropy_coding.c:1386-1404).
    entropy::writeInterMode(w, &ifc, mbmi.mode, 0);
}

}  // namespace pipeline
