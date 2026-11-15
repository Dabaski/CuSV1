#include <doctest.h>
#include <mathutil.h>
#include <utility.h>

// utility.h macros, definition-only batch (U2b). Independent oracles;
// all definition-only in the reference (dead surface).
TEST_CASE("bitdepthMidrangeValue is 2^(p-1)") {
    CHECK(l14_utility::bitdepthMidrangeValue(8) == 128);
    CHECK(l14_utility::bitdepthMidrangeValue(10) == 512);
    CHECK(l14_utility::bitdepthMidrangeValue(12) == 2048);
}

TEST_CASE("ebDiffSqr is the squared difference") {
    CHECK(l14_utility::ebDiffSqr(10, 4) == 36);
    CHECK(l14_utility::ebDiffSqr(4, 10) == 36);
    CHECK(l14_utility::ebDiffSqr(0, 0) == 0);
}

TEST_CASE("signOf is the three-way sign") {
    CHECK(l14_utility::signOf(1, 2) == -1);
    CHECK(l14_utility::signOf(2, 1) == 1);
    CHECK(l14_utility::signOf(5, 5) == 0);
}

TEST_CASE("unsignedDec floors at zero") {
    CHECK(l14_utility::unsignedDec(5) == 4);
    CHECK(l14_utility::unsignedDec(1) == 0);
    CHECK(l14_utility::unsignedDec(0) == 0);
}

TEST_CASE("circularAdd wraps both directions") {
    CHECK(l14_utility::circularAdd(5, 8) == 5);
    CHECK(l14_utility::circularAdd(8, 8) == 0);
    CHECK(l14_utility::circularAdd(10, 8) == 2);
    CHECK(l14_utility::circularAdd(-2, 8) == 6);
    CHECK(l14_utility::circularAdd(0, 8) == 0);
}

TEST_CASE("circularAddUnsigned wraps above only") {
    CHECK(l14_utility::circularAddUnsigned(10, 8) == 2);
    CHECK(l14_utility::circularAddUnsigned(5, 8) == 5);
}

TEST_CASE("ceiling rounds the multiple up") {
    CHECK(l14_utility::ceiling(10, 8) == 16);
    CHECK(l14_utility::ceiling(8, 8) == 8);
    CHECK(l14_utility::ceiling(0, 8) == 0);
}

TEST_CASE("pow2Check accepts exactly the powers of two") {
    CHECK(l14_utility::pow2Check(1));
    CHECK(l14_utility::pow2Check(64));
    CHECK(l14_utility::pow2Check(0x10000));
    CHECK(!l14_utility::pow2Check(6));
    // x=0 is TRUE by the formula (0 == 0 & -0) -- the isPowerOfTwo quirk,
    // pinned in mathutil.h for the definitions.h twin.
    CHECK(l14_utility::pow2Check(0));
    CHECK(!l14_utility::pow2Check(96));
}

TEST_CASE("roundUpMul8 pads to the 8-boundary") {
    CHECK(l14_utility::roundUpMul8(0) == 0);
    CHECK(l14_utility::roundUpMul8(1) == 8);
    CHECK(l14_utility::roundUpMul8(8) == 8);
    CHECK(l14_utility::roundUpMul8(9) == 16);
    CHECK(l14_utility::roundUpMul8(15) == 16);
}

TEST_CASE("roundUpMult pads to an arbitrary power-of-two multiple") {
    CHECK(l14_utility::roundUpMult(0, 16) == 0);
    CHECK(l14_utility::roundUpMult(1, 16) == 16);
    CHECK(l14_utility::roundUpMult(16, 16) == 16);
    CHECK(l14_utility::roundUpMult(17, 16) == 32);
    CHECK(l14_utility::roundUpMult(5, 4) == 8);
}

TEST_CASE("floorPow2/ceilPow2 fold to the adjacent power of two") {
    CHECK(l14_utility::floorPow2(0) == 0);
    CHECK(l14_utility::floorPow2(1) == 1);
    CHECK(l14_utility::floorPow2(5) == 4);
    CHECK(l14_utility::floorPow2(63) == 32);
    CHECK(l14_utility::floorPow2(64) == 64);
    CHECK(l14_utility::ceilPow2(1) == 1);
    CHECK(l14_utility::ceilPow2(2) == 2);
    CHECK(l14_utility::ceilPow2(5) == 8);
    CHECK(l14_utility::ceilPow2(33) == 64);
}

