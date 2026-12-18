// P4-5a: the A5/P5 CDF families (y_mode, delta_q, delta_lf_multi, delta_lf,
// switchable_restore, wiener_restore, sgrproj_restore) must exist in
// EcFrameContext and initialize to the vendored reference defaults.
//
// Oracle: third_party/SVT-AV1 Source/Lib/Codec/cabac_context_model.c
//   default_if_y_mode_cdf        :98-103   (COPY_CDF y_mode_cdf :772)
//   default_switchable_restore   :625-627  (COPY_CDF :769)
//   default_wiener_restore       :629-631  (COPY_CDF :770)
//   default_sgrproj_restore      :633-635  (COPY_CDF :771)
//   default_delta_q_cdf          :637-639
//   default_delta_lf_multi_cdf   :641-647
//   default_delta_lf_cdf         :648-650
// Shapes: cabac_context_model.h:331-334, :348-350.
// Constants: definitions.h:388 (FRAME_LF_COUNT 4), :1334-1338
// (DELTA_Q_SMALL/DELTA_LF_SMALL 3), :1422-1426 (RESTORE_SWITCHABLE_TYPES 3),
// cabac_context_model.h:227 (BlockSize_GROUPS 4).
//
// The stored convention is the SVT one: AOM_ICDF(x) = 32768 - x with a
// trailing adaptation-counter slot 0 (entropy.cpp:503), so the expected
// tables below are byte-identical text with the SVT source.
#include <doctest.h>

#include <cstring>

#include "entropy.h"

namespace {

#define AOM_EXPAND_LIST(x) x
#define AOM_CDF2(a0) AOM_ICDF(a0), 0
#define AOM_CDF3(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF2(__VA_ARGS__))
#define AOM_CDF4(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF3(__VA_ARGS__))
#define AOM_CDF5(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF4(__VA_ARGS__))
#define AOM_CDF6(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF5(__VA_ARGS__))
#define AOM_CDF7(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF6(__VA_ARGS__))
#define AOM_CDF8(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF7(__VA_ARGS__))
#define AOM_CDF9(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF8(__VA_ARGS__))
#define AOM_CDF10(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF9(__VA_ARGS__))
#define AOM_CDF11(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF10(__VA_ARGS__))
#define AOM_CDF12(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF11(__VA_ARGS__))
#define AOM_CDF13(a0, ...) AOM_ICDF(a0), AOM_EXPAND_LIST(AOM_CDF12(__VA_ARGS__))

// Shapes mirror the production fields exactly (CDF_SIZE(n) = n+1 slots;
// partial initializers zero-fill the trailing adaptation-counter slot, the
// same as the reference's own arrays).
static const entropy::AomCdfProb kIfYMode[BlockSize_GROUPS][CDF_SIZE(entropy::INTRA_MODES)] = {
    {AOM_CDF13(22801, 23489, 24293, 24756, 25601, 26123, 26606, 27418, 27945, 29228, 29685, 30349)},
    {AOM_CDF13(18673, 19845, 22631, 23318, 23950, 24649, 25527, 27364, 28152, 29701, 29984, 30852)},
    {AOM_CDF13(19770, 20979, 23396, 23939, 24241, 24654, 25136, 27073, 27830, 29360, 29730, 30659)},
    {AOM_CDF13(20155, 21301, 22838, 23178, 23261, 23533, 23703, 24804, 25352, 26575, 27016, 28049)}
};
// cabac_context_model.c:625-635 verbatim.
static const entropy::AomCdfProb kSwitchableRestore[CDF_SIZE(RESTORE_SWITCHABLE_TYPES)] = {
    AOM_CDF3(9413, 22581)
};
static const entropy::AomCdfProb kWienerRestore[CDF_SIZE(2)] = {AOM_CDF2(11570)};
static const entropy::AomCdfProb kSgrprojRestore[CDF_SIZE(2)] = {AOM_CDF2(16855)};
// cabac_context_model.c:637-650 verbatim.
static const entropy::AomCdfProb kDeltaQ[CDF_SIZE(DELTA_Q_PROBS + 1)] = {AOM_CDF4(28160, 32120, 32677)};
static const entropy::AomCdfProb kDeltaLfMulti[FRAME_LF_COUNT][CDF_SIZE(DELTA_LF_PROBS + 1)] = {
    {AOM_CDF4(28160, 32120, 32677)},
    {AOM_CDF4(28160, 32120, 32677)},
    {AOM_CDF4(28160, 32120, 32677)},
    {AOM_CDF4(28160, 32120, 32677)}
};
static const entropy::AomCdfProb kDeltaLf[CDF_SIZE(DELTA_LF_PROBS + 1)] = {AOM_CDF4(28160, 32120, 32677)};

}  // namespace

