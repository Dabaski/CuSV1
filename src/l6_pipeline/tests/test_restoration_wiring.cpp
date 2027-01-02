#include <doctest.h>

#include <restoration.h>
#include <header_symbols.h>
#include <restoration_wiring.h>
#include <restoration_emission.h>

#include <pipeline.h>  // rate_est.h macros come after the l10/l7 enumerators

#include <cstdint>
#include <cstring>
#include <vector>

// ---------------------------------------------------------------------------
// CDEF-4c-4c: the keyframe SB walk emits loop restoration when a
// KeyframeRestorationState is threaded in. Mirrors runWalk in
// test_p4_3_keyframe_grid.cpp: a 64x64 mono frame is one full 64x64 SB with a
// single 64-pixel restoration unit, so the walk must emit exactly the l7
// dispatcher bits for unit 0 and leave the frame's running refs equal to a
// direct loopRestorationWriteSbCoeffs emission of that unit. A missing or
// mis-ordered emission leaves refs zeroed (the oracle diverges).
// ---------------------------------------------------------------------------

static std::int32_t miSizeStandInWiring(int bsize, std::int32_t isWide) {
    (void)bsize;
    (void)isWide;
    return 16; // BLOCK_64X64 (bsize 18): 16 mi steps per side
}

TEST_CASE("encodeFrameKeyframeGridQ emits loop restoration when the state is active") {
    namespace R = l10_filters::restoration;
    const int W = 64, H = 64;
    REQUIRE(pipeline::keyframeGridGeometryValid(W, H, nullptr));
    const int leafCount = pipeline::keyframeGridLeafCount(W, H);
    const int cw = W / 2, ch = H / 2;

    pixels::Plane sY(W, H, 8), rY(W, H, 8);
    pixels::Plane sU(cw, ch, 8), sV(cw, ch, 8), rU(cw, ch, 8), rV(cw, ch, 8);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) sY.at(x, y) = static_cast<std::uint8_t>((x * 7 + y * 3) & 0xFF);

    // P3-9b: luma coefficient storage is 4096 int32 per leaf.
    std::vector<std::int32_t> coeffsY((std::size_t)leafCount * 4096, 0);
    std::vector<std::int32_t> coeffsU((std::size_t)leafCount * 1024, 0);
    std::vector<std::int32_t> coeffsV((std::size_t)leafCount * 1024, 0);
    std::vector<std::uint16_t> eobsY(leafCount, 0), eobsU(leafCount, 0), eobsV(leafCount, 0);
    std::vector<std::uint8_t> tile((std::size_t)W * H * 8 + 65536, 0);

    // Restoration state: luma WIENER, a single 64-pixel unit over the frame.
    R::SaverCm cm{};
    cm.frameWidth = W;
    cm.frameHeight = H;
    cm.superresUpscaledWidth = W;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;
    R::RestorationInfo rsi[3]{};
    rsi[0].restorationUnitSize = 64;
    rsi[0].unitsPerTile = 1;
    rsi[0].horzUnitsPerTile = 1;
    rsi[0].vertUnitsPerTile = 1;
    rsi[0].frameRestorationType = R::RESTORE_WIENER;
    // rsi[1], rsi[2] stay RESTORE_NONE (mono: no chroma restoration).

    entropy::RestorationUnitInfo units[1]{};
    units[0].restoration_type = entropy::HD_RESTORE_WIENER;
    units[0].wiener_info.vfilter[0] = 3;
    units[0].wiener_info.vfilter[1] = -2;
    units[0].wiener_info.hfilter[0] = 5;

    const entropy::RestorationUnitInfo* ui[3] = {&units[0], nullptr, nullptr};
    entropy::RestorationRunningRefs refs{};

    entropy::AomWriter w{};
    w.ec.buf = tile.data();
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));

    pipeline::KeyframeRestorationState rst{&cm, rsi, ui, &refs, &miSizeStandInWiring};
    pipeline::encodeFrameKeyframeGridQ(sY, sU, sV, rY, rU, rV, coeffsY.data(), coeffsU.data(),
                                       coeffsV.data(), eobsY.data(), eobsU.data(), eobsV.data(),
                                       /*qindex=*/100, &w, &fc, &naY, &naU, &naV,
                                       /*monochrome=*/1, /*lossless=*/0, &rst);

    // Oracle: the same unit emitted directly through the l7 dispatcher.
    entropy::AomWriter wb{};
    std::vector<std::uint8_t> bufB(512, 0);
    wb.ec.buf = bufB.data();
    entropy::odEcEncReset(&wb.ec);
    wb.allow_update_cdf = 0;
    wb.pos = 0;
    entropy::EcFrameContext fcB{};
    entropy::initDefaultEcFrameContext(&fcB, 0);
    entropy::RestorationRunningRefs refsB{};
    entropy::loopRestorationWriteSbCoeffs(entropy::HD_RESTORE_WIENER, &fcB, &refsB, &units[0], &wb, 0);

    // The walk's running refs must match the direct dispatcher emission.
    bool refsEqual = true;
    for (int i = 0; i < 8; ++i) {
        if (refs.wiener_info[0].vfilter[i] != refsB.wiener_info[0].vfilter[i]) refsEqual = false;
        if (refs.wiener_info[0].hfilter[i] != refsB.wiener_info[0].hfilter[i]) refsEqual = false;
    }
    CHECK(refsEqual);
}

