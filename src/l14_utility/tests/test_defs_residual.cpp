// W20/A13 S5: definitions.h residual carry - the last two uncarried named
// surfaces of definitions.h: RasterScanCuIndex (definitions.h:2066-2153, the
// full 85-enumerator raster-scan index domain) and TXFM_CONTEXT
// (definitions.h:1354, the 1-byte txfm-partition-context alias).
// Coverage-only (W20/A13): nothing wires into the emission path. The port
// consumes the raster-scan positions as literal indices with citations (the
// 85-entry variance row at l9 analysis.h:1130 kSbVarRowEntries, the 64x64
// read at l9 analysis.cpp:1777, the ME sad fills at l5 me_drivers.cpp:856)
// and the txfm-partition context arrays as plain uint8 (l18 cdfavg.h:65);
// the named domains land here verbatim so the surface is complete.
#include <cstdint>

#include <doctest.h>

#include "defs.h"

TEST_CASE("RasterScanCuIndex enumerates the full 85-entry raster-scan domain") {
    // definitions.h:2066-2153 - verbatim ordinals, FULL enumeration (the
    // range-enumeration rule admits no spot-checked subset). Group layout
    // per the reference comment ":2067 2Nx2N [85 partitions]": one 64x64,
    // four 32x32, sixteen 16x16, sixty-four 8x8 = 85 entries (0..84). The
    // 85-entry row matches l9 analysis.h:1130 kSbVarRowEntries = 85.
    // 64x64 (1 entry, :2068).
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_64x64) == 0);
    // 32x32 (4 entries, :2069-2072).
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_32x32_0) == 1);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_32x32_1) == 2);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_32x32_2) == 3);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_32x32_3) == 4);
    // 16x16 (16 entries, :2073-2088).
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_0) == 5);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_1) == 6);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_2) == 7);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_3) == 8);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_4) == 9);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_5) == 10);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_6) == 11);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_7) == 12);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_8) == 13);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_9) == 14);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_10) == 15);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_11) == 16);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_12) == 17);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_13) == 18);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_14) == 19);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_16x16_15) == 20);
    // 8x8 (64 entries, :2089-2152).
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_0) == 21);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_1) == 22);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_2) == 23);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_3) == 24);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_4) == 25);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_5) == 26);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_6) == 27);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_7) == 28);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_8) == 29);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_9) == 30);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_10) == 31);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_11) == 32);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_12) == 33);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_13) == 34);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_14) == 35);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_15) == 36);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_16) == 37);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_17) == 38);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_18) == 39);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_19) == 40);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_20) == 41);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_21) == 42);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_22) == 43);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_23) == 44);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_24) == 45);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_25) == 46);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_26) == 47);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_27) == 48);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_28) == 49);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_29) == 50);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_30) == 51);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_31) == 52);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_32) == 53);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_33) == 54);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_34) == 55);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_35) == 56);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_36) == 57);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_37) == 58);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_38) == 59);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_39) == 60);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_40) == 61);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_41) == 62);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_42) == 63);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_43) == 64);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_44) == 65);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_45) == 66);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_46) == 67);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_47) == 68);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_48) == 69);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_49) == 70);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_50) == 71);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_51) == 72);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_52) == 73);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_53) == 74);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_54) == 75);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_55) == 76);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_56) == 77);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_57) == 78);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_58) == 79);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_59) == 80);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_60) == 81);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_61) == 82);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_62) == 83);
    CHECK(static_cast<int>(l14_utility::RASTER_SCAN_CU_INDEX_8x8_63) == 84);
}

TEST_CASE("TxfmContext is a 1-byte alias") {
    // definitions.h:1354 - typedef uint8_t TXFM_CONTEXT (the txfm-partition
    // context element type; the port carries the context COUNT as
    // l18 cdfavg.h:65 TXFM_PARTITION_CONTEXTS = ((TX_SIZES - 1) * 6 - 3)
    // and the arrays as plain uint8/int).
    CHECK(sizeof(l14_utility::TxfmContext) == 1);
}