TEST_CASE("log2f8 saturates the 0..6 cascade at 64") {
    CHECK(l14_utility::log2f8(0) == 0);
    CHECK(l14_utility::log2f8(1) == 0);
    CHECK(l14_utility::log2f8(2) == 1);
    CHECK(l14_utility::log2f8(3) == 1);
    CHECK(l14_utility::log2f8(7) == 2);
    CHECK(l14_utility::log2f8(33) == 5);
    CHECK(l14_utility::log2f8(64) == 6);
    CHECK(l14_utility::log2f8(1000) == 6);
}

TEST_CASE("the min/max value constants are the integer extremes") {
    CHECK(l14_utility::kMaxUnsignedValue == 0xFFFFFFFFu);
    CHECK(l14_utility::kMaxSignedValue == 0x7FFFFFFF);
}

TEST_CASE("kConstSqrt2 is the 34-digit literal") {
    CHECK(l14_utility::kConstSqrt2 == doctest::Approx(1.4142135623730950488));
}

TEST_CASE("float2fp/fp2float are the fixed-point inverse pair") {
    // FLOAT2FP(0.5, 16, int32_t) = (int32_t)(0.5 * 65536) = 32768.
    CHECK(l14_utility::float2fp<std::int32_t>(0.5, 16) == 32768);
    CHECK(l14_utility::float2fp<std::int32_t>(1.5, 16) == 98304);
    CHECK(l14_utility::fp2float<std::int32_t>(32768, 16) == doctest::Approx(0.5));
    CHECK(l14_utility::fp2float<std::int32_t>(98304, 16) == doctest::Approx(1.5));
}


// random.h - the LCG family. The fixture values are computed
// independently (state = state * 1103515245 + 12345 mod 2^32, seed 1):
// 1103527590, 2524885223, 662824084, 3295386429, 4182499122, 2516284547.
TEST_CASE("lcgNext reproduces the seed-1 sequence") {
    std::uint32_t s = 1;
    const std::uint32_t expected[6] = {1103527590u, 2524885223u, 662824084u, 3295386429u, 4182499122u, 2516284547u};
    for (int i = 0; i < 6; ++i) {
        CHECK(l14_utility::lcgNext(&s) == expected[i]);
    }
}

TEST_CASE("lcgRand16 divides by 65536 and folds mod 32768") {
    std::uint32_t s = 1;
    const std::uint32_t expected[6] = {16838u, 5758u, 10113u, 17515u, 31051u, 5627u};
    for (int i = 0; i < 6; ++i) {
        CHECK(l14_utility::lcgRand16(&s) == expected[i]);
    }
    s = 123456789u;
    for (int i = 0; i < 1000; ++i) {
        const std::uint32_t v = l14_utility::lcgRand16(&s);
        CHECK(v < 32768u);
    }
}

TEST_CASE("lcgRandint scales through the top 32 bits") {
    std::uint32_t s = 1;
    const std::uint32_t expected[6] = {2u, 5u, 1u, 7u, 9u, 5u};
    for (int i = 0; i < 6; ++i) {
        CHECK(l14_utility::lcgRandint(&s, 10) == expected[i]);
    }
    s = 42u;
    for (int i = 0; i < 500; ++i) {
        CHECK(l14_utility::lcgRandint(&s, 7) < 7u);
    }
    CHECK(l14_utility::lcgRandint(&s, 1) == 0);
}

TEST_CASE("lcgRandrange stays inside [lo, hi)") {
    std::uint32_t s = 777u;
    for (int i = 0; i < 500; ++i) {
        const std::uint32_t v = l14_utility::lcgRandrange(&s, 100, 110);
        CHECK(v >= 100u);
        CHECK(v < 110u);
    }
}

