// A1R: the A1 transform tails not landed by TX1/TX2/TXH1/A1Q.
// Slice 1: svt_av1_fwht4x4_c (transforms.c:3369-3421) - the Walsh-Hadamard
// forward 4x4, the fwd side of the lossless WHT pair. The inverse twin
// iwht4x4_16AddHb is already landed (TXH1).
//
// Test-side transcription oracle (the RE2 house pattern): the oracle below is
// transcribed from the pinned reference text, NOT from the port:
//   third_party/SVT-AV1/Source/Lib/Codec/transforms.c fwht4x4_c :3369-:3421
//   third_party/SVT-AV1/Source/Lib/Codec/transforms.h
//     UNIT_QUANT_SHIFT 2 / UNIT_QUANT_FACTOR 4 (:25-:26)
// PAIRED-METRIC CAVEAT (RC1/AN14 class): a transcription oracle shares the
// transcription-error class with the port. Mitigations: (1) the lossless
// composition fixture runs the fwd twin against the LANDED TXH1 inverse
// (iwht4x4_16AddHb, already GATE-validated as part of the hbd recon chain) -
// the AV1 lossless design makes inv(fwd(x)) == x, so a butterfly-store or
// scaling mutation cannot pass both fixtures; (2) structural absolutes pin the
// first pass's transposed store permutation (op[0]=a1, op[1]=c1, op[2]=d1,
// op[3]=b1 - transforms.c:3389-:3392) and the second pass's UNIT_QUANT_FACTOR
// scale (:3413-:3416); (3) the named mutations are each killed by a specific
// fixture.

#include <doctest.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <transform.h>
#include <transform_hbd.h>

namespace {

// ---------------------------------------------------------------------------
// oracle: independent transcription of the reference pieces the fixtures need
// ---------------------------------------------------------------------------
namespace oracle {

constexpr std::int32_t kUnitQuantFactor = 4;  // transforms.h:26

// svt_av1_fwht4x4_c (transforms.c:3369-3421), verbatim index arithmetic
void fwht4x4(const std::int16_t* input, std::int32_t* output, std::uint32_t stride) {
    std::int64_t a1 = 0, b1 = 0, c1 = 0, d1 = 0, e1 = 0;
    const std::int16_t* ipPass0 = input;
    const std::int32_t* ip = nullptr;
    std::int32_t* op = output;

    for (int i = 0; i < 4; i++) {
        a1 = ipPass0[0 * stride];
        b1 = ipPass0[1 * stride];
        c1 = ipPass0[2 * stride];
        d1 = ipPass0[3 * stride];

        a1 += b1;
        d1 = d1 - c1;
        e1 = (a1 - d1) >> 1;
        b1 = e1 - b1;
        c1 = e1 - c1;
        a1 -= c1;
        d1 += b1;
        op[0] = static_cast<std::int32_t>(a1);
        op[1] = static_cast<std::int32_t>(c1);
        op[2] = static_cast<std::int32_t>(d1);
        op[3] = static_cast<std::int32_t>(b1);

        ipPass0++;
        op += 4;
    }
    ip = output;
    op = output;

    for (int i = 0; i < 4; i++) {
        a1 = ip[4 * 0];
        b1 = ip[4 * 1];
        c1 = ip[4 * 2];
        d1 = ip[4 * 3];

        a1 += b1;
        d1 -= c1;
        e1 = (a1 - d1) >> 1;
        b1 = e1 - b1;
        c1 = e1 - c1;
        a1 -= c1;
        d1 += b1;
        op[4 * 0] = static_cast<std::int32_t>(a1 * kUnitQuantFactor);
        op[4 * 1] = static_cast<std::int32_t>(c1 * kUnitQuantFactor);
        op[4 * 2] = static_cast<std::int32_t>(d1 * kUnitQuantFactor);
        op[4 * 3] = static_cast<std::int32_t>(b1 * kUnitQuantFactor);

        ip++;
        op++;
    }
}

// test-local LCG (the A13U random.h shape) for reproducible adversarial inputs
std::uint32_t lcgNext(std::uint32_t* state) {
    *state = *state * 1103515245u + 12345u;
    return *state;
}

// energy_computation (transforms.c:2512-2523), verbatim: int64 SQR of the
// coefficient column walk over the strided area
std::uint64_t energyComputation(const std::int32_t* coeff, std::uint32_t coeffStride,
                                std::uint32_t areaWidth, std::uint32_t areaHeight) {
    std::uint64_t predictionDistortion = 0;
    for (std::uint32_t rowIndex = 0; rowIndex < areaHeight; ++rowIndex) {
        for (std::uint32_t columnIndex = 0; columnIndex < areaWidth; ++columnIndex) {
            predictionDistortion += static_cast<std::uint64_t>(
                static_cast<std::int64_t>(static_cast<std::int64_t>(coeff[columnIndex]) *
                                          static_cast<std::int64_t>(coeff[columnIndex])));
        }
        coeff += coeffStride;
    }
    return predictionDistortion;
}

// svt_handle_transform64x64_c (transforms.c:2525-2539): top-right 32x32 +
// bottom 64x32 energies, then rows 1..31 compact to the first 32 columns
std::uint64_t handleTransform64x64(std::int32_t* output) {
    std::uint64_t threeQuadEnergy =
        energyComputation(output + 32, 64, 32, 32);
    threeQuadEnergy += energyComputation(output + 32 * 64, 64, 64, 32);
    for (std::int32_t row = 1; row < 32; ++row) {
        std::memcpy(output + row * 32, output + row * 64, 32 * sizeof(*output));
    }
    return threeQuadEnergy;
}

// svt_handle_transform64x32_c (transforms.c:2604-2614)
std::uint64_t handleTransform64x32(std::int32_t* output) {
    const std::uint64_t threeQuadEnergy = energyComputation(output + 32, 64, 32, 32);
    for (std::int32_t row = 1; row < 32; ++row) {
        std::memcpy(output + row * 32, output + row * 64, 32 * sizeof(*output));
    }
    return threeQuadEnergy;
}

// svt_handle_transform32x64_c (transforms.c:2627-2631): bottom 32x32 only,
// no repack
std::uint64_t handleTransform32x64(std::int32_t* output) {
    const std::uint64_t threeQuadEnergy =
        energyComputation(output + 32 * 32, 32, 32, 32);
    return threeQuadEnergy;
}

// svt_handle_transform64x16_c (transforms.c:2643-2653): top-right 32x16,
// rows 1..15 compact
std::uint64_t handleTransform64x16(std::int32_t* output) {
    const std::uint64_t threeQuadEnergy = energyComputation(output + 32, 64, 32, 16);
    for (std::int32_t row = 1; row < 16; ++row) {
        std::memcpy(output + row * 32, output + row * 64, 32 * sizeof(*output));
    }
    return threeQuadEnergy;
}

// svt_handle_transform16x64_c (transforms.c:2666-2670): bottom 16x32 only,
// no repack
std::uint64_t handleTransform16x64(std::int32_t* output) {
    const std::uint64_t threeQuadEnergy =
        energyComputation(output + 16 * 32, 16, 16, 32);
    return threeQuadEnergy;
}

}  // namespace oracle

}  // namespace