// CDEF-4d R4b-1: the state builder the two-pass driver uses to turn the
// restorationDriveFrame search output into a KeyframeRestorationState for the
// keyframe walk. Per plane: a RESTORE_NONE plane gets a null unit_info slot;
// otherwise the l10 unit is converted (R4a) into the caller's dst buffer and
// the slot points at it. The caller owns dst[3] and ui[3]. RED:
// buildKeyframeRestorationState does not exist yet.
TEST_CASE("CDEF-4d buildKeyframeRestorationState builds the emission state from the search output") {
    namespace R = l10_filters::restoration;
    R::RestorationInfo rsi[3]{};
    rsi[0].restorationUnitSize = 64;
    rsi[0].unitsPerTile = 1;
    rsi[0].horzUnitsPerTile = 1;
    rsi[0].vertUnitsPerTile = 1;
    rsi[0].frameRestorationType = R::RESTORE_WIENER;
    // rsi[1], rsi[2] stay RESTORE_NONE.

    R::RestorationUnitInfo src[3]{};
    src[0].restoration_type = R::RESTORE_WIENER;
    src[0].wiener_info.vfilter[0] = 3;
    src[0].wiener_info.vfilter[1] = -2;
    src[0].wiener_info.hfilter[0] = 5;

    entropy::RestorationUnitInfo dst[3]{};
    const entropy::RestorationUnitInfo* ui[3] = {nullptr, nullptr, nullptr};
    R::SaverCm cm{};
    cm.frameWidth = 64;
    cm.frameHeight = 64;
    cm.superresUpscaledWidth = 64;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;
    entropy::RestorationRunningRefs refs{};

    pipeline::KeyframeRestorationState st{};
    pipeline::buildKeyframeRestorationState(rsi, src, dst, ui, &cm, &refs, &miSizeStandInWiring, &st);

    CHECK(st.cm == &cm);
    CHECK(st.rsi == rsi);
    CHECK(st.refs == &refs);
    CHECK(st.mi_size == &miSizeStandInWiring);
    CHECK(ui[0] == &dst[0]);
    CHECK(ui[1] == nullptr);
    CHECK(ui[2] == nullptr);
    CHECK(dst[0].restoration_type == entropy::HD_RESTORE_WIENER);
    CHECK(dst[0].wiener_info.vfilter[0] == 3);
    CHECK(dst[0].wiener_info.vfilter[1] == -2);
    CHECK(dst[0].wiener_info.hfilter[0] == 5);
}
