// l18_picmgmt - resource_coordination_process.c spans (RCCOORD).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/
// resource_coordination_process.c. The pure arithmetic is 1:1 over
// carriers; the mutex blocks (sc_buffer_mutex, total_number_of_shown_
// frames_mutex), the svt_av1_get_time wall-clock reads and the fifo
// posting inside the kernel driver are PARKED.
#pragma once

#include <cstdint>

namespace l18_picmgmt {

// The quantizer_to_qindex table (md_process.c:20-:23), duplicated from l15
// (l18 cannot link l15; the SYM1 precedent); diff-verified against the
// reference file by the test oracle.
extern const std::uint8_t kQuantizerToQindex[64];

// PictureParentControlSet + its scs, minimal carry for the film-grain seed
// walk: the scs's running seed and the frame header's consumed seed.
struct RcCoordCarrier {
    std::uint16_t scsFilmGrainRandomSeed; // scs->film_grain_random_seed
    std::uint16_t frameHdrRandomSeed;     // frm_hdr.film_grain_params.random_seed
};

// assign_film_grain_random_seed (resource_coordination_process.c:310-:317).
void assignFilmGrainRandomSeed(RcCoordCarrier* pcs);

// get_delta_q_res (:319-:342): the qindex ladder, gated on
// enable_variance_boost; DEFAULT_DELTA_Q_RES = 1 (definitions.h:1336).
std::uint8_t deltaQRes(std::uint8_t qp, bool enableVarianceBoost);

} // namespace l18_picmgmt