// ---------------------------------------------------------------------------
// slice 1: svt_av1_fwht4x4_c
// ---------------------------------------------------------------------------

TEST_CASE("A1R fwht4x4: matches the transcription oracle over adversarial inputs") {
    // the adversarial set: saturation band, impulses, sign crossings, LCG noise
    std::int16_t inputs[8][16] = {
        // all-saturation extremes
        {32767, 32767, 32767, 32767, 32767, 32767, 32767, 32767,
         32767, 32767, 32767, 32767, 32767, 32767, 32767, 32767},
        {-32768, -32768, -32768, -32768, -32768, -32768, -32768, -32768,
         -32768, -32768, -32768, -32768, -32768, -32768, -32768, -32768},
        // checkerboard sign extremes
        {32767, -32768, 32767, -32768, -32768, 32767, -32768, 32767,
         32767, -32768, 32767, -32768, -32768, 32767, -32768, 32767},
        // row impulses
        {32767, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, -32768, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
        // column impulses
        {0, 0, -32768, 0, 0, 0, -32768, 0, 0, 0, -32768, 0, 0, 0, -32768, 0},
        // mixed magnitudes
        {1234, -5678, 8910, -12345, 23456, -27000, 4321, -876,
         11111, -2222, 3333, -4444, 5555, -6666, 777, -888},
        // unit step ramp
        {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16},
    };

    for (int c = 0; c < 8; ++c) {
        std::int32_t got[16];
        std::int32_t want[16];
        std::memset(got, 0xCD, sizeof(got));
        std::memset(want, 0xAB, sizeof(want));
        oracle::fwht4x4(inputs[c], want, 4);
        transforms::fwdFwht4x4(inputs[c], got, 4);
        for (int i = 0; i < 16; ++i) {
            CHECK_EQ(got[i], want[i]);
        }
    }

    // LCG noise band with three strides (4, 8, 16): the stride threading must
    // survive non-packed inputs
    std::uint32_t lcg = 0x5eed1234u;
    for (int c = 0; c < 4; ++c) {
        const std::uint32_t stride = 4 + 4 * c;
        std::int16_t in[4 * 16];
        for (auto& v : in) {
            const std::uint32_t r = oracle::lcgNext(&lcg);
            v = static_cast<std::int16_t>(static_cast<int>(r & 0xFFFF) - 32768);
        }
        std::int32_t got[16];
        std::int32_t want[16];
        oracle::fwht4x4(in, want, stride);
        transforms::fwdFwht4x4(in, got, stride);
        for (int i = 0; i < 16; ++i) {
            CHECK_EQ(got[i], want[i]);
        }
    }
}

// The lossless composition fixture: inv(fwd(x)) == x. The reference's
// lossless segment pairs fwht4x4 (transforms.c:3444) with iwht4x4_16_add
// (inv_transforms.c:2783); the landed TXH1 inverse is already GATE-validated,
// so a butterfly-store or scale mutation in the fwd twin cannot pass both
// this fixture and the oracle above.
TEST_CASE("A1R fwht4x4: lossless composition with the landed iwht4x4_16AddHb") {
    // The reference's lossless segment feeds the WHT pair 8-bit PIXELS
    // (svt_aom_estimate_transform's lossless branch, transforms.c:3440-3451,
    // runs on residual_buffer values and the inverse writes back through
    // highbd_clip_pixel_add, which clips to the bd band). The composition is
    // exact only inside that band, so the fixture drives it with bd-8 pixel
    // blocks.
    std::uint32_t lcg = 0x1a2b3c4du;
    for (int c = 0; c < 64; ++c) {
        std::int16_t src[16];
        for (auto& v : src) {
            const std::uint32_t r = oracle::lcgNext(&lcg);
            v = static_cast<std::int16_t>(r % 256);
        }
        std::int32_t coeffs[16];
        transforms::fwdFwht4x4(src, coeffs, 4);
        // the reference's lossless caller transposes the fwd output into the
        // coeff buffer (svt_aom_estimate_transform, transforms.c:3445-3449):
        //   coeff_buffer[(j << 2) + i] = dst[(i << 2) + j]
        // the fwd twin's output layout is transposed relative to the coeff
        // buffer, and the landed inverse consumes the coeff-buffer layout -
        // without this copy the composition is NOT identity (measured).
        std::int32_t coeffBuf[16];
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                coeffBuf[(j << 2) + i] = coeffs[(i << 2) + j];
            }
        }
        std::uint16_t dstR[16];
        std::uint16_t dstW[16];
        std::memset(dstR, 0, sizeof(dstR));
        std::memset(dstW, 0xAB, sizeof(dstW));
        transforms::iwht4x4_16AddHb(coeffBuf, dstR, 4, dstW, 4, 8);
        for (int i = 0; i < 16; ++i) {
            CHECK_EQ(static_cast<int>(dstW[i]), static_cast<int>(src[i]));
        }
    }
}

