#include <doctest.h>

#include <restoration_emission.h>

// ---------------------------------------------------------------------------
// CDEF-4c-4b: the l6 composer mirroring entropy_coding.c:5440-:5463 (the
// restoration block of svt_aom_write_modes_sb) for ONE plane. It calls
// l10_filters::restoration::loopRestorationCornersInSb for the corners, reads
// rstride from rst_info.horzUnitsPerTile, casts the frame restoration type,
// and delegates the unit iteration + dispatch to l7
// writeLoopRestorationSbUnits (4c-4a). The test is discriminating: the
// geometry/mi_col mirror the l10 corners test's second SB (mi_col=16 ->
// rcol0=1 rcol1=2 -> runit_idx = 0 + 1 + 0*rstride = 1), so the composer must
// emit exactly the dispatcher bits for unit 1; a wrong mi coordinate, frame
// type, or unit index diverges in bits and running refs. Writer B composes the
// dispatcher for unit 1 directly.
// ---------------------------------------------------------------------------

static std::int32_t miSizeStandInL6(int bsize, std::int32_t isWide) {
    (void)bsize;
    (void)isWide;
    return 16; // BLOCK_64X64 (bsize 18): 16 mi steps per side
}

TEST_CASE("writeLoopRestorationSbPlane emits the overlapping unit for a Wiener frame") {
    namespace R = l10_filters::restoration;
    // Geometry mirrors the l10 corners test (200x80, unit 64, unscaled).
    R::SaverCm cm{};
    cm.frameWidth = 200;
    cm.frameHeight = 80;
    cm.superresUpscaledWidth = 200;
    cm.subsamplingX = 0;
    cm.subsamplingY = 0;
    cm.bitDepth = 8;
    R::RestorationInfo rsi{};
    rsi.restorationUnitSize = 64;
    rsi.unitsPerTile = 3;
    rsi.horzUnitsPerTile = 3;
    rsi.vertUnitsPerTile = 1;
    rsi.frameRestorationType = R::RESTORE_WIENER;

    // l7 units: distinct in-range taps per index so a wrong index is detectable.
    entropy::RestorationUnitInfo units[4]{};
    for (int i = 0; i < 4; ++i) {
        units[i].restoration_type = entropy::HD_RESTORE_WIENER;
        units[i].wiener_info.vfilter[0] = static_cast<std::int16_t>(i + 1);
        units[i].wiener_info.vfilter[1] = static_cast<std::int16_t>(-1 - i);
        units[i].wiener_info.hfilter[0] = static_cast<std::int16_t>(i + 2);
    }

    // Writer A: the composer at mi_col=16 (second SB) -> unit 1.
    entropy::AomWriter wa{};
    unsigned char bufA[512] = {0};
    wa.ec.buf = bufA;
    entropy::odEcEncReset(&wa.ec);
    wa.allow_update_cdf = 0;
    wa.pos = 0;
    entropy::EcFrameContext fca{};
    entropy::initDefaultEcFrameContext(&fca, 0);
    entropy::RestorationRunningRefs refsA{};
    pipeline::writeLoopRestorationSbPlane(rsi, cm, &fca, &refsA, units, /*plane=*/0, /*mi_row=*/0,
                                         /*mi_col=*/16, /*bsize=*/18, /*sb_size=*/18, &miSizeStandInL6, &wa);

    // Writer B: manual dispatcher composition for unit 1.
    entropy::AomWriter wb{};
    unsigned char bufB[512] = {0};
    wb.ec.buf = bufB;
    entropy::odEcEncReset(&wb.ec);
    wb.allow_update_cdf = 0;
    wb.pos = 0;
    entropy::EcFrameContext fcb{};
    entropy::initDefaultEcFrameContext(&fcb, 0);
    entropy::RestorationRunningRefs refsB{};
    entropy::loopRestorationWriteSbCoeffs(entropy::HD_RESTORE_WIENER, &fcb, &refsB, &units[1], &wb, 0);

    CHECK(entropy::odEcEncTell(&wa.ec) == entropy::odEcEncTell(&wb.ec));
    bool refsEqual = true;
    for (int i = 0; i < 8; ++i) {
        if (refsA.wiener_info[0].vfilter[i] != refsB.wiener_info[0].vfilter[i]) refsEqual = false;
        if (refsA.wiener_info[0].hfilter[i] != refsB.wiener_info[0].hfilter[i]) refsEqual = false;
    }
    CHECK(refsEqual);
    bool bufEqual = true;
    for (int i = 0; i < 512; ++i) {
        if (bufA[i] != bufB[i]) {
            bufEqual = false;
            break;
        }
    }
    CHECK(bufEqual);
}

// CDEF-4d R4a: the l10->entropy unit-info conversion the two-pass driver uses
// to feed the exposed restorationDriveFrame result into the 4c-4c emission.
// The two RestorationUnitInfo structs are field-identical (SgrprojInfo and the
// int16[8] WienerKernel taps match byte-for-byte); only the restoration_type
// enumerator name differs, so this is a copy plus an enum cast. RED:
// convertRestorationUnitInfo does not exist yet.
TEST_CASE("CDEF-4d convertRestorationUnitInfo copies the coefficients across namespaces") {
    namespace R = l10_filters::restoration;
    R::RestorationUnitInfo src{};
    src.restoration_type = R::RESTORE_WIENER;
    src.wiener_info.vfilter[0] = 3;
    src.wiener_info.vfilter[1] = -2;
    src.wiener_info.hfilter[0] = 5;
    src.sgrproj_info.ep = 7;
    src.sgrproj_info.xqd[0] = 11;
    src.sgrproj_info.xqd[1] = -13;
    const entropy::RestorationUnitInfo dst = pipeline::convertRestorationUnitInfo(src);
    CHECK(dst.restoration_type == entropy::HD_RESTORE_WIENER);
    CHECK(dst.wiener_info.vfilter[0] == 3);
    CHECK(dst.wiener_info.vfilter[1] == -2);
    CHECK(dst.wiener_info.hfilter[0] == 5);
    CHECK(dst.sgrproj_info.ep == 7);
    CHECK(dst.sgrproj_info.xqd[0] == 11);
    CHECK(dst.sgrproj_info.xqd[1] == -13);
}
