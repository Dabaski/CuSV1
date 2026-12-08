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

}  // namespace