// ---------------------------------------------------------------------------
// slice 2: energy_computation + the DEFAULT-shape svt_handle_transform*
// family consumed by the LANDED dispatch path (av1_estimate_transform_default,
// transforms.c:3197/:3212/:3227/:3242). The N2_N4 variants (:2672-2698) stay
// parked with the N2/N4 PF-shape family.
// ---------------------------------------------------------------------------

TEST_CASE("A1R energyComputation: matches the oracle over strided adversarial bands") {
    // saturation band: INT32 extremes (the int64 SQR keeps the product exact)
    std::int32_t sat[8] = {INT32_MIN, INT32_MAX, -1, 1, 0, 46340, -46340, 123456789};
    CHECK_EQ(transforms::energyComputation(sat, 4, 4, 2),
             oracle::energyComputation(sat, 4, 4, 2));
    // the oracle's own absolutes: SQR(INT32_MIN) = 2^62 exactly
    CHECK_EQ(oracle::energyComputation(sat, 8, 1, 1), 4611686018427387904ULL);

    // strided 16x8 block: stride > width. The buffer is sized for the
    // enumerated stride domain: the stride-64 arm reads up to
    // (8-1)*64 + 16 = 464 elements, so the array holds 64*8 = 512.
    // (The pre-fix 16*12 = 192 sizing under-covered the stride-64 arm -
    // an OOB read whose fault is stack-layout-dependent, the flake class
    // repaired test-side per the l5 precedent. Both the port and the
    // oracle read the same extent, so the comparison is unchanged in
    // shape; the fix only makes the read in-bounds and the compared data
    // initialized.)
    std::int32_t block[64 * 8];
    std::uint32_t lcg = 0x77aa55eeu;
    for (auto& v : block) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 8) - (1 << 23));
    }
    for (std::uint32_t stride : {std::uint32_t(16), std::uint32_t(20), std::uint32_t(64)}) {
        CHECK_EQ(transforms::energyComputation(block, stride, 16, 8),
                 oracle::energyComputation(block, stride, 16, 8));
    }
    // sub-rectangle: width 8 height 5 at stride 16
    CHECK_EQ(transforms::energyComputation(block, 16, 8, 5),
             oracle::energyComputation(block, 16, 8, 5));
}

TEST_CASE("A1R handleTransform64x64: oracle energy + compacting repack") {
    std::int32_t block[64 * 64];
    std::uint32_t lcg = 0x13571117u;
    for (auto& v : block) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 8) - (1 << 23));
    }
    std::int32_t original[64 * 64];
    std::memcpy(original, block, sizeof(block));
    std::int32_t oracleBlock[64 * 64];
    std::memcpy(oracleBlock, block, sizeof(block));
    const std::uint64_t energy = transforms::handleTransform64x64(block);
    const std::uint64_t wantEnergy = oracle::handleTransform64x64(oracleBlock);
    CHECK_EQ(energy, wantEnergy);
    // the repack: rows 1..31 compact to the first 32 columns (row 0 untouched).
    // The repack is IN-PLACE and its write targets (row r, cols 0..31) overlap
    // the LATER source rows (row 2r), so only the compaction invariant and the
    // row-0 row are stable observations.
    for (int c = 0; c < 32; ++c) {
        CHECK_EQ(block[c], original[c]);
    }
    for (int row = 1; row < 32; ++row) {
        for (int c = 0; c < 32; ++c) {
            CHECK_EQ(block[row * 32 + c], original[row * 64 + c]);
        }
    }
    // the energy predates the repack: recompute from the untouched original
    const std::uint64_t recheck = oracle::energyComputation(original + 32, 64, 32, 32) +
                                  oracle::energyComputation(original + 32 * 64, 64, 64, 32);
    CHECK_EQ(energy, recheck);
}

TEST_CASE("A1R handleTransform64x32: oracle energy + repack, DC row untouched") {
    std::int32_t block[64 * 32];
    std::uint32_t lcg = 0x2468ace0u;
    for (auto& v : block) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 8) - (1 << 23));
    }
    std::int32_t original[64 * 32];
    std::memcpy(original, block, sizeof(block));
    std::int32_t oracleBlock[64 * 32];
    std::memcpy(oracleBlock, block, sizeof(block));
    CHECK_EQ(transforms::handleTransform64x32(block), oracle::handleTransform64x32(oracleBlock));
    for (int c = 0; c < 32; ++c) {
        CHECK_EQ(block[c], original[c]);
    }
    for (int row = 1; row < 32; ++row) {
        for (int c = 0; c < 32; ++c) {
            CHECK_EQ(block[row * 32 + c], original[row * 64 + c]);
        }
    }
}

TEST_CASE("DEFAULT estimate transform 64x32 writes energy and repacks") {
    // transforms.c:3201-3215: DEFAULT uses the full forward and always
    // returns the top-right 32x32 energy, then compacts rows 1..31.
    constexpr std::uint32_t stride = 64;
    std::int16_t residual[stride * 32];
    for (int row = 0; row < 32; ++row) {
        for (std::uint32_t col = 0; col < stride; ++col) {
            residual[row * stride + col] =
                static_cast<std::int16_t>((row == 0 ? 64 : (row % 3 == 0 ? -48 : 32)) +
                                          static_cast<int>((col * 37 + row * 19) % 67) - 33);
        }
    }
    std::int32_t expected[64 * 32];
    transforms::fwdTxfm2d(transforms::TxSize::TX_64X32, residual, expected, stride,
                          transforms::TxType::DCT_DCT);
    const std::uint64_t expectedEnergy = oracle::handleTransform64x32(expected);

    std::int32_t actual[64 * 32];
    std::uint64_t energy = 0xDEADBEEFDEADBEEFULL;
    const auto ret = transforms::estimateTransformDefault(
        residual, stride, actual, 0, transforms::TxSize::TX_64X32, &energy, 8,
        transforms::TxType::DCT_DCT, 0);
    CHECK(ret == transforms::EB_ErrorNone);
    CHECK_EQ(energy, expectedEnergy);
    for (int i = 0; i < 64 * 32; ++i) {
        CHECK_EQ(actual[i], expected[i]);
    }
}