TEST_CASE("lcgPick yields k distinct values and k=n covers all") {
    int out[8];
    std::uint32_t seed = 2024u;
    l14_utility::lcgPick(8, 5, out, &seed);
    for (int i = 0; i < 5; ++i) {
        CHECK(out[i] >= 0);
        CHECK(out[i] < 8);
    }
    for (int i = 0; i < 5; ++i) {
        for (int j = i + 1; j < 5; ++j) {
            CHECK(out[i] != out[j]);
        }
    }
    int full[8];
    l14_utility::lcgPick(8, 8, full, &seed);
    int seen[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 8; ++i) {
        CHECK(full[i] >= 0);
        CHECK(full[i] < 8);
        seen[full[i]]++;
    }
    for (int i = 0; i < 8; ++i) {
        CHECK(seen[i] == 1);
    }
}

// Independent dims transcription for the TxSize enum order (the CU1
// ebSubTxSizeMap oracle derives every row from these, not from the
// ported table).
namespace {
struct TxDims {
    int w, h;
};
TxDims txDims(int tx) {
    static const TxDims d[19] = {{4, 4},   {8, 8},   {16, 16}, {32, 32}, {64, 64},  {4, 8},  {8, 4},
                                 {8, 16},  {16, 8},  {16, 32}, {32, 16}, {32, 64},  {64, 32}, {4, 16},
                                 {16, 4},  {8, 32},  {32, 8},  {16, 64}, {64, 16}};
    return d[tx];
}
int txIndexFor(int w, int h) {
    for (int i = 0; i < 19; ++i) {
        if (txDims(i).w == w && txDims(i).h == h) {
            return i;
        }
    }
    return -1;
}
}  // namespace

// eb_sub_tx_size_map - common_utils.c:73-93. The oracle derives each row
// independently: the longer dimension halves (floor 4), the shorter
// stays; squares halve both.
TEST_CASE("ebSubTxSizeMap matches the longer-dimension-halving oracle") {
    for (int tx = 0; tx < 19; ++tx) {
        const TxDims d = txDims(tx);
        int w2, h2;
        if (d.w > d.h) {
            w2 = d.w / 2 < 4 ? 4 : d.w / 2;
            h2 = d.h;
        } else if (d.w < d.h) {
            w2 = d.w;
            h2 = d.h / 2 < 4 ? 4 : d.h / 2;
        } else {
            w2 = d.w / 2 < 4 ? 4 : d.w / 2;
            h2 = d.h / 2 < 4 ? 4 : d.h / 2;
        }
        const int expected = txIndexFor(w2, h2);
        CHECK(expected >= 0);
        CHECK((int)l14_utility::ebSubTxSizeMap[tx] == expected);
    }
    // Spots from the reference rows, typed from common_utils.c directly.
    CHECK(l14_utility::ebSubTxSizeMap[l14_utility::TX_64X64] == l14_utility::TX_32X32);
    CHECK(l14_utility::ebSubTxSizeMap[l14_utility::TX_4X4] == l14_utility::TX_4X4);
    CHECK(l14_utility::ebSubTxSizeMap[l14_utility::TX_16X64] == l14_utility::TX_16X32);
    CHECK(l14_utility::ebSubTxSizeMap[l14_utility::TX_64X16] == l14_utility::TX_32X16);
}

// av1_get_tx_size - common_utils.h:152-163. Luma (plane 0) reads
// tx_depth_to_tx_size; the spots are typed from common_utils.c:95-115.
TEST_CASE("av1GetTxSize luma reads tx_depth_to_tx_size") {
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_32X32, 0, 0) == l14_utility::TX_32X32);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_16X16, 1, 0) == l14_utility::TX_8X8);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_16X16, 2, 0) == l14_utility::TX_4X4);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_4X16, 1, 0) == l14_utility::TX_4X8);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_64X16, 2, 0) == l14_utility::TX_16X16);
}

// Chroma (plane > 0) folds get_plane_block_size -> blocksize_to_txsize ->
// av1_get_adjusted_tx_size. The >64 or 64xN shapes collapse (the
// adjusted-tx cases common_utils.h:100-113 carry).
TEST_CASE("av1GetTxSize chroma folds plane size through the adjusted tx") {
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_32X32, 0, 1) == l14_utility::TX_16X16);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_4X4, 0, 1) == l14_utility::TX_4X4);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_64X128, 0, 1) == l14_utility::TX_32X32);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_128X128, 0, 1) == l14_utility::TX_32X32);
    // BLOCK_16X64 -> plane 8x32 -> TX_8X32, which is NOT in the adjusted
    // switch (common_utils.h:100-113), so the default returns it as is.
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_16X64, 0, 1) == l14_utility::TX_8X32);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_64X16, 0, 1) == l14_utility::TX_32X8);
    CHECK(l14_utility::av1GetTxSize(l14_utility::BLOCK_4X16, 0, 1) == l14_utility::TX_4X8);
}

