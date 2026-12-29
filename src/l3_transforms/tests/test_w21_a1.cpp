// W21/A1: the remaining A1 surface after TX1/TX2/TXH1/A1Q/A1R. One file per
// wave, one TEST_CASE group per slice, slices committed in order S1..S16.
//
// Slice S1 - the A1 tails:
//   get_txw_idx / get_txh_idx (inv_transforms.h:183-189)
//   svt_av1_inv_txfm2d_add_facade (inv_transforms.c:2581-2590)
//   svt_handle_transform{16x64,32x64,64x16,64x32,64x64}_N2_N4_c
//     (transforms.c:2672-2708)
//   svt_av1_quantize_fp_{32x32,64x64}_c (full_loop.c:420-461)
//
// Test-side transcription oracle (the RE2 house pattern): every expected value
// below is transcribed from the pinned reference text, NOT from the port:
//   third_party/SVT-AV1/Source/Lib/Codec/inv_transforms.h :183-189
//   third_party/SVT-AV1/Source/Lib/Codec/common_utils.c :125-133 (the log2
//     tables get_txw_idx/get_txh_idx subtract from)
//   third_party/SVT-AV1/Source/Lib/Codec/transforms.c :2672-2708
//   third_party/SVT-AV1/Source/Lib/Codec/full_loop.c :420-461
// PAIRED-METRIC CAVEAT: the facade/quantize fixtures pair against the LANDED
// TX1/TX2/A1Q surfaces (invTxfm2dAdd4x4..32x32, quantizeFp32x32/64x64), which
// are GATE-validated; a mutation in the new tail (wrong cfg size, wrong
// log_scale, skipped repack row) diverges from the landed twin and fails.

#include <doctest.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
#include <transform.h>
#include <transform_hbd.h>

namespace {

// ---------------------------------------------------------------------------
// oracle: the reference log2 tables (common_utils.c:125-133), transcribed
// ---------------------------------------------------------------------------
const std::int32_t kRefTxSizeWideLog2[19] = {2, 3, 4, 5, 6, 2, 3, 3, 4, 4, 5,
                                             5, 6, 2, 4, 3, 5, 4, 6};
const std::int32_t kRefTxSizeHighLog2[19] = {2, 3, 4, 5, 6, 3, 2, 4, 3, 5, 4,
                                             6, 5, 4, 2, 5, 3, 6, 4};

// ---------------------------------------------------------------------------
// S1.1 get_txw_idx / get_txh_idx (inv_transforms.h:183-189): the index into
// the [5][...] cos-bit / stage tables is the log2 width/height minus the 4x4
// base. Enumerated over ALL 19 TxSize values (range-enumeration rule).
// ---------------------------------------------------------------------------
TEST_CASE("w21s1 getTxwIdx/getTxhIdx over all 19 TxSize") {
    for (int i = 0; i < 19; ++i) {
        const auto size = static_cast<transforms::TxSize>(i);
        CAPTURE(i);
        CHECK(transforms::getTxwIdx(size) ==
              kRefTxSizeWideLog2[i] - kRefTxSizeWideLog2[0]);
        CHECK(transforms::getTxhIdx(size) ==
              kRefTxSizeHighLog2[i] - kRefTxSizeHighLog2[0]);
    }
    // structural absolutes: the 4x4 base is index 0 for both axes, the 64x64
    // square is index 4 (the [5][...] table row the cos-bit tabs index by)
    CHECK(transforms::getTxwIdx(transforms::TxSize::TX_4X4) == 0);
    CHECK(transforms::getTxhIdx(transforms::TxSize::TX_4X4) == 0);
    CHECK(transforms::getTxwIdx(transforms::TxSize::TX_64X64) == 4);
    CHECK(transforms::getTxhIdx(transforms::TxSize::TX_64X64) == 4);
    // a rectangular shape mixes the two: TX_4X8 is wide-log2 2, high-log2 3
    CHECK(transforms::getTxwIdx(transforms::TxSize::TX_4X8) == 0);
    CHECK(transforms::getTxhIdx(transforms::TxSize::TX_4X8) == 1);
}

// ---------------------------------------------------------------------------
// S1.2 svt_av1_inv_txfm2d_add_facade (inv_transforms.c:2581-2590): config +
// inv_txfm2d_add_c in one call. Paired against the landed square facades
// (invTxfm2dAdd4x4/8x8/16x16/32x32, TX2) which are the reference's own
// callers of this facade shape.
// ---------------------------------------------------------------------------
TEST_CASE("w21s1 invTxfmAddFacade pairs with the landed square facades") {
    // deterministic coefficient fixture: no RNG dependency, every position
    // non-zero so no eob/skip path can mask a config divergence
    std::vector<std::int32_t> coeffs(32 * 32);
    for (int i = 0; i < 32 * 32; ++i) {
        coeffs[i] = static_cast<std::int32_t>((i * 37) % 251) - 125;
    }

    struct SizeCase {
        transforms::TxSize size;
        std::uint32_t w;
        std::uint32_t h;
    };
    const SizeCase cases[] = {
        {transforms::TxSize::TX_4X4, 4, 4},   {transforms::TxSize::TX_8X8, 8, 8},
        {transforms::TxSize::TX_16X16, 16, 16},
        {transforms::TxSize::TX_32X32, 32, 32},
    };

    for (const auto& c : cases) {
        CAPTURE(static_cast<int>(c.size));
        for (int type = 0; type < 4; ++type) {
            const auto txType = static_cast<transforms::TxType>(type);
            if (!transforms::invTxfmSupported(c.size, txType)) {
                continue;
            }
            const std::uint32_t stride = c.w + 8;
            std::vector<std::uint8_t> dstA(stride * c.h, 100);
            std::vector<std::uint8_t> dstB(stride * c.h, 100);

            // the facade under test: config + core in one call, the port's
            // 8-bit in-place convention (the reference facade's uint16 r/w
            // twin is the landed TXH1 hbd chain); the caller allocates the
            // txfm buffer, the reference's own shape (inv_transforms.c:2581)
            std::vector<std::int32_t> buf(c.w * c.h + 2 * (c.w > c.h ? c.w : c.h));
            transforms::invTxfmAddFacade(coeffs.data(), dstB.data(), stride,
                                         buf.data(), txType, c.size);

            // the landed facade: config + core, the reference's own shape
            transforms::Txfm2dFlipCfg cfg;
            transforms::invTransformConfig(txType, c.size, cfg);
            transforms::invTxfm2dAddCore(coeffs.data(), dstA.data(), stride, cfg,
                                         buf.data());
            CHECK(dstB == dstA);
        }
    }
}

// ---------------------------------------------------------------------------
// S1.3 svt_handle_transform*_N2_N4_c (transforms.c:2672-2708): the N2/N4
// PF-shape repack family. 16x64/32x64 are the reference's no-ops ((void) +
// return 0); 64x16 repacks rows 1..15 of a 64-wide buffer into a 32-wide
// prefix; 64x32/64x64 repack rows 1..31.
// ---------------------------------------------------------------------------
TEST_CASE("w21s1 handle N2_N4 repack family") {
    // no-op shapes: buffer untouched, return 0
    {
        std::vector<std::int32_t> out(16 * 64);
        for (int i = 0; i < 16 * 64; ++i) {
            out[i] = i + 1;
        }
        const std::vector<std::int32_t> before = out;
        CHECK(transforms::handleTransform16x64N2N4(out.data()) == 0);
        CHECK(out == before);
        CHECK(transforms::handleTransform32x64N2N4(out.data()) == 0);
        CHECK(out == before);
    }
    // 64x16: rows 1..15 copied from stride 64 into stride 32 (transforms.c
    // :2682-2690); row 0 untouched
    {
        std::vector<std::int32_t> out(16 * 64, 0);
        for (int r = 0; r < 16; ++r) {
            for (int col = 0; col < 64; ++col) {
                out[r * 64 + col] = r * 1000 + col;
            }
        }
        CHECK(transforms::handleTransform64x16N2N4(out.data()) == 0);
        for (int r = 0; r < 16; ++r) {
            for (int col = 0; col < 32; ++col) {
                CAPTURE(r);
                CAPTURE(col);
                CHECK(out[r * 32 + col] == r * 1000 + col);
            }
        }
        // row 0 must NOT be repacked (the loop starts at row 1)
        for (int col = 0; col < 32; ++col) {
            CHECK(out[col] == col);
        }
    }
    // 64x32 and 64x64: rows 1..31 (transforms.c :2691-2708)
    {
        std::vector<std::int32_t> out(64 * 64, 0);
        for (int r = 0; r < 64; ++r) {
            for (int col = 0; col < 64; ++col) {
                out[r * 64 + col] = r * 97 + col;
            }
        }
        CHECK(transforms::handleTransform64x32N2N4(out.data()) == 0);
        for (int r = 1; r < 32; ++r) {
            for (int col = 0; col < 32; ++col) {
                CAPTURE(r);
                CHECK(out[r * 32 + col] == r * 97 + col);
            }
        }
        // row 0 of a 64x32 stays the identity prefix
        for (int col = 0; col < 32; ++col) {
            CHECK(out[col] == col);
        }
    }
    {
        std::vector<std::int32_t> out(64 * 64, 0);
        for (int r = 0; r < 64; ++r) {
            for (int col = 0; col < 64; ++col) {
                out[r * 64 + col] = r * 13 + col;
            }
        }
        CHECK(transforms::handleTransform64x64N2N4(out.data()) == 0);
        for (int r = 1; r < 32; ++r) {
            for (int col = 0; col < 32; ++col) {
                CAPTURE(r);
                CHECK(out[r * 32 + col] == r * 13 + col);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// S1.4 svt_av1_quantize_fp_{32x32,64x64}_c (full_loop.c:420-461): the
// log_scale-parameterized fp facades (1 for 32x32, 2 for 64x64) over the
// landed size-parameterized helper. Paired against the landed size wrappers
// (A1Q/L5/L9): same inputs must give byte-identical qcoeff/dqcoeff/eob.
// ---------------------------------------------------------------------------
TEST_CASE("w21s1 quantize fp 32x32/64x64 facades pair with the landed wrappers") {
    const std::int32_t qindex = 120;
    transforms::QuantTables tables;
    transforms::buildQuantTables(qindex, tables);

    std::vector<std::int16_t> scan32(1024), iscan32(1024);
    transforms::defaultScan32x32(scan32.data());
    transforms::defaultScan32x32(iscan32.data());
    std::vector<std::int32_t> coeff32(1024, 0);
    for (int i = 0; i < 1024; ++i) {
        coeff32[i] = static_cast<std::int32_t>((i * 53) % 401) - 200;
    }

    std::vector<std::int32_t> qA(1024, 0), dA(1024, 0), qB(1024, 0), dB(1024, 0);
    std::uint16_t eobA = 0, eobB = 0;
    transforms::quantizeFp32x32(coeff32.data(), tables, scan32.data(), qA.data(),
                                dA.data(), &eobA);
    transforms::quantizeFp32x32Facade(coeff32.data(), 1024, tables, scan32.data(),
                                      iscan32.data(), qB.data(), dB.data(),
                                      &eobB);
    CHECK(eobB == eobA);
    CHECK(qB == qA);
    CHECK(dB == dA);
    // the facade is not a no-op: with this fixture at least one coeff survives
    CHECK(eobA > 1);

    std::vector<std::int16_t> scan64(4096), iscan64(4096);
    transforms::defaultScan64x64(scan64.data());
    transforms::defaultScan64x64(iscan64.data());
    std::vector<std::int32_t> coeff64(4096, 0);
    for (int i = 0; i < 4096; ++i) {
        coeff64[i] = static_cast<std::int32_t>((i * 71) % 601) - 300;
    }
    std::vector<std::int32_t> qC(4096, 0), dC(4096, 0), qD(4096, 0), dD(4096, 0);
    std::uint16_t eobC = 0, eobD = 0;
    transforms::quantizeFp64x64(coeff64.data(), tables, scan64.data(), qC.data(),
                                dC.data(), &eobC);
    transforms::quantizeFp64x64Facade(coeff64.data(), 4096, tables, scan64.data(),
                                      iscan64.data(), qD.data(), dD.data(),
                                      &eobD);
    CHECK(eobD == eobC);
    CHECK(qD == qC);
    CHECK(dD == dC);
    CHECK(eobC > 1);
}

// ---------------------------------------------------------------------------
// W21/S2: the N2 PF-shape 1D kernels at 4x4/8x8. The N2 kernels are NOT the
// base kernels with a different tail (measured: fdct64 vs fdct64_N2 differ on
// 410 of 766 lines), so the oracle below is an independent transcription of
// the pinned reference bodies, not a call into the port:
//   third_party/SVT-AV1/Source/Lib/Codec/transforms.c :4379-4386 fidentity8_N2
//   :4387-4475 fadst8_new_N2, :4476-4537 fdct8_new_N2
//   :4538-4545 fidentity4_N2_c, :4546-4588 fadst4_new_N2, :4589-4609 fdct4_new_N2
// The oracles reuse only the GATE-validated landed primitives cospi13 /
// sinpi13 / halfBtf / roundShift (the cos_bit=13 rows the 4x4/8x8 passes use,
// fwd_cos_bit_row 13/13); every index, sign and ping-pong buffer assignment is
// transcribed from the reference text. FIXTURES: all-zero (the fadst4 early-
// out), single impulses at every position, ramps, and a signed pattern that
// exercises half_btf rounding in both directions.
// ---------------------------------------------------------------------------
namespace orc {
// The reference cospi_arr rows the N2 kernels index (svt_aom_eb_av1_cospi_arr_data,
// inv_transforms.c:3290; cos_bit_min = 10, row index = cos_bit - 10). Rows 0-3 =
// bits 10-13, the rows the N2 2D core's cfg cos_bit columns reach (fwd_cos_bit_*
// tables; the 16x16 row pass is 12, the 64x64 row pass 10, 32x32 is 12/12).
constexpr std::int32_t kCospiN2[4][64] = {
    {
        1024, 1024, 1023, 1021, 1019, 1016, 1013, 1009,
        1004, 999, 993, 987, 980, 972, 964, 955,
        946, 936, 926, 915, 903, 891, 878, 865,
        851, 837, 822, 807, 792, 775, 759, 742,
        724, 706, 688, 669, 650, 630, 610, 590,
        569, 548, 526, 505, 483, 460, 438, 415,
        392, 369, 345, 321, 297, 273, 249, 224,
        200, 175, 150, 125, 100, 75, 50, 25
    },
    {
        2048, 2047, 2046, 2042, 2038, 2033, 2026, 2018,
        2009, 1998, 1987, 1974, 1960, 1945, 1928, 1911,
        1892, 1872, 1851, 1829, 1806, 1782, 1757, 1730,
        1703, 1674, 1645, 1615, 1583, 1551, 1517, 1483,
        1448, 1412, 1375, 1338, 1299, 1260, 1220, 1179,
        1138, 1096, 1053, 1009, 965, 921, 876, 830,
        784, 737, 690, 642, 595, 546, 498, 449,
        400, 350, 301, 251, 201, 151, 100, 50
    },
    {
        4096, 4095, 4091, 4085, 4076, 4065, 4052, 4036,
        4017, 3996, 3973, 3948, 3920, 3889, 3857, 3822,
        3784, 3745, 3703, 3659, 3612, 3564, 3513, 3461,
        3406, 3349, 3290, 3229, 3166, 3102, 3035, 2967,
        2896, 2824, 2751, 2675, 2598, 2520, 2440, 2359,
        2276, 2191, 2106, 2019, 1931, 1842, 1751, 1660,
        1567, 1474, 1380, 1285, 1189, 1092, 995, 897,
        799, 700, 601, 501, 401, 301, 201, 101
    },
    {
        8192, 8190, 8182, 8170, 8153, 8130, 8103, 8071,
        8035, 7993, 7946, 7895, 7839, 7779, 7713, 7643,
        7568, 7489, 7405, 7317, 7225, 7128, 7027, 6921,
        6811, 6698, 6580, 6458, 6333, 6203, 6070, 5933,
        5793, 5649, 5501, 5351, 5197, 5040, 4880, 4717,
        4551, 4383, 4212, 4038, 3862, 3683, 3503, 3320,
        3135, 2948, 2760, 2570, 2378, 2185, 1990, 1795,
        1598, 1401, 1202, 1003, 803, 603, 402, 201
    },
};

const std::int32_t* cospiRowN2(int cosBit) { return kCospiN2[cosBit - 10]; }


// svt_av1_fidentity4_N2_c (transforms.c:4538-4545)
void fidentity4N2(const std::int32_t* input, std::int32_t* output,
                  const std::int8_t* stageRange) {
    (void)stageRange;
    output[0] = transforms::roundShift(static_cast<std::int64_t>(input[0]) * 5793, 12);
    output[1] = transforms::roundShift(static_cast<std::int64_t>(input[1]) * 5793, 12);
}

// svt_av1_fadst4_new_N2 (transforms.c:4546-4588)
void fadst4N2(const std::int32_t* input, std::int32_t* output, int bit) {
        std::int32_t x0 = input[0];
    std::int32_t x1 = input[1];
    std::int32_t x2 = input[2];
    std::int32_t x3 = input[3];
    if (!(x0 | x1 | x2 | x3)) {
        output[0] = output[1] = output[2] = output[3] = 0;
        return;
    }
    std::int32_t s0 = transforms::sinpi13(1) * x0;
    std::int32_t s2 = transforms::sinpi13(2) * x1;
    std::int32_t s4 = transforms::sinpi13(3) * x2;
    std::int32_t s5 = transforms::sinpi13(4) * x3;
    std::int32_t s7 = x0 + x1;
    s7 = s7 - x3;
    x0 = s0 + s2;
    std::int32_t x1o = transforms::sinpi13(3) * s7;
    x0 = x0 + s5;
    s0 = x0 + s4;
    output[0] = transforms::roundShift(s0, bit);
    output[1] = transforms::roundShift(x1o, bit);
}

// svt_av1_fdct4_new_N2 (transforms.c:4589-4609)
void fdct4N2(const std::int32_t* input, std::int32_t* output, int cosBit) {
        std::int32_t step[4];
    step[0] = input[0] + input[3];
    step[1] = input[1] + input[2];
    step[2] = -input[2] + input[1];
    step[3] = -input[3] + input[0];
    output[0] = transforms::halfBtf(cospiRowN2(cosBit)[32], step[0], cospiRowN2(cosBit)[32], step[1], cosBit);
    output[1] = transforms::halfBtf(cospiRowN2(cosBit)[48], step[2], cospiRowN2(cosBit)[16], step[3], cosBit);
}

// svt_av1_fidentity8_N2_c (transforms.c:4379-4386)
void fidentity8N2(const std::int32_t* input, std::int32_t* output) {
    for (int32_t i = 0; i < 4; ++i) {
        output[i] = input[i] * 2;
    }
}

// svt_av1_fadst8_new_N2 (transforms.c:4387-4475)
void fadst8N2(const std::int32_t* input, std::int32_t* output, int cosBit) {
        std::int32_t step[8];
    // stage 1
    output[0] = input[0];
    output[1] = -input[7];
    output[2] = -input[3];
    output[3] = input[4];
    output[4] = -input[1];
    output[5] = input[6];
    output[6] = input[2];
    output[7] = -input[5];
    // stage 2
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0];
        step[1] = bf0[1];
        step[2] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[2], cospiRowN2(cosBit)[32], bf0[3], cosBit);
        step[3] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[2], -cospiRowN2(cosBit)[32], bf0[3], cosBit);
        step[4] = bf0[4];
        step[5] = bf0[5];
        step[6] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[6], cospiRowN2(cosBit)[32], bf0[7], cosBit);
        step[7] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[6], -cospiRowN2(cosBit)[32], bf0[7], cosBit);
    }
    // stage 3
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0] + bf0[2];
        output[1] = bf0[1] + bf0[3];
        output[2] = bf0[0] - bf0[2];
        output[3] = bf0[1] - bf0[3];
        output[4] = bf0[4] + bf0[6];
        output[5] = bf0[5] + bf0[7];
        output[6] = bf0[4] - bf0[6];
        output[7] = bf0[5] - bf0[7];
    }
    // stage 4
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0];
        step[1] = bf0[1];
        step[2] = bf0[2];
        step[3] = bf0[3];
        step[4] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[4], cospiRowN2(cosBit)[48], bf0[5], cosBit);
        step[5] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[4], -cospiRowN2(cosBit)[16], bf0[5], cosBit);
        step[6] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[6], cospiRowN2(cosBit)[16], bf0[7], cosBit);
        step[7] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[6], cospiRowN2(cosBit)[48], bf0[7], cosBit);
    }
    // stage 5
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0] + bf0[4];
        output[1] = bf0[1] + bf0[5];
        output[2] = bf0[2] + bf0[6];
        output[3] = bf0[3] + bf0[7];
        output[4] = bf0[0] - bf0[4];
        output[5] = bf0[1] - bf0[5];
        output[6] = bf0[2] - bf0[6];
        output[7] = bf0[3] - bf0[7];
    }
    // stage 6
    {
        const std::int32_t* bf0 = output;
        step[1] = transforms::halfBtf(cospiRowN2(cosBit)[60], bf0[0], -cospiRowN2(cosBit)[4], bf0[1], cosBit);
        step[3] = transforms::halfBtf(cospiRowN2(cosBit)[44], bf0[2], -cospiRowN2(cosBit)[20], bf0[3], cosBit);
        step[4] = transforms::halfBtf(cospiRowN2(cosBit)[36], bf0[4], cospiRowN2(cosBit)[28], bf0[5], cosBit);
        step[6] = transforms::halfBtf(cospiRowN2(cosBit)[52], bf0[6], cospiRowN2(cosBit)[12], bf0[7], cosBit);
    }
    // stage 7
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[1];
        output[1] = bf0[6];
        output[2] = bf0[3];
        output[3] = bf0[4];
    }
}

// svt_av1_fdct8_new_N2 (transforms.c:4476-4537)
void fdct8N2(const std::int32_t* input, std::int32_t* output, int cosBit) {
        std::int32_t step[8];
    // stage 1
    output[0] = input[0] + input[7];
    output[1] = input[1] + input[6];
    output[2] = input[2] + input[5];
    output[3] = input[3] + input[4];
    output[4] = -input[4] + input[3];
    output[5] = -input[5] + input[2];
    output[6] = -input[6] + input[1];
    output[7] = -input[7] + input[0];
    // stage 2
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0] + bf0[3];
        step[1] = bf0[1] + bf0[2];
        step[2] = -bf0[2] + bf0[1];
        step[3] = -bf0[3] + bf0[0];
        step[4] = bf0[4];
        step[5] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[5], cospiRowN2(cosBit)[32], bf0[6], cosBit);
        step[6] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[6], cospiRowN2(cosBit)[32], bf0[5], cosBit);
        step[7] = bf0[7];
    }
    // stage 3
    {
        const std::int32_t* bf0 = step;
        output[0] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[0], cospiRowN2(cosBit)[32], bf0[1], cosBit);
        output[2] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[2], cospiRowN2(cosBit)[16], bf0[3], cosBit);
        output[4] = bf0[4] + bf0[5];
        output[5] = -bf0[5] + bf0[4];
        output[6] = -bf0[6] + bf0[7];
        output[7] = bf0[7] + bf0[6];
    }
    // stage 4
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0];
        step[2] = bf0[2];
        step[4] = transforms::halfBtf(cospiRowN2(cosBit)[56], bf0[4], cospiRowN2(cosBit)[8], bf0[7], cosBit);
        step[6] = transforms::halfBtf(cospiRowN2(cosBit)[24], bf0[6], -cospiRowN2(cosBit)[40], bf0[5], cosBit);
    }
    // stage 5
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0];
        output[1] = bf0[4];
        output[2] = bf0[2];
        output[3] = bf0[6];
    }
}

}  // namespace orc

// the four fixture families shared by the S2 kernels
struct Fixture4 {
    std::int32_t in[4];
};
const Fixture4 kFix4[] = {
    {{0, 0, 0, 0}},
    {{1, 0, 0, 0}},
    {{0, 1, 0, 0}},
    {{0, 0, 1, 0}},
    {{0, 0, 0, 1}},
    {{1, 2, 3, 4}},
    {{4, 3, 2, 1}},
    {{-1024, 511, -256, 1000}},
    {{12345, -12345, 0, 999}},
};
struct Fixture8 {
    std::int32_t in[8];
};
const Fixture8 kFix8[] = {
    {{0, 0, 0, 0, 0, 0, 0, 0}},
    {{1, 0, 0, 0, 0, 0, 0, 0}},
    {{0, 0, 0, 1, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 1}},
    {{1, 2, 3, 4, 5, 6, 7, 8}},
    {{8, 7, 6, 5, 4, 3, 2, 1}},
    {{-2048, 1023, -512, 256, -128, 64, -32, 16}},
    {{12345, -12345, 111, -111, 0, 4096, -4096, 7}},
};

TEST_CASE("w21s2 N2 4x4 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[2] = {13, 13};
    for (const auto& f : kFix4) {
        CAPTURE(f.in[0]);
        CAPTURE(f.in[1]);
        CAPTURE(f.in[2]);
        CAPTURE(f.in[3]);
        // fadst4_new_N2's all-zero early return writes output[0..3] even
        // though the non-zero path writes only 2 slots (reference
        // transforms.c:4559-4561). The 2-element arrays used here were
        // overwritten by the zero fixture (ASan stack-buffer-overflow,
        // 2026-12-25); allocate the 4 slots the reference itself touches.
        std::int32_t port[4] = {0x5a5a5a5a, 0x5a5a5a5a, 0, 0};
        std::int32_t ident[4] = {0, 0, 0, 0};
        orc::fidentity4N2(f.in, ident, stageRange);
        transforms::fidentity4N2(f.in, port, 13, stageRange);
        CHECK(port[0] == ident[0]);
        CHECK(port[1] == ident[1]);
        std::int32_t adst[4] = {0, 0, 0, 0};
        orc::fadst4N2(f.in, adst, 13);
        transforms::fadst4N2(f.in, port, 13, stageRange);
        CHECK(port[0] == adst[0]);
        CHECK(port[1] == adst[1]);
        std::int32_t dct[4] = {0, 0, 0, 0};
        orc::fdct4N2(f.in, dct, 13);
        transforms::fdct4N2(f.in, port, 13, stageRange);
        CHECK(port[0] == dct[0]);
        CHECK(port[1] == dct[1]);
    }
}

TEST_CASE("w21s2 N2 8x8 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[2] = {13, 13};
    for (const auto& f : kFix8) {
        CAPTURE(f.in[0]);
        CAPTURE(f.in[3]);
        CAPTURE(f.in[7]);
        std::int32_t port[8] = {0};
        std::int32_t expect[8] = {0};
        // fidentity8 writes only the first 4 slots
        std::int32_t ident[4] = {0, 0, 0, 0};
        orc::fidentity8N2(f.in, ident);
        transforms::fidentity8N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 4; ++i) {
            CHECK(port[i] == ident[i]);
        }
        orc::fdct8N2(f.in, expect, 13);
        transforms::fdct8N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 8; ++i) {
            CAPTURE(i);
            CHECK(port[i] == expect[i]);
        }
        orc::fadst8N2(f.in, expect, 13);
        transforms::fadst8N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 8; ++i) {
            CAPTURE(i);
            CHECK(port[i] == expect[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S3: the N2 PF-shape 1D kernels at 16x16. Independent transcriptions of
// the pinned reference bodies:
//   third_party/SVT-AV1/Source/Lib/Codec/transforms.c :4059-4067 fidentity16_N2
//   :4068-4249 fadst16_new_N2, :4250-4377 fdct16_new_N2
// Note the reference fadst16_new_N2 indexes cospi_arr (not sinpi) - the N2
// ADST factorization is its own; transcribed exactly as written.
// ---------------------------------------------------------------------------
namespace orc {

// svt_av1_fidentity16_N2_c (transforms.c:4059-4067)
void fidentity16N2(const std::int32_t* input, std::int32_t* output) {
    for (std::int32_t i = 0; i < 8; ++i) {
        output[i] = transforms::roundShift(
            static_cast<std::int64_t>(input[i]) * 2 * 5793, 12);
    }
}

// svt_av1_fadst16_new_N2 (transforms.c:4068-4249)
void fadst16N2(const std::int32_t* input, std::int32_t* output, int cosBit) {
        std::int32_t step[16];
    // stage 1
    output[0] = input[0];
    output[1] = -input[15];
    output[2] = -input[7];
    output[3] = input[8];
    output[4] = -input[3];
    output[5] = input[12];
    output[6] = input[4];
    output[7] = -input[11];
    output[8] = -input[1];
    output[9] = input[14];
    output[10] = input[6];
    output[11] = -input[9];
    output[12] = input[2];
    output[13] = -input[13];
    output[14] = -input[5];
    output[15] = input[10];
    // stage 2
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0];
        step[1] = bf0[1];
        step[2] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[2], cospiRowN2(cosBit)[32], bf0[3], cosBit);
        step[3] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[2], -cospiRowN2(cosBit)[32], bf0[3], cosBit);
        step[4] = bf0[4];
        step[5] = bf0[5];
        step[6] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[6], cospiRowN2(cosBit)[32], bf0[7], cosBit);
        step[7] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[6], -cospiRowN2(cosBit)[32], bf0[7], cosBit);
        step[8] = bf0[8];
        step[9] = bf0[9];
        step[10] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[10], cospiRowN2(cosBit)[32], bf0[11], cosBit);
        step[11] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[10], -cospiRowN2(cosBit)[32], bf0[11], cosBit);
        step[12] = bf0[12];
        step[13] = bf0[13];
        step[14] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[14], cospiRowN2(cosBit)[32], bf0[15], cosBit);
        step[15] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[14], -cospiRowN2(cosBit)[32], bf0[15], cosBit);
    }
    // stage 3
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0] + bf0[2];
        output[1] = bf0[1] + bf0[3];
        output[2] = bf0[0] - bf0[2];
        output[3] = bf0[1] - bf0[3];
        output[4] = bf0[4] + bf0[6];
        output[5] = bf0[5] + bf0[7];
        output[6] = bf0[4] - bf0[6];
        output[7] = bf0[5] - bf0[7];
        output[8] = bf0[8] + bf0[10];
        output[9] = bf0[9] + bf0[11];
        output[10] = bf0[8] - bf0[10];
        output[11] = bf0[9] - bf0[11];
        output[12] = bf0[12] + bf0[14];
        output[13] = bf0[13] + bf0[15];
        output[14] = bf0[12] - bf0[14];
        output[15] = bf0[13] - bf0[15];
    }
    // stage 4
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0];
        step[1] = bf0[1];
        step[2] = bf0[2];
        step[3] = bf0[3];
        step[4] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[4], cospiRowN2(cosBit)[48], bf0[5], cosBit);
        step[5] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[4], -cospiRowN2(cosBit)[16], bf0[5], cosBit);
        step[6] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[6], cospiRowN2(cosBit)[16], bf0[7], cosBit);
        step[7] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[6], cospiRowN2(cosBit)[48], bf0[7], cosBit);
        step[8] = bf0[8];
        step[9] = bf0[9];
        step[10] = bf0[10];
        step[11] = bf0[11];
        step[12] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[12], cospiRowN2(cosBit)[48], bf0[13], cosBit);
        step[13] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[12], -cospiRowN2(cosBit)[16], bf0[13], cosBit);
        step[14] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[14], cospiRowN2(cosBit)[16], bf0[15], cosBit);
        step[15] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[14], cospiRowN2(cosBit)[48], bf0[15], cosBit);
    }
    // stage 5
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0] + bf0[4];
        output[1] = bf0[1] + bf0[5];
        output[2] = bf0[2] + bf0[6];
        output[3] = bf0[3] + bf0[7];
        output[4] = bf0[0] - bf0[4];
        output[5] = bf0[1] - bf0[5];
        output[6] = bf0[2] - bf0[6];
        output[7] = bf0[3] - bf0[7];
        output[8] = bf0[8] + bf0[12];
        output[9] = bf0[9] + bf0[13];
        output[10] = bf0[10] + bf0[14];
        output[11] = bf0[11] + bf0[15];
        output[12] = bf0[8] - bf0[12];
        output[13] = bf0[9] - bf0[13];
        output[14] = bf0[10] - bf0[14];
        output[15] = bf0[11] - bf0[15];
    }
    // stage 6
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0];
        step[1] = bf0[1];
        step[2] = bf0[2];
        step[3] = bf0[3];
        step[4] = bf0[4];
        step[5] = bf0[5];
        step[6] = bf0[6];
        step[7] = bf0[7];
        step[8] = transforms::halfBtf(cospiRowN2(cosBit)[8], bf0[8], cospiRowN2(cosBit)[56], bf0[9], cosBit);
        step[9] = transforms::halfBtf(cospiRowN2(cosBit)[56], bf0[8], -cospiRowN2(cosBit)[8], bf0[9], cosBit);
        step[10] = transforms::halfBtf(cospiRowN2(cosBit)[40], bf0[10], cospiRowN2(cosBit)[24], bf0[11], cosBit);
        step[11] = transforms::halfBtf(cospiRowN2(cosBit)[24], bf0[10], -cospiRowN2(cosBit)[40], bf0[11], cosBit);
        step[12] = transforms::halfBtf(-cospiRowN2(cosBit)[56], bf0[12], cospiRowN2(cosBit)[8], bf0[13], cosBit);
        step[13] = transforms::halfBtf(cospiRowN2(cosBit)[8], bf0[12], cospiRowN2(cosBit)[56], bf0[13], cosBit);
        step[14] = transforms::halfBtf(-cospiRowN2(cosBit)[24], bf0[14], cospiRowN2(cosBit)[40], bf0[15], cosBit);
        step[15] = transforms::halfBtf(cospiRowN2(cosBit)[40], bf0[14], cospiRowN2(cosBit)[24], bf0[15], cosBit);
    }
    // stage 7
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0] + bf0[8];
        output[1] = bf0[1] + bf0[9];
        output[2] = bf0[2] + bf0[10];
        output[3] = bf0[3] + bf0[11];
        output[4] = bf0[4] + bf0[12];
        output[5] = bf0[5] + bf0[13];
        output[6] = bf0[6] + bf0[14];
        output[7] = bf0[7] + bf0[15];
        output[8] = bf0[0] - bf0[8];
        output[9] = bf0[1] - bf0[9];
        output[10] = bf0[2] - bf0[10];
        output[11] = bf0[3] - bf0[11];
        output[12] = bf0[4] - bf0[12];
        output[13] = bf0[5] - bf0[13];
        output[14] = bf0[6] - bf0[14];
        output[15] = bf0[7] - bf0[15];
    }
    // stage 8
    {
        const std::int32_t* bf0 = output;
        step[1] = transforms::halfBtf(cospiRowN2(cosBit)[62], bf0[0], -cospiRowN2(cosBit)[2], bf0[1], cosBit);
        step[3] = transforms::halfBtf(cospiRowN2(cosBit)[54], bf0[2], -cospiRowN2(cosBit)[10], bf0[3], cosBit);
        step[5] = transforms::halfBtf(cospiRowN2(cosBit)[46], bf0[4], -cospiRowN2(cosBit)[18], bf0[5], cosBit);
        step[7] = transforms::halfBtf(cospiRowN2(cosBit)[38], bf0[6], -cospiRowN2(cosBit)[26], bf0[7], cosBit);
        step[8] = transforms::halfBtf(cospiRowN2(cosBit)[34], bf0[8], cospiRowN2(cosBit)[30], bf0[9], cosBit);
        step[10] = transforms::halfBtf(cospiRowN2(cosBit)[42], bf0[10], cospiRowN2(cosBit)[22], bf0[11], cosBit);
        step[12] = transforms::halfBtf(cospiRowN2(cosBit)[50], bf0[12], cospiRowN2(cosBit)[14], bf0[13], cosBit);
        step[14] = transforms::halfBtf(cospiRowN2(cosBit)[58], bf0[14], cospiRowN2(cosBit)[6], bf0[15], cosBit);
    }
    // stage 9
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[1];
        output[1] = bf0[14];
        output[2] = bf0[3];
        output[3] = bf0[12];
        output[4] = bf0[5];
        output[5] = bf0[10];
        output[6] = bf0[7];
        output[7] = bf0[8];
    }
}

