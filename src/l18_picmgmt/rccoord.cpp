// l18_picmgmt - resource_coordination_process.c port. See rccoord.h.
#include "rccoord.h"

namespace l18_picmgmt {

// quantizer_to_qindex (md_process.c:20-:23), mechanically transcribed; the
// test oracle diff-verifies against the reference file.
const std::uint8_t kQuantizerToQindex[64] = {
    0,   4,   8,   12,  16,  20,  24,  28,  32,  36,  40,  44,  48,  52,  56,  60,  64,  68,  72,  76,  80,  84,
    88,  92,  96,  100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144, 148, 152, 156, 160, 164, 168, 172,
    176, 180, 184, 188, 192, 196, 200, 204, 208, 212, 216, 220, 224, 228, 232, 236, 240, 244, 249, 255};

// DEFAULT_DELTA_Q_RES (definitions.h:1336).
static constexpr std::uint8_t kDefaultDeltaQRes = 1;

// assign_film_grain_random_seed (resource_coordination_process.c:310-:317).
void assignFilmGrainRandomSeed(RcCoordCarrier* pcs) {
    std::uint16_t* fgnRandomSeedPtr = &pcs->scsFilmGrainRandomSeed;
    pcs->frameHdrRandomSeed = *fgnRandomSeedPtr;
    *fgnRandomSeedPtr += 3381; // Changing random seed for film grain
    if (!(*fgnRandomSeedPtr)) { // Random seed should not be zero
        *fgnRandomSeedPtr += 7391;
    }
}

// get_delta_q_res (:319-:342).
std::uint8_t deltaQRes(std::uint8_t qp, bool enableVarianceBoost) {
    std::uint8_t res = kDefaultDeltaQRes;

    if (enableVarianceBoost) {
        // use the (sequence) qp value to determine delta_q_res
        std::uint8_t qindex = kQuantizerToQindex[qp];

        // determine delta_q_res based on qindex
        if (qindex >= 160) {
            res = 8;
        } else if (qindex >= 120) {
            res = 4;
        } else if (qindex >= 80) {
            res = 2;
        } else {
            res = kDefaultDeltaQRes;
        }
    }

    return res;
}

} // namespace l18_picmgmt