TEST_CASE("isPowerOfTwo over the power band and its quirk at 0") {
    for (int k = 0; k <= 30; ++k) {
        CHECK(l14_utility::isPowerOfTwo(1u << k) == true);
    }
    CHECK(l14_utility::isPowerOfTwo(0u) == true);  // quirk: (0 & -1) == 0
    for (unsigned x = 3; x < 64; ++x) {
        if ((x & (x - 1)) != 0) {
            CHECK(l14_utility::isPowerOfTwo(x) == false);
        }
    }
    CHECK(l14_utility::isPowerOfTwo(0x80000001ull - 1) == true);
}

TEST_CASE("rightSignedShift shifts by the sign of n") {
    CHECK(l14_utility::rightSignedShift(5, 2) == 1);
    CHECK(l14_utility::rightSignedShift(5, 0) == 5);
    CHECK(l14_utility::rightSignedShift(5, -2) == 20);
    CHECK(l14_utility::rightSignedShift(-5, 1) == -3);
    CHECK(l14_utility::rightSignedShift(-5, -1) == -10);
    CHECK(l14_utility::rightSignedShift(0, 3) == 0);
}

TEST_CASE("memPutLe16 writes the low byte first") {
    std::uint8_t mem[3] = {0, 0, 0};
    l14_utility::memPutLe16(mem, 0x1234);
    CHECK(mem[0] == 0x34);
    CHECK(mem[1] == 0x12);
    CHECK(mem[2] == 0);
    l14_utility::memPutLe16(mem, -2);
    CHECK(mem[0] == 0xFE);
    CHECK(mem[1] == 0xFF);
}

TEST_CASE("memPutLe24 and memPutLe32 write little-endian") {
    std::uint8_t mem[4] = {0, 0, 0, 0};
    l14_utility::memPutLe24(mem, 0xABCDEF);
    CHECK(mem[0] == 0xEF);
    CHECK(mem[1] == 0xCD);
    CHECK(mem[2] == 0xAB);
    l14_utility::memPutLe32(mem, 0x12345678);
    CHECK(mem[0] == 0x78);
    CHECK(mem[1] == 0x56);
    CHECK(mem[2] == 0x34);
    CHECK(mem[3] == 0x12);
    l14_utility::memPutLe32(mem, -1);
    CHECK(mem[0] == 0xFF);
    CHECK(mem[1] == 0xFF);
    CHECK(mem[2] == 0xFF);
    CHECK(mem[3] == 0xFF);
}

// Independent oracle: a bit-loop popcount. The sweep covers 0..2^16-1 in
// full plus wide samples above.
TEST_CASE("svtNumbits matches a bit-loop oracle") {
    auto oracle = [](unsigned int x) {
        int n = 0;
        while (x) {
            n += (int)(x & 1u);
            x >>= 1;
        }
        return n;
    };
    for (unsigned int x = 0; x < 65536u; ++x) {
        CHECK(l14_utility::svtNumbits(x) == oracle(x));
    }
    const unsigned int samples[] = {0x80000000u, 0xF0F0F0F0u, 0xFFFFFFFFu, 0xAAAAAAAAu, 0x55555555u};
    for (unsigned int x : samples) {
        CHECK(l14_utility::svtNumbits(x) == oracle(x));
    }
}

TEST_CASE("svtLog2fSafe is floor(log2(x|1))") {
    CHECK(l14_utility::svtLog2fSafe(0) == 0);
    CHECK(l14_utility::svtLog2fSafe(1) == 0);
    CHECK(l14_utility::svtLog2fSafe(2) == 1);
    CHECK(l14_utility::svtLog2fSafe(3) == 1);
    CHECK(l14_utility::svtLog2fSafe(4) == 2);
    CHECK(l14_utility::svtLog2fSafe(5) == 2);
    CHECK(l14_utility::svtLog2fSafe(7) == 2);
    CHECK(l14_utility::svtLog2fSafe(8) == 3);
    CHECK(l14_utility::svtLog2fSafe(0x80000000u) == 31);
}