// svt_av1_fdct16_new_N2 (transforms.c:4250-4377)
void fdct16N2(const std::int32_t* input, std::int32_t* output, int cosBit) {
        std::int32_t step[16];
    // stage 1
    output[0] = input[0] + input[15];
    output[1] = input[1] + input[14];
    output[2] = input[2] + input[13];
    output[3] = input[3] + input[12];
    output[4] = input[4] + input[11];
    output[5] = input[5] + input[10];
    output[6] = input[6] + input[9];
    output[7] = input[7] + input[8];
    output[8] = -input[8] + input[7];
    output[9] = -input[9] + input[6];
    output[10] = -input[10] + input[5];
    output[11] = -input[11] + input[4];
    output[12] = -input[12] + input[3];
    output[13] = -input[13] + input[2];
    output[14] = -input[14] + input[1];
    output[15] = -input[15] + input[0];
    // stage 2
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0] + bf0[7];
        step[1] = bf0[1] + bf0[6];
        step[2] = bf0[2] + bf0[5];
        step[3] = bf0[3] + bf0[4];
        step[4] = -bf0[4] + bf0[3];
        step[5] = -bf0[5] + bf0[2];
        step[6] = -bf0[6] + bf0[1];
        step[7] = -bf0[7] + bf0[0];
        step[8] = bf0[8];
        step[9] = bf0[9];
        step[10] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[10], cospiRowN2(cosBit)[32], bf0[13], cosBit);
        step[11] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[11], cospiRowN2(cosBit)[32], bf0[12], cosBit);
        step[12] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[12], cospiRowN2(cosBit)[32], bf0[11], cosBit);
        step[13] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[13], cospiRowN2(cosBit)[32], bf0[10], cosBit);
        step[14] = bf0[14];
        step[15] = bf0[15];
    }
    // stage 3
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0] + bf0[3];
        output[1] = bf0[1] + bf0[2];
        output[2] = -bf0[2] + bf0[1];
        output[3] = -bf0[3] + bf0[0];
        output[4] = bf0[4];
        output[5] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[5], cospiRowN2(cosBit)[32], bf0[6], cosBit);
        output[6] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[6], cospiRowN2(cosBit)[32], bf0[5], cosBit);
        output[7] = bf0[7];
        output[8] = bf0[8] + bf0[11];
        output[9] = bf0[9] + bf0[10];
        output[10] = -bf0[10] + bf0[9];
        output[11] = -bf0[11] + bf0[8];
        output[12] = -bf0[12] + bf0[15];
        output[13] = -bf0[13] + bf0[14];
        output[14] = bf0[14] + bf0[13];
        output[15] = bf0[15] + bf0[12];
    }
    // stage 4
    {
        const std::int32_t* bf0 = output;
        step[0] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[0], cospiRowN2(cosBit)[32], bf0[1], cosBit);
        step[2] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[2], cospiRowN2(cosBit)[16], bf0[3], cosBit);
        step[4] = bf0[4] + bf0[5];
        step[5] = -bf0[5] + bf0[4];
        step[6] = -bf0[6] + bf0[7];
        step[7] = bf0[7] + bf0[6];
        step[8] = bf0[8];
        step[9] = transforms::halfBtf(-cospiRowN2(cosBit)[16], bf0[9], cospiRowN2(cosBit)[48], bf0[14], cosBit);
        step[10] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[10], -cospiRowN2(cosBit)[16], bf0[13], cosBit);
        step[11] = bf0[11];
        step[12] = bf0[12];
        step[13] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[13], -cospiRowN2(cosBit)[16], bf0[10], cosBit);
        step[14] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[14], cospiRowN2(cosBit)[48], bf0[9], cosBit);
        step[15] = bf0[15];
    }
    // stage 5
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0];
        output[2] = bf0[2];
        output[4] = transforms::halfBtf(cospiRowN2(cosBit)[56], bf0[4], cospiRowN2(cosBit)[8], bf0[7], cosBit);
        output[6] = transforms::halfBtf(cospiRowN2(cosBit)[24], bf0[6], -cospiRowN2(cosBit)[40], bf0[5], cosBit);
        output[8] = bf0[8] + bf0[9];
        output[9] = -bf0[9] + bf0[8];
        output[10] = -bf0[10] + bf0[11];
        output[11] = bf0[11] + bf0[10];
        output[12] = bf0[12] + bf0[13];
        output[13] = -bf0[13] + bf0[12];
        output[14] = -bf0[14] + bf0[15];
        output[15] = bf0[15] + bf0[14];
    }
    // stage 6
    {
        const std::int32_t* bf0 = output;
        step[0] = bf0[0];
        step[2] = bf0[2];
        step[4] = bf0[4];
        step[6] = bf0[6];
        step[8] = transforms::halfBtf(cospiRowN2(cosBit)[60], bf0[8], cospiRowN2(cosBit)[4], bf0[15], cosBit);
        step[10] = transforms::halfBtf(cospiRowN2(cosBit)[44], bf0[10], cospiRowN2(cosBit)[20], bf0[13], cosBit);
        step[12] = transforms::halfBtf(cospiRowN2(cosBit)[12], bf0[12], -cospiRowN2(cosBit)[52], bf0[11], cosBit);
        step[14] = transforms::halfBtf(cospiRowN2(cosBit)[28], bf0[14], -cospiRowN2(cosBit)[36], bf0[9], cosBit);
    }
    // stage 7
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0];
        output[1] = bf0[8];
        output[2] = bf0[4];
        output[3] = bf0[12];
        output[4] = bf0[2];
        output[5] = bf0[10];
        output[6] = bf0[6];
        output[7] = bf0[14];
    }
}

}  // namespace orc

struct Fixture16 {
    std::int32_t in[16];
};
const Fixture16 kFix16[] = {
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0}},
    {{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}},
    {{16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1}},
    {{-4096, 2047, -1024, 512, -256, 128, -64, 32, -16, 8, -4, 2, -1, 1, 0, 12345}},
    {{12345, -12345, 999, -999, 0, 4096, -4096, 7, -7, 100, -100, 55, -55, 3, -3, 1}},
};

TEST_CASE("w21s3 N2 16x16 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[2] = {13, 13};
    for (const auto& f : kFix16) {
        CAPTURE(f.in[0]);
        CAPTURE(f.in[7]);
        CAPTURE(f.in[15]);
        std::int32_t port[16] = {0};
        std::int32_t expect[16] = {0};
        // fidentity16 writes only the first 8 slots
        std::int32_t ident[8] = {0};
        orc::fidentity16N2(f.in, ident);
        transforms::fidentity16N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 8; ++i) {
            CAPTURE(i);
            CHECK(port[i] == ident[i]);
        }
        orc::fdct16N2(f.in, expect, 13);
        transforms::fdct16N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 8; ++i) {
            CAPTURE(i);
            CHECK(port[i] == expect[i]);
        }
        orc::fadst16N2(f.in, expect, 13);
        transforms::fadst16N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 8; ++i) {
            CAPTURE(i);
            CHECK(port[i] == expect[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S4: the N2 PF-shape 1D kernels at 32x32. Independent transcriptions of
// the pinned reference bodies:
//   third_party/SVT-AV1/Source/Lib/Codec/transforms.c :4610-4895 fdct32_new_N2
//   :4896-4903 fidentity32_N2_c
// Note fidentity32_N2 is input*4 (NOT the sqrt2 form of the 4/16-wide
// identities); transcribed exactly as written. The kernels are
// cos_bit-parameterized; the fixtures run at bit 13 (the oracle reuses the
// GATE-validated cospi13 row - the bit-12/11/10 rows ride the landed
// cospiRow, whose per-bit values the landed B-kernel tests already pin).
// ---------------------------------------------------------------------------
namespace orc {

// svt_av1_fidentity32_N2_c (transforms.c:4896-4903)
void fidentity32N2(const std::int32_t* input, std::int32_t* output) {
    for (std::int32_t i = 0; i < 16; ++i) {
        output[i] = input[i] * 4;
    }
}

// svt_av1_fdct32_new_N2 (transforms.c:4610-4895)
void fdct32N2(const std::int32_t* input, std::int32_t* output, int cosBit) {
    std::int32_t step[32];
    // stage 1
    for (int i = 0; i < 16; ++i) {
        output[i] = input[i] + input[31 - i];
        output[16 + i] = -input[16 + i] + input[15 - i];
    }
    // stage 2
    {
        const std::int32_t* b = output;
        for (int i = 0; i < 8; ++i) {
            step[i] = b[i] + b[15 - i];
            step[8 + i] = -b[8 + i] + b[7 - i];
        }
        for (int i = 16; i < 20; ++i) step[i] = b[i];
        for (int i = 0; i < 8; ++i) {
            step[20 + i] = transforms::halfBtf(-cospiRowN2(cosBit)[32], b[20 + i],
                                               cospiRowN2(cosBit)[32], b[27 - i], cosBit);
        }
        for (int i = 0; i < 8; ++i) {
            step[24 + i] = transforms::halfBtf(cospiRowN2(cosBit)[32], b[24 + i],
                                               cospiRowN2(cosBit)[32], b[23 - i], cosBit);
        }
        for (int i = 28; i < 32; ++i) step[i] = b[i];
    }
    // stage 3
    {
        const std::int32_t* b = step;
        for (int i = 0; i < 4; ++i) {
            output[i] = b[i] + b[7 - i];
            output[4 + i] = -b[4 + i] + b[3 - i];
        }
        output[8] = b[8];
        output[9] = b[9];
        output[10] = transforms::halfBtf(-cospiRowN2(cosBit)[32], b[10],
                                         cospiRowN2(cosBit)[32], b[13], cosBit);
        output[11] = transforms::halfBtf(-cospiRowN2(cosBit)[32], b[11],
                                         cospiRowN2(cosBit)[32], b[12], cosBit);
        output[12] = transforms::halfBtf(cospiRowN2(cosBit)[32], b[12],
                                         cospiRowN2(cosBit)[32], b[11], cosBit);
        output[13] = transforms::halfBtf(cospiRowN2(cosBit)[32], b[13],
                                         cospiRowN2(cosBit)[32], b[10], cosBit);
        output[14] = b[14];
        output[15] = b[15];
        for (int i = 0; i < 4; ++i) {
            output[16 + i] = b[16 + i] + b[23 - i];
            output[20 + i] = -b[20 + i] + b[19 - i];
        }
        for (int i = 0; i < 4; ++i) {
            output[24 + i] = -b[24 + i] + b[31 - i];
            output[28 + i] = b[28 + i] + b[27 - i];
        }
    }
    // stage 4
    {
        const std::int32_t* b = output;
        step[0] = b[0] + b[3];
        step[1] = b[1] + b[2];
        step[2] = -b[2] + b[1];
        step[3] = -b[3] + b[0];
        step[4] = b[4];
        step[5] = transforms::halfBtf(-cospiRowN2(cosBit)[32], b[5],
                                      cospiRowN2(cosBit)[32], b[6], cosBit);
        step[6] = transforms::halfBtf(cospiRowN2(cosBit)[32], b[6],
                                      cospiRowN2(cosBit)[32], b[5], cosBit);
        step[7] = b[7];
        step[8] = b[8] + b[11];
        step[9] = b[9] + b[10];
        step[10] = -b[10] + b[9];
        step[11] = -b[11] + b[8];
        step[12] = -b[12] + b[15];
        step[13] = -b[13] + b[14];
        step[14] = b[14] + b[13];
        step[15] = b[15] + b[12];
        step[16] = b[16];
        step[17] = b[17];
        step[18] = transforms::halfBtf(-cospiRowN2(cosBit)[16], b[18],
                                       cospiRowN2(cosBit)[48], b[29], cosBit);
        step[19] = transforms::halfBtf(-cospiRowN2(cosBit)[16], b[19],
                                       cospiRowN2(cosBit)[48], b[28], cosBit);
        step[20] = transforms::halfBtf(-cospiRowN2(cosBit)[48], b[20],
                                       -cospiRowN2(cosBit)[16], b[27], cosBit);
        step[21] = transforms::halfBtf(-cospiRowN2(cosBit)[48], b[21],
                                       -cospiRowN2(cosBit)[16], b[26], cosBit);
        step[22] = b[22];
        step[23] = b[23];
        step[24] = b[24];
        step[25] = b[25];
        step[26] = transforms::halfBtf(cospiRowN2(cosBit)[48], b[26],
                                       -cospiRowN2(cosBit)[16], b[21], cosBit);
        step[27] = transforms::halfBtf(cospiRowN2(cosBit)[48], b[27],
                                       -cospiRowN2(cosBit)[16], b[20], cosBit);
        step[28] = transforms::halfBtf(cospiRowN2(cosBit)[16], b[28],
                                       cospiRowN2(cosBit)[48], b[19], cosBit);
        step[29] = transforms::halfBtf(cospiRowN2(cosBit)[16], b[29],
                                       cospiRowN2(cosBit)[48], b[18], cosBit);
        step[30] = b[30];
        step[31] = b[31];
    }
    // stage 5
    {
        const std::int32_t* b = step;
        output[0] = transforms::halfBtf(cospiRowN2(cosBit)[32], b[0],
                                        cospiRowN2(cosBit)[32], b[1], cosBit);
        output[2] = transforms::halfBtf(cospiRowN2(cosBit)[48], b[2],
                                        cospiRowN2(cosBit)[16], b[3], cosBit);
        output[4] = b[4] + b[5];
        output[5] = -b[5] + b[4];
        output[6] = -b[6] + b[7];
        output[7] = b[7] + b[6];
        output[8] = b[8];
        output[9] = transforms::halfBtf(-cospiRowN2(cosBit)[16], b[9],
                                        cospiRowN2(cosBit)[48], b[14], cosBit);
        output[10] = transforms::halfBtf(-cospiRowN2(cosBit)[48], b[10],
                                         -cospiRowN2(cosBit)[16], b[13], cosBit);
        output[11] = b[11];
        output[12] = b[12];
        output[13] = transforms::halfBtf(cospiRowN2(cosBit)[48], b[13],
                                         -cospiRowN2(cosBit)[16], b[10], cosBit);
        output[14] = transforms::halfBtf(cospiRowN2(cosBit)[16], b[14],
                                         cospiRowN2(cosBit)[48], b[9], cosBit);
        output[15] = b[15];
        output[16] = b[16] + b[19];
        output[17] = b[17] + b[18];
        output[18] = -b[18] + b[17];
        output[19] = -b[19] + b[16];
        output[20] = -b[20] + b[23];
        output[21] = -b[21] + b[22];
        output[22] = b[22] + b[21];
        output[23] = b[23] + b[20];
        output[24] = b[24] + b[27];
        output[25] = b[25] + b[26];
        output[26] = -b[26] + b[25];
        output[27] = -b[27] + b[24];
        output[28] = -b[28] + b[31];
        output[29] = -b[29] + b[30];
        output[30] = b[30] + b[29];
        output[31] = b[31] + b[28];
    }
    // stage 6
    {
        const std::int32_t* b = output;
        step[0] = b[0];
        step[2] = b[2];
        step[4] = transforms::halfBtf(cospiRowN2(cosBit)[56], b[4],
                                      cospiRowN2(cosBit)[8], b[7], cosBit);
        step[6] = transforms::halfBtf(cospiRowN2(cosBit)[24], b[6],
                                      -cospiRowN2(cosBit)[40], b[5], cosBit);
        step[8] = b[8] + b[9];
        step[9] = -b[9] + b[8];
        step[10] = -b[10] + b[11];
        step[11] = b[11] + b[10];
        step[12] = b[12] + b[13];
        step[13] = -b[13] + b[12];
        step[14] = -b[14] + b[15];
        step[15] = b[15] + b[14];
        step[16] = b[16];
        step[17] = transforms::halfBtf(-cospiRowN2(cosBit)[8], b[17],
                                       cospiRowN2(cosBit)[56], b[30], cosBit);
        step[18] = transforms::halfBtf(-cospiRowN2(cosBit)[56], b[18],
                                       -cospiRowN2(cosBit)[8], b[29], cosBit);
        step[19] = b[19];
        step[20] = b[20];
        step[21] = transforms::halfBtf(-cospiRowN2(cosBit)[40], b[21],
                                       cospiRowN2(cosBit)[24], b[26], cosBit);
        step[22] = transforms::halfBtf(-cospiRowN2(cosBit)[24], b[22],
                                       -cospiRowN2(cosBit)[40], b[25], cosBit);
        step[23] = b[23];
        step[24] = b[24];
        step[25] = transforms::halfBtf(cospiRowN2(cosBit)[24], b[25],
                                       -cospiRowN2(cosBit)[40], b[22], cosBit);
        step[26] = transforms::halfBtf(cospiRowN2(cosBit)[40], b[26],
                                       cospiRowN2(cosBit)[24], b[21], cosBit);
        step[27] = b[27];
        step[28] = b[28];
        step[29] = transforms::halfBtf(cospiRowN2(cosBit)[56], b[29],
                                       -cospiRowN2(cosBit)[8], b[18], cosBit);
        step[30] = transforms::halfBtf(cospiRowN2(cosBit)[8], b[30],
                                       cospiRowN2(cosBit)[56], b[17], cosBit);
        step[31] = b[31];
    }
    // stage 7
    {
        const std::int32_t* b = step;
        output[0] = b[0];
        output[2] = b[2];
        output[4] = b[4];
        output[6] = b[6];
        output[8] = transforms::halfBtf(cospiRowN2(cosBit)[60], b[8],
                                        cospiRowN2(cosBit)[4], b[15], cosBit);
        output[10] = transforms::halfBtf(cospiRowN2(cosBit)[44], b[10],
                                         cospiRowN2(cosBit)[20], b[13], cosBit);
        output[12] = transforms::halfBtf(cospiRowN2(cosBit)[12], b[12],
                                         -cospiRowN2(cosBit)[52], b[11], cosBit);
        output[14] = transforms::halfBtf(cospiRowN2(cosBit)[28], b[14],
                                         -cospiRowN2(cosBit)[36], b[9], cosBit);
        output[16] = b[16] + b[17];
        output[17] = -b[17] + b[16];
        output[18] = -b[18] + b[19];
        output[19] = b[19] + b[18];
        output[20] = b[20] + b[21];
        output[21] = -b[21] + b[20];
        output[22] = -b[22] + b[23];
        output[23] = b[23] + b[22];
        output[24] = b[24] + b[25];
        output[25] = -b[25] + b[24];
        output[26] = -b[26] + b[27];
        output[27] = b[27] + b[26];
        output[28] = b[28] + b[29];
        output[29] = -b[29] + b[28];
        output[30] = -b[30] + b[31];
        output[31] = b[31] + b[30];
    }
    // stage 8
    {
        const std::int32_t* b = output;
        step[0] = b[0];
        step[2] = b[2];
        step[4] = b[4];
        step[6] = b[6];
        step[8] = b[8];
        step[10] = b[10];
        step[12] = b[12];
        step[14] = b[14];
        step[16] = transforms::halfBtf(cospiRowN2(cosBit)[62], b[16],
                                       cospiRowN2(cosBit)[2], b[31], cosBit);
        step[18] = transforms::halfBtf(cospiRowN2(cosBit)[46], b[18],
                                       cospiRowN2(cosBit)[18], b[29], cosBit);
        step[20] = transforms::halfBtf(cospiRowN2(cosBit)[54], b[20],
                                       cospiRowN2(cosBit)[10], b[27], cosBit);
        step[22] = transforms::halfBtf(cospiRowN2(cosBit)[38], b[22],
                                       cospiRowN2(cosBit)[26], b[25], cosBit);
        step[24] = transforms::halfBtf(cospiRowN2(cosBit)[6], b[24],
                                       -cospiRowN2(cosBit)[58], b[23], cosBit);
        step[26] = transforms::halfBtf(cospiRowN2(cosBit)[22], b[26],
                                       -cospiRowN2(cosBit)[42], b[21], cosBit);
        step[28] = transforms::halfBtf(cospiRowN2(cosBit)[14], b[28],
                                       -cospiRowN2(cosBit)[50], b[19], cosBit);
        step[30] = transforms::halfBtf(cospiRowN2(cosBit)[30], b[30],
                                       -cospiRowN2(cosBit)[34], b[17], cosBit);
    }
    // stage 9
    {
        const std::int32_t* b = step;
        output[0] = b[0];
        output[1] = b[16];
        output[2] = b[8];
        output[3] = b[24];
        output[4] = b[4];
        output[5] = b[20];
        output[6] = b[12];
        output[7] = b[28];
        output[8] = b[2];
        output[9] = b[18];
        output[10] = b[10];
        output[11] = b[26];
        output[12] = b[6];
        output[13] = b[22];
        output[14] = b[14];
        output[15] = b[30];
    }
}

}  // namespace orc

struct Fixture32 {
    std::int32_t in[32];
};
const Fixture32 kFix32[] = {
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}},
    {{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
      17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32}},
    {{32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17,
      16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1}},
    {{-8192, 4095, -2048, 1024, -512, 256, -128, 64, -32, 16, -8, 4, -2, 1, 0, 12345,
      -12345, 999, -999, 500, -500, 250, -250, 125, -125, 63, -63, 31, -31, 15, -15, 7}},
};

TEST_CASE("w21s4 N2 32x32 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[2] = {12, 12};
    for (const auto& f : kFix32) {
        CAPTURE(f.in[0]);
        CAPTURE(f.in[16]);
        CAPTURE(f.in[31]);
        std::int32_t port[32] = {0};
        std::int32_t expect[32] = {0};
        // fidentity32 writes only the first 16 slots
        std::int32_t ident[16] = {0};
        orc::fidentity32N2(f.in, ident);
        transforms::fidentity32N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 16; ++i) {
            CAPTURE(i);
            CHECK(port[i] == ident[i]);
        }
        orc::fdct32N2(f.in, expect, 13);
        transforms::fdct32N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 16; ++i) {
            CAPTURE(i);
            CHECK(port[i] == expect[i]);
        }
    }
}


