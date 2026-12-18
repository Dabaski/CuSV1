// P2-14b: the GM parameter bit-cost + upscale transcription rows.
//
// gmGetParamsCost is svt_aom_gm_get_params_cost (global_me_cost.c:24-69)
// over the reference bit-count family svt_aom_count_primitive_subexpfin /
// recenter_finite_nonneg (entropy_coding.c:2841-2994). The expected values
// below are derived term by term from that reference formula:
//   countSigned(n, k, ref, v): ref += n-1, v += n-1, scaled_n = 2n-1,
//   recenter_finite_nonneg(scaled_n, ref, v), then the subexpfin counter
//   (1 prefix bit per level, b literal bits, quniform at the tail).
// Expected terms (n = GM_ALPHA_MAX+1 = 4097 for alpha, (1<<trans_bits)+1):
//   ROTZOOM model (-192512, 197632, 65478, 6968, -6968, 65478) vs IDENTITY:
//     a2: (65478>>1)-32768 = -29 vs 0    -> 9 bits
//     a3: 6968>>1 = 3484 vs 0            -> 22 bits
//     t0: -192512>>10 = -188 vs 0        -> 15 bits
//     t1: 197632>>10 = 193 vs 0          -> 15 bits
//     61 bits * (1 << AV1_PROB_COST_SHIFT=9) = 31232.
//   AFFINE model (10000, -20000, 66000, 1000, -500, 65000) vs IDENTITY:
//     15 + 17 + 15 + 17 + 7 + 9 = 80 bits -> 40960.
//   TRANSLATION model (-131072, -262144, 65536, 0, 0, 65536) vs IDENTITY:
//     trans-only bits 9 (allow_hp 1), prec diff 13: -16 vs 0 -> 7 bits,
//     -32 vs 0 -> 9 bits; 16 bits -> 8192.
//   IDENTITY: 0.
// upscaleWmParams is svt_aom_upscale_wm_params (global_me.c:305-318):
// clamp(wmmat[0/1] * scale_factor, GM_TRANS_MIN*GM_TRANS_DECODE_FACTOR,
// GM_TRANS_MAX*GM_TRANS_DECODE_FACTOR) = +-4096*1024 = +-4194304.
#include <doctest.h>

#include <cstdint>
#include <cstring>

#include "l17_inter_cost.h"
#include "warped_motion.h"

namespace {

l17_inter::WarpedMotionParams makeWm(l17_inter::TransformationType type, const std::int32_t m[6]) {
    l17_inter::WarpedMotionParams w = l17_inter::defaultWarpParams;
    w.wmtype = type;
    for (int i = 0; i < 6; ++i) w.wmmat[i] = m[i];
    return w;
}

const l17_inter::WarpedMotionParams kIdentity = l17_inter::defaultWarpParams;

}  // namespace

TEST_CASE("P2-14b gmGetParamsCost reference bit counts (ROTZOOM/AFFINE/TRANSLATION/IDENTITY)") {
    const std::int32_t rotzoom[6] = {-192512, 197632, 65478, 6968, -6968, 65478};
    const std::int32_t affine[6] = {10000, -20000, 66000, 1000, -500, 65000};
    const std::int32_t trans[6] = {-131072, -262144, 65536, 0, 0, 65536};
    const l17_inter::WarpedMotionParams rz = makeWm(l17_inter::Rotzoom, rotzoom);
    const l17_inter::WarpedMotionParams af = makeWm(l17_inter::Affine, affine);
    const l17_inter::WarpedMotionParams tr = makeWm(l17_inter::Translation, trans);
    CHECK(l17_inter::gmGetParamsCost(&rz, &kIdentity, 1) == 31232);
    CHECK(l17_inter::gmGetParamsCost(&af, &kIdentity, 1) == 40960);
    CHECK(l17_inter::gmGetParamsCost(&tr, &kIdentity, 1) == 8192);
    CHECK(l17_inter::gmGetParamsCost(&kIdentity, &kIdentity, 1) == 0);
}

TEST_CASE("P2-14b upscaleWmParams reference clamp (GM_TRANS_MIN/MAX * GM_TRANS_DECODE_FACTOR)") {
    const std::int32_t kLo = -(4096 * 1024);
    const std::int32_t kHi = 4096 * 1024;
    {
        std::int32_t m[6] = {1000000, -1000000, 65536, 0, 0, 65536};
        l17_inter::WarpedMotionParams w = makeWm(l17_inter::Rotzoom, m);
        l17_inter::upscaleWmParams(&w, 2);
        CHECK(w.wmmat[0] == 2000000);
        CHECK(w.wmmat[1] == -2000000);
        CHECK(w.wmmat[2] == 65536);  // only the translation terms scale
    }
    {
        std::int32_t m[6] = {3000000, -3000000, 65536, 0, 0, 65536};
        l17_inter::WarpedMotionParams w = makeWm(l17_inter::Rotzoom, m);
        l17_inter::upscaleWmParams(&w, 2);
        CHECK(w.wmmat[0] == kHi);
        CHECK(w.wmmat[1] == kLo);
    }
    {
        std::int32_t m[6] = {1000000, -1000000, 65536, 0, 0, 65536};
        l17_inter::WarpedMotionParams w = makeWm(l17_inter::Rotzoom, m);
        l17_inter::upscaleWmParams(&w, 4);
        CHECK(w.wmmat[0] == 4000000);
        CHECK(w.wmmat[1] == -4000000);
    }
    {
        std::int32_t m[6] = {2000000, -2000000, 65536, 0, 0, 65536};
        l17_inter::WarpedMotionParams w = makeWm(l17_inter::Rotzoom, m);
        l17_inter::upscaleWmParams(&w, 4);
        CHECK(w.wmmat[0] == kHi);
        CHECK(w.wmmat[1] == kLo);
    }
    {
        std::int32_t m[6] = {123456, -654321, 65536, 0, 0, 65536};
        l17_inter::WarpedMotionParams w = makeWm(l17_inter::Rotzoom, m);
        l17_inter::upscaleWmParams(&w, 1);
        CHECK(w.wmmat[0] == 123456);
        CHECK(w.wmmat[1] == -654321);
    }
}