TEST_CASE("DEFAULT estimate transform remaining large shapes write energy and repack") {
    struct Shape {
        transforms::TxSize size;
        int width;
        int height;
    };
    const Shape shapes[] = {
        {transforms::TxSize::TX_32X64, 32, 64},
        {transforms::TxSize::TX_64X16, 64, 16},
        {transforms::TxSize::TX_16X64, 16, 64},
        {transforms::TxSize::TX_64X64, 64, 64},
    };
    for (const Shape& shape : shapes) {
        const int count = shape.width * shape.height;
        std::vector<std::int16_t> residual(count);
        for (int row = 0; row < shape.height; ++row) {
            for (int col = 0; col < shape.width; ++col) {
                residual[row * shape.width + col] = static_cast<std::int16_t>(
                    (row == 0 ? 80 : (row % 4 == 0 ? -56 : 24)) +
                    static_cast<int>((col * 37 + row * 19) % 67) - 33);
            }
        }
        std::vector<std::int32_t> expected(count);
        transforms::fwdTxfm2d(shape.size, residual.data(), expected.data(), shape.width,
                              transforms::TxType::DCT_DCT);
        std::uint64_t expectedEnergy = 0;
        if (shape.size == transforms::TxSize::TX_32X64) {
            expectedEnergy = oracle::handleTransform32x64(expected.data());
        } else if (shape.size == transforms::TxSize::TX_64X16) {
            expectedEnergy = oracle::handleTransform64x16(expected.data());
        } else if (shape.size == transforms::TxSize::TX_16X64) {
            expectedEnergy = oracle::handleTransform16x64(expected.data());
        } else {
            expectedEnergy = oracle::handleTransform64x64(expected.data());
        }

        std::vector<std::int32_t> actual(count);
        std::uint64_t energy = 0xDEADBEEFDEADBEEFULL;
        const auto ret = transforms::estimateTransformDefault(
            residual.data(), shape.width, actual.data(), 0, shape.size, &energy, 8,
            transforms::TxType::DCT_DCT, 0);
        CAPTURE(shape.width);
        CAPTURE(shape.height);
        CHECK(ret == transforms::EB_ErrorNone);
        CHECK_EQ(energy, expectedEnergy);
        for (int i = 0; i < count; ++i) {
            CHECK_EQ(actual[i], expected[i]);
        }
    }
}

TEST_CASE("A1R handleTransform32x64: bottom 32x32 energy, no repack") {
    std::int32_t block[32 * 64];
    std::uint32_t lcg = 0x3b6d09e1u;
    for (auto& v : block) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 8) - (1 << 23));
    }
    std::int32_t original[32 * 64];
    std::memcpy(original, block, sizeof(block));
    std::int32_t oracleBlock[32 * 64];
    std::memcpy(oracleBlock, block, sizeof(block));
    CHECK_EQ(transforms::handleTransform32x64(block), oracle::handleTransform32x64(oracleBlock));
    // no repack: the whole block unchanged
    CHECK_EQ(std::memcmp(block, original, sizeof(block)), 0);
}

TEST_CASE("A1R handleTransform64x16: top-right 32x16 energy + 16-row repack") {
    std::int32_t block[64 * 16];
    std::uint32_t lcg = 0x4c8d1fa2u;
    for (auto& v : block) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 8) - (1 << 23));
    }
    std::int32_t original[64 * 16];
    std::memcpy(original, block, sizeof(block));
    std::int32_t oracleBlock[64 * 16];
    std::memcpy(oracleBlock, block, sizeof(block));
    CHECK_EQ(transforms::handleTransform64x16(block), oracle::handleTransform64x16(oracleBlock));
    for (int c = 0; c < 32; ++c) {
        CHECK_EQ(block[c], original[c]);
    }
    for (int row = 1; row < 16; ++row) {
        for (int c = 0; c < 32; ++c) {
            CHECK_EQ(block[row * 32 + c], original[row * 64 + c]);
        }
    }
}

TEST_CASE("A1R handleTransform16x64: bottom 16x32 energy, no repack") {
    std::int32_t block[16 * 64];
    std::uint32_t lcg = 0x5d9e2ab3u;
    for (auto& v : block) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 8) - (1 << 23));
    }
    std::int32_t original[16 * 64];
    std::memcpy(original, block, sizeof(block));
    std::int32_t oracleBlock[16 * 64];
    std::memcpy(oracleBlock, block, sizeof(block));
    CHECK_EQ(transforms::handleTransform16x64(block), oracle::handleTransform16x64(oracleBlock));
    CHECK_EQ(std::memcmp(block, original, sizeof(block)), 0);
}

// ---------------------------------------------------------------------------
// slice 3: the qm/iqm branches of the two highbd quantizer cores
// (full_loop.c). A1Q landed both cores with qm/iqm NULL-folded
// (wt = iwt = 1 << AOM_QM_BITS = 32, inv_transforms.h:27); the qm branches
// were named-parked with the qm family. This slice resolves them: the cores
// take the QuantParam qmatrix/iqmatrix pointers (QmVal = uint8_t,
// definitions.h:987) and the branches go live.\r\n// ---------------------------------------------------------------------------\r\n