// ---------------------------------------------------------------------------
// W21/S5: the N2 PF-shape 1D kernels at 64x64. Test-side transcription
// oracle, mechanically extracted from the pinned vendored reference
// third_party/SVT-AV1/Source/Lib/Codec/transforms.c:4912-5592 under the
// test-side rename map (cospi_arr -> cospi13 calls, half_btf/round_shift ->
// transforms:: twins). The port body is extracted under the port-side rename
// map; the two are independent artifacts, each 1:1 with the reference text.
// The kernels are cos_bit-parameterized; the fixtures run at bit 13 (the
// 64x64 column pass value; the row pass rides the landed cospiRow).
// ---------------------------------------------------------------------------
namespace orc {

void fdct64N2(const std::int32_t* input, std::int32_t* output, int cosBit, const std::int8_t* stageRange) {
    (void)stageRange;
    std::int32_t *bf0, *bf1;
    std::int32_t  step[64];

    // stage 0;

    // stage 1;
    bf1     = output;
    bf1[0]  = input[0] + input[63];
    bf1[1]  = input[1] + input[62];
    bf1[2]  = input[2] + input[61];
    bf1[3]  = input[3] + input[60];
    bf1[4]  = input[4] + input[59];
    bf1[5]  = input[5] + input[58];
    bf1[6]  = input[6] + input[57];
    bf1[7]  = input[7] + input[56];
    bf1[8]  = input[8] + input[55];
    bf1[9]  = input[9] + input[54];
    bf1[10] = input[10] + input[53];
    bf1[11] = input[11] + input[52];
    bf1[12] = input[12] + input[51];
    bf1[13] = input[13] + input[50];
    bf1[14] = input[14] + input[49];
    bf1[15] = input[15] + input[48];
    bf1[16] = input[16] + input[47];
    bf1[17] = input[17] + input[46];
    bf1[18] = input[18] + input[45];
    bf1[19] = input[19] + input[44];
    bf1[20] = input[20] + input[43];
    bf1[21] = input[21] + input[42];
    bf1[22] = input[22] + input[41];
    bf1[23] = input[23] + input[40];
    bf1[24] = input[24] + input[39];
    bf1[25] = input[25] + input[38];
    bf1[26] = input[26] + input[37];
    bf1[27] = input[27] + input[36];
    bf1[28] = input[28] + input[35];
    bf1[29] = input[29] + input[34];
    bf1[30] = input[30] + input[33];
    bf1[31] = input[31] + input[32];
    bf1[32] = -input[32] + input[31];
    bf1[33] = -input[33] + input[30];
    bf1[34] = -input[34] + input[29];
    bf1[35] = -input[35] + input[28];
    bf1[36] = -input[36] + input[27];
    bf1[37] = -input[37] + input[26];
    bf1[38] = -input[38] + input[25];
    bf1[39] = -input[39] + input[24];
    bf1[40] = -input[40] + input[23];
    bf1[41] = -input[41] + input[22];
    bf1[42] = -input[42] + input[21];
    bf1[43] = -input[43] + input[20];
    bf1[44] = -input[44] + input[19];
    bf1[45] = -input[45] + input[18];
    bf1[46] = -input[46] + input[17];
    bf1[47] = -input[47] + input[16];
    bf1[48] = -input[48] + input[15];
    bf1[49] = -input[49] + input[14];
    bf1[50] = -input[50] + input[13];
    bf1[51] = -input[51] + input[12];
    bf1[52] = -input[52] + input[11];
    bf1[53] = -input[53] + input[10];
    bf1[54] = -input[54] + input[9];
    bf1[55] = -input[55] + input[8];
    bf1[56] = -input[56] + input[7];
    bf1[57] = -input[57] + input[6];
    bf1[58] = -input[58] + input[5];
    bf1[59] = -input[59] + input[4];
    bf1[60] = -input[60] + input[3];
    bf1[61] = -input[61] + input[2];
    bf1[62] = -input[62] + input[1];
    bf1[63] = -input[63] + input[0];

    // stage 2
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0] + bf0[31];
    bf1[1]  = bf0[1] + bf0[30];
    bf1[2]  = bf0[2] + bf0[29];
    bf1[3]  = bf0[3] + bf0[28];
    bf1[4]  = bf0[4] + bf0[27];
    bf1[5]  = bf0[5] + bf0[26];
    bf1[6]  = bf0[6] + bf0[25];
    bf1[7]  = bf0[7] + bf0[24];
    bf1[8]  = bf0[8] + bf0[23];
    bf1[9]  = bf0[9] + bf0[22];
    bf1[10] = bf0[10] + bf0[21];
    bf1[11] = bf0[11] + bf0[20];
    bf1[12] = bf0[12] + bf0[19];
    bf1[13] = bf0[13] + bf0[18];
    bf1[14] = bf0[14] + bf0[17];
    bf1[15] = bf0[15] + bf0[16];
    bf1[16] = -bf0[16] + bf0[15];
    bf1[17] = -bf0[17] + bf0[14];
    bf1[18] = -bf0[18] + bf0[13];
    bf1[19] = -bf0[19] + bf0[12];
    bf1[20] = -bf0[20] + bf0[11];
    bf1[21] = -bf0[21] + bf0[10];
    bf1[22] = -bf0[22] + bf0[9];
    bf1[23] = -bf0[23] + bf0[8];
    bf1[24] = -bf0[24] + bf0[7];
    bf1[25] = -bf0[25] + bf0[6];
    bf1[26] = -bf0[26] + bf0[5];
    bf1[27] = -bf0[27] + bf0[4];
    bf1[28] = -bf0[28] + bf0[3];
    bf1[29] = -bf0[29] + bf0[2];
    bf1[30] = -bf0[30] + bf0[1];
    bf1[31] = -bf0[31] + bf0[0];
    bf1[32] = bf0[32];
    bf1[33] = bf0[33];
    bf1[34] = bf0[34];
    bf1[35] = bf0[35];
    bf1[36] = bf0[36];
    bf1[37] = bf0[37];
    bf1[38] = bf0[38];
    bf1[39] = bf0[39];
    bf1[40] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[40], cospiRowN2(cosBit)[32], bf0[55], cosBit);
    bf1[41] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[41], cospiRowN2(cosBit)[32], bf0[54], cosBit);
    bf1[42] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[42], cospiRowN2(cosBit)[32], bf0[53], cosBit);
    bf1[43] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[43], cospiRowN2(cosBit)[32], bf0[52], cosBit);
    bf1[44] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[44], cospiRowN2(cosBit)[32], bf0[51], cosBit);
    bf1[45] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[45], cospiRowN2(cosBit)[32], bf0[50], cosBit);
    bf1[46] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[46], cospiRowN2(cosBit)[32], bf0[49], cosBit);
    bf1[47] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[47], cospiRowN2(cosBit)[32], bf0[48], cosBit);
    bf1[48] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[48], cospiRowN2(cosBit)[32], bf0[47], cosBit);
    bf1[49] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[49], cospiRowN2(cosBit)[32], bf0[46], cosBit);
    bf1[50] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[50], cospiRowN2(cosBit)[32], bf0[45], cosBit);
    bf1[51] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[51], cospiRowN2(cosBit)[32], bf0[44], cosBit);
    bf1[52] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[52], cospiRowN2(cosBit)[32], bf0[43], cosBit);
    bf1[53] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[53], cospiRowN2(cosBit)[32], bf0[42], cosBit);
    bf1[54] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[54], cospiRowN2(cosBit)[32], bf0[41], cosBit);
    bf1[55] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[55], cospiRowN2(cosBit)[32], bf0[40], cosBit);
    bf1[56] = bf0[56];
    bf1[57] = bf0[57];
    bf1[58] = bf0[58];
    bf1[59] = bf0[59];
    bf1[60] = bf0[60];
    bf1[61] = bf0[61];
    bf1[62] = bf0[62];
    bf1[63] = bf0[63];

    // stage 3
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0] + bf0[15];
    bf1[1]  = bf0[1] + bf0[14];
    bf1[2]  = bf0[2] + bf0[13];
    bf1[3]  = bf0[3] + bf0[12];
    bf1[4]  = bf0[4] + bf0[11];
    bf1[5]  = bf0[5] + bf0[10];
    bf1[6]  = bf0[6] + bf0[9];
    bf1[7]  = bf0[7] + bf0[8];
    bf1[8]  = -bf0[8] + bf0[7];
    bf1[9]  = -bf0[9] + bf0[6];
    bf1[10] = -bf0[10] + bf0[5];
    bf1[11] = -bf0[11] + bf0[4];
    bf1[12] = -bf0[12] + bf0[3];
    bf1[13] = -bf0[13] + bf0[2];
    bf1[14] = -bf0[14] + bf0[1];
    bf1[15] = -bf0[15] + bf0[0];
    bf1[16] = bf0[16];
    bf1[17] = bf0[17];
    bf1[18] = bf0[18];
    bf1[19] = bf0[19];
    bf1[20] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[20], cospiRowN2(cosBit)[32], bf0[27], cosBit);
    bf1[21] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[21], cospiRowN2(cosBit)[32], bf0[26], cosBit);
    bf1[22] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[22], cospiRowN2(cosBit)[32], bf0[25], cosBit);
    bf1[23] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[23], cospiRowN2(cosBit)[32], bf0[24], cosBit);
    bf1[24] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[24], cospiRowN2(cosBit)[32], bf0[23], cosBit);
    bf1[25] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[25], cospiRowN2(cosBit)[32], bf0[22], cosBit);
    bf1[26] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[26], cospiRowN2(cosBit)[32], bf0[21], cosBit);
    bf1[27] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[27], cospiRowN2(cosBit)[32], bf0[20], cosBit);
    bf1[28] = bf0[28];
    bf1[29] = bf0[29];
    bf1[30] = bf0[30];
    bf1[31] = bf0[31];
    bf1[32] = bf0[32] + bf0[47];
    bf1[33] = bf0[33] + bf0[46];
    bf1[34] = bf0[34] + bf0[45];
    bf1[35] = bf0[35] + bf0[44];
    bf1[36] = bf0[36] + bf0[43];
    bf1[37] = bf0[37] + bf0[42];
    bf1[38] = bf0[38] + bf0[41];
    bf1[39] = bf0[39] + bf0[40];
    bf1[40] = -bf0[40] + bf0[39];
    bf1[41] = -bf0[41] + bf0[38];
    bf1[42] = -bf0[42] + bf0[37];
    bf1[43] = -bf0[43] + bf0[36];
    bf1[44] = -bf0[44] + bf0[35];
    bf1[45] = -bf0[45] + bf0[34];
    bf1[46] = -bf0[46] + bf0[33];
    bf1[47] = -bf0[47] + bf0[32];
    bf1[48] = -bf0[48] + bf0[63];
    bf1[49] = -bf0[49] + bf0[62];
    bf1[50] = -bf0[50] + bf0[61];
    bf1[51] = -bf0[51] + bf0[60];
    bf1[52] = -bf0[52] + bf0[59];
    bf1[53] = -bf0[53] + bf0[58];
    bf1[54] = -bf0[54] + bf0[57];
    bf1[55] = -bf0[55] + bf0[56];
    bf1[56] = bf0[56] + bf0[55];
    bf1[57] = bf0[57] + bf0[54];
    bf1[58] = bf0[58] + bf0[53];
    bf1[59] = bf0[59] + bf0[52];
    bf1[60] = bf0[60] + bf0[51];
    bf1[61] = bf0[61] + bf0[50];
    bf1[62] = bf0[62] + bf0[49];
    bf1[63] = bf0[63] + bf0[48];

    // stage 4
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0] + bf0[7];
    bf1[1]  = bf0[1] + bf0[6];
    bf1[2]  = bf0[2] + bf0[5];
    bf1[3]  = bf0[3] + bf0[4];
    bf1[4]  = -bf0[4] + bf0[3];
    bf1[5]  = -bf0[5] + bf0[2];
    bf1[6]  = -bf0[6] + bf0[1];
    bf1[7]  = -bf0[7] + bf0[0];
    bf1[8]  = bf0[8];
    bf1[9]  = bf0[9];
    bf1[10] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[10], cospiRowN2(cosBit)[32], bf0[13], cosBit);
    bf1[11] = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[11], cospiRowN2(cosBit)[32], bf0[12], cosBit);
    bf1[12] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[12], cospiRowN2(cosBit)[32], bf0[11], cosBit);
    bf1[13] = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[13], cospiRowN2(cosBit)[32], bf0[10], cosBit);
    bf1[14] = bf0[14];
    bf1[15] = bf0[15];
    bf1[16] = bf0[16] + bf0[23];
    bf1[17] = bf0[17] + bf0[22];
    bf1[18] = bf0[18] + bf0[21];
    bf1[19] = bf0[19] + bf0[20];
    bf1[20] = -bf0[20] + bf0[19];
    bf1[21] = -bf0[21] + bf0[18];
    bf1[22] = -bf0[22] + bf0[17];
    bf1[23] = -bf0[23] + bf0[16];
    bf1[24] = -bf0[24] + bf0[31];
    bf1[25] = -bf0[25] + bf0[30];
    bf1[26] = -bf0[26] + bf0[29];
    bf1[27] = -bf0[27] + bf0[28];
    bf1[28] = bf0[28] + bf0[27];
    bf1[29] = bf0[29] + bf0[26];
    bf1[30] = bf0[30] + bf0[25];
    bf1[31] = bf0[31] + bf0[24];
    bf1[32] = bf0[32];
    bf1[33] = bf0[33];
    bf1[34] = bf0[34];
    bf1[35] = bf0[35];
    bf1[36] = transforms::halfBtf(-cospiRowN2(cosBit)[16], bf0[36], cospiRowN2(cosBit)[48], bf0[59], cosBit);
    bf1[37] = transforms::halfBtf(-cospiRowN2(cosBit)[16], bf0[37], cospiRowN2(cosBit)[48], bf0[58], cosBit);
    bf1[38] = transforms::halfBtf(-cospiRowN2(cosBit)[16], bf0[38], cospiRowN2(cosBit)[48], bf0[57], cosBit);
    bf1[39] = transforms::halfBtf(-cospiRowN2(cosBit)[16], bf0[39], cospiRowN2(cosBit)[48], bf0[56], cosBit);
    bf1[40] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[40], -cospiRowN2(cosBit)[16], bf0[55], cosBit);
    bf1[41] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[41], -cospiRowN2(cosBit)[16], bf0[54], cosBit);
    bf1[42] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[42], -cospiRowN2(cosBit)[16], bf0[53], cosBit);
    bf1[43] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[43], -cospiRowN2(cosBit)[16], bf0[52], cosBit);
    bf1[44] = bf0[44];
    bf1[45] = bf0[45];
    bf1[46] = bf0[46];
    bf1[47] = bf0[47];
    bf1[48] = bf0[48];
    bf1[49] = bf0[49];
    bf1[50] = bf0[50];
    bf1[51] = bf0[51];
    bf1[52] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[52], -cospiRowN2(cosBit)[16], bf0[43], cosBit);
    bf1[53] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[53], -cospiRowN2(cosBit)[16], bf0[42], cosBit);
    bf1[54] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[54], -cospiRowN2(cosBit)[16], bf0[41], cosBit);
    bf1[55] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[55], -cospiRowN2(cosBit)[16], bf0[40], cosBit);
    bf1[56] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[56], cospiRowN2(cosBit)[48], bf0[39], cosBit);
    bf1[57] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[57], cospiRowN2(cosBit)[48], bf0[38], cosBit);
    bf1[58] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[58], cospiRowN2(cosBit)[48], bf0[37], cosBit);
    bf1[59] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[59], cospiRowN2(cosBit)[48], bf0[36], cosBit);
    bf1[60] = bf0[60];
    bf1[61] = bf0[61];
    bf1[62] = bf0[62];
    bf1[63] = bf0[63];

    // stage 5
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0] + bf0[3];
    bf1[1]  = bf0[1] + bf0[2];
    bf1[2]  = -bf0[2] + bf0[1];
    bf1[3]  = -bf0[3] + bf0[0];
    bf1[4]  = bf0[4];
    bf1[5]  = transforms::halfBtf(-cospiRowN2(cosBit)[32], bf0[5], cospiRowN2(cosBit)[32], bf0[6], cosBit);
    bf1[6]  = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[6], cospiRowN2(cosBit)[32], bf0[5], cosBit);
    bf1[7]  = bf0[7];
    bf1[8]  = bf0[8] + bf0[11];
    bf1[9]  = bf0[9] + bf0[10];
    bf1[10] = -bf0[10] + bf0[9];
    bf1[11] = -bf0[11] + bf0[8];
    bf1[12] = -bf0[12] + bf0[15];
    bf1[13] = -bf0[13] + bf0[14];
    bf1[14] = bf0[14] + bf0[13];
    bf1[15] = bf0[15] + bf0[12];
    bf1[16] = bf0[16];
    bf1[17] = bf0[17];
    bf1[18] = transforms::halfBtf(-cospiRowN2(cosBit)[16], bf0[18], cospiRowN2(cosBit)[48], bf0[29], cosBit);
    bf1[19] = transforms::halfBtf(-cospiRowN2(cosBit)[16], bf0[19], cospiRowN2(cosBit)[48], bf0[28], cosBit);
    bf1[20] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[20], -cospiRowN2(cosBit)[16], bf0[27], cosBit);
    bf1[21] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[21], -cospiRowN2(cosBit)[16], bf0[26], cosBit);
    bf1[22] = bf0[22];
    bf1[23] = bf0[23];
    bf1[24] = bf0[24];
    bf1[25] = bf0[25];
    bf1[26] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[26], -cospiRowN2(cosBit)[16], bf0[21], cosBit);
    bf1[27] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[27], -cospiRowN2(cosBit)[16], bf0[20], cosBit);
    bf1[28] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[28], cospiRowN2(cosBit)[48], bf0[19], cosBit);
    bf1[29] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[29], cospiRowN2(cosBit)[48], bf0[18], cosBit);
    bf1[30] = bf0[30];
    bf1[31] = bf0[31];
    bf1[32] = bf0[32] + bf0[39];
    bf1[33] = bf0[33] + bf0[38];
    bf1[34] = bf0[34] + bf0[37];
    bf1[35] = bf0[35] + bf0[36];
    bf1[36] = -bf0[36] + bf0[35];
    bf1[37] = -bf0[37] + bf0[34];
    bf1[38] = -bf0[38] + bf0[33];
    bf1[39] = -bf0[39] + bf0[32];
    bf1[40] = -bf0[40] + bf0[47];
    bf1[41] = -bf0[41] + bf0[46];
    bf1[42] = -bf0[42] + bf0[45];
    bf1[43] = -bf0[43] + bf0[44];
    bf1[44] = bf0[44] + bf0[43];
    bf1[45] = bf0[45] + bf0[42];
    bf1[46] = bf0[46] + bf0[41];
    bf1[47] = bf0[47] + bf0[40];
    bf1[48] = bf0[48] + bf0[55];
    bf1[49] = bf0[49] + bf0[54];
    bf1[50] = bf0[50] + bf0[53];
    bf1[51] = bf0[51] + bf0[52];
    bf1[52] = -bf0[52] + bf0[51];
    bf1[53] = -bf0[53] + bf0[50];
    bf1[54] = -bf0[54] + bf0[49];
    bf1[55] = -bf0[55] + bf0[48];
    bf1[56] = -bf0[56] + bf0[63];
    bf1[57] = -bf0[57] + bf0[62];
    bf1[58] = -bf0[58] + bf0[61];
    bf1[59] = -bf0[59] + bf0[60];
    bf1[60] = bf0[60] + bf0[59];
    bf1[61] = bf0[61] + bf0[58];
    bf1[62] = bf0[62] + bf0[57];
    bf1[63] = bf0[63] + bf0[56];

    // stage 6
    bf0     = output;
    bf1     = step;
    bf1[0]  = transforms::halfBtf(cospiRowN2(cosBit)[32], bf0[0], cospiRowN2(cosBit)[32], bf0[1], cosBit);
    bf1[2]  = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[2], cospiRowN2(cosBit)[16], bf0[3], cosBit);
    bf1[4]  = bf0[4] + bf0[5];
    bf1[5]  = -bf0[5] + bf0[4];
    bf1[6]  = -bf0[6] + bf0[7];
    bf1[7]  = bf0[7] + bf0[6];
    bf1[8]  = bf0[8];
    bf1[9]  = transforms::halfBtf(-cospiRowN2(cosBit)[16], bf0[9], cospiRowN2(cosBit)[48], bf0[14], cosBit);
    bf1[10] = transforms::halfBtf(-cospiRowN2(cosBit)[48], bf0[10], -cospiRowN2(cosBit)[16], bf0[13], cosBit);
    bf1[11] = bf0[11];
    bf1[12] = bf0[12];
    bf1[13] = transforms::halfBtf(cospiRowN2(cosBit)[48], bf0[13], -cospiRowN2(cosBit)[16], bf0[10], cosBit);
    bf1[14] = transforms::halfBtf(cospiRowN2(cosBit)[16], bf0[14], cospiRowN2(cosBit)[48], bf0[9], cosBit);
    bf1[15] = bf0[15];
    bf1[16] = bf0[16] + bf0[19];
    bf1[17] = bf0[17] + bf0[18];
    bf1[18] = -bf0[18] + bf0[17];
    bf1[19] = -bf0[19] + bf0[16];
    bf1[20] = -bf0[20] + bf0[23];
    bf1[21] = -bf0[21] + bf0[22];
    bf1[22] = bf0[22] + bf0[21];
    bf1[23] = bf0[23] + bf0[20];
    bf1[24] = bf0[24] + bf0[27];
    bf1[25] = bf0[25] + bf0[26];
    bf1[26] = -bf0[26] + bf0[25];
    bf1[27] = -bf0[27] + bf0[24];
    bf1[28] = -bf0[28] + bf0[31];
    bf1[29] = -bf0[29] + bf0[30];
    bf1[30] = bf0[30] + bf0[29];
    bf1[31] = bf0[31] + bf0[28];
    bf1[32] = bf0[32];
    bf1[33] = bf0[33];
    bf1[34] = transforms::halfBtf(-cospiRowN2(cosBit)[8], bf0[34], cospiRowN2(cosBit)[56], bf0[61], cosBit);
    bf1[35] = transforms::halfBtf(-cospiRowN2(cosBit)[8], bf0[35], cospiRowN2(cosBit)[56], bf0[60], cosBit);
    bf1[36] = transforms::halfBtf(-cospiRowN2(cosBit)[56], bf0[36], -cospiRowN2(cosBit)[8], bf0[59], cosBit);
    bf1[37] = transforms::halfBtf(-cospiRowN2(cosBit)[56], bf0[37], -cospiRowN2(cosBit)[8], bf0[58], cosBit);
    bf1[38] = bf0[38];
    bf1[39] = bf0[39];
    bf1[40] = bf0[40];
    bf1[41] = bf0[41];
    bf1[42] = transforms::halfBtf(-cospiRowN2(cosBit)[40], bf0[42], cospiRowN2(cosBit)[24], bf0[53], cosBit);
    bf1[43] = transforms::halfBtf(-cospiRowN2(cosBit)[40], bf0[43], cospiRowN2(cosBit)[24], bf0[52], cosBit);
    bf1[44] = transforms::halfBtf(-cospiRowN2(cosBit)[24], bf0[44], -cospiRowN2(cosBit)[40], bf0[51], cosBit);
    bf1[45] = transforms::halfBtf(-cospiRowN2(cosBit)[24], bf0[45], -cospiRowN2(cosBit)[40], bf0[50], cosBit);
    bf1[46] = bf0[46];
    bf1[47] = bf0[47];
    bf1[48] = bf0[48];
    bf1[49] = bf0[49];
    bf1[50] = transforms::halfBtf(cospiRowN2(cosBit)[24], bf0[50], -cospiRowN2(cosBit)[40], bf0[45], cosBit);
    bf1[51] = transforms::halfBtf(cospiRowN2(cosBit)[24], bf0[51], -cospiRowN2(cosBit)[40], bf0[44], cosBit);
    bf1[52] = transforms::halfBtf(cospiRowN2(cosBit)[40], bf0[52], cospiRowN2(cosBit)[24], bf0[43], cosBit);
    bf1[53] = transforms::halfBtf(cospiRowN2(cosBit)[40], bf0[53], cospiRowN2(cosBit)[24], bf0[42], cosBit);
    bf1[54] = bf0[54];
    bf1[55] = bf0[55];
    bf1[56] = bf0[56];
    bf1[57] = bf0[57];
    bf1[58] = transforms::halfBtf(cospiRowN2(cosBit)[56], bf0[58], -cospiRowN2(cosBit)[8], bf0[37], cosBit);
    bf1[59] = transforms::halfBtf(cospiRowN2(cosBit)[56], bf0[59], -cospiRowN2(cosBit)[8], bf0[36], cosBit);
    bf1[60] = transforms::halfBtf(cospiRowN2(cosBit)[8], bf0[60], cospiRowN2(cosBit)[56], bf0[35], cosBit);
    bf1[61] = transforms::halfBtf(cospiRowN2(cosBit)[8], bf0[61], cospiRowN2(cosBit)[56], bf0[34], cosBit);
    bf1[62] = bf0[62];
    bf1[63] = bf0[63];

    // stage 7
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[2]  = bf0[2];
    bf1[4]  = transforms::halfBtf(cospiRowN2(cosBit)[56], bf0[4], cospiRowN2(cosBit)[8], bf0[7], cosBit);
    bf1[6]  = transforms::halfBtf(cospiRowN2(cosBit)[24], bf0[6], -cospiRowN2(cosBit)[40], bf0[5], cosBit);
    bf1[8]  = bf0[8] + bf0[9];
    bf1[9]  = -bf0[9] + bf0[8];
    bf1[10] = -bf0[10] + bf0[11];
    bf1[11] = bf0[11] + bf0[10];
    bf1[12] = bf0[12] + bf0[13];
    bf1[13] = -bf0[13] + bf0[12];
    bf1[14] = -bf0[14] + bf0[15];
    bf1[15] = bf0[15] + bf0[14];
    bf1[16] = bf0[16];
    bf1[17] = transforms::halfBtf(-cospiRowN2(cosBit)[8], bf0[17], cospiRowN2(cosBit)[56], bf0[30], cosBit);
    bf1[18] = transforms::halfBtf(-cospiRowN2(cosBit)[56], bf0[18], -cospiRowN2(cosBit)[8], bf0[29], cosBit);
    bf1[19] = bf0[19];
    bf1[20] = bf0[20];
    bf1[21] = transforms::halfBtf(-cospiRowN2(cosBit)[40], bf0[21], cospiRowN2(cosBit)[24], bf0[26], cosBit);
    bf1[22] = transforms::halfBtf(-cospiRowN2(cosBit)[24], bf0[22], -cospiRowN2(cosBit)[40], bf0[25], cosBit);
    bf1[23] = bf0[23];
    bf1[24] = bf0[24];
    bf1[25] = transforms::halfBtf(cospiRowN2(cosBit)[24], bf0[25], -cospiRowN2(cosBit)[40], bf0[22], cosBit);
    bf1[26] = transforms::halfBtf(cospiRowN2(cosBit)[40], bf0[26], cospiRowN2(cosBit)[24], bf0[21], cosBit);
    bf1[27] = bf0[27];
    bf1[28] = bf0[28];
    bf1[29] = transforms::halfBtf(cospiRowN2(cosBit)[56], bf0[29], -cospiRowN2(cosBit)[8], bf0[18], cosBit);
    bf1[30] = transforms::halfBtf(cospiRowN2(cosBit)[8], bf0[30], cospiRowN2(cosBit)[56], bf0[17], cosBit);
    bf1[31] = bf0[31];
    bf1[32] = bf0[32] + bf0[35];
    bf1[33] = bf0[33] + bf0[34];
    bf1[34] = -bf0[34] + bf0[33];
    bf1[35] = -bf0[35] + bf0[32];
    bf1[36] = -bf0[36] + bf0[39];
    bf1[37] = -bf0[37] + bf0[38];
    bf1[38] = bf0[38] + bf0[37];
    bf1[39] = bf0[39] + bf0[36];
    bf1[40] = bf0[40] + bf0[43];
    bf1[41] = bf0[41] + bf0[42];
    bf1[42] = -bf0[42] + bf0[41];
    bf1[43] = -bf0[43] + bf0[40];
    bf1[44] = -bf0[44] + bf0[47];
    bf1[45] = -bf0[45] + bf0[46];
    bf1[46] = bf0[46] + bf0[45];
    bf1[47] = bf0[47] + bf0[44];
    bf1[48] = bf0[48] + bf0[51];
    bf1[49] = bf0[49] + bf0[50];
    bf1[50] = -bf0[50] + bf0[49];
    bf1[51] = -bf0[51] + bf0[48];
    bf1[52] = -bf0[52] + bf0[55];
    bf1[53] = -bf0[53] + bf0[54];
    bf1[54] = bf0[54] + bf0[53];
    bf1[55] = bf0[55] + bf0[52];
    bf1[56] = bf0[56] + bf0[59];
    bf1[57] = bf0[57] + bf0[58];
    bf1[58] = -bf0[58] + bf0[57];
    bf1[59] = -bf0[59] + bf0[56];
    bf1[60] = -bf0[60] + bf0[63];
    bf1[61] = -bf0[61] + bf0[62];
    bf1[62] = bf0[62] + bf0[61];
    bf1[63] = bf0[63] + bf0[60];

    // stage 8
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0];
    bf1[2]  = bf0[2];
    bf1[4]  = bf0[4];
    bf1[6]  = bf0[6];
    bf1[8]  = transforms::halfBtf(cospiRowN2(cosBit)[60], bf0[8], cospiRowN2(cosBit)[4], bf0[15], cosBit);
    bf1[10] = transforms::halfBtf(cospiRowN2(cosBit)[44], bf0[10], cospiRowN2(cosBit)[20], bf0[13], cosBit);
    bf1[12] = transforms::halfBtf(cospiRowN2(cosBit)[12], bf0[12], -cospiRowN2(cosBit)[52], bf0[11], cosBit);
    bf1[14] = transforms::halfBtf(cospiRowN2(cosBit)[28], bf0[14], -cospiRowN2(cosBit)[36], bf0[9], cosBit);
    bf1[16] = bf0[16] + bf0[17];
    bf1[17] = -bf0[17] + bf0[16];
    bf1[18] = -bf0[18] + bf0[19];
    bf1[19] = bf0[19] + bf0[18];
    bf1[20] = bf0[20] + bf0[21];
    bf1[21] = -bf0[21] + bf0[20];
    bf1[22] = -bf0[22] + bf0[23];
    bf1[23] = bf0[23] + bf0[22];
    bf1[24] = bf0[24] + bf0[25];
    bf1[25] = -bf0[25] + bf0[24];
    bf1[26] = -bf0[26] + bf0[27];
    bf1[27] = bf0[27] + bf0[26];
    bf1[28] = bf0[28] + bf0[29];
    bf1[29] = -bf0[29] + bf0[28];
    bf1[30] = -bf0[30] + bf0[31];
    bf1[31] = bf0[31] + bf0[30];
    bf1[32] = bf0[32];
    bf1[33] = transforms::halfBtf(-cospiRowN2(cosBit)[4], bf0[33], cospiRowN2(cosBit)[60], bf0[62], cosBit);
    bf1[34] = transforms::halfBtf(-cospiRowN2(cosBit)[60], bf0[34], -cospiRowN2(cosBit)[4], bf0[61], cosBit);
    bf1[35] = bf0[35];
    bf1[36] = bf0[36];
    bf1[37] = transforms::halfBtf(-cospiRowN2(cosBit)[36], bf0[37], cospiRowN2(cosBit)[28], bf0[58], cosBit);
    bf1[38] = transforms::halfBtf(-cospiRowN2(cosBit)[28], bf0[38], -cospiRowN2(cosBit)[36], bf0[57], cosBit);
    bf1[39] = bf0[39];
    bf1[40] = bf0[40];
    bf1[41] = transforms::halfBtf(-cospiRowN2(cosBit)[20], bf0[41], cospiRowN2(cosBit)[44], bf0[54], cosBit);
    bf1[42] = transforms::halfBtf(-cospiRowN2(cosBit)[44], bf0[42], -cospiRowN2(cosBit)[20], bf0[53], cosBit);
    bf1[43] = bf0[43];
    bf1[44] = bf0[44];
    bf1[45] = transforms::halfBtf(-cospiRowN2(cosBit)[52], bf0[45], cospiRowN2(cosBit)[12], bf0[50], cosBit);
    bf1[46] = transforms::halfBtf(-cospiRowN2(cosBit)[12], bf0[46], -cospiRowN2(cosBit)[52], bf0[49], cosBit);
    bf1[47] = bf0[47];
    bf1[48] = bf0[48];
    bf1[49] = transforms::halfBtf(cospiRowN2(cosBit)[12], bf0[49], -cospiRowN2(cosBit)[52], bf0[46], cosBit);
    bf1[50] = transforms::halfBtf(cospiRowN2(cosBit)[52], bf0[50], cospiRowN2(cosBit)[12], bf0[45], cosBit);
    bf1[51] = bf0[51];
    bf1[52] = bf0[52];
    bf1[53] = transforms::halfBtf(cospiRowN2(cosBit)[44], bf0[53], -cospiRowN2(cosBit)[20], bf0[42], cosBit);
    bf1[54] = transforms::halfBtf(cospiRowN2(cosBit)[20], bf0[54], cospiRowN2(cosBit)[44], bf0[41], cosBit);
    bf1[55] = bf0[55];
    bf1[56] = bf0[56];
    bf1[57] = transforms::halfBtf(cospiRowN2(cosBit)[28], bf0[57], -cospiRowN2(cosBit)[36], bf0[38], cosBit);
    bf1[58] = transforms::halfBtf(cospiRowN2(cosBit)[36], bf0[58], cospiRowN2(cosBit)[28], bf0[37], cosBit);
    bf1[59] = bf0[59];
    bf1[60] = bf0[60];
    bf1[61] = transforms::halfBtf(cospiRowN2(cosBit)[60], bf0[61], -cospiRowN2(cosBit)[4], bf0[34], cosBit);
    bf1[62] = transforms::halfBtf(cospiRowN2(cosBit)[4], bf0[62], cospiRowN2(cosBit)[60], bf0[33], cosBit);
    bf1[63] = bf0[63];

    // stage 9
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[2]  = bf0[2];
    bf1[4]  = bf0[4];
    bf1[6]  = bf0[6];
    bf1[8]  = bf0[8];
    bf1[10] = bf0[10];
    bf1[12] = bf0[12];
    bf1[14] = bf0[14];
    bf1[16] = transforms::halfBtf(cospiRowN2(cosBit)[62], bf0[16], cospiRowN2(cosBit)[2], bf0[31], cosBit);
    bf1[18] = transforms::halfBtf(cospiRowN2(cosBit)[46], bf0[18], cospiRowN2(cosBit)[18], bf0[29], cosBit);
    bf1[20] = transforms::halfBtf(cospiRowN2(cosBit)[54], bf0[20], cospiRowN2(cosBit)[10], bf0[27], cosBit);
    bf1[22] = transforms::halfBtf(cospiRowN2(cosBit)[38], bf0[22], cospiRowN2(cosBit)[26], bf0[25], cosBit);
    bf1[24] = transforms::halfBtf(cospiRowN2(cosBit)[6], bf0[24], -cospiRowN2(cosBit)[58], bf0[23], cosBit);
    bf1[26] = transforms::halfBtf(cospiRowN2(cosBit)[22], bf0[26], -cospiRowN2(cosBit)[42], bf0[21], cosBit);
    bf1[28] = transforms::halfBtf(cospiRowN2(cosBit)[14], bf0[28], -cospiRowN2(cosBit)[50], bf0[19], cosBit);
    bf1[30] = transforms::halfBtf(cospiRowN2(cosBit)[30], bf0[30], -cospiRowN2(cosBit)[34], bf0[17], cosBit);
    bf1[32] = bf0[32] + bf0[33];
    bf1[33] = -bf0[33] + bf0[32];
    bf1[34] = -bf0[34] + bf0[35];
    bf1[35] = bf0[35] + bf0[34];
    bf1[36] = bf0[36] + bf0[37];
    bf1[37] = -bf0[37] + bf0[36];
    bf1[38] = -bf0[38] + bf0[39];
    bf1[39] = bf0[39] + bf0[38];
    bf1[40] = bf0[40] + bf0[41];
    bf1[41] = -bf0[41] + bf0[40];
    bf1[42] = -bf0[42] + bf0[43];
    bf1[43] = bf0[43] + bf0[42];
    bf1[44] = bf0[44] + bf0[45];
    bf1[45] = -bf0[45] + bf0[44];
    bf1[46] = -bf0[46] + bf0[47];
    bf1[47] = bf0[47] + bf0[46];
    bf1[48] = bf0[48] + bf0[49];
    bf1[49] = -bf0[49] + bf0[48];
    bf1[50] = -bf0[50] + bf0[51];
    bf1[51] = bf0[51] + bf0[50];
    bf1[52] = bf0[52] + bf0[53];
    bf1[53] = -bf0[53] + bf0[52];
    bf1[54] = -bf0[54] + bf0[55];
    bf1[55] = bf0[55] + bf0[54];
    bf1[56] = bf0[56] + bf0[57];
    bf1[57] = -bf0[57] + bf0[56];
    bf1[58] = -bf0[58] + bf0[59];
    bf1[59] = bf0[59] + bf0[58];
    bf1[60] = bf0[60] + bf0[61];
    bf1[61] = -bf0[61] + bf0[60];
    bf1[62] = -bf0[62] + bf0[63];
    bf1[63] = bf0[63] + bf0[62];

    // stage 10
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0];
    bf1[2]  = bf0[2];
    bf1[4]  = bf0[4];
    bf1[6]  = bf0[6];
    bf1[8]  = bf0[8];
    bf1[10] = bf0[10];
    bf1[12] = bf0[12];
    bf1[14] = bf0[14];
    bf1[16] = bf0[16];
    bf1[18] = bf0[18];
    bf1[20] = bf0[20];
    bf1[22] = bf0[22];
    bf1[24] = bf0[24];
    bf1[26] = bf0[26];
    bf1[28] = bf0[28];
    bf1[30] = bf0[30];
    bf1[32] = transforms::halfBtf(cospiRowN2(cosBit)[63], bf0[32], cospiRowN2(cosBit)[1], bf0[63], cosBit);
    bf1[34] = transforms::halfBtf(cospiRowN2(cosBit)[47], bf0[34], cospiRowN2(cosBit)[17], bf0[61], cosBit);
    bf1[36] = transforms::halfBtf(cospiRowN2(cosBit)[55], bf0[36], cospiRowN2(cosBit)[9], bf0[59], cosBit);
    bf1[38] = transforms::halfBtf(cospiRowN2(cosBit)[39], bf0[38], cospiRowN2(cosBit)[25], bf0[57], cosBit);
    bf1[40] = transforms::halfBtf(cospiRowN2(cosBit)[59], bf0[40], cospiRowN2(cosBit)[5], bf0[55], cosBit);
    bf1[42] = transforms::halfBtf(cospiRowN2(cosBit)[43], bf0[42], cospiRowN2(cosBit)[21], bf0[53], cosBit);
    bf1[44] = transforms::halfBtf(cospiRowN2(cosBit)[51], bf0[44], cospiRowN2(cosBit)[13], bf0[51], cosBit);
    bf1[46] = transforms::halfBtf(cospiRowN2(cosBit)[35], bf0[46], cospiRowN2(cosBit)[29], bf0[49], cosBit);
    bf1[48] = transforms::halfBtf(cospiRowN2(cosBit)[3], bf0[48], -cospiRowN2(cosBit)[61], bf0[47], cosBit);
    bf1[50] = transforms::halfBtf(cospiRowN2(cosBit)[19], bf0[50], -cospiRowN2(cosBit)[45], bf0[45], cosBit);
    bf1[52] = transforms::halfBtf(cospiRowN2(cosBit)[11], bf0[52], -cospiRowN2(cosBit)[53], bf0[43], cosBit);
    bf1[54] = transforms::halfBtf(cospiRowN2(cosBit)[27], bf0[54], -cospiRowN2(cosBit)[37], bf0[41], cosBit);
    bf1[56] = transforms::halfBtf(cospiRowN2(cosBit)[7], bf0[56], -cospiRowN2(cosBit)[57], bf0[39], cosBit);
    bf1[58] = transforms::halfBtf(cospiRowN2(cosBit)[23], bf0[58], -cospiRowN2(cosBit)[41], bf0[37], cosBit);
    bf1[60] = transforms::halfBtf(cospiRowN2(cosBit)[15], bf0[60], -cospiRowN2(cosBit)[49], bf0[35], cosBit);
    bf1[62] = transforms::halfBtf(cospiRowN2(cosBit)[31], bf0[62], -cospiRowN2(cosBit)[33], bf0[33], cosBit);

    // stage 11
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[32];
    bf1[2]  = bf0[16];
    bf1[3]  = bf0[48];
    bf1[4]  = bf0[8];
    bf1[5]  = bf0[40];
    bf1[6]  = bf0[24];
    bf1[7]  = bf0[56];
    bf1[8]  = bf0[4];
    bf1[9]  = bf0[36];
    bf1[10] = bf0[20];
    bf1[11] = bf0[52];
    bf1[12] = bf0[12];
    bf1[13] = bf0[44];
    bf1[14] = bf0[28];
    bf1[15] = bf0[60];
    bf1[16] = bf0[2];
    bf1[17] = bf0[34];
    bf1[18] = bf0[18];
    bf1[19] = bf0[50];
    bf1[20] = bf0[10];
    bf1[21] = bf0[42];
    bf1[22] = bf0[26];
    bf1[23] = bf0[58];
    bf1[24] = bf0[6];
    bf1[25] = bf0[38];
    bf1[26] = bf0[22];
    bf1[27] = bf0[54];
    bf1[28] = bf0[14];
    bf1[29] = bf0[46];
    bf1[30] = bf0[30];
    bf1[31] = bf0[62];
}

