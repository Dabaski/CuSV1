#pragma once

#include <cstdint>

#include "entropy.h"
#include "inter_symbols.h"

namespace entropy {

// definitions.h:1334 (verbatim value): DELTA_Q_SMALL 3. DELTA_Q_PROBS is
// already carried by entropy.h (= DELTA_Q_SMALL, :1335); the symbol bound
// for the cdf row and the smallval gate both read this constant.
#define DELTA_Q_SMALL 3

// av1_write_delta_q_index (entropy_coding.c:3962-3979, 15-16 nb)
void writeDeltaQIndex(AomWriter* w, EcFrameContext* fc, std::int32_t delta_qindex);

// svt_av1_encode_dv (entropy_coding.c:4377-4395, 15-17 nb)
void encodeDv(AomWriter* w, const Mv* mv, const Mv* ref, NmvContext* mvctx);

// write_intrabc_info (entropy_coding.c:4401-4412, 9-12 nb). DEVIATION
// (named): the EcFrameContext walls - intrabc_cdf + ndvc - are threaded
// as parameters (the l7 intrabc_cdf/ndvc families cannot be added to the
// shared EcFrameContext surface without a struct-layout change across
// the layer; wall threading follows the neighbor-pattern precedent).
void writeIntrabcInfo(AomWriter* w, AomCdfProb* intrabc_cdf, NmvContext* ndvc,
                      int use_intrabc, const Mv* dv_ref, const Mv* mv);

// encode_intra_luma_mode_nonkey_av1 (entropy_coding.c:1046-1058, 10-11 nb).
// DEVIATION (named): the MbModeInfo/block_mi wall is threaded - the mode
// (the directional gate) and the Y-plane angle delta are carried
// separately from the luma_mode symbol (the reference keeps the three
// apart; the gate uses mbmi->block_mi.mode, the cdf row index uses the
// luma_mode parameter).
void writeIntraLumaModeNonkey(AomWriter* w, EcFrameContext* fc, BlockSize bsize,
                              PredictionMode mode, int angle_delta_y,
                              PredictionMode luma_mode);

}  // namespace entropy