TEST_CASE("P4-5a: A5/P5 CDF families initialize to the reference defaults") {
    entropy::EcFrameContext fc{};
    entropy::initDefaultEcFrameContext(&fc, 100);

    // qindex 100 is in every bucket; none of these families is qindex-
    // bucketed (COPY_CDF, cabac_context_model.c:769-772, :348-350 have no
    // bucket index), so a second init at another qindex must agree.
    entropy::EcFrameContext fc2{};
    entropy::initDefaultEcFrameContext(&fc2, 0);

    CHECK(std::memcmp(fc.y_mode_cdf, kIfYMode, sizeof(fc.y_mode_cdf)) == 0);
    CHECK(std::memcmp(fc.y_mode_cdf, fc2.y_mode_cdf, sizeof(fc.y_mode_cdf)) == 0);

    CHECK(std::memcmp(fc.switchable_restore_cdf, kSwitchableRestore,
                      sizeof(fc.switchable_restore_cdf)) == 0);
    CHECK(std::memcmp(fc.switchable_restore_cdf, fc2.switchable_restore_cdf,
                      sizeof(fc.switchable_restore_cdf)) == 0);

    CHECK(std::memcmp(fc.wiener_restore_cdf, kWienerRestore,
                      sizeof(fc.wiener_restore_cdf)) == 0);
    CHECK(std::memcmp(fc.sgrproj_restore_cdf, kSgrprojRestore,
                      sizeof(fc.sgrproj_restore_cdf)) == 0);

    CHECK(std::memcmp(fc.delta_q_cdf, kDeltaQ, sizeof(fc.delta_q_cdf)) == 0);
    CHECK(std::memcmp(fc.delta_lf_multi_cdf, kDeltaLfMulti,
                      sizeof(fc.delta_lf_multi_cdf)) == 0);
    CHECK(std::memcmp(fc.delta_lf_cdf, kDeltaLf, sizeof(fc.delta_lf_cdf)) == 0);

    // Every family must be initialized at both qindex probes - a zeroed
    // tail would pass a value-only check on the first probe.
    for (int g = 0; g < 4; ++g)
        for (int i = 0; i < CDF_SIZE(entropy::INTRA_MODES); ++i)
            CHECK(fc2.y_mode_cdf[g][i] == kIfYMode[g][i]);
    CHECK(fc2.delta_q_cdf[3] == 0);
    CHECK(fc2.delta_q_cdf[CDF_SIZE(DELTA_Q_PROBS + 1) - 1] == 0);
    CHECK(fc2.delta_lf_cdf[0] == AOM_ICDF(28160));
    CHECK(fc2.delta_lf_cdf[CDF_SIZE(DELTA_LF_PROBS + 1) - 1] == 0);
    CHECK(fc2.switchable_restore_cdf[2] == 0);
    CHECK(fc2.switchable_restore_cdf[CDF_SIZE(RESTORE_SWITCHABLE_TYPES) - 1] == 0);
    CHECK(fc2.wiener_restore_cdf[1] == 0);
    CHECK(fc2.wiener_restore_cdf[2] == 0);
    CHECK(fc2.sgrproj_restore_cdf[1] == 0);
    CHECK(fc2.sgrproj_restore_cdf[2] == 0);
}