void fidentity64N2(const std::int32_t* input, std::int32_t* output, int cosBit, const std::int8_t* stageRange) {
    (void)stageRange;
    (void)cosBit;
    for (std::int32_t i = 0; i < 32; ++i) {
        output[i] = transforms::roundShift((std::int64_t)input[i] * 4 * 5793, 12);
    }
    assert(stageRange[0] + 12 <= 32);
}


}  // namespace orc

struct Fixture64 {
    std::int32_t in[64];
};
const Fixture64 kFix64[] = {
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}},
    {{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
      17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
      33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48,
      49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64}},
    {{64, 63, 62, 61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 51, 50, 49,
      48, 47, 46, 45, 44, 43, 42, 41, 40, 39, 38, 37, 36, 35, 34, 33,
      32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17,
      16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1}},
    {{-16384, 8191, -4096, 2048, -1024, 512, -256, 128, -64, 32, -16, 8, -4, 2, -1, 12345,
      -12345, 999, -999, 500, -500, 250, -250, 125, -125, 63, -63, 31, -31, 15, -15, 7,
      7, -7, 15, -15, 31, -31, 63, -63, 125, -125, 250, -250, 500, -500, 999, -999,
      12345, -1, 2, -4, 8, -16, 32, -64, 128, -256, 512, -1024, 2048, -4096, 8191, -16384}},
};

TEST_CASE("w21s5 N2 64x64 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[2] = {13, 10};
    for (const auto& f : kFix64) {
        CAPTURE(f.in[0]);
        CAPTURE(f.in[32]);
        CAPTURE(f.in[63]);
        std::int32_t port[64] = {0};
        std::int32_t expect[64] = {0};
        // fidentity64 writes only the first 32 slots
        std::int32_t ident[32] = {0};
        orc::fidentity64N2(f.in, ident, 13, stageRange);
        transforms::fidentity64N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 32; ++i) {
            CAPTURE(i);
            CHECK(port[i] == ident[i]);
        }
        orc::fdct64N2(f.in, expect, 13, stageRange);
        transforms::fdct64N2(f.in, port, 13, stageRange);
        for (int i = 0; i < 32; ++i) {
            CAPTURE(i);
            CHECK(port[i] == expect[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S6: the N2 dispatch + the N2 2D core. Test-side transcriptions of:
//   third_party/SVT-AV1/Source/Lib/Codec/transforms.c :148-160
//     svt_av1_gen_fwd_stage_range (NOT landed on the lbd side - the TX1 core
//     skipped it; the hbd twin genFwdStageRangeHb is a different function)
//   :5629-5706 av1_tranform_two_d_core_N2_c (full-stack transcription; the
//     kernel pair arrives as template parameters wired to the orc:: kernel
//     twins, 3-arg with stage_range ignored - faithful to the reference
//     kernels' (void)stage_range)
// The N2 1D kernels write n/2 outputs each; the core halves the post-column
// shift, runs only row/2 row passes and zeroes everything outside the
// top-left (col/2)x(row/2) quadrant - the PF (partial-coefficient) shape.
// ---------------------------------------------------------------------------
namespace orc {

// svt_av1_round_shift_array_c (inv_transforms.c:2449-2464)
void roundShiftArrayN2(std::int32_t* arr, int size, int bit) {
    if (bit == 0) {
        return;
    }
    if (bit > 0) {
        for (int i = 0; i < size; ++i) {
            arr[i] = transforms::roundShift(arr[i], bit);
        }
    } else {
        for (int i = 0; i < size; ++i) {
            arr[i] = arr[i] * (1 << (-bit));
        }
    }
}

// svt_av1_gen_fwd_stage_range (transforms.c:148-160)
void genFwdStageRange(std::int8_t* stageRangeCol, std::int8_t* stageRangeRow,
                      const transforms::Txfm2dFlipCfg& cfg, int bd) {
    const std::int8_t* shift = cfg.shift;
    for (int i = 0; i < cfg.stageNumCol && i < 12; ++i) {
        stageRangeCol[i] =
            static_cast<std::int8_t>(cfg.stageRangeCol[i] + shift[0] + bd + 1);
    }
    for (int i = 0; i < cfg.stageNumRow && i < 12; ++i) {
        stageRangeRow[i] =
            static_cast<std::int8_t>(cfg.stageRangeRow[i] + shift[0] + shift[1] + bd + 1);
    }
}

// av1_tranform_two_d_core_N2_c (transforms.c:5629-5706), full-stack. The
// reference uses the output buffer as scratch; the transcription uses local
// temps zero-initialized (the stale upper half of tempOut is scattered into
// the unread buf region either way - named in the port).
template <typename ColFn, typename RowFn>
void fwdTxfm2dCoreN2(const std::int16_t* input, std::uint32_t stride, std::int32_t* output,
                     const transforms::Txfm2dFlipCfg& cfg, std::int32_t* buf, int bitDepth,
                     ColFn colFn, RowFn rowFn) {
    const int txfmSizeCol = transforms::txSizeWide(cfg.txSize);
    const int txfmSizeRow = transforms::txSizeHigh(cfg.txSize);
    const std::int8_t* shift = cfg.shift;
    const int rectType = transforms::rectTxLogRatio(txfmSizeCol, txfmSizeRow);

    std::int8_t stageRangeCol[12];
    std::int8_t stageRangeRow[12];
    orc::genFwdStageRange(stageRangeCol, stageRangeRow, cfg, bitDepth);

    const std::int8_t cosBitCol = cfg.cosBitCol;
    const std::int8_t cosBitRow = cfg.cosBitRow;

    std::int32_t tempIn[64];
    std::int32_t tempOut[64] = {0};

    // Columns
    for (int c = 0; c < txfmSizeCol; ++c) {
        if (cfg.udFlip == 0) {
            for (int r = 0; r < txfmSizeRow; ++r) {
                tempIn[r] = input[r * stride + c];
            }
        } else {
            for (int r = 0; r < txfmSizeRow; ++r) {
                // flip upside down
                tempIn[r] = input[(txfmSizeRow - r - 1) * stride + c];
            }
        }
        roundShiftArrayN2(tempIn, txfmSizeRow, -shift[0]);
        colFn(tempIn, tempOut, cosBitCol, stageRangeCol);
        roundShiftArrayN2(tempOut, txfmSizeRow / 2, -shift[1]);
        if (cfg.lrFlip == 0) {
            for (int r = 0; r < txfmSizeRow; ++r) {
                buf[r * txfmSizeCol + c] = tempOut[r];
            }
        } else {
            for (int r = 0; r < txfmSizeRow; ++r) {
                // flip from left to right
                buf[r * txfmSizeCol + (txfmSizeCol - c - 1)] = tempOut[r];
            }
        }
    }

    // Rows
    for (int r = 0; r < txfmSizeRow / 2; ++r) {
        rowFn(buf + r * txfmSizeCol, output + r * txfmSizeCol, cosBitRow, stageRangeRow);
        roundShiftArrayN2(output + r * txfmSizeCol, txfmSizeCol / 2, -shift[2]);

        if (rectType == 1 || rectType == -1) {
            // Multiply everything by Sqrt2 if the transform is rectangular
            // and the size difference is a factor of 2.
            for (int c = 0; c < txfmSizeCol / 2; ++c) {
                output[r * txfmSizeCol + c] = transforms::roundShift(
                    static_cast<std::int64_t>(output[r * txfmSizeCol + c]) * 5793, 12);
            }
        }
    }

    for (int i = 0; i < (txfmSizeCol * txfmSizeRow); ++i) {
        if (i % txfmSizeCol >= (txfmSizeCol >> 1) || i / txfmSizeCol >= (txfmSizeRow >> 1)) {
            output[i] = 0;
        }
    }
}

// The ADST32 arm: the reference N2 dispatch routes ADST32 to the BASE
// av1_fadst32_new (transforms.c:1908, (void)stage_range); the landed base
// twin fadst32B is GATE-validated, so the oracle reuses it (paired-metric).
void fadst32BOrC(const std::int32_t* in, std::int32_t* out, int cb, const std::int8_t*) {
    transforms::fadst32B(in, out, cb);
}

// 4-arg wrappers presenting the 3-arg orc:: kernel twins through the
// reference's TxfmFunc shape (stage_range ignored - faithful to the
// reference kernels' (void)stage_range). Named functions so the test's
// dispatch picks have one uniform type.
void fdct4N2x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct4N2(i, o, cb); }
void fadst4N2x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fadst4N2(i, o, cb); }
void fdct8N2x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct8N2(i, o, cb); }
void fadst8N2x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fadst8N2(i, o, cb); }
void fdct16N2x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct16N2(i, o, cb); }
void fadst16N2x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fadst16N2(i, o, cb); }
void fdct32N2x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct32N2(i, o, cb); }
void fdct64N2x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t* sr) { fdct64N2(i, o, cb, sr); }
void noopN2(const std::int32_t*, std::int32_t*, int, const std::int8_t*) {}

}  // namespace orc

TEST_CASE("w21s6 genFwdStageRange pairs with the transcription oracle") {
    // sizes/types whose cfgs exercise different stage counts + shifts
    struct CfgCase {
        transforms::TxType type;
        transforms::TxSize size;
    };
    const CfgCase cases[] = {
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_4X4},
        {transforms::TxType::ADST_DCT, transforms::TxSize::TX_8X8},
        {transforms::TxType::DCT_ADST, transforms::TxSize::TX_16X16},
        {transforms::TxType::ADST_ADST, transforms::TxSize::TX_32X32},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_64X64},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_64X32},
    };
    for (const auto& cc : cases) {
        transforms::Txfm2dFlipCfg cfg;
        transforms::fwdTransformConfig(cc.type, cc.size, cfg);
        std::int8_t portCol[12] = {0};
        std::int8_t portRow[12] = {0};
        std::int8_t orcCol[12] = {0};
        std::int8_t orcRow[12] = {0};
        transforms::genFwdStageRange(portCol, portRow, cfg, 8);
        orc::genFwdStageRange(orcCol, orcRow, cfg, 8);
        for (int i = 0; i < 12; ++i) {
            CAPTURE(i);
            CHECK(portCol[i] == orcCol[i]);
            CHECK(portRow[i] == orcRow[i]);
        }
    }
}