TEST_CASE("divideAndCeil rounds up") {
    CHECK(l14_utility::divideAndCeil(7, 2) == 4);
    CHECK(l14_utility::divideAndCeil(8, 2) == 4);
    CHECK(l14_utility::divideAndCeil(1, 3) == 1);
    CHECK(l14_utility::divideAndCeil(0, 3) == 0);
    CHECK(l14_utility::divideAndCeil(-7, 2) == -3);
}

// FINDING: clip3eq is observationally identical to clip3 for pure inputs;
// the reference carries both because the macros double-evaluate their
// arguments (CLIP3 would compare the side effect twice). The <= shape is
// ported verbatim and pinned at the boundaries.
TEST_CASE("clip3eq clamps at both boundaries") {
    CHECK(l14_utility::clip3eq(0, 10, -1) == 0);
    CHECK(l14_utility::clip3eq(0, 10, 0) == 0);
    CHECK(l14_utility::clip3eq(0, 10, 5) == 5);
    CHECK(l14_utility::clip3eq(0, 10, 10) == 10);
    CHECK(l14_utility::clip3eq(0, 10, 11) == 10);
}

TEST_CASE("twoDIndex folds y*stride + x") {
    CHECK(l14_utility::twoDIndex(3, 2, 8) == 19);
    CHECK(l14_utility::twoDIndex(0, 0, 8) == 0);
    CHECK(l14_utility::twoDIndex(7, 3, 8) == 31);
}

TEST_CASE("max and min order two values") {
    CHECK(l14_utility::max(3, 4) == 4);
    CHECK(l14_utility::max(4, 3) == 4);
    CHECK(l14_utility::max(3, 3) == 3);
    CHECK(l14_utility::min(3, 4) == 3);
    CHECK(l14_utility::min(-2, 7) == -2);
}

TEST_CASE("sqr squares its argument") {
    CHECK(l14_utility::sqr(3) == 9);
    CHECK(l14_utility::sqr(-3) == 9);
    CHECK(l14_utility::sqr(0) == 0);
    CHECK(l14_utility::sqr(65535ll) == 4294836225ll);
}

TEST_CASE("the min-value constants carry INT_MIN and 0") {
    CHECK(l14_utility::kMinSignedValue == -2147483647 - 1);
    CHECK(l14_utility::kMinUnsignedValue == 0);
}

TEST_CASE("miniGopOffset is the 5-entry ladder") {
    CHECK(l14_utility::kMiniGopOffsetCount == 5);
    const std::uint8_t expected[5] = {1, 3, 7, 15, 31};
    for (int i = 0; i < 5; ++i) {
        CHECK(l14_utility::miniGopOffset[i] == expected[i]);
    }
}

TEST_CASE("linsolve solves a 1x1 system") {
    double a[1] = {4.0};
    double b[1] = {10.0};
    double x[1] = {0.0};
    CHECK(l14_utility::linsolve(1, a, 1, b, x) == 1);
    CHECK(x[0] == doctest::Approx(2.5));
}

// The pivot fixture: row 0 has a zero leading entry, so the
// largest-magnitude walk (mathutils.h:29-39) must swap rows before the
// elimination divides by A[k*stride+k].
TEST_CASE("linsolve pivots the 2x2 with a zero first pivot") {
    double a[4] = {0.0, 1.0, 1.0, 0.0};
    double b[2] = {2.0, 6.0};
    double x[2] = {0.0, 0.0};
    CHECK(l14_utility::linsolve(2, a, 2, b, x) == 1);
    CHECK(x[0] == doctest::Approx(6.0));
    CHECK(x[1] == doctest::Approx(2.0));
}

TEST_CASE("linsolve returns 0 on a rank-1 system") {
    // A = [[1,2],[2,4]], b consistent, but A[1][1] eliminates to 0 and the
    // backward substitution rejects it (mathutils.h:53-56).
    double a[4] = {1.0, 2.0, 2.0, 4.0};
    double b[2] = {1.0, 2.0};
    double x[2] = {0.0, 0.0};
    CHECK(l14_utility::linsolve(2, a, 2, b, x) == 0);
}