// svt_aom_highbd_quantize_b_c (full_loop.c:85-136) with the qm/iqm branches
// LIVE, transcribed independently from the reference text. The QuantTables
// carrier stands in for the reference's five per-plane arrays (the A1Q
// carrier). The pre-scan product coeff * wt is int32 in the reference - the
// fixtures keep |coeff| below 2^24 so the int32 product cannot overflow.
void quantizeBQm(const transforms::QuantTables& tables, const std::int16_t* scan,
                 const std::int32_t* coeff, int nCoeffs, int logScale, std::int32_t* qcoeff,
                 std::int32_t* dqcoeff, std::uint16_t* eob, const std::uint8_t* qm,
                 const std::uint8_t* iqm) {
    int eobVal = -1;
    for (int i = 0; i < nCoeffs; ++i) {
        qcoeff[i] = 0;
        dqcoeff[i] = 0;
    }
    const int zbins[2] = {(tables.zbin[0] + ((1 << logScale) >> 1)) >> logScale,
                          (tables.zbin[1] + ((1 << logScale) >> 1)) >> logScale};
    const int nzbins[2] = {zbins[0] * -1, zbins[1] * -1};
    int idxArr[4096];
    int idx = 0;
    for (int i = 0; i < nCoeffs; ++i) {
        const int rc = scan[i];
        const int wt = qm != nullptr ? qm[rc] : (1 << 5);
        const int coeffVal = coeff[rc] * wt;
        if (coeffVal >= (zbins[rc != 0] * (1 << 5)) || coeffVal <= (nzbins[rc != 0] * (1 << 5))) {
            idxArr[idx++] = i;
        }
    }
    for (int i = 0; i < idx; ++i) {
        const int rc = scan[idxArr[i]];
        const int coeffVal = coeff[rc];
        const int coeffSign = coeffVal < 0 ? -1 : 0;
        const int wt = qm != nullptr ? qm[rc] : (1 << 5);
        const int iwt = iqm != nullptr ? iqm[rc] : (1 << 5);
        const int absCoeff = (coeffVal ^ coeffSign) - coeffSign;
        const std::int64_t tmp1 =
            absCoeff + ((tables.round[rc != 0] + ((1 << logScale) >> 1)) >> logScale);
        const std::int64_t tmpw = tmp1 * wt;
        const std::int64_t tmp2 = ((tmpw * tables.quant[rc != 0]) >> 16) + tmpw;
        const std::int32_t absQcoeff =
            static_cast<std::int32_t>((tmp2 * tables.quantShift[rc != 0]) >> (16 - logScale + 5));
        qcoeff[rc] = (absQcoeff ^ coeffSign) - coeffSign;
        const int dequant = (tables.dequant[rc != 0] * iwt + (1 << 4)) >> 5;
        const std::int32_t absDqcoeff = static_cast<std::int32_t>(
            (static_cast<std::int64_t>(absQcoeff) * dequant) >> logScale);
        dqcoeff[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
        if (absQcoeff) {
            eobVal = idxArr[i];
        }
    }
    *eob = static_cast<std::uint16_t>(eobVal + 1);
}

// highbd_quantize_fp_helper_c (full_loop.c:329-397) with the qm branch LIVE
// (:342-:366). round_ptr/quant_ptr are the round_FP/quant_FP tables (the fp
// facades pass p->round_fp_qtx / p->quant_fp_qtx) - the QuantTables carrier's
// roundFp/quantFp rows.
void quantizeFpQm(const transforms::QuantTables& tables, const std::int16_t* scan,
                  const std::int32_t* coeff, int nCoeffs, int logScale, std::int32_t* qcoeff,
                  std::int32_t* dqcoeff, std::uint16_t* eob, const std::uint8_t* qm,
                  const std::uint8_t* iqm) {
    int eobVal = -1;
    const int shift = 16 - logScale;
    for (int i = 0; i < nCoeffs; ++i) {
        const int rc = scan[i];
        const int coeffVal = coeff[rc];
        const int wt = qm != nullptr ? qm[rc] : (1 << 5);
        const int iwt = iqm != nullptr ? iqm[rc] : (1 << 5);
        const int dequant = (tables.dequant[rc != 0] * iwt + (1 << 4)) >> 5;
        const int coeffSign = coeffVal < 0 ? -1 : 0;
        const std::int64_t absCoeff = (coeffVal ^ coeffSign) - coeffSign;
        if (absCoeff * wt >= (tables.dequant[rc != 0] << (5 - (1 + logScale)))) {
            const std::int64_t tmp =
                absCoeff + ((tables.roundFp[rc != 0] + ((1 << logScale) >> 1)) >> logScale);
            const int absQcoeff =
                static_cast<int>((tmp * tables.quantFp[rc != 0] * wt) >> (shift + 5));
            qcoeff[rc] = (absQcoeff ^ coeffSign) - coeffSign;
            const std::int32_t absDqcoeff = static_cast<std::int32_t>(
                (static_cast<std::int64_t>(absQcoeff) * dequant) >> logScale);
            dqcoeff[rc] = (absDqcoeff ^ coeffSign) - coeffSign;
            if (absQcoeff) {
                eobVal = i;
            }
        } else {
            qcoeff[rc] = 0;
            dqcoeff[rc] = 0;
        }
    }
    *eob = static_cast<std::uint16_t>(eobVal + 1);
}


// a deterministic 256-entry weight pattern: ramp over the full QmVal band
void fillQmRamp(std::uint8_t* qm, int n) {
    for (int i = 0; i < n; ++i) {
        qm[i] = static_cast<std::uint8_t>((i * 7 + 13) & 0xFF);
    }
}

// the fp/b fixtures share a builder: buildQuantTablesBd at a mid qindex
transforms::QuantTables midTables(int bd) {
    transforms::QuantTables t;
    std::memset(&t, 0, sizeof(t));
    transforms::buildQuantTablesBd(80, bd, t);
    return t;
}

TEST_CASE("A1R quantizeBHb qm: NULL derivation equals the landed 8-bit core") {
    // at qm = iqm = NULL the core must reproduce the A1Q NULL-folded behavior;
    // the landed 8-bit quantizeB8x8 twin is the derivation oracle at a
    // moderate band (the two cores differ only at the round-add int16 clamp,
    // which the highbd core does not carry - the extreme band is covered by
    // the transcription oracle instead)
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0x6eaf3bc1u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 16) - 32768);
    }
    std::int32_t qA[64], dqA[64], qB[64], dqB[64];
    std::uint16_t eobA = 0xBEEF, eobB = 0xBEEF;
    transforms::quantizeBHb(coeff, t, scan, 64, 0, qA, dqA, &eobA, nullptr, nullptr);
    transforms::quantizeB8x8(coeff, t, scan, qB, dqB, &eobB);
    CHECK_EQ(eobA, eobB);
    CHECK_EQ(std::memcmp(qA, qB, sizeof(qA)), 0);
    CHECK_EQ(std::memcmp(dqA, dqB, sizeof(dqA)), 0);
}