TEST_CASE("w21s6 N2 2D core pairs with the full-stack transcription oracle") {
    struct CoreCase {
        transforms::TxType type;
        transforms::TxSize size;
        int pattern;
        bool flips;
    };
    const CoreCase cases[] = {
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_4X4, 0, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_4X4, 1, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_4X4, 2, false},
        {transforms::TxType::ADST_DCT, transforms::TxSize::TX_4X4, 0, false},
        {transforms::TxType::DCT_ADST, transforms::TxSize::TX_4X4, 0, false},
        {transforms::TxType::ADST_ADST, transforms::TxSize::TX_4X4, 0, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_8X8, 0, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_8X8, 1, true},
        {transforms::TxType::DCT_ADST, transforms::TxSize::TX_8X8, 2, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_16X16, 0, false},
        {transforms::TxType::ADST_ADST, transforms::TxSize::TX_16X16, 0, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_32X32, 0, false},
        {transforms::TxType::ADST_ADST, transforms::TxSize::TX_32X32, 0, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_64X64, 0, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_64X32, 0, false},
    };
    for (const auto& cc : cases) {
        CAPTURE(static_cast<int>(cc.type));
        CAPTURE(static_cast<int>(cc.size));
        CAPTURE(cc.pattern);
        CAPTURE(cc.flips);
        const int col = transforms::txSizeWide(cc.size);
        const int row = transforms::txSizeHigh(cc.size);
        std::vector<std::int16_t> in(col * row);
        for (int i = 0; i < col * row; ++i) {
            if (cc.pattern == 0) {
                in[i] = static_cast<std::int16_t>(i - (col * row) / 2);
            } else if (cc.pattern == 1) {
                in[i] = static_cast<std::int16_t>((i % 2 ? -1 : 1) * (1 + (i * 37) % 251));
            } else {
                in[i] = static_cast<std::int16_t>(i == (col * row) / 3 ? 4096 : 0);
            }
        }
        transforms::Txfm2dFlipCfg cfg;
        transforms::fwdTransformConfig(cc.type, cc.size, cfg);
        if (cc.flips) {
            cfg.udFlip = 1;
            cfg.lrFlip = 1;
        }
        std::vector<std::int32_t> portOut(col * row, 0x5a5a5a5a);
        std::vector<std::int32_t> orcOut(col * row, 0x5a5a5a5a);
        std::vector<std::int32_t> buf(col * row, 0);
        // kernel pair per the landed cfg's 1D types; the ADST32 arm reuses
        // the landed base twin (paired-metric, named above)
        using KFn = void (*)(const std::int32_t*, std::int32_t*, int, const std::int8_t*);
        auto pick = [](transforms::TxfmTypeLs t) -> KFn {
            switch (t) {
            case transforms::TxfmTypeLs::DCT4: return orc::fdct4N2x;
            case transforms::TxfmTypeLs::ADST4: return orc::fadst4N2x;
            case transforms::TxfmTypeLs::DCT8: return orc::fdct8N2x;
            case transforms::TxfmTypeLs::ADST8: return orc::fadst8N2x;
            case transforms::TxfmTypeLs::DCT16: return orc::fdct16N2x;
            case transforms::TxfmTypeLs::ADST16: return orc::fadst16N2x;
            case transforms::TxfmTypeLs::DCT32: return orc::fdct32N2x;
            case transforms::TxfmTypeLs::ADST32: return orc::fadst32BOrC;
            case transforms::TxfmTypeLs::DCT64: return orc::fdct64N2x;
            default: return orc::noopN2;
            }
        };
        orc::fwdTxfm2dCoreN2(in.data(), col, orcOut.data(), cfg, buf.data(), 8,
                             pick(cfg.txfmTypeCol), pick(cfg.txfmTypeRow));
        transforms::fwdTxfm2dCoreN2(in.data(), col, portOut.data(), cfg, buf.data(), 8);
        for (int i = 0; i < col * row; ++i) {
            CAPTURE(i);
            CHECK(portOut[i] == orcOut[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S7: the 19 N2 wrappers (transforms.c:5708-5859, 133 nb measured) pair
// against the S6 full-stack orc core. Every reference wrapper is the same
// three-statement shape (local intermediate buffer + svt_aom_transform_config
// + av1_tranform_two_d_core_N2_c), so the test pins the (wrapper -> TxSize)
// mapping and the config+core passthrough for every size, over a ramp and a
// signed pattern.
// ---------------------------------------------------------------------------
TEST_CASE("w21s7 N2 wrappers pair with the full-stack transcription oracle") {
    using WrapperFn = void (*)(const std::int16_t*, std::int32_t*, std::uint32_t,
                               transforms::TxType, int);
    using KFn = void (*)(const std::int32_t*, std::int32_t*, int, const std::int8_t*);
    auto pick = [](transforms::TxfmTypeLs t) -> KFn {
        switch (t) {
        case transforms::TxfmTypeLs::DCT4: return orc::fdct4N2x;
        case transforms::TxfmTypeLs::ADST4: return orc::fadst4N2x;
        case transforms::TxfmTypeLs::DCT8: return orc::fdct8N2x;
        case transforms::TxfmTypeLs::ADST8: return orc::fadst8N2x;
        case transforms::TxfmTypeLs::DCT16: return orc::fdct16N2x;
        case transforms::TxfmTypeLs::ADST16: return orc::fadst16N2x;
        case transforms::TxfmTypeLs::DCT32: return orc::fdct32N2x;
        case transforms::TxfmTypeLs::ADST32: return orc::fadst32BOrC;
        case transforms::TxfmTypeLs::DCT64: return orc::fdct64N2x;
        default: return orc::noopN2;
        }
    };
    struct WrapCase {
        WrapperFn fn;
        const char* name;
        transforms::TxSize size;
    };
    const WrapCase cases[] = {
        {transforms::fwdTxfm2d4x4N2, "4x4", transforms::TxSize::TX_4X4},
        {transforms::fwdTxfm2d8x8N2, "8x8", transforms::TxSize::TX_8X8},
        {transforms::fwdTxfm2d16x16N2, "16x16", transforms::TxSize::TX_16X16},
        {transforms::fwdTxfm2d32x32N2, "32x32", transforms::TxSize::TX_32X32},
        {transforms::fwdTxfm2d64x64N2, "64x64", transforms::TxSize::TX_64X64},
        {transforms::fwdTxfm2d64x32N2, "64x32", transforms::TxSize::TX_64X32},
        {transforms::fwdTxfm2d32x64N2, "32x64", transforms::TxSize::TX_32X64},
        {transforms::fwdTxfm2d64x16N2, "64x16", transforms::TxSize::TX_64X16},
        {transforms::fwdTxfm2d16x64N2, "16x64", transforms::TxSize::TX_16X64},
        {transforms::fwdTxfm2d32x16N2, "32x16", transforms::TxSize::TX_32X16},
        {transforms::fwdTxfm2d16x32N2, "16x32", transforms::TxSize::TX_16X32},
        {transforms::fwdTxfm2d32x8N2, "32x8", transforms::TxSize::TX_32X8},
        {transforms::fwdTxfm2d8x32N2, "8x32", transforms::TxSize::TX_8X32},
        {transforms::fwdTxfm2d16x8N2, "16x8", transforms::TxSize::TX_16X8},
        {transforms::fwdTxfm2d8x16N2, "8x16", transforms::TxSize::TX_8X16},
        {transforms::fwdTxfm2d16x4N2, "16x4", transforms::TxSize::TX_16X4},
        {transforms::fwdTxfm2d4x16N2, "4x16", transforms::TxSize::TX_4X16},
        {transforms::fwdTxfm2d8x4N2, "8x4", transforms::TxSize::TX_8X4},
        {transforms::fwdTxfm2d4x8N2, "4x8", transforms::TxSize::TX_4X8},
    };
    for (const auto& cc : cases) {
        CAPTURE(cc.name);
        for (int pattern = 0; pattern < 2; ++pattern) {
            CAPTURE(pattern);
            const int col = transforms::txSizeWide(cc.size);
            const int row = transforms::txSizeHigh(cc.size);
            std::vector<std::int16_t> in(col * row);
            for (int i = 0; i < col * row; ++i) {
                if (pattern == 0) {
                    in[i] = static_cast<std::int16_t>(i - (col * row) / 2);
                } else {
                    in[i] = static_cast<std::int16_t>((i % 2 ? -1 : 1) * (1 + (i * 37) % 251));
                }
            }
            transforms::Txfm2dFlipCfg cfg;
            transforms::fwdTransformConfig(transforms::TxType::DCT_DCT, cc.size, cfg);
            std::vector<std::int32_t> portOut(col * row, 0x5a5a5a5a);
            std::vector<std::int32_t> orcOut(col * row, 0x5a5a5a5a);
            std::vector<std::int32_t> bufOrc(col * row, 0);
            cc.fn(in.data(), portOut.data(), static_cast<std::uint32_t>(col),
                  transforms::TxType::DCT_DCT, 8);
            orc::fwdTxfm2dCoreN2(in.data(), col, orcOut.data(), cfg, bufOrc.data(), 8,
                                 pick(cfg.txfmTypeCol), pick(cfg.txfmTypeRow));
            for (int i = 0; i < col * row; ++i) {
                CHECK(portOut[i] == orcOut[i]);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S8: the N4 4x4/8x8 kernels (transforms.c:5860-6053, 163 nb measured):
// fdct4/fadst4/fidentity4 (4 in -> 1 out) + fdct8/fadst8/fidentity8 (8 in ->
// 2 out, output-as-scratch through the pointer swaps). The orc transcribes
// the span 1:1; the cospi side uses the S6 bit-parameterized kCospiN2 rows.
// Named: the ADST4 sinpi side pins transforms::sinpi13 - the only sinpi row
// the landed public API carries, and the only one the 4x4 ADST usage reaches
// (4x4 cos_bit is 13/13); the test therefore calls fadst4N4 at 13 only.
// ---------------------------------------------------------------------------
namespace orc {
void fdct4N4(const std::int32_t* input, std::int32_t* output, int cosBit) {
    const std::int32_t* cospi = cospiRowN2(cosBit);
    std::int32_t step[2];
    // stage 1
    step[0] = input[0] + input[3];
    step[1] = input[1] + input[2];
    output[0] = transforms::halfBtf(cospi[32], step[0], cospi[32], step[1], cosBit);
}

void fadst4N4(const std::int32_t* input, std::int32_t* output, int cosBit) {
    std::int32_t x0 = input[0];
    std::int32_t x1 = input[1];
    std::int32_t x2 = input[2];
    std::int32_t x3 = input[3];
    if (!(x0 | x1 | x2 | x3)) {
        output[0] = output[1] = output[2] = output[3] = 0;
        return;
    }
    // stage 1 (sinpi13 pinned, see the named note above)
    std::int32_t s0 = transforms::sinpi13(1) * x0;
    std::int32_t s2 = transforms::sinpi13(2) * x1;
    std::int32_t s4 = transforms::sinpi13(3) * x2;
    std::int32_t s5 = transforms::sinpi13(4) * x3;
    // stage 3
    x0 = s0 + s2;
    // stage 4
    x0 = x0 + s5;
    // stage 5
    s0 = x0 + s4;
    // 1-D transform scaling factor is sqrt(2).
    output[0] = transforms::roundShift(s0, cosBit);
}

void fidentity4N4(const std::int32_t* input, std::int32_t* output, const std::int8_t* stageRange) {
    (void)stageRange;
    output[0] = transforms::roundShift(static_cast<std::int64_t>(input[0]) * 5793, 12);
    assert(stageRange[0] + 12 <= 32);
}

void fdct8N4(const std::int32_t* input, std::int32_t* output, int cosBit) {
    const std::int32_t* cospi = cospiRowN2(cosBit);
    std::int32_t* bf0 = nullptr;
    std::int32_t* bf1 = nullptr;
    std::int32_t step[8];
    // stage 1
    bf1 = output;
    bf1[0] = input[0] + input[7];
    bf1[1] = input[1] + input[6];
    bf1[2] = input[2] + input[5];
    bf1[3] = input[3] + input[4];
    bf1[4] = -input[4] + input[3];
    bf1[5] = -input[5] + input[2];
    bf1[6] = -input[6] + input[1];
    bf1[7] = -input[7] + input[0];
    // stage 2
    bf0 = output;
    bf1 = step;
    bf1[0] = bf0[0] + bf0[3];
    bf1[1] = bf0[1] + bf0[2];
    bf1[4] = bf0[4];
    bf1[5] = transforms::halfBtf(-cospi[32], bf0[5], cospi[32], bf0[6], cosBit);
    bf1[6] = transforms::halfBtf(cospi[32], bf0[6], cospi[32], bf0[5], cosBit);
    bf1[7] = bf0[7];
    // stage 3
    bf0 = step;
    bf1 = output;
    bf1[0] = transforms::halfBtf(cospi[32], bf0[0], cospi[32], bf0[1], cosBit);
    bf1[4] = bf0[4] + bf0[5];
    bf1[7] = bf0[7] + bf0[6];
    // stage 4
    bf0 = output;
    bf1 = step;
    bf1[0] = bf0[0];
    bf1[4] = transforms::halfBtf(cospi[56], bf0[4], cospi[8], bf0[7], cosBit);
    // stage 5
    bf0 = step;
    bf1 = output;
    bf1[0] = bf0[0];
    bf1[1] = bf0[4];
}

void fadst8N4(const std::int32_t* input, std::int32_t* output, int cosBit) {
    const std::int32_t* cospi = cospiRowN2(cosBit);
    std::int32_t* bf0 = nullptr;
    std::int32_t* bf1 = nullptr;
    std::int32_t step[8];
    assert(output != input);
    // stage 1
    bf1 = output;
    bf1[0] = input[0];
    bf1[1] = -input[7];
    bf1[2] = -input[3];
    bf1[3] = input[4];
    bf1[4] = -input[1];
    bf1[5] = input[6];
    bf1[6] = input[2];
    bf1[7] = -input[5];
    // stage 2
    bf0 = output;
    bf1 = step;
    bf1[0] = bf0[0];
    bf1[1] = bf0[1];
    bf1[2] = transforms::halfBtf(cospi[32], bf0[2], cospi[32], bf0[3], cosBit);
    bf1[3] = transforms::halfBtf(cospi[32], bf0[2], -cospi[32], bf0[3], cosBit);
    bf1[4] = bf0[4];
    bf1[5] = bf0[5];
    bf1[6] = transforms::halfBtf(cospi[32], bf0[6], cospi[32], bf0[7], cosBit);
    bf1[7] = transforms::halfBtf(cospi[32], bf0[6], -cospi[32], bf0[7], cosBit);
    // stage 3
    bf0 = step;
    bf1 = output;
    bf1[0] = bf0[0] + bf0[2];
    bf1[1] = bf0[1] + bf0[3];
    bf1[2] = bf0[0] - bf0[2];
    bf1[3] = bf0[1] - bf0[3];
    bf1[4] = bf0[4] + bf0[6];
    bf1[5] = bf0[5] + bf0[7];
    bf1[6] = bf0[4] - bf0[6];
    bf1[7] = bf0[5] - bf0[7];
    // stage 4
    bf0 = output;
    bf1 = step;
    bf1[0] = bf0[0];
    bf1[1] = bf0[1];
    bf1[2] = bf0[2];
    bf1[3] = bf0[3];
    bf1[4] = transforms::halfBtf(cospi[16], bf0[4], cospi[48], bf0[5], cosBit);
    bf1[5] = transforms::halfBtf(cospi[48], bf0[4], -cospi[16], bf0[5], cosBit);
    bf1[6] = transforms::halfBtf(-cospi[48], bf0[6], cospi[16], bf0[7], cosBit);
    bf1[7] = transforms::halfBtf(cospi[16], bf0[6], cospi[48], bf0[7], cosBit);
    // stage 5
    bf0 = step;
    bf1 = output;
    bf1[0] = bf0[0] + bf0[4];
    bf1[1] = bf0[1] + bf0[5];
    bf1[6] = bf0[2] - bf0[6];
    bf1[7] = bf0[3] - bf0[7];
    // stage 6
    bf0 = output;
    bf1 = step;
    bf1[1] = transforms::halfBtf(cospi[60], bf0[0], -cospi[4], bf0[1], cosBit);
    bf1[6] = transforms::halfBtf(cospi[52], bf0[6], cospi[12], bf0[7], cosBit);
    // stage 7
    bf0 = step;
    bf1 = output;
    bf1[0] = bf0[1];
    bf1[1] = bf0[6];
}

void fidentity8N4(const std::int32_t* input, std::int32_t* output) {
    for (int i = 0; i < 2; ++i) {
        output[i] = input[i] * 2;
    }
}
}  // namespace orc

TEST_CASE("w21s8 N4 4x4/8x8 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[12] = {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (int cosBit : {13, 12}) {
        // fdct4N4 (the 4x4 usage bit is 13; 12 guards the parameterization)
        for (const auto& f : kFix4) {
            CAPTURE(cosBit);
            CAPTURE(f.in[0]);
            CAPTURE(f.in[1]);
            CAPTURE(f.in[2]);
            CAPTURE(f.in[3]);
            std::int32_t port[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            std::int32_t orc[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            orc::fdct4N4(f.in, orc, cosBit);
            transforms::fdct4N4(f.in, port, cosBit, stageRange);
            CHECK(port[0] == orc[0]);
        }
        // fadst4N4 (sinpi side pinned at 13; the 12 run is skipped there)
        if (cosBit == 13) {
            for (const auto& f : kFix4) {
                CAPTURE(cosBit);
                CAPTURE(f.in[0]);
                CAPTURE(f.in[1]);
                CAPTURE(f.in[2]);
                CAPTURE(f.in[3]);
                std::int32_t port[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                        0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
                std::int32_t orc[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                       0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
                orc::fadst4N4(f.in, orc, cosBit);
                transforms::fadst4N4(f.in, port, cosBit, stageRange);
                CHECK(port[0] == orc[0]);
                // the all-zero early-out writes four zeros; pin them too
                CHECK(port[1] == orc[1]);
                CHECK(port[2] == orc[2]);
                CHECK(port[3] == orc[3]);
            }
        }
        // fdct8N4
        for (const auto& f : kFix8) {
            CAPTURE(cosBit);
            CAPTURE(f.in[0]);
            CAPTURE(f.in[1]);
            CAPTURE(f.in[2]);
            CAPTURE(f.in[3]);
            CAPTURE(f.in[4]);
            CAPTURE(f.in[5]);
            CAPTURE(f.in[6]);
            CAPTURE(f.in[7]);
            std::int32_t port[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            std::int32_t orc[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            orc::fdct8N4(f.in, orc, cosBit);
            transforms::fdct8N4(f.in, port, cosBit, stageRange);
            CHECK(port[0] == orc[0]);
            CHECK(port[1] == orc[1]);
        }
        // fadst8N4
        for (const auto& f : kFix8) {
            CAPTURE(cosBit);
            CAPTURE(f.in[0]);
            CAPTURE(f.in[1]);
            CAPTURE(f.in[2]);
            CAPTURE(f.in[3]);
            CAPTURE(f.in[4]);
            CAPTURE(f.in[5]);
            CAPTURE(f.in[6]);
            CAPTURE(f.in[7]);
            std::int32_t port[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            std::int32_t orc[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            orc::fadst8N4(f.in, orc, cosBit);
            transforms::fadst8N4(f.in, port, cosBit, stageRange);
            CHECK(port[0] == orc[0]);
            CHECK(port[1] == orc[1]);
        }
    }
    // fidentity4N4 (cos_bit ignored by the reference; the assert needs a
    // stage range with [0] <= 20 - the fwd 4x4 shift {2,0,0})
    for (const auto& f : kFix4) {
        CAPTURE(f.in[0]);
        std::int32_t port[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
        std::int32_t orc[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                               0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
        orc::fidentity4N4(f.in, orc, stageRange);
        transforms::fidentity4N4(f.in, port, 13, stageRange);
        CHECK(port[0] == orc[0]);
    }
    // fidentity8N4 (cos_bit and stage_range both ignored)
    for (const auto& f : kFix8) {
        CAPTURE(f.in[0]);
        CAPTURE(f.in[1]);
        std::int32_t port[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
        std::int32_t orc[8] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                               0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
        orc::fidentity8N4(f.in, orc);
        transforms::fidentity8N4(f.in, port, 13, stageRange);
        CHECK(port[0] == orc[0]);
        CHECK(port[1] == orc[1]);
    }
}

// ---------------------------------------------------------------------------
// W21/S9: the N4 16x16 kernels (transforms.c:6054-6330, 254 nb measured):
// fdct16/fadst16 (16 in -> 4 out, output-as-scratch through the pointer
// swaps; fadst16 indexes cospi, NOT sinpi - the N4 ADST factorization is its
// own) + fidentity16 (the sqrt2 form round_shift(in*2*5793,12) over four
// slots, with the reference's stage-range assert).
// ---------------------------------------------------------------------------
namespace orc {
void fdct16N4(const std::int32_t* input, std::int32_t* output, int cosBit) {
    const std::int32_t* cospi = cospiRowN2(cosBit);
    std::int32_t* bf0 = nullptr;
    std::int32_t* bf1 = nullptr;
    std::int32_t step[16];
    // stage 1
    bf1 = output;
    bf1[0]  = input[0] + input[15];
    bf1[1]  = input[1] + input[14];
    bf1[2]  = input[2] + input[13];
    bf1[3]  = input[3] + input[12];
    bf1[4]  = input[4] + input[11];
    bf1[5]  = input[5] + input[10];
    bf1[6]  = input[6] + input[9];
    bf1[7]  = input[7] + input[8];
    bf1[8]  = -input[8] + input[7];
    bf1[9]  = -input[9] + input[6];
    bf1[10] = -input[10] + input[5];
    bf1[11] = -input[11] + input[4];
    bf1[12] = -input[12] + input[3];
    bf1[13] = -input[13] + input[2];
    bf1[14] = -input[14] + input[1];
    bf1[15] = -input[15] + input[0];
    // stage 2
    bf0 = output;
    bf1 = step;
    bf1[0]  = bf0[0] + bf0[7];
    bf1[1]  = bf0[1] + bf0[6];
    bf1[2]  = bf0[2] + bf0[5];
    bf1[3]  = bf0[3] + bf0[4];
    bf1[4]  = -bf0[4] + bf0[3];
    bf1[5]  = -bf0[5] + bf0[2];
    bf1[6]  = -bf0[6] + bf0[1];
    bf1[7]  = -bf0[7] + bf0[0];
    bf1[8]  = bf0[8];
    bf1[9]  = bf0[9];
    bf1[10] = transforms::halfBtf(-cospi[32], bf0[10], cospi[32], bf0[13], cosBit);
    bf1[11] = transforms::halfBtf(-cospi[32], bf0[11], cospi[32], bf0[12], cosBit);
    bf1[12] = transforms::halfBtf(cospi[32], bf0[12], cospi[32], bf0[11], cosBit);
    bf1[13] = transforms::halfBtf(cospi[32], bf0[13], cospi[32], bf0[10], cosBit);
    bf1[14] = bf0[14];
    bf1[15] = bf0[15];
    // stage 3
    bf0 = step;
    bf1 = output;
    bf1[0]  = bf0[0] + bf0[3];
    bf1[1]  = bf0[1] + bf0[2];
    bf1[4]  = bf0[4];
    bf1[5]  = transforms::halfBtf(-cospi[32], bf0[5], cospi[32], bf0[6], cosBit);
    bf1[6]  = transforms::halfBtf(cospi[32], bf0[6], cospi[32], bf0[5], cosBit);
    bf1[7]  = bf0[7];
    bf1[8]  = bf0[8] + bf0[11];
    bf1[9]  = bf0[9] + bf0[10];
    bf1[10] = -bf0[10] + bf0[9];
    bf1[11] = -bf0[11] + bf0[8];
    bf1[12] = -bf0[12] + bf0[15];
    bf1[13] = -bf0[13] + bf0[14];
    bf1[14] = bf0[14] + bf0[13];
    bf1[15] = bf0[15] + bf0[12];
    // stage 4
    bf0 = output;
    bf1 = step;
    bf1[0]  = transforms::halfBtf(cospi[32], bf0[0], cospi[32], bf0[1], cosBit);
    bf1[4]  = bf0[4] + bf0[5];
    bf1[7]  = bf0[7] + bf0[6];
    bf1[8]  = bf0[8];
    bf1[9]  = transforms::halfBtf(-cospi[16], bf0[9], cospi[48], bf0[14], cosBit);
    bf1[10] = transforms::halfBtf(-cospi[48], bf0[10], -cospi[16], bf0[13], cosBit);
    bf1[11] = bf0[11];
    bf1[12] = bf0[12];
    bf1[13] = transforms::halfBtf(cospi[48], bf0[13], -cospi[16], bf0[10], cosBit);
    bf1[14] = transforms::halfBtf(cospi[16], bf0[14], cospi[48], bf0[9], cosBit);
    bf1[15] = bf0[15];
    // stage 5
    bf0 = step;
    bf1 = output;
    bf1[0]  = bf0[0];
    bf1[4]  = transforms::halfBtf(cospi[56], bf0[4], cospi[8], bf0[7], cosBit);
    bf1[8]  = bf0[8] + bf0[9];
    bf1[11] = bf0[11] + bf0[10];
    bf1[12] = bf0[12] + bf0[13];
    bf1[15] = bf0[15] + bf0[14];
    // stage 6
    bf0 = output;
    bf1 = step;
    bf1[0]  = bf0[0];
    bf1[4]  = bf0[4];
    bf1[8]  = transforms::halfBtf(cospi[60], bf0[8], cospi[4], bf0[15], cosBit);
    bf1[12] = transforms::halfBtf(cospi[12], bf0[12], -cospi[52], bf0[11], cosBit);
    // stage 7
    bf0    = step;
    bf1    = output;
    bf1[0] = bf0[0];
    bf1[1] = bf0[8];
    bf1[2] = bf0[4];
    bf1[3] = bf0[12];
}

void fadst16N4(const std::int32_t* input, std::int32_t* output, int cosBit) {
    const std::int32_t* cospi = cospiRowN2(cosBit);
    std::int32_t* bf0 = nullptr;
    std::int32_t* bf1 = nullptr;
    std::int32_t step[16];
    assert(output != input);
    // stage 1
    bf1 = output;
    bf1[0]  = input[0];
    bf1[1]  = -input[15];
    bf1[2]  = -input[7];
    bf1[3]  = input[8];
    bf1[4]  = -input[3];
    bf1[5]  = input[12];
    bf1[6]  = input[4];
    bf1[7]  = -input[11];
    bf1[8]  = -input[1];
    bf1[9]  = input[14];
    bf1[10] = input[6];
    bf1[11] = -input[9];
    bf1[12] = input[2];
    bf1[13] = -input[13];
    bf1[14] = -input[5];
    bf1[15] = input[10];
    // stage 2
    bf0 = output;
    bf1 = step;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[1];
    bf1[2]  = transforms::halfBtf(cospi[32], bf0[2], cospi[32], bf0[3], cosBit);
    bf1[3]  = transforms::halfBtf(cospi[32], bf0[2], -cospi[32], bf0[3], cosBit);
    bf1[4]  = bf0[4];
    bf1[5]  = bf0[5];
    bf1[6]  = transforms::halfBtf(cospi[32], bf0[6], cospi[32], bf0[7], cosBit);
    bf1[7]  = transforms::halfBtf(cospi[32], bf0[6], -cospi[32], bf0[7], cosBit);
    bf1[8]  = bf0[8];
    bf1[9]  = bf0[9];
    bf1[10] = transforms::halfBtf(cospi[32], bf0[10], cospi[32], bf0[11], cosBit);
    bf1[11] = transforms::halfBtf(cospi[32], bf0[10], -cospi[32], bf0[11], cosBit);
    bf1[12] = bf0[12];
    bf1[13] = bf0[13];
    bf1[14] = transforms::halfBtf(cospi[32], bf0[14], cospi[32], bf0[15], cosBit);
    bf1[15] = transforms::halfBtf(cospi[32], bf0[14], -cospi[32], bf0[15], cosBit);
    // stage 3
    bf0 = step;
    bf1 = output;
    bf1[0]  = bf0[0] + bf0[2];
    bf1[1]  = bf0[1] + bf0[3];
    bf1[2]  = bf0[0] - bf0[2];
    bf1[3]  = bf0[1] - bf0[3];
    bf1[4]  = bf0[4] + bf0[6];
    bf1[5]  = bf0[5] + bf0[7];
    bf1[6]  = bf0[4] - bf0[6];
    bf1[7]  = bf0[5] - bf0[7];
    bf1[8]  = bf0[8] + bf0[10];
    bf1[9]  = bf0[9] + bf0[11];
    bf1[10] = bf0[8] - bf0[10];
    bf1[11] = bf0[9] - bf0[11];
    bf1[12] = bf0[12] + bf0[14];
    bf1[13] = bf0[13] + bf0[15];
    bf1[14] = bf0[12] - bf0[14];
    bf1[15] = bf0[13] - bf0[15];
    // stage 4
    bf0 = output;
    bf1 = step;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[1];
    bf1[2]  = bf0[2];
    bf1[3]  = bf0[3];
    bf1[4]  = transforms::halfBtf(cospi[16], bf0[4], cospi[48], bf0[5], cosBit);
    bf1[5]  = transforms::halfBtf(cospi[48], bf0[4], -cospi[16], bf0[5], cosBit);
    bf1[6]  = transforms::halfBtf(-cospi[48], bf0[6], cospi[16], bf0[7], cosBit);
    bf1[7]  = transforms::halfBtf(cospi[16], bf0[6], cospi[48], bf0[7], cosBit);
    bf1[8]  = bf0[8];
    bf1[9]  = bf0[9];
    bf1[10] = bf0[10];
    bf1[11] = bf0[11];
    bf1[12] = transforms::halfBtf(cospi[16], bf0[12], cospi[48], bf0[13], cosBit);
    bf1[13] = transforms::halfBtf(cospi[48], bf0[12], -cospi[16], bf0[13], cosBit);
    bf1[14] = transforms::halfBtf(-cospi[48], bf0[14], cospi[16], bf0[15], cosBit);
    bf1[15] = transforms::halfBtf(cospi[16], bf0[14], cospi[48], bf0[15], cosBit);
    // stage 5
    bf0 = step;
    bf1 = output;
    bf1[0]  = bf0[0] + bf0[4];
    bf1[1]  = bf0[1] + bf0[5];
    bf1[2]  = bf0[2] + bf0[6];
    bf1[3]  = bf0[3] + bf0[7];
    bf1[4]  = bf0[0] - bf0[4];
    bf1[5]  = bf0[1] - bf0[5];
    bf1[6]  = bf0[2] - bf0[6];
    bf1[7]  = bf0[3] - bf0[7];
    bf1[8]  = bf0[8] + bf0[12];
    bf1[9]  = bf0[9] + bf0[13];
    bf1[10] = bf0[10] + bf0[14];
    bf1[11] = bf0[11] + bf0[15];
    bf1[12] = bf0[8] - bf0[12];
    bf1[13] = bf0[9] - bf0[13];
    bf1[14] = bf0[10] - bf0[14];
    bf1[15] = bf0[11] - bf0[15];
    // stage 6
    bf0 = output;
    bf1 = step;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[1];
    bf1[2]  = bf0[2];
    bf1[3]  = bf0[3];
    bf1[4]  = bf0[4];
    bf1[5]  = bf0[5];
    bf1[6]  = bf0[6];
    bf1[7]  = bf0[7];
    bf1[8]  = transforms::halfBtf(cospi[8], bf0[8], cospi[56], bf0[9], cosBit);
    bf1[9]  = transforms::halfBtf(cospi[56], bf0[8], -cospi[8], bf0[9], cosBit);
    bf1[10] = transforms::halfBtf(cospi[40], bf0[10], cospi[24], bf0[11], cosBit);
    bf1[11] = transforms::halfBtf(cospi[24], bf0[10], -cospi[40], bf0[11], cosBit);
    bf1[12] = transforms::halfBtf(-cospi[56], bf0[12], cospi[8], bf0[13], cosBit);
    bf1[13] = transforms::halfBtf(cospi[8], bf0[12], cospi[56], bf0[13], cosBit);
    bf1[14] = transforms::halfBtf(-cospi[24], bf0[14], cospi[40], bf0[15], cosBit);
    bf1[15] = transforms::halfBtf(cospi[40], bf0[14], cospi[24], bf0[15], cosBit);
    // stage 7
    bf0 = step;
    bf1 = output;
    bf1[0]  = bf0[0] + bf0[8];
    bf1[1]  = bf0[1] + bf0[9];
    bf1[2]  = bf0[2] + bf0[10];
    bf1[3]  = bf0[3] + bf0[11];
    bf1[12] = bf0[4] - bf0[12];
    bf1[13] = bf0[5] - bf0[13];
    bf1[14] = bf0[6] - bf0[14];
    bf1[15] = bf0[7] - bf0[15];
    // stage 8
    bf0 = output;
    bf1 = step;
    bf1[1]  = transforms::halfBtf(cospi[62], bf0[0], -cospi[2], bf0[1], cosBit);
    bf1[3]  = transforms::halfBtf(cospi[54], bf0[2], -cospi[10], bf0[3], cosBit);
    bf1[12] = transforms::halfBtf(cospi[50], bf0[12], cospi[14], bf0[13], cosBit);
    bf1[14] = transforms::halfBtf(cospi[58], bf0[14], cospi[6], bf0[15], cosBit);
    // stage 9
    bf0    = step;
    bf1    = output;
    bf1[0] = bf0[1];
    bf1[1] = bf0[14];
    bf1[2] = bf0[3];
    bf1[3] = bf0[12];
}

void fidentity16N4(const std::int32_t* input, std::int32_t* output, const std::int8_t* stageRange) {
    (void)stageRange;
    for (int i = 0; i < 4; ++i) {
        output[i] = transforms::roundShift(static_cast<std::int64_t>(input[i]) * 2 * 5793, 12);
    }
    assert(stageRange[0] + 12 <= 32);
}
}  // namespace orc

TEST_CASE("w21s9 N4 16x16 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[12] = {2, -2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (int cosBit : {13, 12}) {
        // fdct16N4 (16x16 usage: col 13 / row 12; both guarded)
        for (const auto& f : kFix16) {
            CAPTURE(cosBit);
            CAPTURE(f.in[0]);
            CAPTURE(f.in[7]);
            CAPTURE(f.in[15]);
            std::int32_t port[16] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            std::int32_t orc[16] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            orc::fdct16N4(f.in, orc, cosBit);
            transforms::fdct16N4(f.in, port, cosBit, stageRange);
            for (int i = 0; i < 4; ++i) {
                CHECK(port[i] == orc[i]);
            }
        }
        // fadst16N4 (cospi-indexed, no early-out)
        for (const auto& f : kFix16) {
            CAPTURE(cosBit);
            CAPTURE(f.in[0]);
            CAPTURE(f.in[7]);
            CAPTURE(f.in[15]);
            std::int32_t port[16] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            std::int32_t orc[16] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                    0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            orc::fadst16N4(f.in, orc, cosBit);
            transforms::fadst16N4(f.in, port, cosBit, stageRange);
            for (int i = 0; i < 4; ++i) {
                CHECK(port[i] == orc[i]);
            }
        }
    }
    // fidentity16N4 (cos_bit ignored; the assert needs stage_range[0] <= 20)
    for (const auto& f : kFix16) {
        CAPTURE(f.in[0]);
        std::int32_t port[16] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
        std::int32_t orc[16] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
        orc::fidentity16N4(f.in, orc, stageRange);
        transforms::fidentity16N4(f.in, port, 13, stageRange);
        for (int i = 0; i < 4; ++i) {
            CHECK(port[i] == orc[i]);
        }
    }
}


// ---------------------------------------------------------------------------
// W21/S10: the N4 32x32 kernels (transforms.c:6331-6587, 244 nb measured):
// fdct32 (32 in -> 8 out, output-as-scratch through the pointer swaps; the
// reference carries NO assert(output != input) here, unlike the 8/16-wide
// ADSTs) + fidentity32 (input*4 over eight slots - NOT the sqrt2 form of the
// 4/16-wide identities, and no stage-range assert, carried 1:1). The orc
// bodies are mechanically derived from the pinned reference (token-level
// port of the C text), so no transcription drift is possible.
// ---------------------------------------------------------------------------
namespace orc {
void fdct32N4(const std::int32_t* input, std::int32_t* output, int cosBit) {
    const std::int32_t* cospi = cospiRowN2(cosBit);

    std::int32_t *bf0, *bf1;
    std::int32_t  step[32];

    // stage 0;

    // stage 1;
    bf1     = output;
    bf1[0]  = input[0] + input[31];
    bf1[1]  = input[1] + input[30];
    bf1[2]  = input[2] + input[29];
    bf1[3]  = input[3] + input[28];
    bf1[4]  = input[4] + input[27];
    bf1[5]  = input[5] + input[26];
    bf1[6]  = input[6] + input[25];
    bf1[7]  = input[7] + input[24];
    bf1[8]  = input[8] + input[23];
    bf1[9]  = input[9] + input[22];
    bf1[10] = input[10] + input[21];
    bf1[11] = input[11] + input[20];
    bf1[12] = input[12] + input[19];
    bf1[13] = input[13] + input[18];
    bf1[14] = input[14] + input[17];
    bf1[15] = input[15] + input[16];
    bf1[16] = -input[16] + input[15];
    bf1[17] = -input[17] + input[14];
    bf1[18] = -input[18] + input[13];
    bf1[19] = -input[19] + input[12];
    bf1[20] = -input[20] + input[11];
    bf1[21] = -input[21] + input[10];
    bf1[22] = -input[22] + input[9];
    bf1[23] = -input[23] + input[8];
    bf1[24] = -input[24] + input[7];
    bf1[25] = -input[25] + input[6];
    bf1[26] = -input[26] + input[5];
    bf1[27] = -input[27] + input[4];
    bf1[28] = -input[28] + input[3];
    bf1[29] = -input[29] + input[2];
    bf1[30] = -input[30] + input[1];
    bf1[31] = -input[31] + input[0];

    // stage 2
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0] + bf0[15];
    bf1[1]  = bf0[1] + bf0[14];
    bf1[2]  = bf0[2] + bf0[13];
    bf1[3]  = bf0[3] + bf0[12];
    bf1[4]  = bf0[4] + bf0[11];
    bf1[5]  = bf0[5] + bf0[10];
    bf1[6]  = bf0[6] + bf0[9];
    bf1[7]  = bf0[7] + bf0[8];
    bf1[8]  = -bf0[8] + bf0[7];
    bf1[9]  = -bf0[9] + bf0[6];
    bf1[10] = -bf0[10] + bf0[5];
    bf1[11] = -bf0[11] + bf0[4];
    bf1[12] = -bf0[12] + bf0[3];
    bf1[13] = -bf0[13] + bf0[2];
    bf1[14] = -bf0[14] + bf0[1];
    bf1[15] = -bf0[15] + bf0[0];
    bf1[16] = bf0[16];
    bf1[17] = bf0[17];
    bf1[18] = bf0[18];
    bf1[19] = bf0[19];
    bf1[20] = transforms::halfBtf(-cospi[32], bf0[20], cospi[32], bf0[27], cosBit);
    bf1[21] = transforms::halfBtf(-cospi[32], bf0[21], cospi[32], bf0[26], cosBit);
    bf1[22] = transforms::halfBtf(-cospi[32], bf0[22], cospi[32], bf0[25], cosBit);
    bf1[23] = transforms::halfBtf(-cospi[32], bf0[23], cospi[32], bf0[24], cosBit);
    bf1[24] = transforms::halfBtf(cospi[32], bf0[24], cospi[32], bf0[23], cosBit);
    bf1[25] = transforms::halfBtf(cospi[32], bf0[25], cospi[32], bf0[22], cosBit);
    bf1[26] = transforms::halfBtf(cospi[32], bf0[26], cospi[32], bf0[21], cosBit);
    bf1[27] = transforms::halfBtf(cospi[32], bf0[27], cospi[32], bf0[20], cosBit);
    bf1[28] = bf0[28];
    bf1[29] = bf0[29];
    bf1[30] = bf0[30];
    bf1[31] = bf0[31];

    // stage 3
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0] + bf0[7];
    bf1[1]  = bf0[1] + bf0[6];
    bf1[2]  = bf0[2] + bf0[5];
    bf1[3]  = bf0[3] + bf0[4];
    bf1[4]  = -bf0[4] + bf0[3];
    bf1[5]  = -bf0[5] + bf0[2];
    bf1[6]  = -bf0[6] + bf0[1];
    bf1[7]  = -bf0[7] + bf0[0];
    bf1[8]  = bf0[8];
    bf1[9]  = bf0[9];
    bf1[10] = transforms::halfBtf(-cospi[32], bf0[10], cospi[32], bf0[13], cosBit);
    bf1[11] = transforms::halfBtf(-cospi[32], bf0[11], cospi[32], bf0[12], cosBit);
    bf1[12] = transforms::halfBtf(cospi[32], bf0[12], cospi[32], bf0[11], cosBit);
    bf1[13] = transforms::halfBtf(cospi[32], bf0[13], cospi[32], bf0[10], cosBit);
    bf1[14] = bf0[14];
    bf1[15] = bf0[15];
    bf1[16] = bf0[16] + bf0[23];
    bf1[17] = bf0[17] + bf0[22];
    bf1[18] = bf0[18] + bf0[21];
    bf1[19] = bf0[19] + bf0[20];
    bf1[20] = -bf0[20] + bf0[19];
    bf1[21] = -bf0[21] + bf0[18];
    bf1[22] = -bf0[22] + bf0[17];
    bf1[23] = -bf0[23] + bf0[16];
    bf1[24] = -bf0[24] + bf0[31];
    bf1[25] = -bf0[25] + bf0[30];
    bf1[26] = -bf0[26] + bf0[29];
    bf1[27] = -bf0[27] + bf0[28];
    bf1[28] = bf0[28] + bf0[27];
    bf1[29] = bf0[29] + bf0[26];
    bf1[30] = bf0[30] + bf0[25];
    bf1[31] = bf0[31] + bf0[24];

    // stage 4
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0] + bf0[3];
    bf1[1]  = bf0[1] + bf0[2];
    bf1[4]  = bf0[4];
    bf1[5]  = transforms::halfBtf(-cospi[32], bf0[5], cospi[32], bf0[6], cosBit);
    bf1[6]  = transforms::halfBtf(cospi[32], bf0[6], cospi[32], bf0[5], cosBit);
    bf1[7]  = bf0[7];
    bf1[8]  = bf0[8] + bf0[11];
    bf1[9]  = bf0[9] + bf0[10];
    bf1[10] = -bf0[10] + bf0[9];
    bf1[11] = -bf0[11] + bf0[8];
    bf1[12] = -bf0[12] + bf0[15];
    bf1[13] = -bf0[13] + bf0[14];
    bf1[14] = bf0[14] + bf0[13];
    bf1[15] = bf0[15] + bf0[12];
    bf1[16] = bf0[16];
    bf1[17] = bf0[17];
    bf1[18] = transforms::halfBtf(-cospi[16], bf0[18], cospi[48], bf0[29], cosBit);
    bf1[19] = transforms::halfBtf(-cospi[16], bf0[19], cospi[48], bf0[28], cosBit);
    bf1[20] = transforms::halfBtf(-cospi[48], bf0[20], -cospi[16], bf0[27], cosBit);
    bf1[21] = transforms::halfBtf(-cospi[48], bf0[21], -cospi[16], bf0[26], cosBit);
    bf1[22] = bf0[22];
    bf1[23] = bf0[23];
    bf1[24] = bf0[24];
    bf1[25] = bf0[25];
    bf1[26] = transforms::halfBtf(cospi[48], bf0[26], -cospi[16], bf0[21], cosBit);
    bf1[27] = transforms::halfBtf(cospi[48], bf0[27], -cospi[16], bf0[20], cosBit);
    bf1[28] = transforms::halfBtf(cospi[16], bf0[28], cospi[48], bf0[19], cosBit);
    bf1[29] = transforms::halfBtf(cospi[16], bf0[29], cospi[48], bf0[18], cosBit);
    bf1[30] = bf0[30];
    bf1[31] = bf0[31];

    // stage 5
    bf0     = step;
    bf1     = output;
    bf1[0]  = transforms::halfBtf(cospi[32], bf0[0], cospi[32], bf0[1], cosBit);
    bf1[4]  = bf0[4] + bf0[5];
    bf1[7]  = bf0[7] + bf0[6];
    bf1[8]  = bf0[8];
    bf1[9]  = transforms::halfBtf(-cospi[16], bf0[9], cospi[48], bf0[14], cosBit);
    bf1[10] = transforms::halfBtf(-cospi[48], bf0[10], -cospi[16], bf0[13], cosBit);
    bf1[11] = bf0[11];
    bf1[12] = bf0[12];
    bf1[13] = transforms::halfBtf(cospi[48], bf0[13], -cospi[16], bf0[10], cosBit);
    bf1[14] = transforms::halfBtf(cospi[16], bf0[14], cospi[48], bf0[9], cosBit);
    bf1[15] = bf0[15];
    bf1[16] = bf0[16] + bf0[19];
    bf1[17] = bf0[17] + bf0[18];
    bf1[18] = -bf0[18] + bf0[17];
    bf1[19] = -bf0[19] + bf0[16];
    bf1[20] = -bf0[20] + bf0[23];
    bf1[21] = -bf0[21] + bf0[22];
    bf1[22] = bf0[22] + bf0[21];
    bf1[23] = bf0[23] + bf0[20];
    bf1[24] = bf0[24] + bf0[27];
    bf1[25] = bf0[25] + bf0[26];
    bf1[26] = -bf0[26] + bf0[25];
    bf1[27] = -bf0[27] + bf0[24];
    bf1[28] = -bf0[28] + bf0[31];
    bf1[29] = -bf0[29] + bf0[30];
    bf1[30] = bf0[30] + bf0[29];
    bf1[31] = bf0[31] + bf0[28];

    // stage 6
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0];
    bf1[4]  = transforms::halfBtf(cospi[56], bf0[4], cospi[8], bf0[7], cosBit);
    bf1[8]  = bf0[8] + bf0[9];
    bf1[11] = bf0[11] + bf0[10];
    bf1[12] = bf0[12] + bf0[13];
    bf1[15] = bf0[15] + bf0[14];
    bf1[16] = bf0[16];
    bf1[17] = transforms::halfBtf(-cospi[8], bf0[17], cospi[56], bf0[30], cosBit);
    bf1[18] = transforms::halfBtf(-cospi[56], bf0[18], -cospi[8], bf0[29], cosBit);
    bf1[19] = bf0[19];
    bf1[20] = bf0[20];
    bf1[21] = transforms::halfBtf(-cospi[40], bf0[21], cospi[24], bf0[26], cosBit);
    bf1[22] = transforms::halfBtf(-cospi[24], bf0[22], -cospi[40], bf0[25], cosBit);
    bf1[23] = bf0[23];
    bf1[24] = bf0[24];
    bf1[25] = transforms::halfBtf(cospi[24], bf0[25], -cospi[40], bf0[22], cosBit);
    bf1[26] = transforms::halfBtf(cospi[40], bf0[26], cospi[24], bf0[21], cosBit);
    bf1[27] = bf0[27];
    bf1[28] = bf0[28];
    bf1[29] = transforms::halfBtf(cospi[56], bf0[29], -cospi[8], bf0[18], cosBit);
    bf1[30] = transforms::halfBtf(cospi[8], bf0[30], cospi[56], bf0[17], cosBit);
    bf1[31] = bf0[31];

    // stage 7
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[4]  = bf0[4];
    bf1[8]  = transforms::halfBtf(cospi[60], bf0[8], cospi[4], bf0[15], cosBit);
    bf1[12] = transforms::halfBtf(cospi[12], bf0[12], -cospi[52], bf0[11], cosBit);
    bf1[16] = bf0[16] + bf0[17];
    bf1[19] = bf0[19] + bf0[18];
    bf1[20] = bf0[20] + bf0[21];
    bf1[23] = bf0[23] + bf0[22];
    bf1[24] = bf0[24] + bf0[25];
    bf1[27] = bf0[27] + bf0[26];
    bf1[28] = bf0[28] + bf0[29];
    bf1[31] = bf0[31] + bf0[30];

    // stage 8
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0];
    bf1[4]  = bf0[4];
    bf1[8]  = bf0[8];
    bf1[12] = bf0[12];
    bf1[16] = transforms::halfBtf(cospi[62], bf0[16], cospi[2], bf0[31], cosBit);
    bf1[20] = transforms::halfBtf(cospi[54], bf0[20], cospi[10], bf0[27], cosBit);
    bf1[24] = transforms::halfBtf(cospi[6], bf0[24], -cospi[58], bf0[23], cosBit);
    bf1[28] = transforms::halfBtf(cospi[14], bf0[28], -cospi[50], bf0[19], cosBit);

    // stage 9
    bf0    = step;
    bf1    = output;
    bf1[0] = bf0[0];
    bf1[1] = bf0[16];
    bf1[2] = bf0[8];
    bf1[3] = bf0[24];
    bf1[4] = bf0[4];
    bf1[5] = bf0[20];
    bf1[6] = bf0[12];
    bf1[7] = bf0[28];
}

void fidentity32N4(const std::int32_t* input, std::int32_t* output, int cosBit,
                  const std::int8_t* stageRange) {
    (void)cosBit;
    (void)stageRange;
    for (std::int32_t i = 0; i < 8; ++i) {
        output[i] = input[i] * 4;
    }
}
}  // namespace orc

TEST_CASE("w21s10 N4 32x32 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[12] = {2, -4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (int cosBit : {12, 13}) {
        // fdct32N4 (the 32x32 usage bit is 12; 13 guards the parameterization)
        for (const auto& f : kFix32) {
            CAPTURE(cosBit);
            CAPTURE(f.in[0]);
            CAPTURE(f.in[15]);
            CAPTURE(f.in[31]);
            std::int32_t port[32] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            std::int32_t orcOut[32] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                       0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                       0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                       0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                       0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                       0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                       0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                       0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
            orc::fdct32N4(f.in, orcOut, cosBit);
            transforms::fdct32N4(f.in, port, cosBit, stageRange);
            for (int i = 0; i < 8; ++i) {
                CHECK(port[i] == orcOut[i]);
            }
        }
    }
    // fidentity32N4 (input*4 over eight slots; cos_bit and stage_range ignored)
    for (const auto& f : kFix32) {
        CAPTURE(f.in[0]);
        CAPTURE(f.in[7]);
        std::int32_t port[32] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
        std::int32_t orcOut[32] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                   0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a};
        orc::fidentity32N4(f.in, orcOut, 12, stageRange);
        transforms::fidentity32N4(f.in, port, 12, stageRange);
        for (int i = 0; i < 8; ++i) {
            CHECK(port[i] == orcOut[i]);
        }
    }
}


// ---------------------------------------------------------------------------
// W21/S11: the N4 64x64 kernels (transforms.c:6588-7189, 587 nb measured -
// atomic oversized by design, the two kernels share one buffer/fixture pair):
// fdct64 (64 in -> 16 out, eleven stages, output-as-scratch through the
// pointer swaps) + fidentity64 (the sqrt2 form round_shift(in*4*5793,12)
// over sixteen slots with the reference's stage-range assert). The reference
// declares av1_fidentity64_N4_c static; the port makes it public like the
// rest of the family (the S5 named deviation). The orc bodies are
// mechanically derived from the pinned reference (token-level port of the C
// text), so no transcription drift is possible.
// ---------------------------------------------------------------------------
namespace orc {
void fdct64N4(const std::int32_t* input, std::int32_t* output, int cosBit) {
    const std::int32_t* cospi = cospiRowN2(cosBit);

    std::int32_t *bf0, *bf1;
    std::int32_t  step[64];

    // stage 0;

    // stage 1;
    bf1     = output;
    bf1[0]  = input[0] + input[63];
    bf1[1]  = input[1] + input[62];
    bf1[2]  = input[2] + input[61];
    bf1[3]  = input[3] + input[60];
    bf1[4]  = input[4] + input[59];
    bf1[5]  = input[5] + input[58];
    bf1[6]  = input[6] + input[57];
    bf1[7]  = input[7] + input[56];
    bf1[8]  = input[8] + input[55];
    bf1[9]  = input[9] + input[54];
    bf1[10] = input[10] + input[53];
    bf1[11] = input[11] + input[52];
    bf1[12] = input[12] + input[51];
    bf1[13] = input[13] + input[50];
    bf1[14] = input[14] + input[49];
    bf1[15] = input[15] + input[48];
    bf1[16] = input[16] + input[47];
    bf1[17] = input[17] + input[46];
    bf1[18] = input[18] + input[45];
    bf1[19] = input[19] + input[44];
    bf1[20] = input[20] + input[43];
    bf1[21] = input[21] + input[42];
    bf1[22] = input[22] + input[41];
    bf1[23] = input[23] + input[40];
    bf1[24] = input[24] + input[39];
    bf1[25] = input[25] + input[38];
    bf1[26] = input[26] + input[37];
    bf1[27] = input[27] + input[36];
    bf1[28] = input[28] + input[35];
    bf1[29] = input[29] + input[34];
    bf1[30] = input[30] + input[33];
    bf1[31] = input[31] + input[32];
    bf1[32] = -input[32] + input[31];
    bf1[33] = -input[33] + input[30];
    bf1[34] = -input[34] + input[29];
    bf1[35] = -input[35] + input[28];
    bf1[36] = -input[36] + input[27];
    bf1[37] = -input[37] + input[26];
    bf1[38] = -input[38] + input[25];
    bf1[39] = -input[39] + input[24];
    bf1[40] = -input[40] + input[23];
    bf1[41] = -input[41] + input[22];
    bf1[42] = -input[42] + input[21];
    bf1[43] = -input[43] + input[20];
    bf1[44] = -input[44] + input[19];
    bf1[45] = -input[45] + input[18];
    bf1[46] = -input[46] + input[17];
    bf1[47] = -input[47] + input[16];
    bf1[48] = -input[48] + input[15];
    bf1[49] = -input[49] + input[14];
    bf1[50] = -input[50] + input[13];
    bf1[51] = -input[51] + input[12];
    bf1[52] = -input[52] + input[11];
    bf1[53] = -input[53] + input[10];
    bf1[54] = -input[54] + input[9];
    bf1[55] = -input[55] + input[8];
    bf1[56] = -input[56] + input[7];
    bf1[57] = -input[57] + input[6];
    bf1[58] = -input[58] + input[5];
    bf1[59] = -input[59] + input[4];
    bf1[60] = -input[60] + input[3];
    bf1[61] = -input[61] + input[2];
    bf1[62] = -input[62] + input[1];
    bf1[63] = -input[63] + input[0];

    // stage 2
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0] + bf0[31];
    bf1[1]  = bf0[1] + bf0[30];
    bf1[2]  = bf0[2] + bf0[29];
    bf1[3]  = bf0[3] + bf0[28];
    bf1[4]  = bf0[4] + bf0[27];
    bf1[5]  = bf0[5] + bf0[26];
    bf1[6]  = bf0[6] + bf0[25];
    bf1[7]  = bf0[7] + bf0[24];
    bf1[8]  = bf0[8] + bf0[23];
    bf1[9]  = bf0[9] + bf0[22];
    bf1[10] = bf0[10] + bf0[21];
    bf1[11] = bf0[11] + bf0[20];
    bf1[12] = bf0[12] + bf0[19];
    bf1[13] = bf0[13] + bf0[18];
    bf1[14] = bf0[14] + bf0[17];
    bf1[15] = bf0[15] + bf0[16];
    bf1[16] = -bf0[16] + bf0[15];
    bf1[17] = -bf0[17] + bf0[14];
    bf1[18] = -bf0[18] + bf0[13];
    bf1[19] = -bf0[19] + bf0[12];
    bf1[20] = -bf0[20] + bf0[11];
    bf1[21] = -bf0[21] + bf0[10];
    bf1[22] = -bf0[22] + bf0[9];
    bf1[23] = -bf0[23] + bf0[8];
    bf1[24] = -bf0[24] + bf0[7];
    bf1[25] = -bf0[25] + bf0[6];
    bf1[26] = -bf0[26] + bf0[5];
    bf1[27] = -bf0[27] + bf0[4];
    bf1[28] = -bf0[28] + bf0[3];
    bf1[29] = -bf0[29] + bf0[2];
    bf1[30] = -bf0[30] + bf0[1];
    bf1[31] = -bf0[31] + bf0[0];
    bf1[32] = bf0[32];
    bf1[33] = bf0[33];
    bf1[34] = bf0[34];
    bf1[35] = bf0[35];
    bf1[36] = bf0[36];
    bf1[37] = bf0[37];
    bf1[38] = bf0[38];
    bf1[39] = bf0[39];
    bf1[40] = transforms::halfBtf(-cospi[32], bf0[40], cospi[32], bf0[55], cosBit);
    bf1[41] = transforms::halfBtf(-cospi[32], bf0[41], cospi[32], bf0[54], cosBit);
    bf1[42] = transforms::halfBtf(-cospi[32], bf0[42], cospi[32], bf0[53], cosBit);
    bf1[43] = transforms::halfBtf(-cospi[32], bf0[43], cospi[32], bf0[52], cosBit);
    bf1[44] = transforms::halfBtf(-cospi[32], bf0[44], cospi[32], bf0[51], cosBit);
    bf1[45] = transforms::halfBtf(-cospi[32], bf0[45], cospi[32], bf0[50], cosBit);
    bf1[46] = transforms::halfBtf(-cospi[32], bf0[46], cospi[32], bf0[49], cosBit);
    bf1[47] = transforms::halfBtf(-cospi[32], bf0[47], cospi[32], bf0[48], cosBit);
    bf1[48] = transforms::halfBtf(cospi[32], bf0[48], cospi[32], bf0[47], cosBit);
    bf1[49] = transforms::halfBtf(cospi[32], bf0[49], cospi[32], bf0[46], cosBit);
    bf1[50] = transforms::halfBtf(cospi[32], bf0[50], cospi[32], bf0[45], cosBit);
    bf1[51] = transforms::halfBtf(cospi[32], bf0[51], cospi[32], bf0[44], cosBit);
    bf1[52] = transforms::halfBtf(cospi[32], bf0[52], cospi[32], bf0[43], cosBit);
    bf1[53] = transforms::halfBtf(cospi[32], bf0[53], cospi[32], bf0[42], cosBit);
    bf1[54] = transforms::halfBtf(cospi[32], bf0[54], cospi[32], bf0[41], cosBit);
    bf1[55] = transforms::halfBtf(cospi[32], bf0[55], cospi[32], bf0[40], cosBit);
    bf1[56] = bf0[56];
    bf1[57] = bf0[57];
    bf1[58] = bf0[58];
    bf1[59] = bf0[59];
    bf1[60] = bf0[60];
    bf1[61] = bf0[61];
    bf1[62] = bf0[62];
    bf1[63] = bf0[63];

    // stage 3
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0] + bf0[15];
    bf1[1]  = bf0[1] + bf0[14];
    bf1[2]  = bf0[2] + bf0[13];
    bf1[3]  = bf0[3] + bf0[12];
    bf1[4]  = bf0[4] + bf0[11];
    bf1[5]  = bf0[5] + bf0[10];
    bf1[6]  = bf0[6] + bf0[9];
    bf1[7]  = bf0[7] + bf0[8];
    bf1[8]  = -bf0[8] + bf0[7];
    bf1[9]  = -bf0[9] + bf0[6];
    bf1[10] = -bf0[10] + bf0[5];
    bf1[11] = -bf0[11] + bf0[4];
    bf1[12] = -bf0[12] + bf0[3];
    bf1[13] = -bf0[13] + bf0[2];
    bf1[14] = -bf0[14] + bf0[1];
    bf1[15] = -bf0[15] + bf0[0];
    bf1[16] = bf0[16];
    bf1[17] = bf0[17];
    bf1[18] = bf0[18];
    bf1[19] = bf0[19];
    bf1[20] = transforms::halfBtf(-cospi[32], bf0[20], cospi[32], bf0[27], cosBit);
    bf1[21] = transforms::halfBtf(-cospi[32], bf0[21], cospi[32], bf0[26], cosBit);
    bf1[22] = transforms::halfBtf(-cospi[32], bf0[22], cospi[32], bf0[25], cosBit);
    bf1[23] = transforms::halfBtf(-cospi[32], bf0[23], cospi[32], bf0[24], cosBit);
    bf1[24] = transforms::halfBtf(cospi[32], bf0[24], cospi[32], bf0[23], cosBit);
    bf1[25] = transforms::halfBtf(cospi[32], bf0[25], cospi[32], bf0[22], cosBit);
    bf1[26] = transforms::halfBtf(cospi[32], bf0[26], cospi[32], bf0[21], cosBit);
    bf1[27] = transforms::halfBtf(cospi[32], bf0[27], cospi[32], bf0[20], cosBit);
    bf1[28] = bf0[28];
    bf1[29] = bf0[29];
    bf1[30] = bf0[30];
    bf1[31] = bf0[31];
    bf1[32] = bf0[32] + bf0[47];
    bf1[33] = bf0[33] + bf0[46];
    bf1[34] = bf0[34] + bf0[45];
    bf1[35] = bf0[35] + bf0[44];
    bf1[36] = bf0[36] + bf0[43];
    bf1[37] = bf0[37] + bf0[42];
    bf1[38] = bf0[38] + bf0[41];
    bf1[39] = bf0[39] + bf0[40];
    bf1[40] = -bf0[40] + bf0[39];
    bf1[41] = -bf0[41] + bf0[38];
    bf1[42] = -bf0[42] + bf0[37];
    bf1[43] = -bf0[43] + bf0[36];
    bf1[44] = -bf0[44] + bf0[35];
    bf1[45] = -bf0[45] + bf0[34];
    bf1[46] = -bf0[46] + bf0[33];
    bf1[47] = -bf0[47] + bf0[32];
    bf1[48] = -bf0[48] + bf0[63];
    bf1[49] = -bf0[49] + bf0[62];
    bf1[50] = -bf0[50] + bf0[61];
    bf1[51] = -bf0[51] + bf0[60];
    bf1[52] = -bf0[52] + bf0[59];
    bf1[53] = -bf0[53] + bf0[58];
    bf1[54] = -bf0[54] + bf0[57];
    bf1[55] = -bf0[55] + bf0[56];
    bf1[56] = bf0[56] + bf0[55];
    bf1[57] = bf0[57] + bf0[54];
    bf1[58] = bf0[58] + bf0[53];
    bf1[59] = bf0[59] + bf0[52];
    bf1[60] = bf0[60] + bf0[51];
    bf1[61] = bf0[61] + bf0[50];
    bf1[62] = bf0[62] + bf0[49];
    bf1[63] = bf0[63] + bf0[48];

    // stage 4
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0] + bf0[7];
    bf1[1]  = bf0[1] + bf0[6];
    bf1[2]  = bf0[2] + bf0[5];
    bf1[3]  = bf0[3] + bf0[4];
    bf1[4]  = -bf0[4] + bf0[3];
    bf1[5]  = -bf0[5] + bf0[2];
    bf1[6]  = -bf0[6] + bf0[1];
    bf1[7]  = -bf0[7] + bf0[0];
    bf1[8]  = bf0[8];
    bf1[9]  = bf0[9];
    bf1[10] = transforms::halfBtf(-cospi[32], bf0[10], cospi[32], bf0[13], cosBit);
    bf1[11] = transforms::halfBtf(-cospi[32], bf0[11], cospi[32], bf0[12], cosBit);
    bf1[12] = transforms::halfBtf(cospi[32], bf0[12], cospi[32], bf0[11], cosBit);
    bf1[13] = transforms::halfBtf(cospi[32], bf0[13], cospi[32], bf0[10], cosBit);
    bf1[14] = bf0[14];
    bf1[15] = bf0[15];
    bf1[16] = bf0[16] + bf0[23];
    bf1[17] = bf0[17] + bf0[22];
    bf1[18] = bf0[18] + bf0[21];
    bf1[19] = bf0[19] + bf0[20];
    bf1[20] = -bf0[20] + bf0[19];
    bf1[21] = -bf0[21] + bf0[18];
    bf1[22] = -bf0[22] + bf0[17];
    bf1[23] = -bf0[23] + bf0[16];
    bf1[24] = -bf0[24] + bf0[31];
    bf1[25] = -bf0[25] + bf0[30];
    bf1[26] = -bf0[26] + bf0[29];
    bf1[27] = -bf0[27] + bf0[28];
    bf1[28] = bf0[28] + bf0[27];
    bf1[29] = bf0[29] + bf0[26];
    bf1[30] = bf0[30] + bf0[25];
    bf1[31] = bf0[31] + bf0[24];
    bf1[32] = bf0[32];
    bf1[33] = bf0[33];
    bf1[34] = bf0[34];
    bf1[35] = bf0[35];
    bf1[36] = transforms::halfBtf(-cospi[16], bf0[36], cospi[48], bf0[59], cosBit);
    bf1[37] = transforms::halfBtf(-cospi[16], bf0[37], cospi[48], bf0[58], cosBit);
    bf1[38] = transforms::halfBtf(-cospi[16], bf0[38], cospi[48], bf0[57], cosBit);
    bf1[39] = transforms::halfBtf(-cospi[16], bf0[39], cospi[48], bf0[56], cosBit);
    bf1[40] = transforms::halfBtf(-cospi[48], bf0[40], -cospi[16], bf0[55], cosBit);
    bf1[41] = transforms::halfBtf(-cospi[48], bf0[41], -cospi[16], bf0[54], cosBit);
    bf1[42] = transforms::halfBtf(-cospi[48], bf0[42], -cospi[16], bf0[53], cosBit);
    bf1[43] = transforms::halfBtf(-cospi[48], bf0[43], -cospi[16], bf0[52], cosBit);
    bf1[44] = bf0[44];
    bf1[45] = bf0[45];
    bf1[46] = bf0[46];
    bf1[47] = bf0[47];
    bf1[48] = bf0[48];
    bf1[49] = bf0[49];
    bf1[50] = bf0[50];
    bf1[51] = bf0[51];
    bf1[52] = transforms::halfBtf(cospi[48], bf0[52], -cospi[16], bf0[43], cosBit);
    bf1[53] = transforms::halfBtf(cospi[48], bf0[53], -cospi[16], bf0[42], cosBit);
    bf1[54] = transforms::halfBtf(cospi[48], bf0[54], -cospi[16], bf0[41], cosBit);
    bf1[55] = transforms::halfBtf(cospi[48], bf0[55], -cospi[16], bf0[40], cosBit);
    bf1[56] = transforms::halfBtf(cospi[16], bf0[56], cospi[48], bf0[39], cosBit);
    bf1[57] = transforms::halfBtf(cospi[16], bf0[57], cospi[48], bf0[38], cosBit);
    bf1[58] = transforms::halfBtf(cospi[16], bf0[58], cospi[48], bf0[37], cosBit);
    bf1[59] = transforms::halfBtf(cospi[16], bf0[59], cospi[48], bf0[36], cosBit);
    bf1[60] = bf0[60];
    bf1[61] = bf0[61];
    bf1[62] = bf0[62];
    bf1[63] = bf0[63];

    // stage 5
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0] + bf0[3];
    bf1[1]  = bf0[1] + bf0[2];
    bf1[4]  = bf0[4];
    bf1[5]  = transforms::halfBtf(-cospi[32], bf0[5], cospi[32], bf0[6], cosBit);
    bf1[6]  = transforms::halfBtf(cospi[32], bf0[6], cospi[32], bf0[5], cosBit);
    bf1[7]  = bf0[7];
    bf1[8]  = bf0[8] + bf0[11];
    bf1[9]  = bf0[9] + bf0[10];
    bf1[10] = -bf0[10] + bf0[9];
    bf1[11] = -bf0[11] + bf0[8];
    bf1[12] = -bf0[12] + bf0[15];
    bf1[13] = -bf0[13] + bf0[14];
    bf1[14] = bf0[14] + bf0[13];
    bf1[15] = bf0[15] + bf0[12];
    bf1[16] = bf0[16];
    bf1[17] = bf0[17];
    bf1[18] = transforms::halfBtf(-cospi[16], bf0[18], cospi[48], bf0[29], cosBit);
    bf1[19] = transforms::halfBtf(-cospi[16], bf0[19], cospi[48], bf0[28], cosBit);
    bf1[20] = transforms::halfBtf(-cospi[48], bf0[20], -cospi[16], bf0[27], cosBit);
    bf1[21] = transforms::halfBtf(-cospi[48], bf0[21], -cospi[16], bf0[26], cosBit);
    bf1[22] = bf0[22];
    bf1[23] = bf0[23];
    bf1[24] = bf0[24];
    bf1[25] = bf0[25];
    bf1[26] = transforms::halfBtf(cospi[48], bf0[26], -cospi[16], bf0[21], cosBit);
    bf1[27] = transforms::halfBtf(cospi[48], bf0[27], -cospi[16], bf0[20], cosBit);
    bf1[28] = transforms::halfBtf(cospi[16], bf0[28], cospi[48], bf0[19], cosBit);
    bf1[29] = transforms::halfBtf(cospi[16], bf0[29], cospi[48], bf0[18], cosBit);
    bf1[30] = bf0[30];
    bf1[31] = bf0[31];
    bf1[32] = bf0[32] + bf0[39];
    bf1[33] = bf0[33] + bf0[38];
    bf1[34] = bf0[34] + bf0[37];
    bf1[35] = bf0[35] + bf0[36];
    bf1[36] = -bf0[36] + bf0[35];
    bf1[37] = -bf0[37] + bf0[34];
    bf1[38] = -bf0[38] + bf0[33];
    bf1[39] = -bf0[39] + bf0[32];
    bf1[40] = -bf0[40] + bf0[47];
    bf1[41] = -bf0[41] + bf0[46];
    bf1[42] = -bf0[42] + bf0[45];
    bf1[43] = -bf0[43] + bf0[44];
    bf1[44] = bf0[44] + bf0[43];
    bf1[45] = bf0[45] + bf0[42];
    bf1[46] = bf0[46] + bf0[41];
    bf1[47] = bf0[47] + bf0[40];
    bf1[48] = bf0[48] + bf0[55];
    bf1[49] = bf0[49] + bf0[54];
    bf1[50] = bf0[50] + bf0[53];
    bf1[51] = bf0[51] + bf0[52];
    bf1[52] = -bf0[52] + bf0[51];
    bf1[53] = -bf0[53] + bf0[50];
    bf1[54] = -bf0[54] + bf0[49];
    bf1[55] = -bf0[55] + bf0[48];
    bf1[56] = -bf0[56] + bf0[63];
    bf1[57] = -bf0[57] + bf0[62];
    bf1[58] = -bf0[58] + bf0[61];
    bf1[59] = -bf0[59] + bf0[60];
    bf1[60] = bf0[60] + bf0[59];
    bf1[61] = bf0[61] + bf0[58];
    bf1[62] = bf0[62] + bf0[57];
    bf1[63] = bf0[63] + bf0[56];

    // stage 6
    bf0     = output;
    bf1     = step;
    bf1[0]  = transforms::halfBtf(cospi[32], bf0[0], cospi[32], bf0[1], cosBit);
    bf1[4]  = bf0[4] + bf0[5];
    bf1[7]  = bf0[7] + bf0[6];
    bf1[8]  = bf0[8];
    bf1[9]  = transforms::halfBtf(-cospi[16], bf0[9], cospi[48], bf0[14], cosBit);
    bf1[10] = transforms::halfBtf(-cospi[48], bf0[10], -cospi[16], bf0[13], cosBit);
    bf1[11] = bf0[11];
    bf1[12] = bf0[12];
    bf1[13] = transforms::halfBtf(cospi[48], bf0[13], -cospi[16], bf0[10], cosBit);
    bf1[14] = transforms::halfBtf(cospi[16], bf0[14], cospi[48], bf0[9], cosBit);
    bf1[15] = bf0[15];
    bf1[16] = bf0[16] + bf0[19];
    bf1[17] = bf0[17] + bf0[18];
    bf1[18] = -bf0[18] + bf0[17];
    bf1[19] = -bf0[19] + bf0[16];
    bf1[20] = -bf0[20] + bf0[23];
    bf1[21] = -bf0[21] + bf0[22];
    bf1[22] = bf0[22] + bf0[21];
    bf1[23] = bf0[23] + bf0[20];
    bf1[24] = bf0[24] + bf0[27];
    bf1[25] = bf0[25] + bf0[26];
    bf1[26] = -bf0[26] + bf0[25];
    bf1[27] = -bf0[27] + bf0[24];
    bf1[28] = -bf0[28] + bf0[31];
    bf1[29] = -bf0[29] + bf0[30];
    bf1[30] = bf0[30] + bf0[29];
    bf1[31] = bf0[31] + bf0[28];
    bf1[32] = bf0[32];
    bf1[33] = bf0[33];
    bf1[34] = transforms::halfBtf(-cospi[8], bf0[34], cospi[56], bf0[61], cosBit);
    bf1[35] = transforms::halfBtf(-cospi[8], bf0[35], cospi[56], bf0[60], cosBit);
    bf1[36] = transforms::halfBtf(-cospi[56], bf0[36], -cospi[8], bf0[59], cosBit);
    bf1[37] = transforms::halfBtf(-cospi[56], bf0[37], -cospi[8], bf0[58], cosBit);
    bf1[38] = bf0[38];
    bf1[39] = bf0[39];
    bf1[40] = bf0[40];
    bf1[41] = bf0[41];
    bf1[42] = transforms::halfBtf(-cospi[40], bf0[42], cospi[24], bf0[53], cosBit);
    bf1[43] = transforms::halfBtf(-cospi[40], bf0[43], cospi[24], bf0[52], cosBit);
    bf1[44] = transforms::halfBtf(-cospi[24], bf0[44], -cospi[40], bf0[51], cosBit);
    bf1[45] = transforms::halfBtf(-cospi[24], bf0[45], -cospi[40], bf0[50], cosBit);
    bf1[46] = bf0[46];
    bf1[47] = bf0[47];
    bf1[48] = bf0[48];
    bf1[49] = bf0[49];
    bf1[50] = transforms::halfBtf(cospi[24], bf0[50], -cospi[40], bf0[45], cosBit);
    bf1[51] = transforms::halfBtf(cospi[24], bf0[51], -cospi[40], bf0[44], cosBit);
    bf1[52] = transforms::halfBtf(cospi[40], bf0[52], cospi[24], bf0[43], cosBit);
    bf1[53] = transforms::halfBtf(cospi[40], bf0[53], cospi[24], bf0[42], cosBit);
    bf1[54] = bf0[54];
    bf1[55] = bf0[55];
    bf1[56] = bf0[56];
    bf1[57] = bf0[57];
    bf1[58] = transforms::halfBtf(cospi[56], bf0[58], -cospi[8], bf0[37], cosBit);
    bf1[59] = transforms::halfBtf(cospi[56], bf0[59], -cospi[8], bf0[36], cosBit);
    bf1[60] = transforms::halfBtf(cospi[8], bf0[60], cospi[56], bf0[35], cosBit);
    bf1[61] = transforms::halfBtf(cospi[8], bf0[61], cospi[56], bf0[34], cosBit);
    bf1[62] = bf0[62];
    bf1[63] = bf0[63];

    // stage 7
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[4]  = transforms::halfBtf(cospi[56], bf0[4], cospi[8], bf0[7], cosBit);
    bf1[8]  = bf0[8] + bf0[9];
    bf1[11] = bf0[11] + bf0[10];
    bf1[12] = bf0[12] + bf0[13];
    bf1[15] = bf0[15] + bf0[14];
    bf1[16] = bf0[16];
    bf1[17] = transforms::halfBtf(-cospi[8], bf0[17], cospi[56], bf0[30], cosBit);
    bf1[18] = transforms::halfBtf(-cospi[56], bf0[18], -cospi[8], bf0[29], cosBit);
    bf1[19] = bf0[19];
    bf1[20] = bf0[20];
    bf1[21] = transforms::halfBtf(-cospi[40], bf0[21], cospi[24], bf0[26], cosBit);
    bf1[22] = transforms::halfBtf(-cospi[24], bf0[22], -cospi[40], bf0[25], cosBit);
    bf1[23] = bf0[23];
    bf1[24] = bf0[24];
    bf1[25] = transforms::halfBtf(cospi[24], bf0[25], -cospi[40], bf0[22], cosBit);
    bf1[26] = transforms::halfBtf(cospi[40], bf0[26], cospi[24], bf0[21], cosBit);
    bf1[27] = bf0[27];
    bf1[28] = bf0[28];
    bf1[29] = transforms::halfBtf(cospi[56], bf0[29], -cospi[8], bf0[18], cosBit);
    bf1[30] = transforms::halfBtf(cospi[8], bf0[30], cospi[56], bf0[17], cosBit);
    bf1[31] = bf0[31];
    bf1[32] = bf0[32] + bf0[35];
    bf1[33] = bf0[33] + bf0[34];
    bf1[34] = -bf0[34] + bf0[33];
    bf1[35] = -bf0[35] + bf0[32];
    bf1[36] = -bf0[36] + bf0[39];
    bf1[37] = -bf0[37] + bf0[38];
    bf1[38] = bf0[38] + bf0[37];
    bf1[39] = bf0[39] + bf0[36];
    bf1[40] = bf0[40] + bf0[43];
    bf1[41] = bf0[41] + bf0[42];
    bf1[42] = -bf0[42] + bf0[41];
    bf1[43] = -bf0[43] + bf0[40];
    bf1[44] = -bf0[44] + bf0[47];
    bf1[45] = -bf0[45] + bf0[46];
    bf1[46] = bf0[46] + bf0[45];
    bf1[47] = bf0[47] + bf0[44];
    bf1[48] = bf0[48] + bf0[51];
    bf1[49] = bf0[49] + bf0[50];
    bf1[50] = -bf0[50] + bf0[49];
    bf1[51] = -bf0[51] + bf0[48];
    bf1[52] = -bf0[52] + bf0[55];
    bf1[53] = -bf0[53] + bf0[54];
    bf1[54] = bf0[54] + bf0[53];
    bf1[55] = bf0[55] + bf0[52];
    bf1[56] = bf0[56] + bf0[59];
    bf1[57] = bf0[57] + bf0[58];
    bf1[58] = -bf0[58] + bf0[57];
    bf1[59] = -bf0[59] + bf0[56];
    bf1[60] = -bf0[60] + bf0[63];
    bf1[61] = -bf0[61] + bf0[62];
    bf1[62] = bf0[62] + bf0[61];
    bf1[63] = bf0[63] + bf0[60];

    // stage 8
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0];
    bf1[4]  = bf0[4];
    bf1[8]  = transforms::halfBtf(cospi[60], bf0[8], cospi[4], bf0[15], cosBit);
    bf1[12] = transforms::halfBtf(cospi[12], bf0[12], -cospi[52], bf0[11], cosBit);
    bf1[16] = bf0[16] + bf0[17];
    bf1[19] = bf0[19] + bf0[18];
    bf1[20] = bf0[20] + bf0[21];
    bf1[23] = bf0[23] + bf0[22];
    bf1[24] = bf0[24] + bf0[25];
    bf1[27] = bf0[27] + bf0[26];
    bf1[28] = bf0[28] + bf0[29];
    bf1[31] = bf0[31] + bf0[30];
    bf1[32] = bf0[32];
    bf1[33] = transforms::halfBtf(-cospi[4], bf0[33], cospi[60], bf0[62], cosBit);
    bf1[34] = transforms::halfBtf(-cospi[60], bf0[34], -cospi[4], bf0[61], cosBit);
    bf1[35] = bf0[35];
    bf1[36] = bf0[36];
    bf1[37] = transforms::halfBtf(-cospi[36], bf0[37], cospi[28], bf0[58], cosBit);
    bf1[38] = transforms::halfBtf(-cospi[28], bf0[38], -cospi[36], bf0[57], cosBit);
    bf1[39] = bf0[39];
    bf1[40] = bf0[40];
    bf1[41] = transforms::halfBtf(-cospi[20], bf0[41], cospi[44], bf0[54], cosBit);
    bf1[42] = transforms::halfBtf(-cospi[44], bf0[42], -cospi[20], bf0[53], cosBit);
    bf1[43] = bf0[43];
    bf1[44] = bf0[44];
    bf1[45] = transforms::halfBtf(-cospi[52], bf0[45], cospi[12], bf0[50], cosBit);
    bf1[46] = transforms::halfBtf(-cospi[12], bf0[46], -cospi[52], bf0[49], cosBit);
    bf1[47] = bf0[47];
    bf1[48] = bf0[48];
    bf1[49] = transforms::halfBtf(cospi[12], bf0[49], -cospi[52], bf0[46], cosBit);
    bf1[50] = transforms::halfBtf(cospi[52], bf0[50], cospi[12], bf0[45], cosBit);
    bf1[51] = bf0[51];
    bf1[52] = bf0[52];
    bf1[53] = transforms::halfBtf(cospi[44], bf0[53], -cospi[20], bf0[42], cosBit);
    bf1[54] = transforms::halfBtf(cospi[20], bf0[54], cospi[44], bf0[41], cosBit);
    bf1[55] = bf0[55];
    bf1[56] = bf0[56];
    bf1[57] = transforms::halfBtf(cospi[28], bf0[57], -cospi[36], bf0[38], cosBit);
    bf1[58] = transforms::halfBtf(cospi[36], bf0[58], cospi[28], bf0[37], cosBit);
    bf1[59] = bf0[59];
    bf1[60] = bf0[60];
    bf1[61] = transforms::halfBtf(cospi[60], bf0[61], -cospi[4], bf0[34], cosBit);
    bf1[62] = transforms::halfBtf(cospi[4], bf0[62], cospi[60], bf0[33], cosBit);
    bf1[63] = bf0[63];

    // stage 9
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[4]  = bf0[4];
    bf1[8]  = bf0[8];
    bf1[12] = bf0[12];
    bf1[16] = transforms::halfBtf(cospi[62], bf0[16], cospi[2], bf0[31], cosBit);
    bf1[20] = transforms::halfBtf(cospi[54], bf0[20], cospi[10], bf0[27], cosBit);
    bf1[24] = transforms::halfBtf(cospi[6], bf0[24], -cospi[58], bf0[23], cosBit);
    bf1[28] = transforms::halfBtf(cospi[14], bf0[28], -cospi[50], bf0[19], cosBit);
    bf1[32] = bf0[32] + bf0[33];
    bf1[35] = bf0[35] + bf0[34];
    bf1[36] = bf0[36] + bf0[37];
    bf1[39] = bf0[39] + bf0[38];
    bf1[40] = bf0[40] + bf0[41];
    bf1[43] = bf0[43] + bf0[42];
    bf1[44] = bf0[44] + bf0[45];
    bf1[47] = bf0[47] + bf0[46];
    bf1[48] = bf0[48] + bf0[49];
    bf1[51] = bf0[51] + bf0[50];
    bf1[52] = bf0[52] + bf0[53];
    bf1[55] = bf0[55] + bf0[54];
    bf1[56] = bf0[56] + bf0[57];
    bf1[59] = bf0[59] + bf0[58];
    bf1[60] = bf0[60] + bf0[61];
    bf1[63] = bf0[63] + bf0[62];

    // stage 10
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0];
    bf1[4]  = bf0[4];
    bf1[8]  = bf0[8];
    bf1[12] = bf0[12];
    bf1[16] = bf0[16];
    bf1[20] = bf0[20];
    bf1[24] = bf0[24];
    bf1[28] = bf0[28];
    bf1[32] = transforms::halfBtf(cospi[63], bf0[32], cospi[1], bf0[63], cosBit);
    bf1[36] = transforms::halfBtf(cospi[55], bf0[36], cospi[9], bf0[59], cosBit);
    bf1[40] = transforms::halfBtf(cospi[59], bf0[40], cospi[5], bf0[55], cosBit);
    bf1[44] = transforms::halfBtf(cospi[51], bf0[44], cospi[13], bf0[51], cosBit);
    bf1[48] = transforms::halfBtf(cospi[3], bf0[48], -cospi[61], bf0[47], cosBit);
    bf1[52] = transforms::halfBtf(cospi[11], bf0[52], -cospi[53], bf0[43], cosBit);
    bf1[56] = transforms::halfBtf(cospi[7], bf0[56], -cospi[57], bf0[39], cosBit);
    bf1[60] = transforms::halfBtf(cospi[15], bf0[60], -cospi[49], bf0[35], cosBit);

    // stage 11
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[32];
    bf1[2]  = bf0[16];
    bf1[3]  = bf0[48];
    bf1[4]  = bf0[8];
    bf1[5]  = bf0[40];
    bf1[6]  = bf0[24];
    bf1[7]  = bf0[56];
    bf1[8]  = bf0[4];
    bf1[9]  = bf0[36];
    bf1[10] = bf0[20];
    bf1[11] = bf0[52];
    bf1[12] = bf0[12];
    bf1[13] = bf0[44];
    bf1[14] = bf0[28];
    bf1[15] = bf0[60];
}

void fidentity64N4(const std::int32_t* input, std::int32_t* output, int cosBit,
                  const std::int8_t* stageRange) {
    (void)cosBit;
    (void)stageRange;
    for (std::int32_t i = 0; i < 16; ++i) {
        output[i] = transforms::roundShift((std::int64_t)input[i] * 4 * 5793, 12);
    }
    assert(stageRange[0] + 12 <= 32);
}

}  // namespace orc

TEST_CASE("w21s11 N4 64x64 kernels pair with the transcription oracle") {
    static const std::int8_t stageRange[12] = {0, -2, -2, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (int cosBit : {13, 10}) {
        // fdct64N4 (the 64x64 usage bits are col 13 / row 10)
        for (const auto& f : kFix64) {
            CAPTURE(cosBit);
            CAPTURE(f.in[0]);
            CAPTURE(f.in[31]);
            CAPTURE(f.in[63]);
            std::int32_t port[64] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,};
            std::int32_t orcOut[64] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,};
            orc::fdct64N4(f.in, orcOut, cosBit);
            transforms::fdct64N4(f.in, port, cosBit, stageRange);
            for (int i = 0; i < 16; ++i) {
                CHECK(port[i] == orcOut[i]);
            }
        }
    }
    // fidentity64N4 (the sqrt2 form over sixteen slots; the assert consumes
    // the 64x64 shift {0,-2,-2} whose [0] is 0)
    for (const auto& f : kFix64) {
        CAPTURE(f.in[0]);
        CAPTURE(f.in[15]);
        std::int32_t port[64] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,};
        std::int32_t orcOut[64] = {0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,
                                     0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a, 0x5a5a5a5a,};
        orc::fidentity64N4(f.in, orcOut, 13, stageRange);
        transforms::fidentity64N4(f.in, port, 13, stageRange);
        for (int i = 0; i < 16; ++i) {
            CHECK(port[i] == orcOut[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S12: the N4 2D dispatch + core (transforms.c:7190-7303, 108 nb
// measured). fwd1dN4 mirrors fwd_txfm_type_to_func_N4 (:7190-7224): the same
// 15-type routing over the same TxfmFnCBN2 callback shape as fwd1dN2, ADST32
// to the BASE twin via the landed fadst32B4 shim (the reference returns
// av1_fadst32_new at :7209 - the same routing as the N2 dispatch), default
// assert(0) + NULL kept 1:1. The orc side transcribes the core
// (av1_tranform_two_d_core_N4_c, :7226-7302) full-stack: the N4 kernels write
// n/4 outputs, so the post-column shift covers row/4, the row loop runs row/4
// passes, and the trailing loop zeroes outside the top-left (col/4)x(row/4)
// quadrant. The reference's abs(rect_type) == 1 sqrt2 arm is carried in the
// landed rectType == 1 || rectType == -1 form (equivalent for the -1/0/1
// log-ratio values - the S6 named form).
// ---------------------------------------------------------------------------
namespace orc {

// av1_tranform_two_d_core_N4_c (transforms.c:7226-7302), full-stack. The
// reference uses the output buffer as scratch; the transcription uses local
// temps zero-initialized (the stale upper part of tempOut is scattered into
// the unread buf region either way - named in the port). The round-shift-array
// arithmetic is the same reference function as the N2 core's, so the S6 orc
// transcription roundShiftArrayN2 is reused here (named).
template <typename ColFn, typename RowFn>
void fwdTxfm2dCoreN4(const std::int16_t* input, std::uint32_t stride, std::int32_t* output,
                     const transforms::Txfm2dFlipCfg& cfg, std::int32_t* buf, int bitDepth,
                     ColFn colFn, RowFn rowFn) {
    const int txfmSizeCol = transforms::txSizeWide(cfg.txSize);
    const int txfmSizeRow = transforms::txSizeHigh(cfg.txSize);
    const std::int8_t* shift = cfg.shift;
    const int rectType = transforms::rectTxLogRatio(txfmSizeCol, txfmSizeRow);

    std::int8_t stageRangeCol[12];
    std::int8_t stageRangeRow[12];
    orc::genFwdStageRange(stageRangeCol, stageRangeRow, cfg, bitDepth);

    const std::int8_t cosBitCol = cfg.cosBitCol;
    const std::int8_t cosBitRow = cfg.cosBitRow;

    std::int32_t tempIn[64];
    std::int32_t tempOut[64] = {0};

    // Columns
    for (int c = 0; c < txfmSizeCol; ++c) {
        if (cfg.udFlip == 0) {
            for (int r = 0; r < txfmSizeRow; ++r) {
                tempIn[r] = input[r * stride + c];
            }
        } else {
            for (int r = 0; r < txfmSizeRow; ++r) {
                // flip upside down
                tempIn[r] = input[(txfmSizeRow - r - 1) * stride + c];
            }
        }
        roundShiftArrayN2(tempIn, txfmSizeRow, -shift[0]);
        colFn(tempIn, tempOut, cosBitCol, stageRangeCol);
        roundShiftArrayN2(tempOut, txfmSizeRow / 4, -shift[1]);
        if (cfg.lrFlip == 0) {
            for (int r = 0; r < txfmSizeRow; ++r) {
                buf[r * txfmSizeCol + c] = tempOut[r];
            }
        } else {
            for (int r = 0; r < txfmSizeRow; ++r) {
                // flip from left to right
                buf[r * txfmSizeCol + (txfmSizeCol - c - 1)] = tempOut[r];
            }
        }
    }

    // Rows
    for (int r = 0; r < txfmSizeRow / 4; ++r) {
        rowFn(buf + r * txfmSizeCol, output + r * txfmSizeCol, cosBitRow, stageRangeRow);
        roundShiftArrayN2(output + r * txfmSizeCol, txfmSizeCol / 4, -shift[2]);

        if (rectType == 1 || rectType == -1) {
            // Multiply everything by Sqrt2 if the transform is rectangular
            // and the size difference is a factor of 2.
            for (int c = 0; c < txfmSizeCol / 4; ++c) {
                output[r * txfmSizeCol + c] = transforms::roundShift(
                    static_cast<std::int64_t>(output[r * txfmSizeCol + c]) * 5793, 12);
            }
        }
    }

    for (int i = 0; i < (txfmSizeCol * txfmSizeRow); ++i) {
        if (i % txfmSizeCol >= (txfmSizeCol >> 2) || i / txfmSizeCol >= (txfmSizeRow >> 2)) {
            output[i] = 0;
        }
    }
}

// 4-arg wrappers presenting the 3-arg orc:: N4 kernel twins through the
// reference's TxfmFunc shape (the S6 named pattern). fidentity32N4 and
// fidentity64N4 are already 4-arg and pass through; the ADST32 arm reuses the
// landed base twin (paired-metric, named in S6).
void fdct4N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct4N4(i, o, cb); }
void fadst4N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fadst4N4(i, o, cb); }
void fdct8N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct8N4(i, o, cb); }
void fadst8N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fadst8N4(i, o, cb); }
void fdct16N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct16N4(i, o, cb); }
void fadst16N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fadst16N4(i, o, cb); }
void fdct32N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct32N4(i, o, cb); }
void fdct64N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t*) { fdct64N4(i, o, cb); }
void fidentity4N4x(const std::int32_t* i, std::int32_t* o, int, const std::int8_t* sr) { fidentity4N4(i, o, sr); }
void fidentity8N4x(const std::int32_t* i, std::int32_t* o, int, const std::int8_t*) { fidentity8N4(i, o); }
void fidentity16N4x(const std::int32_t* i, std::int32_t* o, int, const std::int8_t* sr) { fidentity16N4(i, o, sr); }
void fidentity32N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t* sr) { fidentity32N4(i, o, cb, sr); }
void fidentity64N4x(const std::int32_t* i, std::int32_t* o, int cb, const std::int8_t* sr) { fidentity64N4(i, o, cb, sr); }
void noopN4(const std::int32_t*, std::int32_t*, int, const std::int8_t*) {}

}  // namespace orc

