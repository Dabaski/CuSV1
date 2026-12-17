// l6_pipeline inter-emission seam (M1-a4b).
//
// The forced single-leaf inter symbol block is emitted through the landed l7
// inter writers (entropy::writePartition / writeSkip / writeIsInter /
// writeRefFrames / writeInterMode), so the port has ONE implementation of the
// inter symbol surface. It lives in inter_emission.cpp, the ONLY l6 TU that
// includes l7's inter_symbols.h: l16_rdo's rate_est.h (pulled by rdlite.h and
// coding_loop_driver.h) defines SWITCHABLE_FILTERS / SWITCHABLE_FILTER_CONTEXTS
// macros that collide with l7's InterpFilter enum, so a TU that includes both
// headers cannot compile. This header therefore includes only entropy.h.
#pragma once

#include <entropy.h>

namespace pipeline {

// M1-a4b: emit the forced 64x64-leaf inter MODE symbol block in decoder read
// order (aom decodemv.c:1512-1555; SVT entropy_coding.c:5114-5403):
//   [partition NONE at the 64x64 root]         writePartition, fresh ctx
//   [skip = 0, ctx 0]                          writeSkip
//   [is_inter = 1, ctx 0]                      writeIsInter (no neighbors)
//   [single ref LAST: p1/p3/p4 = 0,0,0 ctx 1]  writeRefFrames (SINGLE_REFERENCE)
//   [inter mode NEARESTMV, mode_ctx 0: newmv=1, zeromv=1, refmv=0]
//                                              writeInterMode
// The single-block neighbor state is all-unavailable (above_mi = left_mi =
// null, up_available = left_available = 0, zero ref counts), which is what
// makes the mode context 0 and the three single-ref contexts 1. A fresh
// default InterFc is built here: the frame is primary_ref NONE with
// refresh_frame_context DISABLED, so frame 1 starts from the default CDFs.
// The per-TU coefficient chains follow the mode block (luma, U, V); this
// function emits only the mode block. a4c generalizes it to running InterFc
// and neighbor grids.
void writeForcedInterLeafSymbols(entropy::AomWriter* w, entropy::EcFrameContext* fc);

}  // namespace pipeline