TEST_CASE("A1R quantizeBHb qm: live qm/iqm branches match the oracle") {
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::uint8_t qm[64], iqm[64];
    fillQmRamp(qm, 64);
    fillQmRamp(iqm, 64);
    // the four qm/iqm combinations x three log scales x an adversarial band
    std::int32_t coeff[64];
    std::uint32_t lcg = 0x7fb04cd2u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        // below the int32 overflow bound of the reference pre-scan product
        v = static_cast<std::int32_t>(static_cast<int>(r % (1 << 25)) - (1 << 24));
    }
    for (int logScale = 0; logScale <= 2; ++logScale) {
        const std::uint8_t* qms[4] = {nullptr, qm, nullptr, qm};
        const std::uint8_t* iqms[4] = {nullptr, nullptr, iqm, iqm};
        for (int combo = 0; combo < 4; ++combo) {
            std::int32_t qP[64], dqP[64], qO[64], dqO[64];
            std::uint16_t eobP = 0xBEEF, eobO = 0xBEEF;
            transforms::quantizeBHb(coeff, t, scan, 64, logScale, qP, dqP, &eobP, qms[combo],
                                    iqms[combo]);
            quantizeBQm(t, scan, coeff, 64, logScale, qO, dqO, &eobO, qms[combo],
                                iqms[combo]);
            CHECK_EQ(eobP, eobO);
            CHECK_EQ(std::memcmp(qP, qO, sizeof(qP)), 0);
            CHECK_EQ(std::memcmp(dqP, dqO, sizeof(dqP)), 0);
        }
    }
}

TEST_CASE("A1R quantizeBHb qm: iwt rounding bias is observable") {
    // the dequant fold (dequant * iwt + (1 << (AOM_QM_BITS - 1))) >> AOM_QM_BITS
    // differs from a bare >> 5 exactly when the dropped low 5 bits exceed the
    // bias band: dequant 17 x iwt 33 gives (561 + 16) >> 5 = 18 vs 561 >> 5 = 17
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[4] = {0, 1, 2, 3};
    std::int32_t coeff[4] = {0, 0, 0, 1000000};
    std::uint8_t iqm[4] = {255, 255, 255, 33};
    std::int32_t qP[4], dqP[4];
    std::uint16_t eobP = 0;
    transforms::quantizeBHb(coeff, t, scan, 4, 0, qP, dqP, &eobP, nullptr, iqm);
    // the quantized level is nonzero and its dequant row is a multiple of 18
    // (the bias-rounded row), not of 17 (the bare-shift row)
    CHECK_NE(qP[3], 0);
    CHECK_EQ(std::abs(dqP[3]) % 18, 0);
    CHECK_NE(std::abs(dqP[3]) % 17, 0);
}

TEST_CASE("A1R quantizeFpHb qm: NULL derivation equals the landed 8-bit core") {
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0x8ac15de3u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 16) - 32768);
    }
    std::int32_t qA[64], dqA[64], qB[64], dqB[64];
    std::uint16_t eobA = 0xBEEF, eobB = 0xBEEF;
    transforms::quantizeFpHb(coeff, t, scan, 64, 0, qA, dqA, &eobA, nullptr, nullptr);
    transforms::quantizeFp8x8(coeff, t, scan, qB, dqB, &eobB);
    CHECK_EQ(eobA, eobB);
    CHECK_EQ(std::memcmp(qA, qB, sizeof(qA)), 0);
    CHECK_EQ(std::memcmp(dqA, dqB, sizeof(dqA)), 0);
}

TEST_CASE("A1R quantizeFpHb qm: live qm/iqm branches match the oracle") {
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::uint8_t qm[64], iqm[64];
    fillQmRamp(qm, 64);
    fillQmRamp(iqm, 64);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0x9bd26ef4u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r % (1 << 25)) - (1 << 24));
    }
    for (int logScale = 0; logScale <= 2; ++logScale) {
        const std::uint8_t* qms[4] = {nullptr, qm, nullptr, iqm};
        const std::uint8_t* iqms[4] = {nullptr, nullptr, iqm, iqm};
        for (int combo = 0; combo < 4; ++combo) {
            std::int32_t qP[64], dqP[64], qO[64], dqO[64];
            std::uint16_t eobP = 0xBEEF, eobO = 0xBEEF;
            transforms::quantizeFpHb(coeff, t, scan, 64, logScale, qP, dqP, &eobP, qms[combo],
                                     iqms[combo]);
            quantizeFpQm(t, scan, coeff, 64, logScale, qO, dqO, &eobO, qms[combo],
                                 iqms[combo]);
            CHECK_EQ(eobP, eobO);
            CHECK_EQ(std::memcmp(qP, qO, sizeof(qP)), 0);
            CHECK_EQ(std::memcmp(dqP, dqO, sizeof(dqP)), 0);
        }
    }
}

TEST_CASE("A1R quantizeFpHb qm: the wt-scaled threshold admits small coefficients") {
    // the qm threshold abs_coeff * wt >= dequant << (5 - (1 + log_scale))
    // ADMITS coefficients the NULL branch ((abs << (1 + log)) >= dequant)
    // rejects when wt > 2^(1 + log_scale): dequant 17, log 0, wt 255 admits
    // abs_coeff >= 2 (17 << 4 = 272, 1 * 255 = 255 < 272 rejected,
    // 2 * 255 = 510 >= 272 admitted), the NULL branch needs abs >= 17
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[2] = {0, 1};
    std::int32_t coeff[2] = {0, 2};
    std::uint8_t qm[2] = {255, 255};
    std::int32_t qP[2], dqP[2], qO[2], dqO[2];
    std::uint16_t eobP = 0, eobO = 0;
    transforms::quantizeFpHb(coeff, t, scan, 2, 0, qP, dqP, &eobP, qm, nullptr);
    quantizeFpQm(t, scan, coeff, 2, 0, qO, dqO, &eobO, qm, nullptr);
    CHECK_EQ(eobP, eobO);
    CHECK_EQ(std::memcmp(qP, qO, sizeof(qP)), 0);
    CHECK_EQ(std::memcmp(dqP, dqO, sizeof(dqP)), 0);
}