TEST_CASE("w21s12 N4 2D core pairs with the full-stack transcription oracle") {
    struct CoreCase {
        transforms::TxType type;
        transforms::TxSize size;
        int pattern;
        bool flips;
        bool identity;
    };
    const CoreCase cases[] = {
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_4X4, 0, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_4X4, 1, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_4X4, 2, false, false},
        {transforms::TxType::ADST_DCT, transforms::TxSize::TX_4X4, 0, false, false},
        {transforms::TxType::DCT_ADST, transforms::TxSize::TX_4X4, 0, false, false},
        {transforms::TxType::ADST_ADST, transforms::TxSize::TX_4X4, 0, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_8X8, 0, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_8X8, 1, true, false},
        {transforms::TxType::DCT_ADST, transforms::TxSize::TX_8X8, 2, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_16X16, 0, false, false},
        {transforms::TxType::ADST_ADST, transforms::TxSize::TX_16X16, 0, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_32X32, 0, false, false},
        {transforms::TxType::ADST_ADST, transforms::TxSize::TX_32X32, 0, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_64X64, 0, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_64X32, 0, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_32X16, 0, false, false},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_4X4, 1, false, true},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_16X16, 0, false, true},
        {transforms::TxType::DCT_DCT, transforms::TxSize::TX_64X16, 0, false, true},
    };
    using KFn = void (*)(const std::int32_t*, std::int32_t*, int, const std::int8_t*);
    auto pick = [](transforms::TxfmTypeLs t) -> KFn {
        switch (t) {
        case transforms::TxfmTypeLs::DCT4: return orc::fdct4N4x;
        case transforms::TxfmTypeLs::ADST4: return orc::fadst4N4x;
        case transforms::TxfmTypeLs::DCT8: return orc::fdct8N4x;
        case transforms::TxfmTypeLs::ADST8: return orc::fadst8N4x;
        case transforms::TxfmTypeLs::DCT16: return orc::fdct16N4x;
        case transforms::TxfmTypeLs::ADST16: return orc::fadst16N4x;
        case transforms::TxfmTypeLs::DCT32: return orc::fdct32N4x;
        case transforms::TxfmTypeLs::ADST32: return orc::fadst32BOrC;
        case transforms::TxfmTypeLs::DCT64: return orc::fdct64N4x;
        case transforms::TxfmTypeLs::IDENTITY4: return orc::fidentity4N4x;
        case transforms::TxfmTypeLs::IDENTITY8: return orc::fidentity8N4x;
        case transforms::TxfmTypeLs::IDENTITY16: return orc::fidentity16N4x;
        case transforms::TxfmTypeLs::IDENTITY32: return orc::fidentity32N4x;
        case transforms::TxfmTypeLs::IDENTITY64: return orc::fidentity64N4x;
        default: return orc::noopN4;
        }
    };
    auto idFor = [](int w) -> transforms::TxfmTypeLs {
        if (w >= 64) return transforms::TxfmTypeLs::IDENTITY64;
        if (w >= 32) return transforms::TxfmTypeLs::IDENTITY32;
        if (w >= 16) return transforms::TxfmTypeLs::IDENTITY16;
        if (w >= 8) return transforms::TxfmTypeLs::IDENTITY8;
        return transforms::TxfmTypeLs::IDENTITY4;
    };
    for (const auto& cc : cases) {
        CAPTURE(static_cast<int>(cc.type));
        CAPTURE(static_cast<int>(cc.size));
        CAPTURE(cc.pattern);
        CAPTURE(cc.flips);
        CAPTURE(cc.identity);
        const int col = transforms::txSizeWide(cc.size);
        const int row = transforms::txSizeHigh(cc.size);
        std::vector<std::int16_t> in(col * row);
        for (int i = 0; i < col * row; ++i) {
            if (cc.pattern == 0) {
                in[i] = static_cast<std::int16_t>(i - (col * row) / 2);
            } else if (cc.pattern == 1) {
                in[i] = static_cast<std::int16_t>((i % 2 ? -1 : 1) * (1 + (i * 37) % 251));
            } else {
                in[i] = static_cast<std::int16_t>(i == (col * row) / 3 ? 4096 : 0);
            }
        }
        transforms::Txfm2dFlipCfg cfg;
        transforms::fwdTransformConfig(cc.type, cc.size, cfg);
        if (cc.flips) {
            cfg.udFlip = 1;
            cfg.lrFlip = 1;
        }
        if (cc.identity) {
            // Pin the identity dispatch arms directly (the IDTX config path is
            // S13's surface, not this one). The column pass consumes
            // txfmSizeRow samples and the row pass txfmSizeCol samples, so the
            // col/row 1D types key off the opposite dimension.
            cfg.txfmTypeCol = idFor(row);
            cfg.txfmTypeRow = idFor(col);
        }
        std::vector<std::int32_t> portOut(col * row, 0x5a5a5a5a);
        std::vector<std::int32_t> orcOut(col * row, 0x5a5a5a5a);
        std::vector<std::int32_t> buf(col * row, 0);
        orc::fwdTxfm2dCoreN4(in.data(), col, orcOut.data(), cfg, buf.data(), 8,
                             pick(cfg.txfmTypeCol), pick(cfg.txfmTypeRow));
        transforms::fwdTxfm2dCoreN4(in.data(), col, portOut.data(), cfg, buf.data(), 8);
        for (int i = 0; i < col * row; ++i) {
            CAPTURE(i);
            CHECK(portOut[i] == orcOut[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S13: the 19 N4 wrappers (transforms.c:7304-7454, 151 nb measured) pair
// against the S12 full-stack orc core. Every reference wrapper is the same
// three-statement shape (local intermediate buffer + svt_aom_transform_config
// + av1_tranform_two_d_core_N4_c), so the test pins the (wrapper -> TxSize)
// mapping and the config+core passthrough for every size, over a ramp and a
// signed pattern (the S7 test pattern). The boundary collapses (uint8_t
// bit_depth / non-const input -> int bitDepth / const input) are the S7 named
// deviations, carried identically.
// ---------------------------------------------------------------------------
TEST_CASE("w21s13 N4 wrappers pair with the full-stack transcription oracle") {
    using WrapperFn = void (*)(const std::int16_t*, std::int32_t*, std::uint32_t,
                               transforms::TxType, int);
    using KFn = void (*)(const std::int32_t*, std::int32_t*, int, const std::int8_t*);
    auto pick = [](transforms::TxfmTypeLs t) -> KFn {
        switch (t) {
        case transforms::TxfmTypeLs::DCT4: return orc::fdct4N4x;
        case transforms::TxfmTypeLs::ADST4: return orc::fadst4N4x;
        case transforms::TxfmTypeLs::DCT8: return orc::fdct8N4x;
        case transforms::TxfmTypeLs::ADST8: return orc::fadst8N4x;
        case transforms::TxfmTypeLs::DCT16: return orc::fdct16N4x;
        case transforms::TxfmTypeLs::ADST16: return orc::fadst16N4x;
        case transforms::TxfmTypeLs::DCT32: return orc::fdct32N4x;
        case transforms::TxfmTypeLs::ADST32: return orc::fadst32BOrC;
        case transforms::TxfmTypeLs::DCT64: return orc::fdct64N4x;
        case transforms::TxfmTypeLs::IDENTITY4: return orc::fidentity4N4x;
        case transforms::TxfmTypeLs::IDENTITY8: return orc::fidentity8N4x;
        case transforms::TxfmTypeLs::IDENTITY16: return orc::fidentity16N4x;
        case transforms::TxfmTypeLs::IDENTITY32: return orc::fidentity32N4x;
        case transforms::TxfmTypeLs::IDENTITY64: return orc::fidentity64N4x;
        default: return orc::noopN4;
        }
    };
    struct WrapCase {
        WrapperFn fn;
        const char* name;
        transforms::TxSize size;
    };
    const WrapCase cases[] = {
        {transforms::fwdTxfm2d4x4N4, "4x4", transforms::TxSize::TX_4X4},
        {transforms::fwdTxfm2d8x8N4, "8x8", transforms::TxSize::TX_8X8},
        {transforms::fwdTxfm2d16x16N4, "16x16", transforms::TxSize::TX_16X16},
        {transforms::fwdTxfm2d32x32N4, "32x32", transforms::TxSize::TX_32X32},
        {transforms::fwdTxfm2d64x64N4, "64x64", transforms::TxSize::TX_64X64},
        {transforms::fwdTxfm2d64x32N4, "64x32", transforms::TxSize::TX_64X32},
        {transforms::fwdTxfm2d32x64N4, "32x64", transforms::TxSize::TX_32X64},
        {transforms::fwdTxfm2d64x16N4, "64x16", transforms::TxSize::TX_64X16},
        {transforms::fwdTxfm2d16x64N4, "16x64", transforms::TxSize::TX_16X64},
        {transforms::fwdTxfm2d32x16N4, "32x16", transforms::TxSize::TX_32X16},
        {transforms::fwdTxfm2d16x32N4, "16x32", transforms::TxSize::TX_16X32},
        {transforms::fwdTxfm2d32x8N4, "32x8", transforms::TxSize::TX_32X8},
        {transforms::fwdTxfm2d8x32N4, "8x32", transforms::TxSize::TX_8X32},
        {transforms::fwdTxfm2d16x8N4, "16x8", transforms::TxSize::TX_16X8},
        {transforms::fwdTxfm2d8x16N4, "8x16", transforms::TxSize::TX_8X16},
        {transforms::fwdTxfm2d16x4N4, "16x4", transforms::TxSize::TX_16X4},
        {transforms::fwdTxfm2d4x16N4, "4x16", transforms::TxSize::TX_4X16},
        {transforms::fwdTxfm2d8x4N4, "8x4", transforms::TxSize::TX_8X4},
        {transforms::fwdTxfm2d4x8N4, "4x8", transforms::TxSize::TX_4X8},
    };
    for (const auto& cc : cases) {
        CAPTURE(cc.name);
        for (int pattern = 0; pattern < 2; ++pattern) {
            CAPTURE(pattern);
            const int col = transforms::txSizeWide(cc.size);
            const int row = transforms::txSizeHigh(cc.size);
            std::vector<std::int16_t> in(col * row);
            for (int i = 0; i < col * row; ++i) {
                if (pattern == 0) {
                    in[i] = static_cast<std::int16_t>(i - (col * row) / 2);
                } else {
                    in[i] = static_cast<std::int16_t>((i % 2 ? -1 : 1) * (1 + (i * 37) % 251));
                }
            }
            transforms::Txfm2dFlipCfg cfg;
            transforms::fwdTransformConfig(transforms::TxType::DCT_DCT, cc.size, cfg);
            std::vector<std::int32_t> portOut(col * row, 0x5a5a5a5a);
            std::vector<std::int32_t> orcOut(col * row, 0x5a5a5a5a);
            std::vector<std::int32_t> bufOrc(col * row, 0);
            cc.fn(in.data(), portOut.data(), static_cast<std::uint32_t>(col),
                  transforms::TxType::DCT_DCT, 8);
            orc::fwdTxfm2dCoreN4(in.data(), col, orcOut.data(), cfg, bufOrc.data(), 8,
                                 pick(cfg.txfmTypeCol), pick(cfg.txfmTypeRow));
            for (int i = 0; i < col * row; ++i) {
                CHECK(portOut[i] == orcOut[i]);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S14: the est drivers (transforms.c:2800-3173, 292 nb measured):
// av1_estimate_transform_N2 (:2800-2955, reference-guarded with
// #if CONFIG_ENABLE_TX_PF_N2 - EbConfigMacros.h:241-243 default 1, the
// MINIMAL_BUILD block :106-108 sets 0), av1_estimate_transform_N4
// (:2958-3147, the CONFIG_ENABLE_NON_DCT_LARGE_TX arms - :245-247 default 1 -
// carried as live code) and av1_estimate_transform_ONLY_DC (:3149-3172). The
// orc side transcribes all three 1:1 and reuses the landed fwdTxfm2d*N2/N4
// wrappers + handleTransform*N2N4 (the S6-S13 pinned surface); the port side
// lands the same dispatch. The test pins the switch structure (wrapper per
// size, DCT_DCT/non-DCT and IDTX arms), the energy wiring (written exactly at
// 64x32/32x64/64x16/16x64/64x64, sentinel-preserving elsewhere) and the
// ONLY_DC zero loop. The (size, type) matrix gates on the landed
// fwdTxfmSupported surface (the reference's ext-tx asserts document the same
// reachable set).
// ---------------------------------------------------------------------------
namespace orc {

// av1_estimate_transform_N2 (transforms.c:2800-2955), 1:1 dispatch. The
// rtcd collapse makes the DCT_DCT arm and its _c arm call the same landed
// wrapper; both arms kept.
transforms::EbErrorType estimateTransformN2(const std::int16_t* residual, std::uint32_t residualStride,
                                            std::int32_t* coeff, std::uint32_t coeffStride,
                                            transforms::TxSize size, std::uint64_t* threeQuadEnergy,
                                            int bitDepth, transforms::TxType type, int componentType) {
    transforms::EbErrorType returnError = transforms::EB_ErrorNone;

    (void)coeffStride;
    (void)componentType;

    switch (size) {
    case transforms::TxSize::TX_64X32:
        if (type == transforms::TxType::DCT_DCT) {
            transforms::fwdTxfm2d64x32N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d64x32N2(residual, coeff, residualStride, type, bitDepth);
        }
        *threeQuadEnergy = transforms::handleTransform64x32N2N4(coeff);
        break;
    case transforms::TxSize::TX_32X64:
        if (type == transforms::TxType::DCT_DCT) {
            transforms::fwdTxfm2d32x64N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d32x64N2(residual, coeff, residualStride, type, bitDepth);
        }
        *threeQuadEnergy = transforms::handleTransform32x64N2N4(coeff);
        break;
    case transforms::TxSize::TX_64X16:
        if (type == transforms::TxType::DCT_DCT) {
            transforms::fwdTxfm2d64x16N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d64x16N2(residual, coeff, residualStride, type, bitDepth);
        }
        *threeQuadEnergy = transforms::handleTransform64x16N2N4(coeff);
        break;
    case transforms::TxSize::TX_16X64:
        if (type == transforms::TxType::DCT_DCT) {
            transforms::fwdTxfm2d16x64N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d16x64N2(residual, coeff, residualStride, type, bitDepth);
        }
        *threeQuadEnergy = transforms::handleTransform16x64N2N4(coeff);
        break;
    case transforms::TxSize::TX_32X16:
        if ((type == transforms::TxType::DCT_DCT) || (type == transforms::TxType::IDTX)) {
            transforms::fwdTxfm2d32x16N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d32x16N2(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_16X32:
        if ((type == transforms::TxType::DCT_DCT) || (type == transforms::TxType::IDTX)) {
            transforms::fwdTxfm2d16x32N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d16x32N2(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_16X8:
        transforms::fwdTxfm2d16x8N2(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_8X16:
        transforms::fwdTxfm2d8x16N2(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_32X8:
        if ((type == transforms::TxType::DCT_DCT) || (type == transforms::TxType::IDTX)) {
            transforms::fwdTxfm2d32x8N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d32x8N2(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_8X32:
        if ((type == transforms::TxType::DCT_DCT) || (type == transforms::TxType::IDTX)) {
            transforms::fwdTxfm2d8x32N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d8x32N2(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_16X4:
        transforms::fwdTxfm2d16x4N2(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_4X16:
        transforms::fwdTxfm2d4x16N2(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_8X4:
        transforms::fwdTxfm2d8x4N2(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_4X8:
        transforms::fwdTxfm2d4x8N2(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_64X64:
        transforms::fwdTxfm2d64x64N2(residual, coeff, residualStride, type, bitDepth);
        *threeQuadEnergy = transforms::handleTransform64x64N2N4(coeff);
        break;
    case transforms::TxSize::TX_32X32:
        if (type == transforms::TxType::V_DCT || type == transforms::TxType::H_DCT ||
            type == transforms::TxType::V_ADST || type == transforms::TxType::H_ADST ||
            type == transforms::TxType::V_FLIPADST || type == transforms::TxType::H_FLIPADST) {
            // Tahani: I believe those cases are never hit (reference :2923)
            transforms::fwdTxfm2d32x32N2(residual, coeff, residualStride, type, bitDepth);
        } else {
            transforms::fwdTxfm2d32x32N2(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_16X16:
        transforms::fwdTxfm2d16x16N2(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_8X8:
        transforms::fwdTxfm2d8x8N2(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_4X4:
        transforms::fwdTxfm2d4x4N2(residual, coeff, residualStride, type, bitDepth);
        break;
    default:
        assert(0);
        break;
    }

    return returnError;
}

// av1_estimate_transform_N4 (transforms.c:2958-3147), 1:1 dispatch. The
// CONFIG_ENABLE_NON_DCT_LARGE_TX arms are carried live (default 1); the
// reference's asserts are kept (they drop under NDEBUG as in the reference).
transforms::EbErrorType estimateTransformN4(const std::int16_t* residual, std::uint32_t residualStride,
                                            std::int32_t* coeff, std::uint32_t coeffStride,
                                            transforms::TxSize size, std::uint64_t* threeQuadEnergy,
                                            int bitDepth, transforms::TxType type, int componentType) {
    transforms::EbErrorType returnError = transforms::EB_ErrorNone;

    (void)coeffStride;
    (void)componentType;

    switch (size) {
    case transforms::TxSize::TX_64X32:
        if (type != transforms::TxType::DCT_DCT) {
            transforms::fwdTxfm2d64x32N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT);  // :2976
            transforms::fwdTxfm2d64x32N4(residual, coeff, residualStride, type, bitDepth);
        }
        *threeQuadEnergy = transforms::handleTransform64x32N2N4(coeff);
        break;
    case transforms::TxSize::TX_32X64:
        if (type != transforms::TxType::DCT_DCT) {
            transforms::fwdTxfm2d32x64N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT);  // :2991
            transforms::fwdTxfm2d32x64N4(residual, coeff, residualStride, type, bitDepth);
        }
        *threeQuadEnergy = transforms::handleTransform32x64N2N4(coeff);
        break;
    case transforms::TxSize::TX_64X16:
        if (type != transforms::TxType::DCT_DCT) {
            transforms::fwdTxfm2d64x16N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT);  // :3006
            transforms::fwdTxfm2d64x16N4(residual, coeff, residualStride, type, bitDepth);
        }
        *threeQuadEnergy = transforms::handleTransform64x16N2N4(coeff);
        break;
    case transforms::TxSize::TX_16X64:
        if (type != transforms::TxType::DCT_DCT) {
            transforms::fwdTxfm2d16x64N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT);  // :3021
            transforms::fwdTxfm2d16x64N4(residual, coeff, residualStride, type, bitDepth);
        }
        *threeQuadEnergy = transforms::handleTransform16x64N2N4(coeff);
        break;
    case transforms::TxSize::TX_32X16:
        if (type != transforms::TxType::DCT_DCT && type != transforms::TxType::IDTX) {
            transforms::fwdTxfm2d32x16N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT || type == transforms::TxType::IDTX);  // :3037
            transforms::fwdTxfm2d32x16N4(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_16X32:
        if (type != transforms::TxType::DCT_DCT && type != transforms::TxType::IDTX) {
            transforms::fwdTxfm2d16x32N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT || type == transforms::TxType::IDTX);  // :3049
            transforms::fwdTxfm2d16x32N4(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_16X8:
        transforms::fwdTxfm2d16x8N4(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_8X16:
        transforms::fwdTxfm2d8x16N4(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_32X8:
        if (type != transforms::TxType::DCT_DCT && type != transforms::TxType::IDTX) {
            transforms::fwdTxfm2d32x8N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT || type == transforms::TxType::IDTX);  // :3069
            transforms::fwdTxfm2d32x8N4(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_8X32:
        if (type != transforms::TxType::DCT_DCT && type != transforms::TxType::IDTX) {
            transforms::fwdTxfm2d8x32N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT || type == transforms::TxType::IDTX);  // :3081
            transforms::fwdTxfm2d8x32N4(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_16X4:
        transforms::fwdTxfm2d16x4N4(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_4X16:
        transforms::fwdTxfm2d4x16N4(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_8X4:
        transforms::fwdTxfm2d8x4N4(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_4X8:
        transforms::fwdTxfm2d4x8N4(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_64X64:
        transforms::fwdTxfm2d64x64N4(residual, coeff, residualStride, type, bitDepth);
        *threeQuadEnergy = transforms::handleTransform64x64N2N4(coeff);
        break;
    case transforms::TxSize::TX_32X32:
        if (type == transforms::TxType::V_DCT || type == transforms::TxType::H_DCT ||
            type == transforms::TxType::V_ADST || type == transforms::TxType::H_ADST ||
            type == transforms::TxType::V_FLIPADST || type == transforms::TxType::H_FLIPADST) {
            // Non-DCT at 32x32 is forbidden by the ext-tx set (never hit); C
            // fallback only (reference :3114)
            transforms::fwdTxfm2d32x32N4(residual, coeff, residualStride, type, bitDepth);
        } else {
            assert(type == transforms::TxType::DCT_DCT || type == transforms::TxType::IDTX);  // :3120
            transforms::fwdTxfm2d32x32N4(residual, coeff, residualStride, type, bitDepth);
        }
        break;
    case transforms::TxSize::TX_16X16:
        transforms::fwdTxfm2d16x16N4(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_8X8:
        transforms::fwdTxfm2d8x8N4(residual, coeff, residualStride, type, bitDepth);
        break;
    case transforms::TxSize::TX_4X4:
        transforms::fwdTxfm2d4x4N4(residual, coeff, residualStride, type, bitDepth);
        break;
    default:
        assert(0);
        break;
    }

    return returnError;
}

// av1_estimate_transform_ONLY_DC (transforms.c:3149-3172), 1:1: the N4 call
// then the zero loop. The reference's condition is `<` on BOTH axes - it
// zeroes the first-quarter column strip and the first-quarter row strip
// (keeping the bottom-right region plus coeff[0], which the loop bound skips).
// Carried 1:1; the pinned bytes govern whatever the upstream intent was.
transforms::EbErrorType estimateTransformOnlyDc(const std::int16_t* residual, std::uint32_t residualStride,
                                                std::int32_t* coeff, std::uint32_t coeffStride,
                                                transforms::TxSize size, std::uint64_t* threeQuadEnergy,
                                                int bitDepth, transforms::TxType type, int componentType) {
    transforms::EbErrorType returnError = orc::estimateTransformN4(residual, residualStride, coeff,
                                                                   coeffStride, size, threeQuadEnergy,
                                                                   bitDepth, type, componentType);

    for (int i = 1; i < (transforms::txSizeWide(size) * transforms::txSizeHigh(size)); i++) {
        if (i % transforms::txSizeWide(size) < (transforms::txSizeWide(size) >> 2) ||
            i / transforms::txSizeWide(size) < (transforms::txSizeHigh(size) >> 2)) {
            coeff[i] = 0;
        }
    }
    return returnError;
}

}  // namespace orc

TEST_CASE("w21s14 est drivers pair with the full-stack transcription oracle") {
    const transforms::TxSize sizes[] = {
        transforms::TxSize::TX_4X4,   transforms::TxSize::TX_8X8,
        transforms::TxSize::TX_16X16, transforms::TxSize::TX_32X32,
        transforms::TxSize::TX_64X64, transforms::TxSize::TX_4X8,
        transforms::TxSize::TX_8X4,   transforms::TxSize::TX_8X16,
        transforms::TxSize::TX_16X8,  transforms::TxSize::TX_16X32,
        transforms::TxSize::TX_32X16, transforms::TxSize::TX_32X64,
        transforms::TxSize::TX_64X32, transforms::TxSize::TX_4X16,
        transforms::TxSize::TX_16X4,  transforms::TxSize::TX_8X32,
        transforms::TxSize::TX_32X8,  transforms::TxSize::TX_16X64,
        transforms::TxSize::TX_64X16,
    };
    const transforms::TxType types[] = {
        transforms::TxType::DCT_DCT, transforms::TxType::ADST_ADST,
        transforms::TxType::IDTX,    transforms::TxType::V_DCT,
    };
    for (const auto size : sizes) {
        for (const auto type : types) {
            // Gate on the landed support surface: the drivers run exactly
            // where the TX1/TX2 config admits (the reference's ext-tx asserts
            // document the same reachable set).
            if (!transforms::fwdTxfmSupported(size, type)) continue;
            for (int pattern = 0; pattern < 2; ++pattern) {
                CAPTURE(static_cast<int>(size));
                CAPTURE(static_cast<int>(type));
                CAPTURE(pattern);
                const int col = transforms::txSizeWide(size);
                const int row = transforms::txSizeHigh(size);
                std::vector<std::int16_t> in(col * row);
                for (int i = 0; i < col * row; ++i) {
                    if (pattern == 0) {
                        in[i] = static_cast<std::int16_t>(i - (col * row) / 2);
                    } else {
                        in[i] = static_cast<std::int16_t>((i % 2 ? -1 : 1) * (1 + (i * 37) % 251));
                    }
                }
                const std::uint32_t stride = static_cast<std::uint32_t>(col);

                // N2
                {
                    std::vector<std::int32_t> portCoeff(col * row, 0x5a5a5a5a);
                    std::vector<std::int32_t> orcCoeff(col * row, 0x5a5a5a5a);
                    std::uint64_t portEnergy = 0xDEADBEEFDEADBEEF, orcEnergy = 0xDEADBEEFDEADBEEF;
                    const auto portRet = transforms::estimateTransformN2(
                        in.data(), stride, portCoeff.data(), col, size, &portEnergy, 8, type, 0);
                    const auto orcRet = orc::estimateTransformN2(
                        in.data(), stride, orcCoeff.data(), col, size, &orcEnergy, 8, type, 0);
                    CHECK(portRet == orcRet);
                    CHECK(portEnergy == orcEnergy);
                    for (int i = 0; i < col * row; ++i) {
                        CAPTURE(i);
                        CHECK(portCoeff[i] == orcCoeff[i]);
                    }
                }
                // N4
                {
                    std::vector<std::int32_t> portCoeff(col * row, 0x5a5a5a5a);
                    std::vector<std::int32_t> orcCoeff(col * row, 0x5a5a5a5a);
                    std::uint64_t portEnergy = 0xDEADBEEFDEADBEEF, orcEnergy = 0xDEADBEEFDEADBEEF;
                    const auto portRet = transforms::estimateTransformN4(
                        in.data(), stride, portCoeff.data(), col, size, &portEnergy, 8, type, 0);
                    const auto orcRet = orc::estimateTransformN4(
                        in.data(), stride, orcCoeff.data(), col, size, &orcEnergy, 8, type, 0);
                    CHECK(portRet == orcRet);
                    CHECK(portEnergy == orcEnergy);
                    for (int i = 0; i < col * row; ++i) {
                        CAPTURE(i);
                        CHECK(portCoeff[i] == orcCoeff[i]);
                    }
                }
                // ONLY_DC
                {
                    std::vector<std::int32_t> portCoeff(col * row, 0x5a5a5a5a);
                    std::vector<std::int32_t> orcCoeff(col * row, 0x5a5a5a5a);
                    std::uint64_t portEnergy = 0xDEADBEEFDEADBEEF, orcEnergy = 0xDEADBEEFDEADBEEF;
                    const auto portRet = transforms::estimateTransformOnlyDc(
                        in.data(), stride, portCoeff.data(), col, size, &portEnergy, 8, type, 0);
                    const auto orcRet = orc::estimateTransformOnlyDc(
                        in.data(), stride, orcCoeff.data(), col, size, &orcEnergy, 8, type, 0);
                    CHECK(portRet == orcRet);
                    CHECK(portEnergy == orcEnergy);
                    for (int i = 0; i < col * row; ++i) {
                        CAPTURE(i);
                        CHECK(portCoeff[i] == orcCoeff[i]);
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S15: the N4 PF-shape highbd fwd family (transforms.c:3505-3613 the 18
// per-size statics under the "//PF_N4" marker at :3504, and the
// svt_av1_highbd_fwd_txfm_n4 dispatcher :3836-3901). The orc side transcribes
// both 1:1 and reuses the landed fwdTxfm2d*_N4 wrappers (the S13 pinned
// surface) + the landed default fwdTxfm2d4x16 for the 4x16 quirk (the
// reference's 4x16 static calls the DEFAULT 4x16 wrapper, :3597 - carried
// 1:1, named quirk). bd is LIVE on this chain (fwdTxfm2dCoreN4 threads it
// into genFwdStageRange, transform.cpp:4547), so the matrix sweeps bd
// 8/10/12. The reference's leading dispatcher
// assert(av1_ext_tx_used[tx_set_type][tx_type]) is dropped with tx_set_type
// (the TXH1 precedent, transform_hbd.h:43-44). The (size, type) matrix
// gates on the landed fwdTxfmSupported surface; the five assert-DCT sizes
// (64x64/32x64/64x32/16x64/64x16) take DCT_DCT only (the reference's own
// per-size assert documents the reachable set). TX_4X4 stays the reference's
// no-op (the hack comment, :3883). The whtFwdTxfmHb N4_SHAPE arm resolves
// into this dispatcher (transforms.c:4048-4050).
// ---------------------------------------------------------------------------
namespace orc {

void highbdFwdTxfm64x64N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d64x64N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 transforms::TxType::DCT_DCT, txfmParam->bd);
}

void highbdFwdTxfm32x64N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d32x64N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm64x32N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d64x32N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm16x64N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d16x64N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 transforms::TxType::DCT_DCT, txfmParam->bd);
}

void highbdFwdTxfm64x16N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d64x16N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 transforms::TxType::DCT_DCT, txfmParam->bd);
}

void highbdFwdTxfm32x32N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d32x32N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm16x16N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d16x16N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm8x8N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                        const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d8x8N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                               txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm4x8N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                        const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d4x8N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                               txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm8x4N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                        const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d8x4N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                               txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm8x16N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d8x16N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm16x8N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d16x8N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm16x32N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d16x32N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm32x16N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d32x16N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

// the 4x16 quirk: the reference static calls the DEFAULT 4x16 wrapper, not
// the N4 twin (transforms.c:3597); the landed default wrapper is bd-free
// (the TXH1 named drop), so this arm passes no bd
void highbdFwdTxfm4x16N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d4x16(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                              txfmParam->txType);
}

void highbdFwdTxfm16x4N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d16x4N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm8x32N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d8x32N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm32x8N4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d32x8N4(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

// svt_av1_highbd_fwd_txfm_n4 (transforms.c:3836-3901), 1:1 dispatch
void highbdFwdTxfmN4(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                     const transforms::TxfmParamHb& txfmParam) {
    const transforms::TxSize txSize = txfmParam.txSize;
    switch (txSize) {
    case transforms::TxSize::TX_64X64: highbdFwdTxfm64x64N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_32X64: highbdFwdTxfm32x64N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_64X32: highbdFwdTxfm64x32N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X64: highbdFwdTxfm16x64N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_64X16: highbdFwdTxfm64x16N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_32X32: highbdFwdTxfm32x32N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X16: highbdFwdTxfm16x16N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_8X8: highbdFwdTxfm8x8N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_4X8: highbdFwdTxfm4x8N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_8X4: highbdFwdTxfm8x4N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_8X16: highbdFwdTxfm8x16N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X8: highbdFwdTxfm16x8N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X32: highbdFwdTxfm16x32N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_32X16: highbdFwdTxfm32x16N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_4X4:
        // hack highbd_fwd_txfm_4x4_n4 (transforms.c:3883)
        break;
    case transforms::TxSize::TX_4X16: highbdFwdTxfm4x16N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X4: highbdFwdTxfm16x4N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_8X32: highbdFwdTxfm8x32N4(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_32X8: highbdFwdTxfm32x8N4(srcDiff, coeff, diffStride, &txfmParam); break;
    default:
        assert(0);
        break;
    }
}

}  // namespace orc

TEST_CASE("w21s15 hbd fwd N4 family pairs with the full-stack transcription oracle") {
    const transforms::TxSize sizes[] = {
        transforms::TxSize::TX_4X4,   transforms::TxSize::TX_8X8,
        transforms::TxSize::TX_16X16, transforms::TxSize::TX_32X32,
        transforms::TxSize::TX_64X64, transforms::TxSize::TX_4X8,
        transforms::TxSize::TX_8X4,   transforms::TxSize::TX_8X16,
        transforms::TxSize::TX_16X8,  transforms::TxSize::TX_16X32,
        transforms::TxSize::TX_32X16, transforms::TxSize::TX_32X64,
        transforms::TxSize::TX_64X32, transforms::TxSize::TX_4X16,
        transforms::TxSize::TX_16X4,  transforms::TxSize::TX_8X32,
        transforms::TxSize::TX_32X8,  transforms::TxSize::TX_16X64,
        transforms::TxSize::TX_64X16,
    };
    const int bds[] = { 8, 10, 12 };
    for (const auto size : sizes) {
        // the five assert-DCT sizes take DCT_DCT only (the reference's own
        // per-size assert documents the reachable set)
        const bool assertDct = size == transforms::TxSize::TX_64X64 ||
                               size == transforms::TxSize::TX_32X64 ||
                               size == transforms::TxSize::TX_64X32 ||
                               size == transforms::TxSize::TX_16X64 ||
                               size == transforms::TxSize::TX_64X16;
        const transforms::TxType types[] = {
            transforms::TxType::DCT_DCT, transforms::TxType::ADST_ADST, transforms::TxType::IDTX,
        };
        for (const auto type : types) {
            if (assertDct && type != transforms::TxType::DCT_DCT) continue;
            if (!assertDct && !transforms::fwdTxfmSupported(size, type)) continue;
            for (const int bd : bds) {
                for (int pattern = 0; pattern < 2; ++pattern) {
                    CAPTURE(static_cast<int>(size));
                    CAPTURE(static_cast<int>(type));
                    CAPTURE(bd);
                    CAPTURE(pattern);
                    const int col = transforms::txSizeWide(size);
                    const int row = transforms::txSizeHigh(size);
                    std::vector<std::int16_t> in(col * row);
                    for (int i = 0; i < col * row; ++i) {
                        if (pattern == 0) {
                            in[i] = static_cast<std::int16_t>(i - (col * row) / 2);
                        } else {
                            in[i] = static_cast<std::int16_t>((i % 2 ? -1 : 1) * (1 + (i * 37) % 251));
                        }
                    }
                    transforms::TxfmParamHb param;
                    param.txType = type;
                    param.txSize = size;
                    param.lossless = 0;
                    param.bd = bd;
                    param.isHbd = 1;
                    param.eob = col * row;
                    std::vector<std::int32_t> portCoeff(col * row, 0x5a5a5a5a);
                    std::vector<std::int32_t> orcCoeff(col * row, 0x5a5a5a5a);
                    transforms::highbdFwdTxfmN4(in.data(), portCoeff.data(), col, param);
                    orc::highbdFwdTxfmN4(in.data(), orcCoeff.data(), col, param);
                    for (int i = 0; i < col * row; ++i) {
                        CAPTURE(i);
                        CHECK(portCoeff[i] == orcCoeff[i]);
                    }
                    if (size == transforms::TxSize::TX_4X4) {
                        // the hack no-op: coeff untouched on both sides
                        for (int i = 0; i < col * row; ++i) {
                            CHECK(portCoeff[i] == 0x5a5a5a5a);
                        }
                    }
                }
            }
        }
    }
    // the whtFwdTxfmHb N4_SHAPE arm resolves into the N4 dispatcher
    // (transforms.c:4048-4050): wht hard-codes txType=DCT_DCT, lossless=0
    for (const auto size : sizes) {
        for (const int bd : bds) {
            CAPTURE(static_cast<int>(size));
            CAPTURE(bd);
            const int col = transforms::txSizeWide(size);
            const int row = transforms::txSizeHigh(size);
            std::vector<std::int16_t> in(col * row);
            for (int i = 0; i < col * row; ++i) {
                in[i] = static_cast<std::int16_t>(((i * 53) % 199) - 99);
            }
            std::vector<std::int32_t> whtCoeff(col * row, 0x5a5a5a5a);
            std::vector<std::int32_t> directCoeff(col * row, 0x5a5a5a5a);
            transforms::whtFwdTxfmHb(in.data(), col, whtCoeff.data(), size,
                                     transforms::TxCoeffShapeHb::N4_SHAPE, bd, 1);
            transforms::TxfmParamHb param;
            param.txType = transforms::TxType::DCT_DCT;
            param.txSize = size;
            param.lossless = 0;
            param.bd = bd;
            param.isHbd = 1;
            param.eob = col * row;
            transforms::highbdFwdTxfmN4(in.data(), directCoeff.data(), col, param);
            for (int i = 0; i < col * row; ++i) {
                CAPTURE(i);
                CHECK(whtCoeff[i] == directCoeff[i]);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// W21/S16: the N2 PF-shape highbd fwd family (transforms.c:3616-3725 the 18
// per-size statics under the "//PF_N2" marker at :3615, and the
// svt_av1_highbd_fwd_txfm_n2 dispatcher :3903-3968). The orc side transcribes
// both 1:1 and reuses the landed fwdTxfm2d*_N2 wrappers (the S7 pinned
// surface) + the landed default fwdTxfm2d4x16 for the 4x16 quirk (the
// reference's 4x16_n2 static calls the DEFAULT 4x16 wrapper, :3708 - carried
// 1:1, named quirk). bd is LIVE on this chain (the N2 core threads it into
// genFwdStageRange), so the matrix sweeps bd 8/10/12. The reference's
// leading dispatcher assert(av1_ext_tx_used[tx_set_type][tx_type]) is
// dropped with tx_set_type (the TXH1 precedent, transform_hbd.h:43-44). The
// (size, type) matrix gates on the landed fwdTxfmSupported surface; the
// five assert-DCT sizes (64x64/32x64/64x32/16x64/64x16) take DCT_DCT only
// (the reference's own per-size assert documents the reachable set).
// TX_4X4 stays the reference's no-op (the hack comment, :3950). This slice
// resolves the whtFwdTxfmHb N2_SHAPE park (transforms.c:4051-4053) - the
// park is fully resolved with this arm.
// ---------------------------------------------------------------------------
namespace orc {

void highbdFwdTxfm64x64N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d64x64N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 transforms::TxType::DCT_DCT, txfmParam->bd);
}

void highbdFwdTxfm32x64N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d32x64N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm64x32N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d64x32N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm16x64N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d16x64N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 transforms::TxType::DCT_DCT, txfmParam->bd);
}

void highbdFwdTxfm64x16N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    assert(txfmParam->txType == transforms::TxType::DCT_DCT);
    transforms::fwdTxfm2d64x16N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 transforms::TxType::DCT_DCT, txfmParam->bd);
}

void highbdFwdTxfm32x32N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d32x32N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm16x16N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d16x16N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm8x8N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                        const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d8x8N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                               txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm4x8N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                        const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d4x8N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                               txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm8x4N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                        const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d8x4N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                               txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm8x16N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d8x16N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm16x8N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d16x8N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm16x32N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d16x32N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm32x16N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                          const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d32x16N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                 txfmParam->txType, txfmParam->bd);
}

// the 4x16 quirk: the reference static calls the DEFAULT 4x16 wrapper, not
// the N2 twin (transforms.c:3708); the landed default wrapper is bd-free
// (the TXH1 named drop), so this arm passes no bd
void highbdFwdTxfm4x16N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d4x16(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                              txfmParam->txType);
}

void highbdFwdTxfm16x4N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d16x4N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm8x32N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d8x32N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

void highbdFwdTxfm32x8N2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                         const transforms::TxfmParamHb* txfmParam) {
    transforms::fwdTxfm2d32x8N2(srcDiff, coeff, static_cast<std::uint32_t>(diffStride),
                                txfmParam->txType, txfmParam->bd);
}

// svt_av1_highbd_fwd_txfm_n2 (transforms.c:3903-3968), 1:1 dispatch
void highbdFwdTxfmN2(std::int16_t* srcDiff, std::int32_t* coeff, int diffStride,
                     const transforms::TxfmParamHb& txfmParam) {
    const transforms::TxSize txSize = txfmParam.txSize;
    switch (txSize) {
    case transforms::TxSize::TX_64X64: highbdFwdTxfm64x64N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_32X64: highbdFwdTxfm32x64N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_64X32: highbdFwdTxfm64x32N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X64: highbdFwdTxfm16x64N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_64X16: highbdFwdTxfm64x16N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_32X32: highbdFwdTxfm32x32N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X16: highbdFwdTxfm16x16N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_8X8: highbdFwdTxfm8x8N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_4X8: highbdFwdTxfm4x8N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_8X4: highbdFwdTxfm8x4N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_8X16: highbdFwdTxfm8x16N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X8: highbdFwdTxfm16x8N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X32: highbdFwdTxfm16x32N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_32X16: highbdFwdTxfm32x16N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_4X4:
        // hack highbd_fwd_txfm_4x4_n2 (transforms.c:3950)
        break;
    case transforms::TxSize::TX_4X16: highbdFwdTxfm4x16N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_16X4: highbdFwdTxfm16x4N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_8X32: highbdFwdTxfm8x32N2(srcDiff, coeff, diffStride, &txfmParam); break;
    case transforms::TxSize::TX_32X8: highbdFwdTxfm32x8N2(srcDiff, coeff, diffStride, &txfmParam); break;
    default:
        assert(0);
        break;
    }
}

}  // namespace orc

TEST_CASE("w21s16 hbd fwd N2 family pairs with the full-stack transcription oracle") {
    const transforms::TxSize sizes[] = {
        transforms::TxSize::TX_4X4,   transforms::TxSize::TX_8X8,
        transforms::TxSize::TX_16X16, transforms::TxSize::TX_32X32,
        transforms::TxSize::TX_64X64, transforms::TxSize::TX_4X8,
        transforms::TxSize::TX_8X4,   transforms::TxSize::TX_8X16,
        transforms::TxSize::TX_16X8,  transforms::TxSize::TX_16X32,
        transforms::TxSize::TX_32X16, transforms::TxSize::TX_32X64,
        transforms::TxSize::TX_64X32, transforms::TxSize::TX_4X16,
        transforms::TxSize::TX_16X4,  transforms::TxSize::TX_8X32,
        transforms::TxSize::TX_32X8,  transforms::TxSize::TX_16X64,
        transforms::TxSize::TX_64X16,
    };
    const int bds[] = { 8, 10, 12 };
    for (const auto size : sizes) {
        // the five assert-DCT sizes take DCT_DCT only (the reference's own
        // per-size assert documents the reachable set)
        const bool assertDct = size == transforms::TxSize::TX_64X64 ||
                               size == transforms::TxSize::TX_32X64 ||
                               size == transforms::TxSize::TX_64X32 ||
                               size == transforms::TxSize::TX_16X64 ||
                               size == transforms::TxSize::TX_64X16;
        const transforms::TxType types[] = {
            transforms::TxType::DCT_DCT, transforms::TxType::ADST_ADST, transforms::TxType::IDTX,
        };
        for (const auto type : types) {
            if (assertDct && type != transforms::TxType::DCT_DCT) continue;
            if (!assertDct && !transforms::fwdTxfmSupported(size, type)) continue;
            for (const int bd : bds) {
                for (int pattern = 0; pattern < 2; ++pattern) {
                    CAPTURE(static_cast<int>(size));
                    CAPTURE(static_cast<int>(type));
                    CAPTURE(bd);
                    CAPTURE(pattern);
                    const int col = transforms::txSizeWide(size);
                    const int row = transforms::txSizeHigh(size);
                    std::vector<std::int16_t> in(col * row);
                    for (int i = 0; i < col * row; ++i) {
                        if (pattern == 0) {
                            in[i] = static_cast<std::int16_t>(i - (col * row) / 2);
                        } else {
                            in[i] = static_cast<std::int16_t>((i % 2 ? -1 : 1) * (1 + (i * 37) % 251));
                        }
                    }
                    transforms::TxfmParamHb param;
                    param.txType = type;
                    param.txSize = size;
                    param.lossless = 0;
                    param.bd = bd;
                    param.isHbd = 1;
                    param.eob = col * row;
                    std::vector<std::int32_t> portCoeff(col * row, 0x5a5a5a5a);
                    std::vector<std::int32_t> orcCoeff(col * row, 0x5a5a5a5a);
                    transforms::highbdFwdTxfmN2(in.data(), portCoeff.data(), col, param);
                    orc::highbdFwdTxfmN2(in.data(), orcCoeff.data(), col, param);
                    for (int i = 0; i < col * row; ++i) {
                        CAPTURE(i);
                        CHECK(portCoeff[i] == orcCoeff[i]);
                    }
                    if (size == transforms::TxSize::TX_4X4) {
                        // the hack no-op: coeff untouched on both sides
                        for (int i = 0; i < col * row; ++i) {
                            CHECK(portCoeff[i] == 0x5a5a5a5a);
                        }
                    }
                }
            }
        }
    }
    // the whtFwdTxfmHb N2_SHAPE arm resolves into the N2 dispatcher
    // (transforms.c:4051-4053): wht hard-codes txType=DCT_DCT, lossless=0
    for (const auto size : sizes) {
        for (const int bd : bds) {
            CAPTURE(static_cast<int>(size));
            CAPTURE(bd);
            const int col = transforms::txSizeWide(size);
            const int row = transforms::txSizeHigh(size);
            std::vector<std::int16_t> in(col * row);
            for (int i = 0; i < col * row; ++i) {
                in[i] = static_cast<std::int16_t>(((i * 53) % 199) - 99);
            }
            std::vector<std::int32_t> whtCoeff(col * row, 0x5a5a5a5a);
            std::vector<std::int32_t> directCoeff(col * row, 0x5a5a5a5a);
            transforms::whtFwdTxfmHb(in.data(), col, whtCoeff.data(), size,
                                     transforms::TxCoeffShapeHb::N2_SHAPE, bd, 1);
            transforms::TxfmParamHb param;
            param.txType = transforms::TxType::DCT_DCT;
            param.txSize = size;
            param.lossless = 0;
            param.bd = bd;
            param.isHbd = 1;
            param.eob = col * row;
            transforms::highbdFwdTxfmN2(in.data(), directCoeff.data(), col, param);
            for (int i = 0; i < col * row; ++i) {
                CAPTURE(i);
                CHECK(whtCoeff[i] == directCoeff[i]);
            }
        }
    }
}

// Slice S17 - svt_av1_compute_cul_level_c (full_loop.c:1356-1373, 18 nb):
// the cul_level/eob helper the carrier-walled quantize_inv_quantize drivers
// call. Carry-on-demand, coverage-only: no live l3 consumer (those drivers are
// parked at the pcs/ctx wall, lead ruling W21). set_dc_sign is DUPLICATED from
// l7 entropy.cpp:2502-2508 (l3 cannot link l7; the SYM1 wb-trio precedent).
// COEFF_CONTEXT_BITS 6 / COEFF_CONTEXT_MASK 63 (cabac_context_model.h:127-128).
namespace orc {

// set_dc_sign (l7 entropy.cpp:2502; the aom dc-sign pack), transcribed 1:1.
inline void orcSetDcSign(std::int32_t* cul_level, std::int32_t dc_val) {
    if (dc_val < 0) {
        *cul_level |= 1 << 6;
    } else if (dc_val > 0) {
        *cul_level += 2 << 6;
    }
}

// svt_av1_compute_cul_level_c (full_loop.c:1356-1373), transcribed 1:1.
inline std::uint8_t orcComputeCulLevel(const std::int16_t* scan,
                                       const std::int32_t* quant_coeff,
                                       std::uint16_t eob) {
    std::int32_t cul_level = 0;
    for (std::int32_t c = 0; c < eob; ++c) {
        const std::int16_t pos = scan[c];
        const std::int32_t v = quant_coeff[pos];
        std::int32_t level = v < 0 ? -v : v;
        cul_level += level;
        if (cul_level >= 63) {
            break;
        }
    }
    cul_level = cul_level < 63 ? cul_level : 63;
    orcSetDcSign(&cul_level, quant_coeff[0]);
    return static_cast<std::uint8_t>(cul_level);
}

}  // namespace orc

TEST_CASE("w21s17 compute_cul_level pairs with the transcription oracle") {
    // eob is the reference's uint16_t* (read-only); the port mirrors it.
    auto run = [](const std::vector<std::int16_t>& scan,
                  const std::vector<std::int32_t>& qc, std::uint16_t eob) {
        std::uint16_t e = eob;
        std::uint8_t got = transforms::computeCulLevel(scan.data(), qc.data(), &e);
        std::uint8_t want = orc::orcComputeCulLevel(scan.data(), qc.data(), eob);
        CAPTURE(eob);
        CHECK(got == want);
        return got;
    };

    // eob = 0: the loop never runs; only quant_coeff[0]'s sign acts (the DC
    // magnitude does NOT enter cul_level because the loop body never runs).
    {
        std::vector<std::int16_t> scan = {0};
        CHECK(run(scan, {0}, 0) == 0);                 // dc 0: no sign bit
        CHECK(run(scan, {9}, 0) == (2 << 6));          // dc +9: += 128
        CHECK(run(scan, {-9}, 0) == (1 << 6));         // dc -9: |= 64
    }

    // eob = 1, single coefficient via the identity scan, dc sets the sign.
    {
        std::vector<std::int16_t> scan = {0};
        CHECK(run(scan, {7}, 1) == 7 + (2 << 6));      // cul 7, dc +7
        CHECK(run(scan, {-7}, 1) == (7 | (1 << 6)));   // cul 7, dc -7 -> 71
    }

    // the DC contributes its magnitude to cul_level AND sets the sign bit.
    {
        std::vector<std::int16_t> scan = {0, 1};
        CHECK(run(scan, {5, 3}, 2) == 8 + (2 << 6));   // cul |5|+|3| = 8, dc +5
    }

    // exact cap 63: the sum reaches 63, the break fires, the clamp keeps 63.
    {
        std::vector<std::int16_t> scan = {0, 1};
        CHECK(run(scan, {63}, 1) == 63 + (2 << 6));    // 191
        CHECK(run(scan, {1, 62}, 2) == 63 + (2 << 6)); // 1 + 62 = 63
    }

    // over cap: the sum exceeds 63, the break fires, the clamp pulls to 63.
    {
        std::vector<std::int16_t> scan = {0, 1};
        CHECK(run(scan, {100}, 1) == 63 + (2 << 6));   // dc +100 -> clamp 63
        CHECK(run(scan, {62, 50}, 2) == 63 + (2 << 6)); // 112 -> break -> 63
    }

    // under cap 62: no break, the clamp is a no-op.
    {
        std::vector<std::int16_t> scan = {0};
        CHECK(run(scan, {62}, 1) == 62 + (2 << 6));
    }

    // negative coefficients: ABS before the accumulate.
    {
        std::vector<std::int16_t> scan = {0, 1};
        CHECK(run(scan, {-40, -30}, 2) == (63 | (1 << 6))); // 70 -> 63, dc -40
    }

    // non-identity scan: scan[c] indexes into quant_coeff; the DC is qc[0].
    {
        std::vector<std::int16_t> scan = {1, 0};
        std::vector<std::int32_t> qc = {3, 4, 0, 0};
        // cul = |qc[1]| + |qc[0]| = 4 + 3 = 7, dc = qc[0] = 3 -> += 128
        CHECK(run(scan, qc, 2) == 7 + (2 << 6));
    }

    // deterministic sweep: breadth over magnitudes (straddling the 63 cap),
    // eob, and scan order; the port pairs with the oracle on every trial.
    {
        std::uint32_t state = 0x1234567u;
        auto nxt = [&state]() {
            state = state * 1664525u + 1013904223u;
            return state >> 16;
        };
        for (int trial = 0; trial < 400; ++trial) {
            const int n = 1 + static_cast<int>(nxt() % 16);
            std::vector<std::int16_t> scan(n);
            std::vector<std::int32_t> qc(n, 0);
            for (int i = 0; i < n; ++i) scan[i] = static_cast<std::int16_t>(nxt() % n);
            for (int i = 0; i < n; ++i) {
                std::int32_t mag = static_cast<std::int32_t>(nxt() % 80);
                qc[i] = (nxt() & 1) ? mag : -mag;
            }
            std::uint16_t eob = static_cast<std::uint16_t>(nxt() % (n + 1));
            run(scan, qc, eob);
        }
    }
}

TEST_CASE("default transform estimator follows the pinned full-frequency path") {
    // transforms.c:3174-3363: the DEFAULT shape runs the full forward
    // transform. Small transforms do not write three_quad_energy.
    constexpr int col = 8;
    constexpr int row = 8;
    std::vector<std::int16_t> in(col * row);
    for (int i = 0; i < col * row; ++i) {
        in[i] = static_cast<std::int16_t>((i % 2 ? -1 : 1) * (3 + (i * 17) % 97));
    }
    std::vector<std::int32_t> expected(col * row, 0);
    transforms::fwdTxfm2d(transforms::TxSize::TX_8X8, in.data(), expected.data(), col,
                          transforms::TxType::DCT_DCT);

    std::vector<std::int32_t> actual(col * row, 0);
    std::uint64_t energy = 0xDEADBEEFDEADBEEFULL;
    const auto ret = transforms::estimateTransformDefault(
        in.data(), col, actual.data(), col, transforms::TxSize::TX_8X8, &energy, 8,
        transforms::TxType::DCT_DCT, 0);
    CHECK(ret == transforms::EB_ErrorNone);
    CHECK(actual == expected);
    CHECK(energy == 0xDEADBEEFDEADBEEFULL);
}

}  // namespace