TEST_CASE("linsolve solves a 3x3 system against its known solution") {
    // A*x = b for x = (1,-2,3): b = (-3,5,2) computed independently.
    double a[9] = {2.0, 1.0, -1.0, -3.0, -1.0, 2.0, -2.0, 1.0, 2.0};
    double b[3] = {-3.0, 5.0, 2.0};
    double x[3] = {0.0, 0.0, 0.0};
    CHECK(l14_utility::linsolve(3, a, 3, b, x) == 1);
    CHECK(x[0] == doctest::Approx(1.0).epsilon(1e-12));
    CHECK(x[1] == doctest::Approx(-2.0).epsilon(1e-12));
    CHECK(x[2] == doctest::Approx(3.0).epsilon(1e-12));
}

// least_squares_init/accumulate/solve - mathutils.h:90-108. The exact-fit
// case: three equations whose normal system is [[2,1],[1,2]] (3,0) with
// solution x = (2,-1) - the accumulate step must build A'A and A'b so the
// solve returns the exact x_true.
TEST_CASE("leastSquares trio recovers an exact fit") {
    double mat[4], y[2], x[2];
    l14_utility::leastSquaresInit(mat, y, 2);
    const double a0[2] = {1.0, 0.0};
    const double a1[2] = {0.0, 1.0};
    const double a2[2] = {1.0, 1.0};
    l14_utility::leastSquaresAccumulate(mat, y, a0, 2.0, 2);
    l14_utility::leastSquaresAccumulate(mat, y, a1, -1.0, 2);
    l14_utility::leastSquaresAccumulate(mat, y, a2, 1.0, 2);
    CHECK(mat[0] == doctest::Approx(2.0));
    CHECK(mat[1] == doctest::Approx(1.0));
    CHECK(mat[2] == doctest::Approx(1.0));
    CHECK(mat[3] == doctest::Approx(2.0));
    CHECK(y[0] == doctest::Approx(3.0));
    CHECK(y[1] == doctest::Approx(0.0));
    CHECK(l14_utility::leastSquaresSolve(mat, y, x, 2) == 1);
    CHECK(x[0] == doctest::Approx(2.0).epsilon(1e-12));
    CHECK(x[1] == doctest::Approx(-1.0).epsilon(1e-12));
}

// The overdetermined inconsistent case, normal equations solved by hand:
// mat = [[2,1],[1,2]], y = (5,6), x = (1/3)*(4,7).
TEST_CASE("leastSquares trio returns the least-squares solution") {
    double mat[4], y[2], x[2];
    l14_utility::leastSquaresInit(mat, y, 2);
    const double a0[2] = {1.0, 0.0};
    const double a1[2] = {0.0, 1.0};
    const double a2[2] = {1.0, 1.0};
    l14_utility::leastSquaresAccumulate(mat, y, a0, 1.0, 2);
    l14_utility::leastSquaresAccumulate(mat, y, a1, 2.0, 2);
    l14_utility::leastSquaresAccumulate(mat, y, a2, 4.0, 2);
    CHECK(l14_utility::leastSquaresSolve(mat, y, x, 2) == 1);
    CHECK(x[0] == doctest::Approx(4.0 / 3.0).epsilon(1e-12));
    CHECK(x[1] == doctest::Approx(7.0 / 3.0).epsilon(1e-12));
}

TEST_CASE("leastSquaresSolve returns 0 when the normal system is singular") {
    double mat[4] = {1.0, 2.0, 2.0, 4.0};
    double y[2] = {1.0, 2.0};
    double x[2] = {0.0, 0.0};
    CHECK(l14_utility::leastSquaresSolve(mat, y, x, 2) == 0);
}

// definitions.h scalar helpers (D1a). Independent oracles.
TEST_CASE("svtCtzll counts trailing zeros of a 64-bit value") {
    CHECK(l14_utility::svtCtzll(1u) == 0);
    CHECK(l14_utility::svtCtzll(2u) == 1);
    CHECK(l14_utility::svtCtzll(0x100000000ull) == 32);
    CHECK(l14_utility::svtCtzll(0x8000000000000000ull) == 63);
    CHECK(l14_utility::svtCtzll(0xF0ull) == 4);
}

TEST_CASE("svtCtzll lowest set bit position over a shift ladder") {
    for (int i = 0; i < 64; ++i) {
        CHECK(l14_utility::svtCtzll(1ull << i) == i);
    }
}