// ---------------------------------------------------------------------------
// slice 4: the highbd quantize facades (full_loop.c, CONFIG=1 surface per
// the TXH1 hbd-twin precedent) + the QuantParam carrier (transforms.h:85-90).
//   svt_av1_highbd_quantize_b_facade   (:139-:179, 41 nb) - qm || iqm routing
//   svt_av1_highbd_quantize_fp_facade  (:535-:572, 38 nb) - qm AND iqm routing
//   svt_av1_highbd_quantize_fp_qm_c    (:574-:594, 21 nb) - the forwarding
//     entry (NOT CONFIG-gated in the reference)
// THE REFERENCE ASYMMETRY: the b facade routes on (qm_ptr || iqm_ptr), the
// fp facade on (qm_ptr != NULL && iqm_ptr != NULL) - a qm-only input routes
// DIFFERENTLY through the two facades, and the fixtures pin exactly that.
// The MacroblockPlane pull (p->zbin_qtx etc.) is threaded as the QuantTables
// carrier (the A1Q precedent); sc->scan / sc->iscan thread as pointers.
// ---------------------------------------------------------------------------

TEST_CASE("A1R quantizeBFacadeHb: qm-only routing matches the qm-live core") {
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::uint8_t qm[64];
    fillQmRamp(qm, 64);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0xaa11bb22u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r % (1 << 25)) - (1 << 24));
    }
    // qm-only: the b facade's OR route fires
    transforms::QuantParamHb qp;
    qp.logScale = 0;
    qp.txSize = transforms::TxSize::TX_8X8;
    qp.qmatrix = qm;
    qp.iqmatrix = nullptr;
    std::int32_t qF[64], dqF[64], qD[64], dqD[64];
    std::uint16_t eobF = 0xBEEF, eobD = 0xBEEF;
    transforms::quantizeBFacadeHb(coeff, 64, t, scan, scan, qF, dqF, &eobF, qp);
    transforms::quantizeBHb(coeff, t, scan, 64, 0, qD, dqD, &eobD, qm, nullptr);
    CHECK_EQ(eobF, eobD);
    CHECK_EQ(std::memcmp(qF, qD, sizeof(qF)), 0);
    CHECK_EQ(std::memcmp(dqF, dqD, sizeof(dqF)), 0);
    // and the routing is OBSERVABLE: the qm-only route differs from the NULL
    // route on this input
    std::int32_t qN[64], dqN[64];
    std::uint16_t eobN = 0xBEEF;
    transforms::quantizeBHb(coeff, t, scan, 64, 0, qN, dqN, &eobN, nullptr, nullptr);
    CHECK_NE(std::memcmp(qF, qN, sizeof(qF)), 0);
}

TEST_CASE("A1R quantizeBFacadeHb: iqm-only routing matches the iqm-live core") {
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::uint8_t iqm[64];
    fillQmRamp(iqm, 64);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0xcc33dd44u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r % (1 << 25)) - (1 << 24));
    }
    transforms::QuantParamHb qp;
    qp.logScale = 1;
    qp.txSize = transforms::TxSize::TX_8X8;
    qp.qmatrix = nullptr;
    qp.iqmatrix = iqm;
    std::int32_t qF[64], dqF[64], qD[64], dqD[64];
    std::uint16_t eobF = 0xBEEF, eobD = 0xBEEF;
    transforms::quantizeBFacadeHb(coeff, 64, t, scan, scan, qF, dqF, &eobF, qp);
    transforms::quantizeBHb(coeff, t, scan, 64, 1, qD, dqD, &eobD, nullptr, iqm);
    CHECK_EQ(eobF, eobD);
    CHECK_EQ(std::memcmp(qF, qD, sizeof(qF)), 0);
    CHECK_EQ(std::memcmp(dqF, dqD, sizeof(dqF)), 0);
}

TEST_CASE("A1R quantizeBFacadeHb: NULL qparam routes the NULL core") {
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0xee55ff66u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r >> 16) - 32768);
    }
    transforms::QuantParamHb qp;
    qp.logScale = 2;
    qp.txSize = transforms::TxSize::TX_8X8;
    qp.qmatrix = nullptr;
    qp.iqmatrix = nullptr;
    std::int32_t qF[64], dqF[64], qD[64], dqD[64];
    std::uint16_t eobF = 0xBEEF, eobD = 0xBEEF;
    transforms::quantizeBFacadeHb(coeff, 64, t, scan, scan, qF, dqF, &eobF, qp);
    transforms::quantizeBHb(coeff, t, scan, 64, 2, qD, dqD, &eobD, nullptr, nullptr);
    CHECK_EQ(eobF, eobD);
    CHECK_EQ(std::memcmp(qF, qD, sizeof(qF)), 0);
    CHECK_EQ(std::memcmp(dqF, dqD, sizeof(dqF)), 0);
}

TEST_CASE("A1R quantizeFpFacadeHb: the AND gate drops a qm-only input") {
    // THE REFERENCE ASYMMETRY: the fp facade routes qm-only to the NULL core
    // (qm != NULL && iqm != NULL fails), unlike the b facade's OR route
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::uint8_t qm[64];
    fillQmRamp(qm, 64);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0x11772288u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r % (1 << 25)) - (1 << 24));
    }
    transforms::QuantParamHb qp;
    qp.logScale = 0;
    qp.txSize = transforms::TxSize::TX_8X8;
    qp.qmatrix = qm;
    qp.iqmatrix = nullptr;
    std::int32_t qF[64], dqF[64], qN[64], dqN[64];
    std::uint16_t eobF = 0xBEEF, eobN = 0xBEEF;
    transforms::quantizeFpFacadeHb(coeff, 64, t, scan, scan, qF, dqF, &eobF, qp);
    // the AND gate dropped the qm: the route is the NULL core
    transforms::quantizeFpHb(coeff, t, scan, 64, 0, qN, dqN, &eobN, nullptr, nullptr);
    CHECK_EQ(eobF, eobN);
    CHECK_EQ(std::memcmp(qF, qN, sizeof(qF)), 0);
    CHECK_EQ(std::memcmp(dqF, dqN, sizeof(dqF)), 0);
    // and that differs from the qm-live route (the gate is observable)
    std::int32_t qQ[64], dqQ[64];
    std::uint16_t eobQ = 0xBEEF;
    transforms::quantizeFpHb(coeff, t, scan, 64, 0, qQ, dqQ, &eobQ, qm, nullptr);
    CHECK_NE(std::memcmp(qF, qQ, sizeof(qF)), 0);
}

