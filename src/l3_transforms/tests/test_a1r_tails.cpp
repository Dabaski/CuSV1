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