TEST_CASE("alignPowerOfTwo rounds up to a power of two") {
    CHECK(l14_utility::alignPowerOfTwo(0, 3) == 0);
    CHECK(l14_utility::alignPowerOfTwo(1, 3) == 8);
    CHECK(l14_utility::alignPowerOfTwo(8, 3) == 8);
    CHECK(l14_utility::alignPowerOfTwo(9, 3) == 16);
    CHECK(l14_utility::alignPowerOfTwo(17, 3) == 24);
}

TEST_CASE("addOffsetOrNull returns the offset base or null") {
    int storage = 0;
    int* base = &storage;
    CHECK(l14_utility::addOffsetOrNull(base, 4) == base + 4);
    CHECK(l14_utility::addOffsetOrNull<int*>(nullptr, 4) == nullptr);
}

// definitions.h scalar helpers, second batch (D1b).
TEST_CASE("aomLeftTopMarginPx folds the 288 border down by the interp extend") {
    CHECK(l14_utility::aomLeftTopMarginPx(0) == 284);   // 288 - 4
    CHECK(l14_utility::aomLeftTopMarginPx(1) == 140);   // 144 - 4
    CHECK(l14_utility::aomLeftTopMarginPx(2) == 68);    // 72 - 4
}

TEST_CASE("aomLeftTopMarginScaled shifts into subpel resolution") {
    CHECK(l14_utility::aomLeftTopMarginScaled(0) == 290816);  // 284 << 10
    CHECK(l14_utility::aomLeftTopMarginScaled(1) == 143360);  // 140 << 10
}

TEST_CASE("isSframeFlexibleInsert admits only modes 3 and 4") {
    CHECK(!l14_utility::isSframeFlexibleInsert(1));
    CHECK(!l14_utility::isSframeFlexibleInsert(2));
    CHECK(l14_utility::isSframeFlexibleInsert(3));
    CHECK(l14_utility::isSframeFlexibleInsert(4));
    CHECK(!l14_utility::isSframeFlexibleInsert(5));
}

TEST_CASE("aomBlendA64 is the alpha-64 weighted round of the two taps") {
    // a=64 all tap0; a=0 all tap1; a=32 half/half folds the +32 rounding.
    CHECK(l14_utility::aomBlendA64(64, 100, 200) == 100);  // (6400 + 32) >> 6 = 100
    CHECK(l14_utility::aomBlendA64(0, 100, 200) == 200);   // (12800 + 32) >> 6 = 200
    CHECK(l14_utility::aomBlendA64(32, 100, 101) == 101);  // (3200 + 3232 + 32) >> 6 = 101
    // Remainder-63 fixture: sum 4127, (4127 + 32) >> 6 = 64 -- the +32
    // half-round is the only thing pushing 63.98 up to 64.
    CHECK(l14_utility::aomBlendA64(1, 95, 64) == 64);
}

TEST_CASE("aomBlendAvg is the two-tap average") {
    CHECK(l14_utility::aomBlendAvg(10, 20) == 15);
    CHECK(l14_utility::aomBlendAvg(10, 21) == 16);  // (31 + 1) >> 1, rounds half up
}

TEST_CASE("is2dTransform admits only the 2D tx types below IDTX(9)") {
    for (int t = 0; t < 9; ++t) CHECK(l14_utility::is2dTransform(t));
    for (int t = 9; t < 16; ++t) CHECK(!l14_utility::is2dTransform(t));
}

TEST_CASE("fwdRfOffset/bwdRfOffset are offsets from LAST/BWDREF") {
    CHECK(l14_utility::fwdRfOffset(1) == 0);   // LAST_FRAME
    CHECK(l14_utility::fwdRfOffset(4) == 3);   // GOLDEN_FRAME - LAST_FRAME
    CHECK(l14_utility::bwdRfOffset(5) == 0);   // BWDREF_FRAME
    CHECK(l14_utility::bwdRfOffset(7) == 2);   // ALTREF_FRAME - BWDREF_FRAME
}

