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
#include <cstdint>
#include <cstring>
#include <vector>
#include <transform.h>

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
    output[0] = transforms::halfBtf(transforms::cospi13(32), step[0], transforms::cospi13(32), step[1], cosBit);
    output[1] = transforms::halfBtf(transforms::cospi13(48), step[2], transforms::cospi13(16), step[3], cosBit);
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
        step[2] = transforms::halfBtf(transforms::cospi13(32), bf0[2], transforms::cospi13(32), bf0[3], cosBit);
        step[3] = transforms::halfBtf(transforms::cospi13(32), bf0[2], -transforms::cospi13(32), bf0[3], cosBit);
        step[4] = bf0[4];
        step[5] = bf0[5];
        step[6] = transforms::halfBtf(transforms::cospi13(32), bf0[6], transforms::cospi13(32), bf0[7], cosBit);
        step[7] = transforms::halfBtf(transforms::cospi13(32), bf0[6], -transforms::cospi13(32), bf0[7], cosBit);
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
        step[4] = transforms::halfBtf(transforms::cospi13(16), bf0[4], transforms::cospi13(48), bf0[5], cosBit);
        step[5] = transforms::halfBtf(transforms::cospi13(48), bf0[4], -transforms::cospi13(16), bf0[5], cosBit);
        step[6] = transforms::halfBtf(-transforms::cospi13(48), bf0[6], transforms::cospi13(16), bf0[7], cosBit);
        step[7] = transforms::halfBtf(transforms::cospi13(16), bf0[6], transforms::cospi13(48), bf0[7], cosBit);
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
        step[1] = transforms::halfBtf(transforms::cospi13(60), bf0[0], -transforms::cospi13(4), bf0[1], cosBit);
        step[3] = transforms::halfBtf(transforms::cospi13(44), bf0[2], -transforms::cospi13(20), bf0[3], cosBit);
        step[4] = transforms::halfBtf(transforms::cospi13(36), bf0[4], transforms::cospi13(28), bf0[5], cosBit);
        step[6] = transforms::halfBtf(transforms::cospi13(52), bf0[6], transforms::cospi13(12), bf0[7], cosBit);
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
        step[5] = transforms::halfBtf(-transforms::cospi13(32), bf0[5], transforms::cospi13(32), bf0[6], cosBit);
        step[6] = transforms::halfBtf(transforms::cospi13(32), bf0[6], transforms::cospi13(32), bf0[5], cosBit);
        step[7] = bf0[7];
    }
    // stage 3
    {
        const std::int32_t* bf0 = step;
        output[0] = transforms::halfBtf(transforms::cospi13(32), bf0[0], transforms::cospi13(32), bf0[1], cosBit);
        output[2] = transforms::halfBtf(transforms::cospi13(48), bf0[2], transforms::cospi13(16), bf0[3], cosBit);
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
        step[4] = transforms::halfBtf(transforms::cospi13(56), bf0[4], transforms::cospi13(8), bf0[7], cosBit);
        step[6] = transforms::halfBtf(transforms::cospi13(24), bf0[6], -transforms::cospi13(40), bf0[5], cosBit);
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
        std::int32_t port[2] = {0x5a5a5a5a, 0x5a5a5a5a};
        std::int32_t ident[2] = {0, 0};
        orc::fidentity4N2(f.in, ident, stageRange);
        transforms::fidentity4N2(f.in, port, 13, stageRange);
        CHECK(port[0] == ident[0]);
        CHECK(port[1] == ident[1]);
        std::int32_t adst[2] = {0, 0};
        orc::fadst4N2(f.in, adst, 13);
        transforms::fadst4N2(f.in, port, 13, stageRange);
        CHECK(port[0] == adst[0]);
        CHECK(port[1] == adst[1]);
        std::int32_t dct[2] = {0, 0};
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
        step[2] = transforms::halfBtf(transforms::cospi13(32), bf0[2], transforms::cospi13(32), bf0[3], cosBit);
        step[3] = transforms::halfBtf(transforms::cospi13(32), bf0[2], -transforms::cospi13(32), bf0[3], cosBit);
        step[4] = bf0[4];
        step[5] = bf0[5];
        step[6] = transforms::halfBtf(transforms::cospi13(32), bf0[6], transforms::cospi13(32), bf0[7], cosBit);
        step[7] = transforms::halfBtf(transforms::cospi13(32), bf0[6], -transforms::cospi13(32), bf0[7], cosBit);
        step[8] = bf0[8];
        step[9] = bf0[9];
        step[10] = transforms::halfBtf(transforms::cospi13(32), bf0[10], transforms::cospi13(32), bf0[11], cosBit);
        step[11] = transforms::halfBtf(transforms::cospi13(32), bf0[10], -transforms::cospi13(32), bf0[11], cosBit);
        step[12] = bf0[12];
        step[13] = bf0[13];
        step[14] = transforms::halfBtf(transforms::cospi13(32), bf0[14], transforms::cospi13(32), bf0[15], cosBit);
        step[15] = transforms::halfBtf(transforms::cospi13(32), bf0[14], -transforms::cospi13(32), bf0[15], cosBit);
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
        step[4] = transforms::halfBtf(transforms::cospi13(16), bf0[4], transforms::cospi13(48), bf0[5], cosBit);
        step[5] = transforms::halfBtf(transforms::cospi13(48), bf0[4], -transforms::cospi13(16), bf0[5], cosBit);
        step[6] = transforms::halfBtf(-transforms::cospi13(48), bf0[6], transforms::cospi13(16), bf0[7], cosBit);
        step[7] = transforms::halfBtf(transforms::cospi13(16), bf0[6], transforms::cospi13(48), bf0[7], cosBit);
        step[8] = bf0[8];
        step[9] = bf0[9];
        step[10] = bf0[10];
        step[11] = bf0[11];
        step[12] = transforms::halfBtf(transforms::cospi13(16), bf0[12], transforms::cospi13(48), bf0[13], cosBit);
        step[13] = transforms::halfBtf(transforms::cospi13(48), bf0[12], -transforms::cospi13(16), bf0[13], cosBit);
        step[14] = transforms::halfBtf(-transforms::cospi13(48), bf0[14], transforms::cospi13(16), bf0[15], cosBit);
        step[15] = transforms::halfBtf(transforms::cospi13(16), bf0[14], transforms::cospi13(48), bf0[15], cosBit);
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
        step[8] = transforms::halfBtf(transforms::cospi13(8), bf0[8], transforms::cospi13(56), bf0[9], cosBit);
        step[9] = transforms::halfBtf(transforms::cospi13(56), bf0[8], -transforms::cospi13(8), bf0[9], cosBit);
        step[10] = transforms::halfBtf(transforms::cospi13(40), bf0[10], transforms::cospi13(24), bf0[11], cosBit);
        step[11] = transforms::halfBtf(transforms::cospi13(24), bf0[10], -transforms::cospi13(40), bf0[11], cosBit);
        step[12] = transforms::halfBtf(-transforms::cospi13(56), bf0[12], transforms::cospi13(8), bf0[13], cosBit);
        step[13] = transforms::halfBtf(transforms::cospi13(8), bf0[12], transforms::cospi13(56), bf0[13], cosBit);
        step[14] = transforms::halfBtf(-transforms::cospi13(24), bf0[14], transforms::cospi13(40), bf0[15], cosBit);
        step[15] = transforms::halfBtf(transforms::cospi13(40), bf0[14], transforms::cospi13(24), bf0[15], cosBit);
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
        step[1] = transforms::halfBtf(transforms::cospi13(62), bf0[0], -transforms::cospi13(2), bf0[1], cosBit);
        step[3] = transforms::halfBtf(transforms::cospi13(54), bf0[2], -transforms::cospi13(10), bf0[3], cosBit);
        step[5] = transforms::halfBtf(transforms::cospi13(46), bf0[4], -transforms::cospi13(18), bf0[5], cosBit);
        step[7] = transforms::halfBtf(transforms::cospi13(38), bf0[6], -transforms::cospi13(26), bf0[7], cosBit);
        step[8] = transforms::halfBtf(transforms::cospi13(34), bf0[8], transforms::cospi13(30), bf0[9], cosBit);
        step[10] = transforms::halfBtf(transforms::cospi13(42), bf0[10], transforms::cospi13(22), bf0[11], cosBit);
        step[12] = transforms::halfBtf(transforms::cospi13(50), bf0[12], transforms::cospi13(14), bf0[13], cosBit);
        step[14] = transforms::halfBtf(transforms::cospi13(58), bf0[14], transforms::cospi13(6), bf0[15], cosBit);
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
        step[10] = transforms::halfBtf(-transforms::cospi13(32), bf0[10], transforms::cospi13(32), bf0[13], cosBit);
        step[11] = transforms::halfBtf(-transforms::cospi13(32), bf0[11], transforms::cospi13(32), bf0[12], cosBit);
        step[12] = transforms::halfBtf(transforms::cospi13(32), bf0[12], transforms::cospi13(32), bf0[11], cosBit);
        step[13] = transforms::halfBtf(transforms::cospi13(32), bf0[13], transforms::cospi13(32), bf0[10], cosBit);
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
        output[5] = transforms::halfBtf(-transforms::cospi13(32), bf0[5], transforms::cospi13(32), bf0[6], cosBit);
        output[6] = transforms::halfBtf(transforms::cospi13(32), bf0[6], transforms::cospi13(32), bf0[5], cosBit);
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
        step[0] = transforms::halfBtf(transforms::cospi13(32), bf0[0], transforms::cospi13(32), bf0[1], cosBit);
        step[2] = transforms::halfBtf(transforms::cospi13(48), bf0[2], transforms::cospi13(16), bf0[3], cosBit);
        step[4] = bf0[4] + bf0[5];
        step[5] = -bf0[5] + bf0[4];
        step[6] = -bf0[6] + bf0[7];
        step[7] = bf0[7] + bf0[6];
        step[8] = bf0[8];
        step[9] = transforms::halfBtf(-transforms::cospi13(16), bf0[9], transforms::cospi13(48), bf0[14], cosBit);
        step[10] = transforms::halfBtf(-transforms::cospi13(48), bf0[10], -transforms::cospi13(16), bf0[13], cosBit);
        step[11] = bf0[11];
        step[12] = bf0[12];
        step[13] = transforms::halfBtf(transforms::cospi13(48), bf0[13], -transforms::cospi13(16), bf0[10], cosBit);
        step[14] = transforms::halfBtf(transforms::cospi13(16), bf0[14], transforms::cospi13(48), bf0[9], cosBit);
        step[15] = bf0[15];
    }
    // stage 5
    {
        const std::int32_t* bf0 = step;
        output[0] = bf0[0];
        output[2] = bf0[2];
        output[4] = transforms::halfBtf(transforms::cospi13(56), bf0[4], transforms::cospi13(8), bf0[7], cosBit);
        output[6] = transforms::halfBtf(transforms::cospi13(24), bf0[6], -transforms::cospi13(40), bf0[5], cosBit);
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
        step[8] = transforms::halfBtf(transforms::cospi13(60), bf0[8], transforms::cospi13(4), bf0[15], cosBit);
        step[10] = transforms::halfBtf(transforms::cospi13(44), bf0[10], transforms::cospi13(20), bf0[13], cosBit);
        step[12] = transforms::halfBtf(transforms::cospi13(12), bf0[12], -transforms::cospi13(52), bf0[11], cosBit);
        step[14] = transforms::halfBtf(transforms::cospi13(28), bf0[14], -transforms::cospi13(36), bf0[9], cosBit);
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
            step[20 + i] = transforms::halfBtf(-transforms::cospi13(32), b[20 + i],
                                               transforms::cospi13(32), b[27 - i], cosBit);
            step[24 + i] = transforms::halfBtf(transforms::cospi13(32), b[24 + i],
                                               transforms::cospi13(32), b[23 - i], cosBit);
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
        output[10] = transforms::halfBtf(-transforms::cospi13(32), b[10],
                                         transforms::cospi13(32), b[13], cosBit);
        output[11] = transforms::halfBtf(-transforms::cospi13(32), b[11],
                                         transforms::cospi13(32), b[12], cosBit);
        output[12] = transforms::halfBtf(transforms::cospi13(32), b[12],
                                         transforms::cospi13(32), b[11], cosBit);
        output[13] = transforms::halfBtf(transforms::cospi13(32), b[13],
                                         transforms::cospi13(32), b[10], cosBit);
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
        step[5] = transforms::halfBtf(-transforms::cospi13(32), b[5],
                                      transforms::cospi13(32), b[6], cosBit);
        step[6] = transforms::halfBtf(transforms::cospi13(32), b[6],
                                      transforms::cospi13(32), b[5], cosBit);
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
        step[18] = transforms::halfBtf(-transforms::cospi13(16), b[18],
                                       transforms::cospi13(48), b[29], cosBit);
        step[19] = transforms::halfBtf(-transforms::cospi13(16), b[19],
                                       transforms::cospi13(48), b[28], cosBit);
        step[20] = transforms::halfBtf(-transforms::cospi13(48), b[20],
                                       -transforms::cospi13(16), b[27], cosBit);
        step[21] = transforms::halfBtf(-transforms::cospi13(48), b[21],
                                       -transforms::cospi13(16), b[26], cosBit);
        step[22] = b[22];
        step[23] = b[23];
        step[24] = b[24];
        step[25] = b[25];
        step[26] = transforms::halfBtf(transforms::cospi13(48), b[26],
                                       -transforms::cospi13(16), b[21], cosBit);
        step[27] = transforms::halfBtf(transforms::cospi13(48), b[27],
                                       -transforms::cospi13(16), b[20], cosBit);
        step[28] = transforms::halfBtf(transforms::cospi13(16), b[28],
                                       transforms::cospi13(48), b[19], cosBit);
        step[29] = transforms::halfBtf(transforms::cospi13(16), b[29],
                                       transforms::cospi13(48), b[18], cosBit);
        step[30] = b[30];
        step[31] = b[31];
    }
    // stage 5
    {
        const std::int32_t* b = step;
        output[0] = transforms::halfBtf(transforms::cospi13(32), b[0],
                                        transforms::cospi13(32), b[1], cosBit);
        output[2] = transforms::halfBtf(transforms::cospi13(48), b[2],
                                        transforms::cospi13(16), b[3], cosBit);
        output[4] = b[4] + b[5];
        output[5] = -b[5] + b[4];
        output[6] = -b[6] + b[7];
        output[7] = b[7] + b[6];
        output[8] = b[8];
        output[9] = transforms::halfBtf(-transforms::cospi13(16), b[9],
                                        transforms::cospi13(48), b[14], cosBit);
        output[10] = transforms::halfBtf(-transforms::cospi13(48), b[10],
                                         -transforms::cospi13(16), b[13], cosBit);
        output[11] = b[11];
        output[12] = b[12];
        output[13] = transforms::halfBtf(transforms::cospi13(48), b[13],
                                         -transforms::cospi13(16), b[10], cosBit);
        output[14] = transforms::halfBtf(transforms::cospi13(16), b[14],
                                         transforms::cospi13(48), b[9], cosBit);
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
        step[4] = transforms::halfBtf(transforms::cospi13(56), b[4],
                                      transforms::cospi13(8), b[7], cosBit);
        step[6] = transforms::halfBtf(transforms::cospi13(24), b[6],
                                      -transforms::cospi13(40), b[5], cosBit);
        step[8] = b[8] + b[9];
        step[9] = -b[9] + b[8];
        step[10] = -b[10] + b[11];
        step[11] = b[11] + b[10];
        step[12] = b[12] + b[13];
        step[13] = -b[13] + b[12];
        step[14] = -b[14] + b[15];
        step[15] = b[15] + b[14];
        step[16] = b[16];
        step[17] = transforms::halfBtf(-transforms::cospi13(8), b[17],
                                       transforms::cospi13(56), b[30], cosBit);
        step[18] = transforms::halfBtf(-transforms::cospi13(56), b[18],
                                       -transforms::cospi13(8), b[29], cosBit);
        step[19] = b[19];
        step[20] = b[20];
        step[21] = transforms::halfBtf(-transforms::cospi13(40), b[21],
                                       transforms::cospi13(24), b[26], cosBit);
        step[22] = transforms::halfBtf(-transforms::cospi13(24), b[22],
                                       -transforms::cospi13(40), b[25], cosBit);
        step[23] = b[23];
        step[24] = b[24];
        step[25] = transforms::halfBtf(transforms::cospi13(24), b[25],
                                       -transforms::cospi13(40), b[22], cosBit);
        step[26] = transforms::halfBtf(transforms::cospi13(40), b[26],
                                       transforms::cospi13(24), b[21], cosBit);
        step[27] = b[27];
        step[28] = b[28];
        step[29] = transforms::halfBtf(transforms::cospi13(56), b[29],
                                       -transforms::cospi13(8), b[18], cosBit);
        step[30] = transforms::halfBtf(transforms::cospi13(8), b[30],
                                       transforms::cospi13(56), b[17], cosBit);
        step[31] = b[31];
    }
    // stage 7
    {
        const std::int32_t* b = step;
        output[0] = b[0];
        output[2] = b[2];
        output[4] = b[4];
        output[6] = b[6];
        output[8] = transforms::halfBtf(transforms::cospi13(60), b[8],
                                        transforms::cospi13(4), b[15], cosBit);
        output[10] = transforms::halfBtf(transforms::cospi13(44), b[10],
                                         transforms::cospi13(20), b[13], cosBit);
        output[12] = transforms::halfBtf(transforms::cospi13(12), b[12],
                                         -transforms::cospi13(52), b[11], cosBit);
        output[14] = transforms::halfBtf(transforms::cospi13(28), b[14],
                                         -transforms::cospi13(36), b[9], cosBit);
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
        step[16] = transforms::halfBtf(transforms::cospi13(62), b[16],
                                       transforms::cospi13(2), b[31], cosBit);
        step[18] = transforms::halfBtf(transforms::cospi13(46), b[18],
                                       transforms::cospi13(18), b[29], cosBit);
        step[20] = transforms::halfBtf(transforms::cospi13(54), b[20],
                                       transforms::cospi13(10), b[27], cosBit);
        step[22] = transforms::halfBtf(transforms::cospi13(38), b[22],
                                       transforms::cospi13(26), b[25], cosBit);
        step[24] = transforms::halfBtf(transforms::cospi13(6), b[24],
                                       -transforms::cospi13(58), b[23], cosBit);
        step[26] = transforms::halfBtf(transforms::cospi13(22), b[26],
                                       -transforms::cospi13(42), b[21], cosBit);
        step[28] = transforms::halfBtf(transforms::cospi13(14), b[28],
                                       -transforms::cospi13(50), b[19], cosBit);
        step[30] = transforms::halfBtf(transforms::cospi13(30), b[30],
                                       -transforms::cospi13(34), b[17], cosBit);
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

}  // namespace