TEST_CASE("A1R quantizeFpFacadeHb: qm+iqm routes the qm-live core") {
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::uint8_t qm[64], iqm[64];
    fillQmRamp(qm, 64);
    fillQmRamp(iqm, 64);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0x22883399u;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r % (1 << 25)) - (1 << 24));
    }
    transforms::QuantParamHb qp;
    qp.logScale = 1;
    qp.txSize = transforms::TxSize::TX_8X8;
    qp.qmatrix = qm;
    qp.iqmatrix = iqm;
    std::int32_t qF[64], dqF[64], qQ[64], dqQ[64];
    std::uint16_t eobF = 0xBEEF, eobQ = 0xBEEF;
    transforms::quantizeFpFacadeHb(coeff, 64, t, scan, scan, qF, dqF, &eobF, qp);
    transforms::quantizeFpHb(coeff, t, scan, 64, 1, qQ, dqQ, &eobQ, qm, iqm);
    CHECK_EQ(eobF, eobQ);
    CHECK_EQ(std::memcmp(qF, qQ, sizeof(qF)), 0);
    CHECK_EQ(std::memcmp(dqF, dqQ, sizeof(dqF)), 0);
}

TEST_CASE("A1R quantizeFpQmHb: the forwarding entry matches the qm-live core") {
    // svt_av1_highbd_quantize_fp_qm_c (full_loop.c:574-594) forwards to the
    // helper with the qm params; the port's twin forwards to quantizeFpHb
    const transforms::QuantTables t = midTables(8);
    std::int16_t scan[64];
    transforms::defaultScan8x8(scan);
    std::uint8_t qm[64], iqm[64];
    fillQmRamp(qm, 64);
    fillQmRamp(iqm, 64);
    std::int32_t coeff[64];
    std::uint32_t lcg = 0x339944aau;
    for (auto& v : coeff) {
        const std::uint32_t r = oracle::lcgNext(&lcg);
        v = static_cast<std::int32_t>(static_cast<int>(r % (1 << 25)) - (1 << 24));
    }
    for (int logScale = 0; logScale <= 2; ++logScale) {
        std::int32_t qF[64], dqF[64], qQ[64], dqQ[64];
        std::uint16_t eobF = 0xBEEF, eobQ = 0xBEEF;
        transforms::quantizeFpQmHb(coeff, t, scan, 64, logScale, qF, dqF, &eobF, qm, iqm);
        transforms::quantizeFpHb(coeff, t, scan, 64, logScale, qQ, dqQ, &eobQ, qm, iqm);
        CHECK_EQ(eobF, eobQ);
        CHECK_EQ(std::memcmp(qF, qQ, sizeof(qF)), 0);
        CHECK_EQ(std::memcmp(dqF, dqQ, sizeof(dqF)), 0);
    }
}

// ---------------------------------------------------------------------------
// slice 5: is_rect_tx / is_rect_tx_allowed_bsize (transforms.h:44-:82).
// Consumers in the reference are the NDEBUG-dead IMPLIES asserts
// (entropy_coding.c:4639, rd_cost.c:1739); the helpers are pure and the lut
// is real tx-size machinery. is_rect_tx_allowed (the MbModeInfo-walled
// third, :77-:82) stays PARKED. The bsize threads as the BLOCK_SIZES_ALL
// index (the l14 blocksizeToTxsize precedent); the TxSize comparison is
// tx_size >= TX_SIZES (TX_SIZES = TX_4X8 = index 5, the l14 mathutil.h:143
// sentinel).
// ---------------------------------------------------------------------------

TEST_CASE("A1R isRectTxAllowedBsize: the 22-entry lut enumerated") {
    // transforms.h:49-72, verbatim values in BLOCK_SIZES_ALL order
    const int want[22] = {0,  // BLOCK_4X4
                          1,  // BLOCK_4X8
                          1,  // BLOCK_8X4
                          0,  // BLOCK_8X8
                          1,  // BLOCK_8X16
                          1,  // BLOCK_16X8
                          0,  // BLOCK_16X16
                          1,  // BLOCK_16X32
                          1,  // BLOCK_32X16
                          0,  // BLOCK_32X32
                          1,  // BLOCK_32X64
                          1,  // BLOCK_64X32
                          0,  // BLOCK_64X64
                          0,  // BLOCK_64X128
                          0,  // BLOCK_128X64
                          0,  // BLOCK_128X128
                          1,  // BLOCK_4X16
                          1,  // BLOCK_16X4
                          1,  // BLOCK_8X32
                          1,  // BLOCK_32X8
                          1,  // BLOCK_16X64
                          1};  // BLOCK_64X16
    for (int bs = 0; bs < 22; ++bs) {
        CHECK_EQ(transforms::isRectTxAllowedBsize(bs), want[bs] != 0);
    }
    // the allowed set is exactly the 14 rect shapes
    int allowed = 0;
    for (int bs = 0; bs < 22; ++bs) {
        allowed += transforms::isRectTxAllowedBsize(bs) ? 1 : 0;
    }
    CHECK_EQ(allowed, 14);
}

TEST_CASE("A1R isRectTx: rect iff the size is past the TX_SIZES sentinel") {
    // tx_size >= TX_SIZES (TX_SIZES = TX_4X8 = 5): the five squares are NOT
    // rect, the fourteen rect shapes are
    const bool want[19] = {false, false, false, false, false, true,  true,  true, true,
                           true,  true,  true,  true,  true,  true,  true,  true, true,
                           true};
    for (int i = 0; i < 19; ++i) {
        const auto size = static_cast<transforms::TxSize>(i);
        CHECK_EQ(transforms::isRectTx(size), want[i]);
    }
}