// multiply_mat - mathutils.h:111-125. [[1,2,3],[4,5,6]] * [[7,8],[9,10],
// [11,12]] = [[58,64],[139,154]], computed independently.
TEST_CASE("multiplyMat computes a 2x3 by 3x2 product") {
    const double m1[6] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    const double m2[6] = {7.0, 8.0, 9.0, 10.0, 11.0, 12.0};
    double res[4] = {0.0, 0.0, 0.0, 0.0};
    l14_utility::multiplyMat(m1, m2, res, 2, 3, 2);
    CHECK(res[0] == doctest::Approx(58.0));
    CHECK(res[1] == doctest::Approx(64.0));
    CHECK(res[2] == doctest::Approx(139.0));
    CHECK(res[3] == doctest::Approx(154.0));
}

// The inner-dim/m2-cols stride discriminator: m2 diagonal 3x3, m1 2x3, so
// res[r][c] = m1[r][c] only if the m2 row stride is m2_cols (3), and the
// result layout is m1_rows x m2_cols (2x3).
TEST_CASE("multiplyMat strides discriminate inner dim from m2 cols") {
    const double m1[6] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    const double m2[9] = {1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0};
    double res[6];
    l14_utility::multiplyMat(m1, m2, res, 2, 3, 3);
    CHECK(res[0] == doctest::Approx(1.0));
    CHECK(res[1] == doctest::Approx(2.0));
    CHECK(res[2] == doctest::Approx(3.0));
    CHECK(res[3] == doctest::Approx(4.0));
    CHECK(res[4] == doctest::Approx(5.0));
    CHECK(res[5] == doctest::Approx(6.0));
}

// definitions.h INLINE helpers not landed anywhere (D1c). Independent
// oracles: the enum is mirrored (definitions.h:766-:774), the seq-level
// set is enumerated over the full 0..255 range.
TEST_CASE("isIntraClass admits only classes 0, 3 and 4") {
    // CAND_CLASS_0..CAND_CLASS_TOTAL (definitions.h:766-:774).
    CHECK(l14_utility::isIntraClass(l14_utility::CAND_CLASS_0));
    CHECK(!l14_utility::isIntraClass(l14_utility::CAND_CLASS_1));
    CHECK(!l14_utility::isIntraClass(l14_utility::CAND_CLASS_2));
    CHECK(l14_utility::isIntraClass(l14_utility::CAND_CLASS_3));
    CHECK(l14_utility::isIntraClass(l14_utility::CAND_CLASS_4));
    CHECK(l14_utility::CAND_CLASS_TOTAL == 5);
    CHECK(!l14_utility::isIntraClass(static_cast<l14_utility::CandClass>(l14_utility::CAND_CLASS_TOTAL)));
}

TEST_CASE("isValidSeqLevelIdx admits only the 15 defined levels") {
    // The oracle set: 31, or (idx < 24 && idx not in {2,3,6,7,10,11,20,21,22,23}).
    const std::uint8_t valid[] = {0, 1, 4, 5, 8, 9, 12, 13, 14, 15, 16, 17, 18, 19, 31};
    int validCount = 0;
    for (int idx = 0; idx < 256; ++idx) {
        bool expectValid = false;
        for (int v : valid) {
            if (v == idx) {
                expectValid = true;
            }
        }
        if (l14_utility::isValidSeqLevelIdx(static_cast<std::uint8_t>(idx))) {
            CHECK(expectValid);
            ++validCount;
        } else {
            CHECK(!expectValid);
        }
    }
    CHECK(validCount == 15);
}

TEST_CASE("av1NumPlanes is 1 for mono_chrome and 3 for MAX_PLANES") {
    l14_utility::ColorConfig color;
    color.monoChrome = false;
    CHECK(l14_utility::av1NumPlanes(&color) == 3);
    CHECK(l14_utility::kMaxPlanes == 3);
    color.monoChrome = true;
    CHECK(l14_utility::av1NumPlanes(&color) == 1);
}

// encoder.h get_stats_buf_size (EN1). The reference's only caller is
// encode_context.c:22 (num_lap_buffers, MAX_LAG_BUFFERS).
TEST_CASE("getStatsBufSize returns num_lap_buffers + 1 when lookahead is on") {
    CHECK(l14_utility::getStatsBufSize(0, 17) == 17);  // lookahead off
    CHECK(l14_utility::getStatsBufSize(1, 17) == 2);   // lap + 1
    CHECK(l14_utility::getStatsBufSize(5, 17) == 6);
}
