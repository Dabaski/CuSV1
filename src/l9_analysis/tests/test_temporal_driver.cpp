#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <regex>
#include <vector>

#include "temporal_driver.h"
#include "temporal_filter.h"
#include "analysis.h"
#include "packunpack.h"

#include <cstring>

// A11E-S2: derive_tf_32x32_block_split_flag (temporal_filtering.c:152-202)
// over the TfCtx carrier. The oracle is a SECOND INDEPENDENT TRANSCRIPTION
// of the reference body (the A3M search-oracle precedent), driven from the
// same carrier values the fixture poisons.
namespace {

constexpr std::uint64_t kIntMax = 2147483647ull;

// Independent transcription of temporal_filtering.c:152-202.
void deriveTf32x32BlockSplitFlagRef(analysis::temporal::TfCtx& ctx) {
    auto& c = ctx;
    int subblockErrors[4];
    unsigned idx = c.idx32x32;
    int blockError = static_cast<int>(c.tf32x32BlockError[idx]);
    if (blockError == INT_MAX) {
        c.tf32x32BlockSplitFlag[idx] = 0;
        for (int i = 0; i < 4; ++i) c.tf16x16BlockSplitFlag[idx][i] = 0;
        return;
    }
    int minSub = INT_MAX, maxSub = INT_MIN, sumSub = 0;
    for (int i = 0; i < 4; ++i) {
        subblockErrors[i] = static_cast<int>(c.tf16x16BlockError[idx * 4 + i]);
        if (c.ctrls.enable8x8Pred) {
            int error8x8 = 0;
            for (int k = 0; k < 4; ++k)
                error8x8 += static_cast<int>(c.tf8x8BlockError[idx * 16 + 4 * i + k]);
            if (subblockErrors[i] * 8 < error8x8 * 16) {
                c.tf16x16BlockSplitFlag[idx][i] = 0;
            } else {
                c.tf16x16BlockSplitFlag[idx][i] = 1;
                c.tf16x16BlockError[idx * 4 + i] = static_cast<std::uint64_t>(error8x8);
                subblockErrors[i] = error8x8;
            }
        } else {
            c.tf16x16BlockSplitFlag[idx][i] = 0;
        }
        sumSub += subblockErrors[i];
        if (subblockErrors[i] < minSub) minSub = subblockErrors[i];
        if (subblockErrors[i] > maxSub) maxSub = subblockErrors[i];
    }
    if (blockError * 14 < sumSub * 16) {
        c.tf32x32BlockSplitFlag[idx] = 0;
    } else {
        c.tf32x32BlockSplitFlag[idx] = 1;
    }
}

}  // namespace

TEST_CASE("l9 temporal deriveSplitFlag INT_MAX seed returns with flags zeroed") {
    using analysis::temporal::TfCtx;
    using analysis::temporal::deriveTf32x32BlockSplitFlag;
    TfCtx ctx{};
    for (int e = 0; e < 4; ++e) ctx.tf32x32BlockError[e] = kIntMax;
    // Poison every 16x16 flag so the early return must clear exactly the
    // addressed 32x32's row.
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) ctx.tf16x16BlockSplitFlag[i][j] = -77;
    ctx.idx32x32 = 2;
    deriveTf32x32BlockSplitFlag(ctx);
    CHECK(ctx.tf32x32BlockSplitFlag[2] == 0);
    for (int j = 0; j < 4; ++j) CHECK(ctx.tf16x16BlockSplitFlag[2][j] == 0);
    // Other rows keep their poison (the early return touches only idx).
    CHECK(ctx.tf32x32BlockSplitFlag[0] == 0);  // never written by the port
    for (int j = 0; j < 4; ++j) CHECK(ctx.tf16x16BlockSplitFlag[0][j] == -77);
    for (int j = 0; j < 4; ++j) CHECK(ctx.tf16x16BlockSplitFlag[3][j] == -77);
}

TEST_CASE("l9 temporal deriveSplitFlag 8x8 fold and 14/16 threshold vs oracle") {
    using analysis::temporal::TfCtx;
    using analysis::temporal::deriveTf32x32BlockSplitFlag;
    // A deterministic sweep over block errors: for each idx and each
    // enable8x8Pred value, the port and the independent transcription must
    // agree on every flag AND on the 16x16 error fold.
    for (int enable8 = 0; enable8 <= 1; ++enable8) {
        for (std::uint64_t seed = 1; seed <= 40; ++seed) {
            TfCtx a{}, b{};
            a.ctrls.enable8x8Pred = enable8 != 0;
            b.ctrls.enable8x8Pred = enable8 != 0;
            for (unsigned idx = 0; idx < 4; ++idx) {
                a.idx32x32 = idx;
                b.idx32x32 = idx;
                // 32x32 error and the four 16x16 errors as deterministic
                // functions of seed (broad enough to sweep the *8 < *16
                // and *14 < *16 boundaries).
                a.tf32x32BlockError[idx] = seed * 37 + 5;
                b.tf32x32BlockError[idx] = a.tf32x32BlockError[idx];
                for (int i = 0; i < 4; ++i) {
                    a.tf16x16BlockError[idx * 4 + i] = seed * 11 + i * 3 + 1;
                    b.tf16x16BlockError[idx * 4 + i] = a.tf16x16BlockError[idx * 4 + i];
                    for (int k = 0; k < 4; ++k) {
                        // 8x8 errors large enough to force the fold for
                        // some i, small for others.
                        a.tf8x8BlockError[idx * 16 + 4 * i + k] = seed * 2 + i * 7 + k;
                        b.tf8x8BlockError[idx * 16 + 4 * i + k] = a.tf8x8BlockError[idx * 16 + 4 * i + k];
                    }
                }
                deriveTf32x32BlockSplitFlag(a);
                deriveTf32x32BlockSplitFlagRef(b);
                CHECK(a.tf32x32BlockSplitFlag[idx] == b.tf32x32BlockSplitFlag[idx]);
                for (int i = 0; i < 4; ++i) {
                    CHECK(a.tf16x16BlockSplitFlag[idx][i] == b.tf16x16BlockSplitFlag[idx][i]);
                    CHECK(a.tf16x16BlockError[idx * 4 + i] == b.tf16x16BlockError[idx * 4 + i]);
                }
            }
        }
    }
}

TEST_CASE("l9 temporal deriveSplitFlag threshold bands pinned exactly") {
    using analysis::temporal::TfCtx;
    using analysis::temporal::deriveTf32x32BlockSplitFlag;
    // The 32x32 band: err32*14 < sum16*16 means no split. err32 = 100,
    // sum16 = 100: 1400 < 1600 -> no split. err32 = 120: 1680 >= 1600 ->
    // split.
    TfCtx ctx{};
    ctx.ctrls.enable8x8Pred = false;
    ctx.idx32x32 = 1;
    ctx.tf32x32BlockError[1] = 100;
    for (int i = 0; i < 4; ++i) ctx.tf16x16BlockError[4 + i] = 25;
    deriveTf32x32BlockSplitFlag(ctx);
    CHECK(ctx.tf32x32BlockSplitFlag[1] == 0);
    TfCtx ctx2{};
    ctx2.ctrls.enable8x8Pred = false;
    ctx2.idx32x32 = 1;
    ctx2.tf32x32BlockError[1] = 120;
    for (int i = 0; i < 4; ++i) ctx2.tf16x16BlockError[4 + i] = 25;
    deriveTf32x32BlockSplitFlag(ctx2);
    CHECK(ctx2.tf32x32BlockSplitFlag[1] == 1);

    // The 16x16 band (8x8 on): err16*8 < sum8*16 means no split.
    // err16 = 300, sum8 = 100: 2400 < 1600 false -> split + fold to 100.
    // err16 = 150, sum8 = 100: 1200 < 1600 true -> no split.
    TfCtx ctx3{};
    ctx3.ctrls.enable8x8Pred = true;
    ctx3.idx32x32 = 0;
    ctx3.tf32x32BlockError[0] = 100000;
    ctx3.tf16x16BlockError[0] = 300;
    for (int k = 0; k < 4; ++k) ctx3.tf8x8BlockError[k] = 25;
    deriveTf32x32BlockSplitFlag(ctx3);
    CHECK(ctx3.tf16x16BlockSplitFlag[0][0] == 1);
    CHECK(ctx3.tf16x16BlockError[0] == 100);
    TfCtx ctx4{};
    ctx4.ctrls.enable8x8Pred = true;
    ctx4.idx32x32 = 0;
    ctx4.tf32x32BlockError[0] = 100000;
    ctx4.tf16x16BlockError[0] = 150;
    for (int k = 0; k < 4; ++k) ctx4.tf8x8BlockError[k] = 25;
    deriveTf32x32BlockSplitFlag(ctx4);
    CHECK(ctx4.tf16x16BlockSplitFlag[0][0] == 0);
    CHECK(ctx4.tf16x16BlockError[0] == 150);
}

// A11E-S3: apply_filtering_block_plane_wise (temporal_filtering.c:1289-1424)
// over the carrier. The oracle is an independent OFFSET transcription: the
// test computes the six per-plane sub-block offsets by hand, then drives the
// landed TF1/TF2 planewise kernels DIRECTLY with those pointers on a second
// accumulator pair. src/pred content varies across the whole 64x64, so a
// wrong sub-block offset in the port lands different values and the arrays
// diverge entry for entry.
namespace {

// Deterministic 64x64 content varying per plane and per pixel. The diffs
// are kept small (1-2) so the planewise weight stays in the exp-table's
// SENSITIVE region: window/block errors under ~1100 keep scaledDiff16 in
// [0..112) unsaturated (the M3 lesson - a saturated weight hides src
// offset mutations; the V-plane window error must reach the weight).
unsigned char srcVal(unsigned plane, unsigned r, unsigned c) {
    return static_cast<unsigned char>((plane * 3 + r + c * 2 + (r & 1) + 1) & 0xFF);
}
unsigned char predVal(unsigned plane, unsigned r, unsigned c) {
    return static_cast<unsigned char>((plane * 3 + r + c * 2) & 0xFF);
}
std::uint16_t srcVal16(unsigned plane, unsigned r, unsigned c) {
    return static_cast<std::uint16_t>(200 + ((plane * 3 + r + c * 2 + (r & 1) + 1) & 0x2FF));
}
std::uint16_t predVal16(unsigned plane, unsigned r, unsigned c) {
    return static_cast<std::uint16_t>(200 + ((plane * 3 + r + c * 2) & 0x2FF));
}

struct BpwFixture {
    // src: stride 68 luma (4 pad), chroma 36; pred: stride 64 luma, chroma
    // 32. The chroma src strides are EQUAL (36/36) and the chroma pred
    // strides EQUAL (32/32) - the reference's own invariant (the kernel is
    // passed stride[PLANE_U]/stride_pred[PLANE_U] for BOTH chroma planes,
    // temporal_filtering.c:1351/:1354); the src-vs-pred stride gap (36 vs
    // 32) is what makes a src-offset-vs-pred-offset mutation observable.
    std::vector<std::uint8_t> srcY, srcU, srcV;
    std::vector<std::uint16_t> srcY16, srcU16, srcV16;
    std::vector<std::uint8_t> predY, predU, predV;
    std::vector<std::uint16_t> predY16, predU16, predV16;
    std::uint32_t stride[3] = {68, 36, 36};
    std::uint32_t stridePred[3] = {64, 32, 32};

    explicit BpwFixture(bool hbd) {
        srcY.resize(68 * 66);
        srcU.resize(36 * 34);
        srcV.resize(36 * 34);
        predY.resize(64 * 64);
        predU.resize(32 * 32);
        predV.resize(32 * 32);
        for (unsigned r = 0; r < 64; ++r)
            for (unsigned c = 0; c < 64; ++c) {
                srcY[r * 68 + c] = srcVal(0, r, c);
                predY[r * 64 + c] = predVal(0, r, c);
            }
        for (unsigned r = 0; r < 32; ++r)
            for (unsigned c = 0; c < 32; ++c) {
                srcU[r * 36 + c] = srcVal(1, r, c);
                srcV[r * 36 + c] = srcVal(2, r, c);
                predU[r * 32 + c] = predVal(1, r, c);
                predV[r * 32 + c] = predVal(2, r, c);
            }
        if (hbd) {
            srcY16.resize(68 * 66);
            srcU16.resize(36 * 34);
            srcV16.resize(36 * 34);
            predY16.resize(64 * 64);
            predU16.resize(32 * 32);
            predV16.resize(32 * 32);
            for (unsigned r = 0; r < 64; ++r)
                for (unsigned c = 0; c < 64; ++c) {
                    srcY16[r * 68 + c] = srcVal16(0, r, c);
                    predY16[r * 64 + c] = predVal16(0, r, c);
                }
            for (unsigned r = 0; r < 32; ++r)
                for (unsigned c = 0; c < 32; ++c) {
                    srcU16[r * 36 + c] = srcVal16(1, r, c);
                    srcV16[r * 36 + c] = srcVal16(2, r, c);
                    predU16[r * 32 + c] = predVal16(1, r, c);
                    predV16[r * 32 + c] = predVal16(2, r, c);
                }
        }
    }
};

// Fill with poison; compare whole buffers at the end.
constexpr std::uint32_t kAccumPoison = 0xDEADBEEFu;
constexpr std::uint16_t kCountPoison = 0xBEEF;

void poisonAccum(std::uint32_t* a, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) a[i] = kAccumPoison;
}
void poisonCount(std::uint16_t* a, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) a[i] = kCountPoison;
}

}  // namespace

// One comparison run: drive the port over the 2x2 sub-blocks on fixture A
// and the independent oracle on fixture B, compare accum/count including
// the untouched tails.
void runBpwCompare(const analysis::temporal::TfCtx& ctxIn, bool hbd, bool useZz,
                   analysis::temporal::TfCtx* oracleCtx) {
    using namespace analysis::temporal;
    using analysis::temporal::applyFilteringBlockPlaneWise;

    BpwFixture fx(hbd);
    BpwFixture fxRef(hbd);

    std::vector<std::uint32_t> accum(kBlkPels * kMaxPlanes, kAccumPoison);
    std::vector<std::uint16_t> count(kBlkPels * kMaxPlanes, kCountPoison);
    std::vector<std::uint32_t> accumRef(kBlkPels * kMaxPlanes, kAccumPoison);
    std::vector<std::uint16_t> countRef(kBlkPels * kMaxPlanes, kCountPoison);

    std::uint8_t* srcArr[3] = {fx.srcY.data(), fx.srcU.data(), fx.srcV.data()};
    std::uint16_t* srcArr16[3] = {fx.srcY16.data(), fx.srcU16.data(), fx.srcV16.data()};
    const std::uint8_t* predArr[3] = {fx.predY.data(), fx.predU.data(), fx.predV.data()};
    const std::uint16_t* predArr16[3] = {fx.predY16.data(), fx.predU16.data(), fx.predV16.data()};
    std::uint32_t* accumArr[3] = {accum.data(), accum.data() + kBlkPels, accum.data() + 2 * kBlkPels};
    std::uint16_t* countArr[3] = {count.data(), count.data() + kBlkPels, count.data() + 2 * kBlkPels};
    std::uint32_t* accumArrRef[3] = {accumRef.data(), accumRef.data() + kBlkPels, accumRef.data() + 2 * kBlkPels};
    std::uint16_t* countArrRef[3] = {countRef.data(), countRef.data() + kBlkPels, countRef.data() + 2 * kBlkPels};

    TfCtx ctx = ctxIn;
    // The 2x2 walk sets tf_block_row/col per sub-block (the reference
    // :3118-3119); each sub-block gets its own distinct state so a
    // mis-resolved slice is observable.
    for (int blockRow = 0; blockRow < 2; ++blockRow) {
        for (int blockCol = 0; blockCol < 2; ++blockCol) {
            ctx.tfBlockRow = blockRow;
            ctx.tfBlockCol = blockCol;
            applyFilteringBlockPlaneWise(ctx, blockRow, blockCol, srcArr, srcArr16, predArr, predArr16, accumArr,
                                         countArr, fx.stride, fx.stridePred, kTfBw >> 1, kTfBh >> 1, 1, 1, hbd ? 10 : 8);
        }
    }
    TfCtx ctxRef = ctxIn;
    // The oracle: hand-computed sub-block offsets (the function's actual
    // job) + the landed kernels driven DIRECTLY, fixture B.
    for (int blockRow = 0; blockRow < 2; ++blockRow) {
        for (int blockCol = 0; blockCol < 2; ++blockCol) {
            ctxRef.tfBlockRow = blockRow;
            ctxRef.tfBlockCol = blockCol;
            // Independent offset transcription (reference :1296-1313): the
            // src offsets use stride[], the PRED offsets use stride_pred[].
            int offSrcY = blockRow * 32 * fxRef.stride[0] + blockCol * 32;
            int offSrcU = blockRow * (32 >> 1) * fxRef.stride[1] + blockCol * (32 >> 1);
            int offSrcV = blockRow * (32 >> 1) * fxRef.stride[2] + blockCol * (32 >> 1);
            int offY = blockRow * 32 * fxRef.stridePred[0] + blockCol * 32;
            int offU = blockRow * (32 >> 1) * fxRef.stridePred[1] + blockCol * (32 >> 1);
            int offV = blockRow * (32 >> 1) * fxRef.stridePred[2] + blockCol * (32 >> 1);
            std::uint32_t* apY = accumArrRef[0] + offY;
            std::uint32_t* apU = accumArrRef[1] + offU;
            std::uint32_t* apV = accumArrRef[2] + offV;
            std::uint16_t* cpY = countArrRef[0] + offY;
            std::uint16_t* cpU = countArrRef[1] + offU;
            std::uint16_t* cpV = countArrRef[2] + offV;
            unsigned idx = static_cast<unsigned>(blockCol + blockRow * 2);
            if (useZz) {
                if (!hbd) {
                    applyZzBasedTemporalFilterPlanewiseMedium(
                        ctxRef.tf32x32BlockSplitFlag[idx] != 0, &ctxRef.tf16x16BlockError[idx * 4],
                        ctxRef.tf32x32BlockError[idx], fxRef.predY.data() + offY, fxRef.stridePred[0],
                        fxRef.predU.data() + offU, fxRef.predV.data() + offV, fxRef.stridePred[1], 32, 32, 1, 1, apY, cpY,
                        apU, cpU, apV, cpV, ctxRef.tfDecayFactorFp16, ctxRef.tfChroma != 0);
                } else {
                    applyZzBasedTemporalFilterPlanewiseMediumHbd(
                        ctxRef.tf32x32BlockSplitFlag[idx] != 0, &ctxRef.tf16x16BlockError[idx * 4],
                        ctxRef.tf32x32BlockError[idx], fxRef.predY16.data() + offY, fxRef.stridePred[0],
                        fxRef.predU16.data() + offU, fxRef.predV16.data() + offV, fxRef.stridePred[1], 32, 32, 1, 1, apY, cpY,
                        apU, cpU, apV, cpV, ctxRef.tfDecayFactorFp16, ctxRef.tfChroma != 0);
                }
            } else {
                if (!hbd) {
                    applyTemporalFilterPlanewiseMedium(
                        ctxRef.tfMvDistTh, ctxRef.tf32x32BlockSplitFlag[idx] != 0,
                        &ctxRef.tf16x16MvX[idx * 4], &ctxRef.tf16x16MvY[idx * 4],
                        &ctxRef.tf16x16BlockError[idx * 4], ctxRef.tf32x32MvX[idx], ctxRef.tf32x32MvY[idx],
                        ctxRef.tf32x32BlockError[idx], fxRef.srcY.data() + offSrcY, fxRef.stride[0],
                        fxRef.predY.data() + offY, fxRef.stridePred[0], fxRef.srcU.data() + offSrcU, fxRef.srcV.data() + offSrcV,
                        fxRef.stride[1], fxRef.predU.data() + offU, fxRef.predV.data() + offV, fxRef.stridePred[1], 32, 32,
                        1, 1, apY, cpY, apU, cpU, apV, cpV, ctxRef.tfDecayFactorFp16, ctxRef.tfChroma != 0);
                } else {
                    applyTemporalFilterPlanewiseMediumHbd(
                        ctxRef.tfMvDistTh, ctxRef.tf32x32BlockSplitFlag[idx] != 0,
                        &ctxRef.tf16x16MvX[idx * 4], &ctxRef.tf16x16MvY[idx * 4],
                        &ctxRef.tf16x16BlockError[idx * 4], ctxRef.tf32x32MvX[idx], ctxRef.tf32x32MvY[idx],
                        ctxRef.tf32x32BlockError[idx], fxRef.srcY16.data() + offSrcY, fxRef.stride[0],
                        fxRef.predY16.data() + offY, fxRef.stridePred[0], fxRef.srcU16.data() + offSrcU,
                        fxRef.srcV16.data() + offSrcV, fxRef.stride[1], fxRef.predU16.data() + offU,
                        fxRef.predV16.data() + offV, fxRef.stridePred[1], 32, 32, 1, 1, apY, cpY, apU, cpU, apV, cpV,
                        ctxRef.tfDecayFactorFp16, ctxRef.tfChroma != 0, 10);
                }
            }
        }
    }
    for (std::size_t i = 0; i < accum.size(); ++i) {
        if (accum[i] != accumRef[i]) {
            MESSAGE("first accum mismatch i=" << i << " port=" << accum[i] << " oracle=" << accumRef[i]);
            break;
        }
    }
    for (std::size_t i = 0; i < accum.size(); ++i) {
        CHECK(accum[i] == accumRef[i]);
    }
    for (std::size_t i = 0; i < count.size(); ++i) {
        CHECK(count[i] == countRef[i]);
    }
    (void)oracleCtx;
}

// Distinct per-sub-block carrier state: the four 32x32 slices get
// recognisable values so a mis-resolved idx changes the payload.
analysis::temporal::TfCtx bpwCtx() {
    using analysis::temporal::TfCtx;
    TfCtx ctx{};
    ctx.ctrls.useZzBasedFilter = 1;
    ctx.ctrls.chromaLvl = 1;
    ctx.tfChroma = 1;
    ctx.tfMvDistTh = 450;
    for (int i = 0; i < 3; ++i) ctx.tfDecayFactorFp16[i] = 40000u + 1234u * i;
    for (int idx = 0; idx < 4; ++idx) {
        ctx.tf32x32BlockError[idx] = 200u + 40u * idx;
        ctx.tf32x32BlockSplitFlag[idx] = idx % 2;  // split on odd idx
        ctx.tf32x32MvX[idx] = static_cast<std::int16_t>(3 + idx);
        ctx.tf32x32MvY[idx] = static_cast<std::int16_t>(-2 - idx);
        for (int i = 0; i < 4; ++i) {
            ctx.tf16x16BlockError[idx * 4 + i] = 40u * (idx + 1) + 5u * i;
            ctx.tf16x16MvX[idx * 4 + i] = static_cast<std::int16_t>(5 + 2 * idx + i);
            ctx.tf16x16MvY[idx * 4 + i] = static_cast<std::int16_t>(-1 - 2 * idx - i);
        }
    }
    return ctx;
}

TEST_CASE("l9 temporal applyFilteringBlockPlaneWise zz 8-bit 2x2 walk matches offsets") {
    runBpwCompare(bpwCtx(), /*hbd=*/false, /*useZz=*/true, nullptr);
}

TEST_CASE("l9 temporal applyFilteringBlockPlaneWise non-zz 8-bit 2x2 walk matches offsets") {
    analysis::temporal::TfCtx ctx = bpwCtx();
    ctx.ctrls.useZzBasedFilter = 0;
    runBpwCompare(ctx, /*hbd=*/false, /*useZz=*/false, nullptr);
}

TEST_CASE("l9 temporal applyFilteringBlockPlaneWise zz hbd 2x2 walk matches offsets") {
    runBpwCompare(bpwCtx(), /*hbd=*/true, /*useZz=*/true, nullptr);
}

TEST_CASE("l9 temporal applyFilteringBlockPlaneWise non-zz hbd 2x2 walk matches offsets") {
    analysis::temporal::TfCtx ctx = bpwCtx();
    ctx.ctrls.useZzBasedFilter = 0;
    runBpwCompare(ctx, /*hbd=*/true, /*useZz=*/false, nullptr);
}

// A11E-S4: svt_estimate_noise_highbd_fp16_c (temporal_filtering.c:3589-3619).
// The gradients/Laplacian are linear in the samples, so at bd = 10 on a
// plane that is exactly 4x an 8-bit plane (every pixel in [0,1020]), the
// ROUND_POWER_OF_TWO(x, 2) steps recover the 8-bit arithmetic exactly:
// noise10(4*s, 10) == noise8(s, 8). The landed 8-bit twin
// (vmafEstimateNoiseFp16, temporal_filtering.c:3556-3585) is the oracle.
namespace {
// Smooth noise-like plane: the Sobel gradients stay under EDGE_THRESHOLD
// (50) so pixels are admitted - the first noisePlane draft (a steep ramp)
// gated every pixel and both twins returned -65536, hiding any sum bug.
std::uint8_t noisePlane(std::vector<std::uint8_t>& p, unsigned w, unsigned h, unsigned stride) {
    p.assign(stride * h, 0);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) p[r * stride + c] = static_cast<std::uint8_t>(100 + ((r * 5 + c * 3 + r * c) & 3));
    return 0;
}
}  // namespace

TEST_CASE("l9 temporal estimateNoiseHighbdFp16 bd-10 4x plane equals the 8-bit twin") {
    using analysis::temporal::estimateNoiseHighbdFp16;
    using analysis::temporal::vmafEstimateNoiseFp16;
    const unsigned w = 32, h = 32, stride = 34;
    std::vector<std::uint8_t> p8;
    noisePlane(p8, w, h, stride);
    std::vector<std::uint16_t> p10(stride * h);
    for (std::size_t i = 0; i < p8.size(); ++i) p10[i] = static_cast<std::uint16_t>(p8[i] * 4);
    auto hbd = estimateNoiseHighbdFp16(p10.data(), static_cast<int>(w), static_cast<int>(h),
                                       static_cast<int>(stride), 10);
    auto lbd = vmafEstimateNoiseFp16(p8.data(), static_cast<std::uint16_t>(w), static_cast<std::uint16_t>(h),
                                     static_cast<std::uint16_t>(stride));
    CHECK(hbd == lbd);
    CHECK(hbd != -65536);  // the smooth plane admits pixels (the M4 lesson)
}

TEST_CASE("l9 temporal estimateNoiseHighbdFp16 bd-8 equality and tiny-plane branch") {
    using analysis::temporal::estimateNoiseHighbdFp16;
    using analysis::temporal::vmafEstimateNoiseFp16;
    // At bd = 8 the highbd twin is the same arithmetic on uint16 samples.
    const unsigned w = 24, h = 20, stride = 26;
    std::vector<std::uint8_t> p8;
    noisePlane(p8, w, h, stride);
    std::vector<std::uint16_t> p10(stride * h);
    for (std::size_t i = 0; i < p8.size(); ++i) p10[i] = p8[i];
    CHECK(estimateNoiseHighbdFp16(p10.data(), static_cast<int>(w), static_cast<int>(h), static_cast<int>(stride), 8) ==
          vmafEstimateNoiseFp16(p8.data(), static_cast<std::uint16_t>(w), static_cast<std::uint16_t>(h),
                                static_cast<std::uint16_t>(stride)));
    // Too few smooth pels -> -65536 (the reference's :3613-3615).
    std::vector<std::uint16_t> tiny(4 * 4, 128);
    CHECK(estimateNoiseHighbdFp16(tiny.data(), 4, 4, 4, 10) == -65536);
}

// A11E-S5: svt_check_position (temporal_filtering.c:1431-1529) over the
// carrier. The recording unipred callback stands in for the parked wall
// (svt_aom_simple_luma_unipred, enc_inter_prediction.c:2682) and gives the
// caller a hook to WRITE the predicted block; the distortion half is checked
// against the landed variance instances called DIRECTLY with the same
// pointers/strides.
namespace {

// 64x64 pred (stride 64) + 64x64 src (stride 68) with content that makes
// each variance geometry produce a distinct value.
struct CpFixture {
    std::vector<std::uint8_t> predY;
    std::vector<std::uint8_t> srcY;
    std::vector<std::uint16_t> predY16;
    std::vector<std::uint16_t> srcY16;
    std::uint32_t stridePred[3] = {64, 32, 32};
    std::uint32_t strideSrc[3] = {68, 36, 36};
    const std::uint8_t* pred[3];
    const std::uint16_t* pred16[3];
    const std::uint8_t* src[3];
    const std::uint16_t* src16[3];

    explicit CpFixture(bool hbd) {
        predY.resize(64 * 64);
        srcY.resize(68 * 66);
        for (unsigned r = 0; r < 64; ++r)
            for (unsigned c = 0; c < 64; ++c) {
                predY[r * 64 + c] = static_cast<std::uint8_t>((r + c + 3) & 0xFF);
                srcY[r * 68 + c] = static_cast<std::uint8_t>((r * 2 + c + 11) & 0xFF);
            }
        if (hbd) {
            predY16.resize(64 * 64);
            srcY16.resize(68 * 66);
            for (unsigned r = 0; r < 64; ++r)
                for (unsigned c = 0; c < 64; ++c) {
                    predY16[r * 64 + c] = static_cast<std::uint16_t>(300 + ((r + c + 3) & 0x3F));
                    srcY16[r * 68 + c] = static_cast<std::uint16_t>(300 + ((r * 2 + c + 11) & 0x3F));
                }
            pred16[0] = predY16.data();
            pred16[1] = pred16[2] = predY16.data();
            src16[0] = srcY16.data();
            src16[1] = src16[2] = srcY16.data();
            pred[0] = pred[1] = pred[2] = predY.data();
            src[0] = src[1] = src[2] = srcY.data();
        } else {
            pred[0] = pred[1] = pred[2] = predY.data();
            src[0] = src[1] = src[2] = srcY.data();
        }
    }
};

// The recording wall: appends the resolved mv and clip; writes nothing.
struct UnipredRecorder {
    std::vector<std::int16_t> mvXs, mvYs;
    std::vector<std::uint8_t> clips;
    static void call(const analysis::temporal::TfUnipredCall& c, void* ctx) {
        auto* rec = static_cast<UnipredRecorder*>(ctx);
        rec->mvXs.push_back(c.mvX);
        rec->mvYs.push_back(c.mvY);
        rec->clips.push_back(c.subsamplingClip);
    }
};

}  // namespace

TEST_CASE("l9 temporal checkPosition gates fire before the wall") {
    using analysis::temporal::TfBlkEdges;
    using analysis::temporal::TfBlkEdges;
    using analysis::temporal::TfCtx;
    using analysis::temporal::TfSubpelSearchParams;
    using analysis::temporal::checkPosition;
    CpFixture fx(false);
    UnipredRecorder rec;
    TfCtx ctx{};

    // (a) subpel_pel_mode >= 2 with a diagonal candidate: the reference's
    // :1436-1438 early return.
    TfSubpelSearchParams sp{};
    sp.subpelPelMode = 2;
    sp.xd = -1;
    sp.yd = 1;
    sp.bsize = 64;
    std::uint64_t bestDist = 1000;
    std::int16_t bestMvX = 7, bestMvY = -9;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    CHECK(rec.mvXs.empty());
    CHECK(bestDist == 1000);

    // (b) best_dist == 0 cannot be beaten: :1441-1443.
    sp.subpelPelMode = 1;
    bestDist = 0;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    CHECK(rec.mvXs.empty());
    CHECK(bestDist == 0);

    // (c) the subpel early-exit: dist < (bsize^2 * th) << is_highbd.
    // bsize 64: 4096 * 2 = 8192; bestDist 8000 -> return.
    ctx.tfSubpelEarlyExitTh = 2;
    sp.subpelPelMode = 1;
    sp.xd = 0;
    sp.yd = 0;
    bestDist = 8000;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    CHECK(rec.mvXs.empty());
    CHECK(bestDist == 8000);

    // (d) same threshold, dist at the bound: the search proceeds.
    bestDist = 8192;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    REQUIRE(rec.mvXs.size() == 1);
    CHECK(rec.mvXs[0] == 0);
    CHECK(rec.mvYs[0] == 0);
    CHECK(rec.clips[0] == 0);  // xd == 0 && yd == 0 -> subsampling_shift = 0
    // (e) the tie: probe the candidate's exact distortion, then re-offer it
    // as bestDist - the strict-< update must keep the OLD mv.
    std::uint64_t probe = ~0ull;
    std::int16_t px = 0, py = 0;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &probe, &px, &py);
    const std::uint64_t candDist = probe;
    REQUIRE(candDist != ~0ull);
    bestDist = candDist;
    bestMvX = 7;
    bestMvY = -9;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    CHECK(bestMvX == 7);
    CHECK(bestMvY == -9);
    CHECK(bestDist == candDist);
}

TEST_CASE("l9 temporal checkPosition mv resolution clip and strict improvement") {
    using analysis::temporal::TfBlkEdges;
    using analysis::temporal::TfCtx;
    using analysis::temporal::TfSubpelSearchParams;
    using analysis::temporal::checkPosition;
    CpFixture fx(false);
    UnipredRecorder rec;
    TfCtx ctx{};
    ctx.tfSubpelEarlyExitTh = 0;  // the gate off

    TfSubpelSearchParams sp{};
    sp.subpelPelMode = 1;
    sp.mvX = 41;
    sp.mvY = -13;
    sp.xd = -2;
    sp.yd = 2;
    sp.bsize = 64;
    sp.subsamplingShift = 1;
    std::uint64_t bestDist = ~0ull;
    std::int16_t bestMvX = 0, bestMvY = 0;
    // Seed a FIXED distortion via the wall stand-in: the caller writes the
    // pred block; the recorder here only records, so the distortion comes
    // from the fixture's pred/src - deterministic.
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    REQUIRE(rec.mvXs.size() == 1);
    CHECK(rec.mvXs[0] == 39);   // mv_x + xd
    CHECK(rec.mvYs[0] == -11);  // mv_y + yd
    CHECK(rec.clips[0] == 0);   // xd != 0 -> clip 0 even with shift 1
    // The candidate lost (dist >= ~0 seeded MAX means it won) - check the
    // mv bookkeeping.
    CHECK(bestMvX == 39);
    CHECK(bestMvY == -11);
    CHECK(bestDist < ~0ull);
}

TEST_CASE("l9 temporal checkPosition bsize mapping selects the landed variance") {
    using analysis::temporal::TfBlkEdges;
    using analysis::temporal::TfCtx;
    using analysis::temporal::TfSubpelSearchParams;
    using analysis::temporal::checkPosition;
    using analysis::variance8x4;
    using analysis::variance16x8;
    using analysis::variance32x16;
    using analysis::variance32x32;
    using analysis::variance64x32;
    using analysis::variance32x16;
    using analysis::variance64x64;
    using analysis::temporal::variance8x8TwoBuf;
    using analysis::temporal::variance16x16TwoBuf;
    CpFixture fx(false);
    UnipredRecorder rec;
    TfCtx ctx{};
    ctx.tfSubpelEarlyExitTh = 0;

    // For each (bsize, shift) the port's distortion must equal the landed
    // instance the reference's fn_ptr dispatch names, evaluated at the same
    // pointers and doubled strides.
    struct MapCase {
        std::uint32_t bsize;
        std::uint8_t shift;
        std::uint32_t (*vf)(const std::uint8_t*, int, const std::uint8_t*, int, std::uint32_t*);
    };
    const MapCase cases[8] = {
        {64, 0, variance64x64}, {64, 1, variance64x32}, {32, 0, variance32x32}, {32, 1, variance32x16},
        {16, 0, variance16x16TwoBuf}, {16, 1, variance16x8},  {8, 0, variance8x8TwoBuf},    {8, 1, variance8x4},
    };
    for (const auto& mc : cases) {
        TfSubpelSearchParams sp{};
        sp.subpelPelMode = 1;
        sp.bsize = mc.bsize;
        sp.subsamplingShift = mc.shift;
        std::uint64_t bestDist = ~0ull;
        std::int16_t bestMvX = 0, bestMvY = 0;
        checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                      fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
        std::uint32_t sse = 0;
        const std::uint8_t* predPtr = fx.pred[0] + mc.bsize * 0 * fx.stridePred[0] + mc.bsize * 0;
        const std::uint8_t* srcPtr = fx.src[0] + mc.bsize * 0 * fx.strideSrc[0] + mc.bsize * 0;
        std::uint64_t expect = static_cast<std::uint64_t>(mc.vf(predPtr, fx.stridePred[0] << mc.shift, srcPtr,
                                                                fx.strideSrc[0] << mc.shift, &sse))
            << mc.shift;
        CHECK(bestDist == expect);
    }

    // With idx (1, 1) the pointers advance by bsize: verify one geometry at
    // the nonzero quadrant.
    TfSubpelSearchParams sp{};
    sp.subpelPelMode = 1;
    sp.bsize = 16;
    sp.idxX = 1;
    sp.idxY = 1;
    std::uint64_t bestDist = ~0ull;
    std::int16_t bestMvX = 0, bestMvY = 0;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    std::uint32_t sse = 0;
    const std::uint8_t* predPtr = fx.pred[0] + 16 * 1 * fx.stridePred[0] + 16 * 1;
    const std::uint8_t* srcPtr = fx.src[0] + 16 * 1 * fx.strideSrc[0] + 16 * 1;
    std::uint64_t expect = static_cast<std::uint64_t>(variance16x16TwoBuf(predPtr, fx.stridePred[0], srcPtr,
                                                                          fx.strideSrc[0], &sse));
    CHECK(bestDist == expect);
}

TEST_CASE("l9 temporal checkPosition hbd dispatch matches the HIGHBD_VAR instances") {
    using analysis::temporal::TfBlkEdges;
    using analysis::temporal::TfCtx;
    using analysis::temporal::TfSubpelSearchParams;
    using analysis::temporal::checkPosition;
    using analysis::temporal::highbd10Var64x64;
    using analysis::temporal::highbd10Var64x32;
    using analysis::temporal::highbd10Var32x32;
    using analysis::temporal::highbd10Var32x16;
    CpFixture fx(true);
    UnipredRecorder rec;
    TfCtx ctx{};
    ctx.tfSubpelEarlyExitTh = 0;

    struct MapCase {
        std::uint32_t bsize;
        std::uint8_t shift;
        std::uint32_t (*vf)(const std::uint16_t*, int, const std::uint16_t*, int, std::uint32_t*);
    };
    const MapCase cases[4] = {
        {64, 0, highbd10Var64x64}, {64, 1, highbd10Var64x32}, {32, 0, highbd10Var32x32}, {32, 1, highbd10Var32x16},
    };
    for (const auto& mc : cases) {
        TfSubpelSearchParams sp{};
        sp.subpelPelMode = 1;
        sp.bsize = mc.bsize;
        sp.subsamplingShift = mc.shift;
        sp.isHighbd = 1;
        std::uint64_t bestDist = ~0ull;
        std::int16_t bestMvX = 0, bestMvY = 0;
        checkPosition(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                      fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
        std::uint32_t sse = 0;
        const std::uint16_t* predPtr = fx.pred16[0] + mc.bsize * 0 * fx.stridePred[0] + mc.bsize * 0;
        const std::uint16_t* srcPtr = fx.src16[0] + mc.bsize * 0 * fx.strideSrc[0] + mc.bsize * 0;
        std::uint64_t expect = static_cast<std::uint64_t>(mc.vf(predPtr, fx.stridePred[0] << mc.shift, srcPtr,
                                                                fx.strideSrc[0] << mc.shift, &sse))
            << mc.shift;
        CHECK(bestDist == expect);
    }
}

// A11E-S6: tf_subpel_search (temporal_filtering.c:1536-1658). The recorder
// sees every candidate the search offers, so the enumeration is exhaustive:
// with all three modes on, exactly 25 candidates (centre + 8x3 rings) in the
// reference's ring order; with a mode off, its ring disappears.
namespace {

std::vector<std::int16_t> ringMvs(std::int16_t baseX, std::int16_t baseY, int step) {
    std::vector<std::int16_t> xs, ys;
    std::vector<std::int16_t> out;
    const int offs[3] = {-step, 0, step};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            if (offs[i] == 0 && offs[j] == 0) continue;
            out.push_back(static_cast<std::int16_t>(baseX + offs[i]));
            out.push_back(static_cast<std::int16_t>(baseY + offs[j]));
        }
    return out;
}

bool mvSeqEqual(const std::vector<std::int16_t>& got, const std::vector<std::int16_t>& want) {
    if (got.size() != want.size()) return false;
    for (std::size_t i = 0; i < want.size(); ++i)
        if (got[i] != want[i]) return false;
    return true;
}

}  // namespace

TEST_CASE("l9 temporal tfSubpelSearch exhaustive candidate enumeration") {
    using analysis::temporal::TfBlkEdges;
    using analysis::temporal::TfCtx;
    using analysis::temporal::TfSubpelSearchParams;
    using analysis::temporal::tfSubpelSearch;
    CpFixture fx(false);

    // All three modes on: centre + the +-4, +-2, +-1 rings in order.
    TfCtx ctx{};
    ctx.ctrls.halfPelMode = 1;
    ctx.ctrls.quarterPelMode = 1;
    ctx.ctrls.eightPelMode = 1;
    ctx.tfSubpelEarlyExitTh = 0;
    TfSubpelSearchParams sp{};
    sp.bsize = 32;
    UnipredRecorder rec;
    std::uint64_t bestDist = 1ull << 62;
    std::int16_t bestMvX = 10, bestMvY = 20;
    tfSubpelSearch(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                   fx.strideSrc, &bestDist, &bestMvX, &bestMvY);

    std::vector<std::int16_t> want;
    want.push_back(10);  // centre (mv refreshed from best)
    want.push_back(20);
    auto half = ringMvs(10, 20, 4);
    want.insert(want.end(), half.begin(), half.end());
    auto quarter = ringMvs(10, 20, 2);
    want.insert(want.end(), quarter.begin(), quarter.end());
    auto eight = ringMvs(10, 20, 1);
    want.insert(want.end(), eight.begin(), eight.end());
    // Exact check on interleaved (x,y) pairs:
    REQUIRE(rec.mvXs.size() == want.size() / 2);
    for (std::size_t i = 0; i < want.size() / 2; ++i) {
        CHECK(rec.mvXs[i] == want[2 * i]);
        CHECK(rec.mvYs[i] == want[2 * i + 1]);
    }
    // The centre carries the subsampling clip; every ring candidate has
    // xd or yd != 0 -> clip 0.
    CHECK(rec.clips[0] == sp.subsamplingShift);
    for (std::size_t i = 1; i < rec.clips.size(); ++i) CHECK(rec.clips[i] == 0);
    // best stays at the seed (all candidates evaluate to the same fixture
    // distortion, the strict < keeps the first).
    CHECK(bestMvX == 10);
    CHECK(bestMvY == 20);
}

TEST_CASE("l9 temporal tfSubpelSearch mode gating") {
    using analysis::temporal::TfBlkEdges;
    using analysis::temporal::TfCtx;
    using analysis::temporal::TfSubpelSearchParams;
    using analysis::temporal::tfSubpelSearch;
    CpFixture fx(false);
    TfSubpelSearchParams sp{};
    sp.bsize = 16;

    // All modes off: ONLY the centre.
    TfCtx ctx{};
    ctx.tfSubpelEarlyExitTh = 0;
    UnipredRecorder rec;
    std::uint64_t bestDist = 1ull << 62;
    std::int16_t bestMvX = 5, bestMvY = 6;
    tfSubpelSearch(ctx, &sp, UnipredRecorder::call, &rec, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                   fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    CHECK(rec.mvXs.size() == 1);
    CHECK(rec.mvXs[0] == 5);
    CHECK(rec.mvYs[0] == 6);

    // Only the quarter mode: centre + the +-2 ring (8).
    TfCtx ctxQ{};
    ctxQ.ctrls.quarterPelMode = 1;
    ctxQ.tfSubpelEarlyExitTh = 0;
    UnipredRecorder recQ;
    bestDist = 1ull << 62;
    bestMvX = 5;
    bestMvY = 6;
    tfSubpelSearch(ctxQ, &sp, UnipredRecorder::call, &recQ, TfBlkEdges{}, nullptr, nullptr, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                   fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    std::vector<std::int16_t> wantQ;
    wantQ.push_back(5);
    wantQ.push_back(6);
    auto q = ringMvs(5, 6, 2);
    wantQ.insert(wantQ.end(), q.begin(), q.end());
    REQUIRE(recQ.mvXs.size() == wantQ.size() / 2);
    for (std::size_t i = 0; i < wantQ.size() / 2; ++i) {
        CHECK(recQ.mvXs[i] == wantQ[2 * i]);
        CHECK(recQ.mvYs[i] == wantQ[2 * i + 1]);
    }
}

// A11E-S7: the four subpel drivers (temporal_filtering.c:1660-2100). The
// tests run with all subpel modes OFF so each driver issues exactly ONE
// wall call (the centre), which the recorder captures in full: the seeded
// starting MV (the p_best_mv*/hme carriers), the mb-edge carrier, the
// prediction/reference descriptor construction, and the packed interp
// filters.
namespace {

// Full-capture recorder. The seam's TfPicDesc/TfSubpelSearchParams point
// into the drivers' stack locals, so the recorder snapshots the POINTED-TO
// data (the drivers' stack dies when they return).
struct CallRecorder {
    struct Snap {
        std::int16_t mvX, mvY;
        std::uint8_t subsamplingClip;
        std::int32_t mbToTopEdge, mbToBottomEdge, mbToLeftEdge, mbToRightEdge;
        analysis::temporal::TfSubpelSearchParams sp;      // *c.sp
        bool hasPicRef;
        analysis::temporal::TfPicDesc picRef;            // *c.picRef
        analysis::temporal::TfPicDesc prediction;        // *c.prediction
    };
    std::vector<Snap> calls;
    static void call(const analysis::temporal::TfUnipredCall& c, void* ctx) {
        Snap s;
        s.mvX = c.mvX;
        s.mvY = c.mvY;
        s.subsamplingClip = c.subsamplingClip;
        s.mbToTopEdge = c.mbToTopEdge;
        s.mbToBottomEdge = c.mbToBottomEdge;
        s.mbToLeftEdge = c.mbToLeftEdge;
        s.mbToRightEdge = c.mbToRightEdge;
        if (c.sp) s.sp = *c.sp;
        s.hasPicRef = c.picRef != nullptr;
        if (c.picRef) s.picRef = *c.picRef;
        if (c.prediction) s.prediction = *c.prediction;
        static_cast<CallRecorder*>(ctx)->calls.push_back(s);
    }
};

}  // namespace

TEST_CASE("l9 temporal tf64x64SubPelSearch seed edges and descriptors") {
    using namespace analysis::temporal;
    CpFixture fx(false);
    TfCtx ctx{};
    ctx.ctrls.halfPelMode = 0;
    ctx.ctrls.quarterPelMode = 0;
    ctx.ctrls.eightPelMode = 0;
    ctx.ctrls.subSamplingShift = 1;
    ctx.ctrls.use2tap = 0;
    ctx.ctrls.usePred64x64OnlyTh = 5;  // != ~0 -> seed from p_best_mv64x64
    ctx.pBestMv64x64 = (2u << 16) | 0xFFFFu;  // _MVXT = -1, _MVYT = 2
    TfPcs pcs{};
    pcs.miRows = 40;
    pcs.miCols = 40;
    TfPcs pcsRef{};
    TfPicDesc picRef{};
    picRef.yStride = 70;
    picRef.uStride = 36;
    picRef.vStride = 36;
    picRef.border = 12;
    picRef.width = 64;
    picRef.height = 64;
    CallRecorder rec;
    tf64x64SubPelSearch(ctx, pcs, pcsRef, picRef, CallRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src,
                        fx.src16, fx.strideSrc, 128, 64, 1, 8);
    REQUIRE(rec.calls.size() == 1);
    const auto& c = rec.calls[0];
    // Starting MV: _MVXT * 8 = -8, _MVYT * 8 = 16; centre (xd=yd=0).
    CHECK(c.mvX == -8);
    CHECK(c.mvY == 16);
    // Edges: mirow = 64>>2 = 16, micol = 128>>2 = 32.
    CHECK(c.mbToTopEdge == -(16 * 4 * 8));          // -512
    CHECK(c.mbToBottomEdge == ((40 - 16 - 16) * 32));  // 256
    CHECK(c.mbToLeftEdge == -(32 * 4 * 8));         // -1024
    CHECK(c.mbToRightEdge == ((40 - 16 - 32) * 32));   // -256
    // Prediction descriptor: border 0, strides TF_BW / TF_BW>>1.
        CHECK(c.prediction.border == 0);
    CHECK(c.prediction.yStride == 64);
    CHECK(c.prediction.uStride == 32);
    CHECK(c.prediction.yBuffer == fx.predY.data());
    // 8-bit: the reference descriptor IS the caller's.
    CHECK(c.hasPicRef);
    // Interp filters packed: EIGHTTAP_REGULAR both axes = 0.
        CHECK(c.sp.interpFilters == 0u);
    CHECK(c.sp.bsize == 64);
    CHECK(c.sp.puOriginX == 128);
    CHECK(c.sp.puOriginY == 64);
    CHECK(c.subsamplingClip == 1);
}

TEST_CASE("l9 temporal tf64x64SubPelSearch hme seed and hbd reference descriptor") {
    using namespace analysis::temporal;
    CpFixture fx(true);
    TfCtx ctx{};
    ctx.ctrls.halfPelMode = 0;
    ctx.ctrls.quarterPelMode = 0;
    ctx.ctrls.eightPelMode = 0;
    ctx.ctrls.subSamplingShift = 0;
    ctx.ctrls.usePred64x64OnlyTh = 0xFF;  // ~0 -> seed from hme_sc * 8
    ctx.hmeScX = 3;
    ctx.hmeScY = -2;
    TfPcs pcs{};
    pcs.miRows = 32;
    pcs.miCols = 32;
    TfPcs pcsRef{};
    std::vector<std::uint16_t> refY(70 * 70, 200);
    std::vector<std::uint16_t> refU(36 * 36, 100);
    std::vector<std::uint16_t> refV(36 * 36, 150);
    pcsRef.altrefBufferHighbd[0] = refY.data();
    pcsRef.altrefBufferHighbd[1] = refU.data();
    pcsRef.altrefBufferHighbd[2] = refV.data();
    TfPicDesc picRef{};
    picRef.yStride = 70;
    picRef.uStride = 36;
    picRef.vStride = 36;
    picRef.border = 12;
    picRef.width = 64;
    picRef.height = 64;
    CallRecorder rec;
    tf64x64SubPelSearch(ctx, pcs, pcsRef, picRef, CallRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src,
                        fx.src16, fx.strideSrc, 0, 0, 1, 10);
    REQUIRE(rec.calls.size() == 1);
    const auto& c = rec.calls[0];
    CHECK(c.mvX == 24);   // 3 * 8
    CHECK(c.mvY == -16);  // -2 * 8
    // hbd: the reference descriptor is BUILT (offsets into altref).
    REQUIRE(c.hasPicRef);
    CHECK(c.picRef.yBuffer ==
          reinterpret_cast<std::uint8_t*>(refY.data() + 12 + 70 * 12));
    CHECK(c.prediction.yBuffer == reinterpret_cast<std::uint8_t*>(fx.predY16.data()));
}

// A11E-S9: filt_unfilt_dist (temporal_filtering.c:3908-3934) + the
// spatialFullDistortionKernel carry (C_DEFAULT/picture_operators_c.c:53-71).
// The oracle drives the carried kernel DIRECTLY with hand-computed b64
// offsets and compares the averaged sum; the b64-grid clamp (MIN at the
// right/bottom edge) is exercised with a 96x96 aligned picture.
namespace {
std::uint8_t fudVal(unsigned r, unsigned c, bool filt) {
    return static_cast<std::uint8_t>(filt ? (r * 3 + c) & 0xFF : (r * 3 + c + 5) & 0xFF);
}
}  // namespace

TEST_CASE("l9 temporal filtUnfiltDist b64 grid sum matches the carried kernel") {
    using namespace analysis::temporal;
    TfPcs ppcs{};
    ppcs.alignedWidth = 96;
    ppcs.alignedHeight = 96;
    ppcs.b64Size = 64;
    // Strides 100 (4 pad columns).
    std::vector<std::uint8_t> filtBuf(100 * 100), unfiltBuf(100 * 100);
    for (unsigned r = 0; r < 96; ++r)
        for (unsigned c = 0; c < 96; ++c) {
            filtBuf[r * 100 + c] = fudVal(r, c, true);
            unfiltBuf[r * 100 + c] = fudVal(r, c, false);
        }
    TfPicDesc filt{};
    filt.yBuffer = filtBuf.data();
    filt.yStride = 100;
    TfPicDesc unfilt{};
    unfilt.yBuffer = unfiltBuf.data();
    unfilt.yStride = 100;

    const std::uint32_t got = filtUnfiltDist(ppcs, filt, unfilt);

    // Oracle: the grid is 2x2; the (1,*) and (*,1) blocks clamp to 32.
    std::uint64_t dist = 0;
    const std::uint32_t origins[2] = {0, 64};
    for (unsigned ry = 0; ry < 2; ++ry)
        for (unsigned rx = 0; rx < 2; ++rx) {
            const std::uint32_t w = (96 - origins[rx]) < 64 ? (96 - origins[rx]) : 64;
            const std::uint32_t h = (96 - origins[ry]) < 64 ? (96 - origins[ry]) : 64;
            dist += spatialFullDistortionKernel(filtBuf.data(), origins[ry] * 100 + origins[rx], 100, unfiltBuf.data(),
                                                static_cast<std::int32_t>(origins[ry] * 100 + origins[rx]), 100, w, h);
        }
    CHECK(got == static_cast<std::uint32_t>(dist / 4));

    // A full-64x64 single block: the average divides by 1.
    TfPcs one{};
    one.alignedWidth = 64;
    one.alignedHeight = 64;
    one.b64Size = 64;
    const std::uint32_t gotOne = filtUnfiltDist(one, filt, unfilt);
    CHECK(gotOne == static_cast<std::uint32_t>(spatialFullDistortionKernel(filtBuf.data(), 0, 100, unfiltBuf.data(), 0, 100, 64, 64)));

    // Identical pictures distort to 0.
    TfPicDesc same{};
    same.yBuffer = filtBuf.data();
    same.yStride = 100;
    CHECK(filtUnfiltDist(one, filt, same) == 0);
}

// A11E-S10: init_temporal_filtering's pure setup
// (temporal_filtering.c:3937-4104 minus the parked walls).
TEST_CASE("l9 temporal initPrelude ctrls copy chroma derivation and mv-dist clip") {
    using namespace analysis::temporal;
    TfCtx ctx{};
    TfPcs centre{};
    centre.ctrls.chromaLvl = 2;
    centre.ctrls.subSamplingShift = 1;
    centre.ctrls.refFrameFactor = 2;
    centre.pastAltrefNframes = 3;
    centre.futureAltrefNframes = 1;  // the window is 3 + 1 + 1 = 5
    centre.alignedWidth = 1280;
    centre.alignedHeight = 700;
    // Luma noise below both chroma -> high_chroma_noise_lvl true.
    centre.noiseLevelsLog1pFp16[0] = 100;
    centre.noiseLevelsLog1pFp16[1] = 200;
    centre.noiseLevelsLog1pFp16[2] = 150;
    TfPicDesc pics[5];
    for (int i = 0; i < 5; ++i) centre.enhancedUnscaledPic = &pics[i];  // (unused here)
    TfPicDesc* list[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    TfPcs pcsList[5];
    for (int i = 0; i < 5; ++i) pcsList[i].enhancedUnscaledPic = &pics[i];
    (void)list;

    const auto out = initTemporalFilteringPrelude(ctx, centre, 8, list, pcsList, 5);
    // tf_ctrls copied verbatim from the centre pcs.
    CHECK(ctx.ctrls.chromaLvl == 2);
    CHECK(ctx.ctrls.subSamplingShift == 1);
    CHECK(ctx.ctrls.refFrameFactor == 2);
    // chroma_lvl == 2 && high_chroma_noise_lvl -> tf_chroma = 1.
    CHECK(ctx.tfChroma == 1);
    // index_center = past_altref_nframes; 8-bit -> not highbd.
    CHECK(out.indexCenter == 3);
    CHECK(out.isHighbd == false);
    // The tot counters reset.
    CHECK(ctx.tfTotHorzBlks == 0);
    CHECK(ctx.tfTotVertBlks == 0);
    // CLIP3(64, 450, MIN(700, 1280) - 150) = 550 -> 450.
    CHECK(ctx.tfMvDistTh == 450);
    // The list build: pcs_list[i]->enhanced_unscaled_pic.
    for (int i = 0; i < 5; ++i) CHECK(list[i] == &pics[i]);

    // The other chroma branches.
    TfCtx ctx2{};
    TfPcs centre2 = centre;
    centre2.ctrls.chromaLvl = 1;
    const auto out2 = initTemporalFilteringPrelude(ctx2, centre2, 8, list, pcsList, 5);
    CHECK(ctx2.tfChroma == 1);
    TfCtx ctx3{};
    TfPcs centre3 = centre;
    centre3.ctrls.chromaLvl = 2;
    centre3.noiseLevelsLog1pFp16[0] = 500;  // luma dominates
    const auto out3 = initTemporalFilteringPrelude(ctx3, centre3, 8, list, pcsList, 5);
    CHECK(ctx3.tfChroma == 0);
    TfCtx ctx4{};
    TfPcs centre4 = centre3;
    centre4.ctrls.chromaLvl = 0;
    const auto out4 = initTemporalFilteringPrelude(ctx4, centre4, 8, list, pcsList, 5);
    CHECK(ctx4.tfChroma == 0);
    // mv-dist clip lower band: MIN - 150 < 64 -> 64.
    TfCtx ctx5{};
    TfPcs centre5 = centre;
    centre5.alignedWidth = 200;
    centre5.alignedHeight = 100;
    const auto out5 = initTemporalFilteringPrelude(ctx5, centre5, 8, list, pcsList, 5);
    CHECK(ctx5.tfMvDistTh == 64);
    // mv-dist clip mid band: unclamped.
    TfCtx ctx6{};
    TfPcs centre6 = centre;
    centre6.alignedWidth = 400;
    centre6.alignedHeight = 400;
    const auto out6 = initTemporalFilteringPrelude(ctx6, centre6, 8, list, pcsList, 5);
    CHECK(ctx6.tfMvDistTh == 250);
    // hbd: encoder_bit_depth 10.
    TfCtx ctx7{};
    const auto out7 = initTemporalFilteringPrelude(ctx7, centre, 10, list, pcsList, 5);
    CHECK(out7.isHighbd == true);
}

TEST_CASE("l9 temporal tfSaveBuffersDecision dispatch matrix") {
    using analysis::temporal::tfSaveBuffersDecision;
    // psnr wins over everything.
    CHECK(tfSaveBuffersDecision(true, false, 0, 0, 0, 1) == 1);
    CHECK(tfSaveBuffersDecision(false, true, 0, 0, 0, 1) == 1);
    // superres recode: mode AUTO (4) AND search DUAL(1)/ALL(0) AND kf(0)/arf(3).
    CHECK(tfSaveBuffersDecision(false, false, 4, 1, 0, 0) == 1);
    CHECK(tfSaveBuffersDecision(false, false, 4, 0, 3, 0) == 1);
    // superres AUTO but wrong search type / wrong frame type: no recode.
    CHECK(tfSaveBuffersDecision(false, false, 4, 2, 0, 0) == 0);
    CHECK(tfSaveBuffersDecision(false, false, 4, 1, 1, 0) == 0);   // LF update
    CHECK(tfSaveBuffersDecision(false, false, 0, 1, 0, 0) == 0);   // mode not AUTO
    // Otherwise an I-slice saves Y only.
    CHECK(tfSaveBuffersDecision(false, false, 0, 0, 0, 1) == 2);
    CHECK(tfSaveBuffersDecision(false, false, 0, 0, 3, 1) == 2);
    // Non-I slice with nothing set: none.
    CHECK(tfSaveBuffersDecision(false, false, 0, 0, 0, 0) == 0);
}

TEST_CASE("l9 temporal tfSegAccStep accumulation and completion gate") {
    using analysis::temporal::tfSegAccStep;
    std::uint16_t segAcc = 2;
    std::uint32_t totH = 100, totV = 50;
    const bool done = tfSegAccStep(segAcc, 4, totH, totV, 7, 3);
    CHECK(segAcc == 3);
    CHECK(totH == 107);
    CHECK(totV == 53);
    CHECK(done == false);
    const bool done2 = tfSegAccStep(segAcc, 4, totH, totV, 1, 1);
    CHECK(segAcc == 4);
    CHECK(done2 == true);
}



// A11E-S11a: the tf-strength chain (temporal_filtering.c:2665-2815). The
// RC carries are diff-verified against the reference files parsed at test
// time (the RC1 runtime diff-verify pattern; the PAIRED-METRIC CAVEAT:
// transcription, not algorithm).
TEST_CASE("l9 temporal RC carries diff-verify against the reference files") {
    using analysis::temporal::tfConvertQindexToQFp8;
    using analysis::temporal::tfComputeQdeltaFp;
    // Parse the 8-bit ac_qlookup_QTX row out of inv_transforms.c. The
    // reference root is a compile definition (ctest's CWD is the build
    // dir).
    std::vector<int> ref;
    std::ifstream f(TF_REFERENCE_ROOT "/third_party/SVT-AV1/Source/Lib/Codec/inv_transforms.c");
    REQUIRE(f.good());
    std::string line;
    bool inArr = false;
    while (std::getline(f, line)) {
        if (line.find("ac_qlookup_QTX[") != std::string::npos) {
            inArr = true;
            continue;
        }
        if (inArr) {
            if (line.find("};") != std::string::npos) break;
            std::regex re("\\d+");
            auto begin = std::sregex_iterator(line.begin(), line.end(), re);
            for (auto it = begin; it != std::sregex_iterator(); ++it) ref.push_back(std::stoi(it->str()));
        }
    }
    REQUIRE(ref.size() == 256);
    // The port's row is visible through the fp8 conversion: for every
    // qindex, convertQindexToQFp8(q, 8) >> 6 == ref[q].
    for (int q = 0; q < 256; ++q) {
        CHECK((tfConvertQindexToQFp8(q, 8) >> 6) == ref[q]);
    }
    // The 10/12-bit rows are the -1 branch (the RC2 pin); the fp8 wrapper
    // shifts the -1 (the reference's own (int32_t)(-1) << 4/<<3 form).
    CHECK(tfConvertQindexToQFp8(64, 10) == -16);
    CHECK(tfConvertQindexToQFp8(64, 12) == -8);
    // compute_qdelta_fp: identity target gives 0.
    CHECK(tfComputeQdeltaFp(tfConvertQindexToQFp8(100, 8), tfConvertQindexToQFp8(100, 8), 8) == 0);
    // A lower target gives a negative delta (target q < start q).
    CHECK(tfComputeQdeltaFp(tfConvertQindexToQFp8(100, 8), tfConvertQindexToQFp8(50, 8), 8) < 0);
}

TEST_CASE("l9 temporal tfStrengthCalculation decay bands and KF zeroing") {
    using namespace analysis::temporal;
    TfStrengthIn in{};
    in.vqSharpnessTf = 0;
    in.calculateVariance = 1;
    in.qp = 50;  // quantizer_to_qindex[50] = 200 (the index range is 0..63)
    in.enableTf = 1;
    in.tfStrength = 3;
    in.isNoiseLevel = 1;
    in.picAvgVariance = 500;  // < VQ_PIC_AVG_VARIANCE_TH
    in.sliceType = 1;         // I_SLICE
    in.isRef = true;
    in.idrFlag = true;
    in.temporalLayerIndex = 0;
    in.hierarchicalLevels = 4;
    in.filtToUnfiltDiff = 0;
    in.frameUpdateType = 0;  // KF
    std::int32_t noiseLevels[3] = {100, 50, 50};

    // vq path off (sharpness 0): decay_control = 3/6/6, I-slice so no
    // ratio boost. n_decay = 3 * (45875 + 100) >> 6.
    TfCtx ctx{};
    ctx.tf64x64BlockError = 1;  // adaptive shift floor
    std::int32_t nDecay = 0;
    tfStrengthCalculation(ctx, in, noiseLevels, &nDecay);
    CHECK(nDecay == (3 * (45875 + 100)) / 64);
    // tfChroma 0: only the luma decay is written (the landed carrier).
    CHECK(ctx.tfDecayFactorFp16[0] != 0);
    CHECK(ctx.tfDecayFactorFp16[1] == 0);
    CHECK(ctx.tfDecayFactorFp16[2] == 0);

    // The vq path on: decay_control = 1/1/1 (and the ratio boost branch
    // at a non-I slice with a big filt_to_unfilt_diff).
    in.vqSharpnessTf = 0;
    in.sliceType = 0;  // not I_SLICE
    in.filtToUnfiltDiff = 100000;
    TfCtx ctxVq{};
    ctxVq.tf64x64BlockError = 1;
    ctxVq.tfChroma = 1;
    tfStrengthCalculation(ctxVq, in, noiseLevels, &nDecay);
    // non-I: ratio = 100000*100/100 = 100000 > 150 -> decay_control[0] = 4
    CHECK(nDecay == (4 * (45875 + 100)) / 64);
    CHECK(ctxVq.tfDecayFactorFp16[1] != 0);
    in.sliceType = 1;
    in.filtToUnfiltDiff = 0;

    // The ratio band: ratio 200 (in (150, 15000]) boosts; ratio 100 does
    // not. nl[0] = 100: filtToUnfiltDiff 200 -> ratio 2... the ratio is
    // (diff * 100) / nl: diff 20000 -> ratio 20000; use diff 200 -> 200.
    in.sliceType = 0;
    in.filtToUnfiltDiff = 200;
    TfCtx ctxR1{};
    ctxR1.tf64x64BlockError = 1;
    tfStrengthCalculation(ctxR1, in, noiseLevels, &nDecay);
    CHECK(nDecay == (4 * (45875 + 100)) / 64);  // 200 > 150 boosts
    in.filtToUnfiltDiff = 100;                  // ratio 100
    TfCtx ctxR2{};
    ctxR2.tf64x64BlockError = 1;
    tfStrengthCalculation(ctxR2, in, noiseLevels, &nDecay);
    CHECK(nDecay == (3 * (45875 + 100)) / 64);  // no boost
    in.sliceType = 1;
    in.filtToUnfiltDiff = 0;

    // The q-chain: qp 100 -> worst 220 -> q_val_fp8 = ac[220]<<6; offset 0
    // (idr) -> target = q - q*76/100 (hierarchical_levels<=4 row 0? No:
    // idr -> offset_idx 0 -> percents[h<=4][0] = 75).
    // active_best = 220 + delta(q, q*25/100).

    // KF zeroing: enable_tf>1, adaptive+1 == 14 -> impossible here; use
    // the tf_strength path: enable_tf = 1, tf_strength = 0 -> shift 14.
    in.enableTf = 1;
    in.tfStrength = 0;
    TfCtx ctxKf{};
    ctxKf.tf64x64BlockError = 1;
    tfStrengthCalculation(ctxKf, in, noiseLevels, &nDecay);
    CHECK(ctxKf.tfDecayFactorFp16[0] == 0);
    CHECK(ctxKf.tfDecayFactorFp16[1] == 0);
    CHECK(ctxKf.tfDecayFactorFp16[2] == 0);

    // The same shift at a non-KF update: decay factors computed.
    in.frameUpdateType = 3;  // ARF
    TfCtx ctxArf{};
    ctxArf.tf64x64BlockError = 1;
    tfStrengthCalculation(ctxArf, in, noiseLevels, &nDecay);
    CHECK(ctxArf.tfDecayFactorFp16[0] != 0);
}

TEST_CASE("l9 temporal tf32x32SubPelSearch idx quadrant seeding") {
    using namespace analysis::temporal;
    CpFixture fx(false);
    TfCtx ctx{};
    ctx.ctrls.halfPelMode = 0;
    ctx.ctrls.quarterPelMode = 0;
    ctx.ctrls.eightPelMode = 0;
    ctx.ctrls.subSamplingShift = 1;
    ctx.idx32x32 = 2;  // idx_x = 0, idx_y = 1
    for (int i = 0; i < 4; ++i) ctx.pBestMv32x32[i] = ((i + 1) << 16) | (0xFFFEu - i);
    TfPcs pcs{};
    pcs.miRows = 48;
    pcs.miCols = 48;
    TfPcs pcsRef{};
    TfPicDesc picRef{};
    picRef.yStride = 70;
    picRef.uStride = 36;
    picRef.vStride = 36;
    picRef.border = 12;
    picRef.width = 64;
    picRef.height = 64;
    CallRecorder rec;
    tf32x32SubPelSearch(ctx, pcs, pcsRef, picRef, CallRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src,
                        fx.src16, fx.strideSrc, 96, 160, 1, 8);
    REQUIRE(rec.calls.size() == 1);
    const auto& c = rec.calls[0];
    // mv[2] = (x = 0xFFFC = -4 -> *8 = -32, y = 3 -> *8 = 24).
    CHECK(c.mvX == -32);
    CHECK(c.mvY == 24);
    // pu = sb + idx*32: (96, 160+32=192); mirow = 192>>2 = 48, micol = 96>>2 = 24.
    CHECK(c.sp.puOriginX == 96);
    CHECK(c.sp.puOriginY == 192);
    CHECK(c.mbToTopEdge == -(48 * 32));
    CHECK(c.mbToBottomEdge == ((48 - 8 - 48) * 32));   // -256
    CHECK(c.mbToLeftEdge == -(24 * 32));
    CHECK(c.mbToRightEdge == ((48 - 8 - 24) * 32));    // 512
    CHECK(c.sp.bsize == 32);
    CHECK(c.sp.idxX == 0);
    CHECK(c.sp.idxY == 1);
    CHECK(c.sp.localOriginX == 0);
    CHECK(c.sp.localOriginY == 32);
    // The seeded slot was idx 2; the value-init carrier's other slots were
    // never touched by this call.
    CHECK(ctx.tf32x32BlockError[2] != 2147483647u);
    CHECK(ctx.tf32x32BlockError[0] == 0);
    CHECK(ctx.tf32x32BlockError[1] == 0);
    CHECK(ctx.tf32x32BlockError[3] == 0);
}

TEST_CASE("l9 temporal tf16x16SubPelSearch four-quadrant walk") {
    using namespace analysis::temporal;
    CpFixture fx(false);
    TfCtx ctx{};
    ctx.ctrls.halfPelMode = 0;
    ctx.ctrls.quarterPelMode = 0;
    ctx.ctrls.eightPelMode = 0;
    ctx.ctrls.subSamplingShift = 1;
    ctx.idx32x32 = 1;
    for (int i = 0; i < 16; ++i) ctx.pBestMv16x16[i] = static_cast<std::uint32_t>((i * 3) << 16 | (i * 7 + 1));
    TfPcs pcs{};
    pcs.miRows = 40;
    pcs.miCols = 40;
    TfPcs pcsRef{};
    TfPicDesc picRef{};
    picRef.yStride = 70;
    picRef.uStride = 36;
    picRef.vStride = 36;
    picRef.border = 12;
    picRef.width = 64;
    picRef.height = 64;
    CallRecorder rec;
    tf16x16SubPelSearch(ctx, pcs, pcsRef, picRef, CallRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src,
                        fx.src16, fx.strideSrc, 64, 32, 1, 8);
    // Four subpel searches, one per 16x16 quadrant.
    REQUIRE(rec.calls.size() == 4);
    for (unsigned k = 0; k < 4; ++k) {
        const std::uint32_t puIndex = idx32x32ToIdx16x16[1][k];
        const std::uint32_t idxY = subblockXy16x16[puIndex][0];
        const std::uint32_t idxX = subblockXy16x16[puIndex][1];
        const std::uint32_t mvIndex = tab16x16[puIndex];
        const auto& c = rec.calls[k];
        CHECK(c.sp.puOriginX == 64 + idxX * 16);
        CHECK(c.sp.puOriginY == 32 + idxY * 16);
        CHECK(c.sp.idxX == idxX);
        CHECK(c.sp.idxY == idxY);
        // Seed: (x = (i*7+1), y = i*3) each *8, low 16 signed.
        const std::int16_t wantX = static_cast<std::int16_t>(mvIndex * 7 + 1);
        const std::int16_t wantY = static_cast<std::int16_t>(mvIndex * 3);
        CHECK(c.mvX == static_cast<std::int16_t>(wantX * 8));
        CHECK(c.mvY == static_cast<std::int16_t>(wantY * 8));
        CHECK(ctx.tf16x16BlockError[4 + k] != 2147483647ull);
    }
    // Only idx_32x32 = 1's four slots were seeded; slots 0-3 were never
    // written by this call.
    for (int slot = 0; slot < 4; ++slot) CHECK(ctx.tf16x16BlockError[slot] == 0ull);
}

TEST_CASE("l9 temporal tf8x8SubPelSearch sixteen-quadrant walk") {
    using namespace analysis::temporal;
    CpFixture fx(false);
    TfCtx ctx{};
    ctx.ctrls.halfPelMode = 0;
    ctx.ctrls.quarterPelMode = 0;
    ctx.ctrls.eightPelMode = 0;
    ctx.ctrls.subSamplingShift = 0;
    ctx.idx32x32 = 3;
    for (int i = 0; i < 64; ++i) ctx.pBestMv8x8[i] = static_cast<std::uint32_t>((i) << 16 | ((2 * i) + 1));
    TfPcs pcs{};
    pcs.miRows = 64;
    pcs.miCols = 64;
    TfPcs pcsRef{};
    TfPicDesc picRef{};
    picRef.yStride = 70;
    picRef.uStride = 36;
    picRef.vStride = 36;
    picRef.border = 12;
    picRef.width = 64;
    picRef.height = 64;
    CallRecorder rec;
    tf8x8SubPelSearch(ctx, pcs, pcsRef, picRef, CallRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src,
                      fx.src16, fx.strideSrc, 192, 128, 1, 8);
    REQUIRE(rec.calls.size() == 16);
    for (unsigned i16 = 0; i16 < 4; ++i16) {
        for (unsigned i8 = 0; i8 < 4; ++i8) {
            const std::uint32_t puIndex = idx32x32ToIdx8x8[3][i16][i8];
            const std::uint32_t idxY = subblockXy8x8[puIndex][0];
            const std::uint32_t idxX = subblockXy8x8[puIndex][1];
            const std::uint32_t mvIndex = tab8x8[puIndex];
            const auto& c = rec.calls[i16 * 4 + i8];
            CHECK(c.sp.puOriginX == 192 + idxX * 8);
            CHECK(c.sp.puOriginY == 128 + idxY * 8);
            const std::int16_t wantX = static_cast<std::int16_t>(2 * mvIndex + 1);
            const std::int16_t wantY = static_cast<std::int16_t>(mvIndex);
            CHECK(c.mvX == static_cast<std::int16_t>(wantX * 8));
            CHECK(c.mvY == static_cast<std::int16_t>(wantY * 8));
            CHECK(ctx.tf8x8BlockError[3 * 16 + 4 * i16 + i8] != 2147483647ull);
        }
    }
    // Other 32x32 slots untouched (value-init zeros).
    CHECK(ctx.tf8x8BlockError[0] == 0ull);
    CHECK(ctx.tf8x8BlockError[47] == 0ull);
}



// A11E-S8: the inter-prediction drivers (:2102-2424) over the interpred
// seam. The recorder snapshots each call's resolved inputs; the split
// recursion is enumerated over all flag combinations.
namespace {

struct IpRecorder {
    struct Snap {
        // flat value fields (the TfInterpredCall scalars)
        std::int16_t mvX, mvY;
        std::uint32_t interpFilters, bsizeGeom;
        std::uint16_t puOriginX, puOriginY, localOriginX, localOriginY;
        bool tfChroma;
        std::uint8_t encoderBitDepth;
        bool isHighbd;
        // snapshots of the pointees (the drivers' stack dies at return)
        analysis::temporal::TfBlkEdges blkEdges;
        bool hasPicRef;
        analysis::temporal::TfPicDesc picRef;
        analysis::temporal::TfPicDesc prediction;
    };
    std::vector<Snap> calls;
    static void call(const analysis::temporal::TfInterpredCall& c, void* ctx) {
        Snap s;
        s.mvX = c.mvX;
        s.mvY = c.mvY;
        s.interpFilters = c.interpFilters;
        s.bsizeGeom = c.bsizeGeom;
        s.puOriginX = c.puOriginX;
        s.puOriginY = c.puOriginY;
        s.localOriginX = c.localOriginX;
        s.localOriginY = c.localOriginY;
        s.tfChroma = c.tfChroma;
        s.encoderBitDepth = c.encoderBitDepth;
        s.isHighbd = c.isHighbd;
        s.blkEdges = *c.blkEdges;
        s.hasPicRef = c.picRef != nullptr;
        if (c.picRef) s.picRef = *c.picRef;
        s.prediction = *c.prediction;
        static_cast<IpRecorder*>(ctx)->calls.push_back(s);
    }
};

}  // namespace

// A11E-S11b: produce_temporally_filtered_pic's block loop
// (:2816-3166). The integration fixture: a 64x64 picture (one b64 block),
// one past frame + the centre (the segment walk visits exactly one
// non-centre frame), all subpel modes off, and recording seams for the ME
// step, the unipred wall and the interpred wall. The ME stand-in seeds the
// p_best_mv/sad carriers deterministically.
namespace {

struct MeRecorder {
    std::vector<std::int32_t> frameIdx;
    std::vector<std::uint32_t> rows, cols;
    static void call(analysis::temporal::TfCtx& ctx, const analysis::temporal::TfMeStepCall& c, void* me) {
        auto* rec = static_cast<MeRecorder*>(me);
        rec->frameIdx.push_back(c.frameIndex);
        rec->rows.push_back(c.blkRow);
        rec->cols.push_back(c.blkCol);
        // The wall's outputs, seeded deterministically (the reference's ME
        // would fill p_best_mv*/sad).
        ctx.pBestMv32x32[0] = (1u << 16) | 2u;
        ctx.pBestMv32x32[1] = (1u << 16) | 2u;
        ctx.pBestMv32x32[2] = (1u << 16) | 2u;
        ctx.pBestMv32x32[3] = (1u << 16) | 2u;
        ctx.pBestMv16x16[0] = (1u << 16) | 2u;
        for (int i = 1; i < 16; ++i) ctx.pBestMv16x16[i] = (1u << 16) | 2u;
        for (int i = 0; i < 64; ++i) ctx.pBestMv8x8[i] = (1u << 16) | 2u;
        ctx.pBestSad32x32[0] = 400;
        ctx.pBestSad32x32[1] = 400;
        ctx.pBestSad32x32[2] = 400;
        ctx.pBestSad32x32[3] = 400;
        ctx.pBestSad64x64 = 1700;
    }
};

}  // namespace

TEST_CASE("l9 temporal produceTemporallyFilteredPic single block walk") {
    using namespace analysis::temporal;
    using analysis::variance64x64;
    using analysis::variance64x32;
    using analysis::variance32x16;
    // 64x64 4:2:0 picture, stride 68/36.
    const unsigned w = 64, h = 64;
    std::vector<std::uint8_t> picY(68 * 68), picU(36 * 36), picV(36 * 36);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) {
            picY[r * 68 + c] = static_cast<std::uint8_t>((r * 3 + c * 5 + 7) & 0xFF);
        }
    for (unsigned r = 0; r < 32; ++r)
        for (unsigned c = 0; c < 32; ++c) {
            picU[r * 36 + c] = static_cast<std::uint8_t>((r * 3 + c * 5 + 50) & 0xFF);
            picV[r * 36 + c] = static_cast<std::uint8_t>((r * 3 + c * 5 + 90) & 0xFF);
        }
    TfPicDesc pic{};
    pic.yBuffer = picY.data();
    pic.uBuffer = picU.data();
    pic.vBuffer = picV.data();
    pic.yStride = 68;
    pic.uStride = 36;
    pic.vStride = 36;
    pic.width = 64;
    pic.height = 64;
    pic.border = 0;
    std::vector<std::uint8_t> origY(picY.begin(), picY.end());  // the pre-call luma

    TfPcs pcsList[2];
    for (int i = 0; i < 2; ++i) {
        pcsList[i].alignedWidth = 64;
        pcsList[i].alignedHeight = 64;
        pcsList[i].b64Size = 64;
        pcsList[i].noiseLevelsLog1pFp16[0] = 100;
        pcsList[i].noiseLevelsLog1pFp16[1] = 50;
        pcsList[i].noiseLevelsLog1pFp16[2] = 50;
        pcsList[i].ctrls.chromaLvl = 1;
        pcsList[i].ctrls.subSamplingShift = 1;
        pcsList[i].ctrls.refFrameFactor = 1;
        pcsList[i].ctrls.halfPelMode = 0;
        pcsList[i].ctrls.quarterPelMode = 0;
        pcsList[i].ctrls.eightPelMode = 0;
        pcsList[i].ctrls.enable8x8Pred = false;
        pcsList[i].ctrls.usePred64x64OnlyTh = 0;
        pcsList[i].ctrls.predError32x32Th = 0;  // always the split-search path
        pcsList[i].ctrls.useZzBasedFilter = 0;
        pcsList[i].ctrls.use8bitSubpel = 0;
        pcsList[i].pastAltrefNframes = 1;
        pcsList[i].futureAltrefNframes = 0;
        pcsList[i].tfSegmentsColumnCount = 1;
        pcsList[i].tfSegmentsRowCount = 1;
        pcsList[i].tfSegmentsTotalCount = 1;
        pcsList[i].sliceType = 1;  // I_SLICE
        pcsList[i].enhancedUnscaledPic = &pic;
        pcsList[i].tfAhdErrorToCentral = 0;  // gates off
        pcsList[i].tfAvgAhdError = 0;
        pcsList[i].tfAvgLuma = 7;
        pcsList[i].avgLuma = 7;
        for (int rw = 0; rw < 4; ++rw)
            for (int rh = 0; rh < 4; ++rh) pcsList[i].averageIntensityPerRegion[rw][rh] = 100;
    }
    TfPicDesc* list[2] = {&pic, &pic};

    TfCtx ctx{};
    ctx.ctrls = pcsList[1].ctrls;
    ctx.tfChroma = 1;
    // The strength chain runs INSIDE produce_pic now; give it filtering
    // inputs (the same chain the LD test verifies against the landed
    // calculateDecayFactor: qp 100, tf_strength 3, ARF -> decay ~580503).
    pcsList[1].isRef = true;
    pcsList[1].idrFlag = true;
    pcsList[1].temporalLayerIndex = 0;
    pcsList[1].hierarchicalLevels = 4;
    pcsList[1].filtToUnfiltDiff = 0;
    ctx.tfMvDistTh = 450;

    TfProduceIn in{};
    in.pcsList = pcsList;
    in.pcsListCount = 2;
    in.listInputPicturePtr = list;
    in.listCount = 2;
    in.indexCenter = 1;
    in.noiseLevelsLog1pFp16 = pcsList[1].noiseLevelsLog1pFp16;
    in.segmentIndex = 0;
    in.isHighbd = false;
    in.ssX = 1;
    in.ssY = 1;
    in.regionsPerWidth = 4;   // 1x1 trips the reference's own (14*n)/16
    in.regionsPerHeight = 4;  // == 0 threshold quirk and skips everything
    in.encoderBitDepth = 8;
    in.vqSharpnessTf = 0;
    in.calculateVariance = 1;
    in.qp = 50;
    in.enableTf = 0;
    in.tfStrength = 3;
    in.frameUpdateType = 3;  // ARF

    std::vector<std::uint8_t> predictor(kBlkPels * 3, 0);
    // The pred buffer sits 5 below the source: a pred at 0 saturates the
    // exp weight table (expfTabFp16[112]*1000 >> 16 == 0) and an exact
    // pred rounds back to the source under OD_DIVU; -5 at decay 1<<20
    // (weight ~731) moves the rounded average strictly below the source.
    for (unsigned r = 0; r < 64; ++r)
        for (unsigned c = 0; c < 64; ++c) {
            const unsigned v = picY[r * 68 + c];
            predictor[r * 64 + c] = static_cast<std::uint8_t>(v > 5 ? v - 5 : 0);
        }
    for (unsigned r = 0; r < 32; ++r)
        for (unsigned c = 0; c < 32; ++c) {
            const unsigned u = picU[r * 36 + c];
            const unsigned v = picV[r * 36 + c];
            predictor[kBlkPels + r * 32 + c] = static_cast<std::uint8_t>(u > 5 ? u - 5 : 0);
            predictor[2 * kBlkPels + r * 32 + c] = static_cast<std::uint8_t>(v > 5 ? v - 5 : 0);
        }
    std::vector<std::uint32_t> accumulator(kBlkPels * 3, 0);
    std::vector<std::uint16_t> counter(kBlkPels * 3, 0);

    MeRecorder meRec;
    CallRecorder upRec;
    IpRecorder ipRec;

    produceTemporallyFilteredPic(ctx, in, MeRecorder::call, &meRec, CallRecorder::call, &upRec,
                                 IpRecorder::call, &ipRec, predictor.data(), nullptr, accumulator.data(),
                                 counter.data());

    // The segment walk: exactly ONE non-centre frame (frame 0, segment 0).
    REQUIRE(meRec.frameIdx.size() == 1);
    CHECK(meRec.frameIdx[0] == 0);
    CHECK(meRec.rows[0] == 0);
    CHECK(meRec.cols[0] == 0);
    // The subpel dispatch: 64x64 (call 0) + 4x 32x32 (calls 1-4); the
    // 16x16 path is branch-dependent (asserted below).
    REQUIRE(upRec.calls.size() >= 5);
    CHECK(upRec.calls[0].sp.bsize == 64);
    CHECK(upRec.calls[0].sp.puOriginX == 0);
    CHECK(upRec.calls[0].sp.puOriginY == 0);
    for (unsigned k = 1; k < 5; ++k) {
        CHECK(upRec.calls[k].sp.bsize == 32);
        CHECK(upRec.calls[k].sp.puOriginX == ((k % 2) == 1 ? 0 : 32));
        CHECK(upRec.calls[k].sp.puOriginY == (k < 3 ? 0 : 32));
    }
    // The 64x64 error was seeded INT_MAX then updated by the centre
    // candidate: it equals the mefn variance at the fixture's shift 1
    // (BLOCK_64X32 over the doubled strides, << 1).
    {
        std::uint32_t sse = 0;
        const std::uint64_t want =
            static_cast<std::uint64_t>(variance64x32(predictor.data(), 64 << 1, origY.data(), 68 << 1, &sse)) << 1;
        CHECK(ctx.tf64x64BlockError == want);
    }
    // usePred64x64OnlyTh = 0 -> the else path ran; compute the SECOND
    // branch from the landed instances (the reference's own :3030-3031
    // condition over the four 32x32 centre errors).
    std::uint64_t sum32x32 = 0;
    for (unsigned idx = 0; idx < 4; ++idx) {
        const std::uint32_t px = (idx & 1) * 32, py = (idx >> 1) * 32;
        std::uint32_t sse = 0;
        sum32x32 += static_cast<std::uint64_t>(
                        variance32x16(predictor.data() + py * 64 + px, 64 << 1, origY.data() + py * 68 + px, 68 << 1, &sse))
            << 1;
    }
    const bool took64Inter = (ctx.tf64x64BlockError * 14 < sum32x32 * 16) && (ctx.tf64x64BlockError < (1ull << 18));
    if (took64Inter) {
        // The 64x64 inter + convert path: ONE interpred call, the 32x32
        // mvs/errors converted from the 64x64 pair.
        REQUIRE(ipRec.calls.size() == 1);
        CHECK(ipRec.calls[0].bsizeGeom == 0);
        for (int i = 0; i < 4; ++i) {
            CHECK(ctx.tf32x32MvX[i] == ctx.tf64x64MvX);
            CHECK(ctx.tf32x32MvY[i] == ctx.tf64x64MvY);
        }
    } else {
        // The 16x16 subpel path: 16 more unipred calls (bsize 16).
        REQUIRE(upRec.calls.size() == 21);
        for (unsigned k = 5; k < 21; ++k) CHECK(upRec.calls[k].sp.bsize == 16);
        CHECK(ipRec.calls.size() >= 4);
    }
    // The block-plane-wise apply ran (count entries carry the planewise
    // weights).
    CHECK(counter[0] != 0);
    // The final filtered output: the centre block was REPLACED by the
    // weighted average - with pred = src - 2 the output luma sum is
    // strictly below the source's.
    std::uint32_t srcSum = 0, outSum = 0;
    for (unsigned i = 0; i < 64; ++i) {
        srcSum += origY[i];
        outSum += picY[i];
    }
    CHECK(outSum < srcSum);
}

// A11E-S12: produce_temporally_filtered_pic_ld (:3170-3545). Same fixture
// family as S11b; the LD walk runs ONE 64x64 inter prediction per ref
// frame at the ZEROED mv, then the 32x32 fanout and the mefn block-error
// update - no subpel searches.
TEST_CASE("l9 temporal produceTemporallyFilteredPicLd zero-mv walk and 32x32 errors") {
    using namespace analysis::temporal;
    using analysis::variance32x16;
    const unsigned w = 64, h = 64;
    std::vector<std::uint8_t> picY(68 * 68), picU(36 * 36), picV(36 * 36);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) picY[r * 68 + c] = static_cast<std::uint8_t>((r * 3 + c * 5 + 7) & 0xFF);
    for (unsigned r = 0; r < 32; ++r)
        for (unsigned c = 0; c < 32; ++c) {
            picU[r * 36 + c] = static_cast<std::uint8_t>((r * 3 + c * 5 + 50) & 0xFF);
            picV[r * 36 + c] = static_cast<std::uint8_t>((r * 3 + c * 5 + 90) & 0xFF);
        }
    TfPicDesc pic{};
    pic.yBuffer = picY.data();
    pic.uBuffer = picU.data();
    pic.vBuffer = picV.data();
    pic.yStride = 68;
    pic.uStride = 36;
    pic.vStride = 36;
    pic.width = 64;
    pic.height = 64;
    pic.border = 0;
    std::vector<std::uint8_t> origY(picY.begin(), picY.end());

    TfPcs pcsList[2];
    for (int i = 0; i < 2; ++i) {
        pcsList[i].alignedWidth = 64;
        pcsList[i].alignedHeight = 64;
        pcsList[i].b64Size = 64;
        pcsList[i].noiseLevelsLog1pFp16[0] = 100;
        pcsList[i].noiseLevelsLog1pFp16[1] = 50;
        pcsList[i].noiseLevelsLog1pFp16[2] = 50;
        pcsList[i].ctrls.chromaLvl = 1;
        pcsList[i].ctrls.subSamplingShift = 1;
        pcsList[i].ctrls.refFrameFactor = 1;
        pcsList[i].ctrls.use8bitSubpel = 0;
        pcsList[i].ctrls.meExitTh = 77;
        pcsList[i].ctrls.usePred64x64OnlyTh = 9;
        pcsList[i].ctrls.subpelEarlyExitTh = 11;
        pcsList[i].pastAltrefNframes = 1;
        pcsList[i].futureAltrefNframes = 0;
        pcsList[i].tfSegmentsColumnCount = 1;
        pcsList[i].tfSegmentsRowCount = 1;
        pcsList[i].tfSegmentsTotalCount = 1;
        pcsList[i].sliceType = 1;
        pcsList[i].isNoiseLevel = 1;
        pcsList[i].picAvgVariance = 500;
        pcsList[i].enhancedUnscaledPic = &pic;
        pcsList[i].tfAhdErrorToCentral = 0;
        pcsList[i].tfAvgAhdError = 0;
        pcsList[i].tfAvgLuma = 7;
        pcsList[i].avgLuma = 7;
        for (int rw = 0; rw < 4; ++rw)
            for (int rh = 0; rh < 4; ++rh) pcsList[i].averageIntensityPerRegion[rw][rh] = 100;
    }
    TfPicDesc* list[2] = {&pic, &pic};

    TfCtx ctx{};
    ctx.ctrls = pcsList[1].ctrls;
    ctx.tfChroma = 1;

    TfProduceIn in{};
    in.pcsList = pcsList;
    in.pcsListCount = 2;
    in.listInputPicturePtr = list;
    in.listCount = 2;
    in.indexCenter = 1;
    in.noiseLevelsLog1pFp16 = pcsList[1].noiseLevelsLog1pFp16;
    in.segmentIndex = 0;
    in.isHighbd = false;
    in.ssX = 1;
    in.ssY = 1;
    in.regionsPerWidth = 4;
    in.regionsPerHeight = 4;
    in.encoderBitDepth = 8;
    in.vqSharpnessTf = 0;
    in.calculateVariance = 1;
    in.qp = 100;      // > ALT_REF_QP_THRESH: no decrement
    in.enableTf = 0;  // the tf_strength path
    in.tfStrength = 3;
    in.frameUpdateType = 3;  // ARF (non-KF: the decay computes)

    std::vector<std::uint8_t> predictor(kBlkPels * 3, 0);
    for (unsigned r = 0; r < 64; ++r)
        for (unsigned c = 0; c < 64; ++c) {
            const unsigned v = picY[r * 68 + c];
            predictor[r * 64 + c] = static_cast<std::uint8_t>(v > 5 ? v - 5 : 0);
        }
    for (unsigned r = 0; r < 32; ++r)
        for (unsigned c = 0; c < 32; ++c) {
            const unsigned u = picU[r * 36 + c];
            const unsigned v = picV[r * 36 + c];
            predictor[kBlkPels + r * 32 + c] = static_cast<std::uint8_t>(u > 5 ? u - 5 : 0);
            predictor[2 * kBlkPels + r * 32 + c] = static_cast<std::uint8_t>(v > 5 ? v - 5 : 0);
        }
    std::vector<std::uint32_t> accumulator(kBlkPels * 3, 0);
    std::vector<std::uint16_t> counter(kBlkPels * 3, 0);

    MeRecorder meRec;
    IpRecorder ipRec;

    produceTemporallyFilteredPicLd(ctx, in, MeRecorder::call, &meRec, IpRecorder::call, &ipRec, predictor.data(),
                                   nullptr, accumulator.data(), counter.data());

    // One non-centre frame walked.
    REQUIRE(meRec.frameIdx.size() == 1);
    CHECK(meRec.frameIdx[0] == 0);
    // The carrier writes after the wall: the th sets and the resets.
    CHECK(ctx.tfMeExitTh == 77);
    CHECK(ctx.tfUsePred64x64OnlyTh == 9);
    CHECK(ctx.tfSubpelEarlyExitTh == 11);
    CHECK(ctx.hmeScX == 0);
    CHECK(ctx.hmeScY == 0);
    // ONE interpred call at the zeroed 64x64 mv.
    REQUIRE(ipRec.calls.size() == 1);
    CHECK(ipRec.calls[0].mvX == 0);
    CHECK(ipRec.calls[0].mvY == 0);
    CHECK(ipRec.calls[0].bsizeGeom == 0);
    // The 32x32 fanout: all four mvs == the (zeroed) 64x64 mv; the split
    // flags zeroed.
    for (int i = 0; i < 4; ++i) {
        CHECK(ctx.tf32x32MvX[i] == 0);
        CHECK(ctx.tf32x32MvY[i] == 0);
        CHECK(ctx.tf32x32BlockSplitFlag[i] == 0);
    }
    // The 32x32 block errors: the mefn variances at shift 1 (BLOCK_32X16
    // over the doubled strides, << 1).
    for (unsigned idx = 0; idx < 4; ++idx) {
        const std::uint32_t px = (idx & 1) * 32, py = (idx >> 1) * 32;
        std::uint32_t sse = 0;
        const std::uint64_t want =
            static_cast<std::uint64_t>(variance32x16(predictor.data() + py * 64 + px, 64 << 1,
                                                     origY.data() + py * 68 + px, 68 << 1, &sse))
            << 1;
        CHECK(ctx.tf32x32BlockError[idx] == want);
    }
    // The strength chain ran inside: decay_control 3 (qp 100 > 20), the
    // ARF (non-KF) path at tf_strength 3 -> shift 11; verify against the
    // landed calculateDecayFactor driven with the same inputs.
    {
        std::uint32_t wantDecay[3] = {0, 0, 0};
        const std::int32_t nDecay = (3 * (45875 + 100)) / 64;
        calculateDecayFactor(wantDecay, nDecay, 256, 3, 3, 45875, pcsList[1].noiseLevelsLog1pFp16,
                             static_cast<std::uint8_t>(10 + (4 - 3)), true);
        CHECK(ctx.tfDecayFactorFp16[0] == wantDecay[0]);
        CHECK(ctx.tfDecayFactorFp16[1] == wantDecay[1]);
        CHECK(ctx.tfDecayFactorFp16[2] == wantDecay[2]);
    }
    // The output dropped below the source (the pred is 5 below).
    std::uint32_t srcSum = 0, outSum = 0;
    for (unsigned i = 0; i < 64; ++i) {
        srcSum += origY[i];
        outSum += picY[i];
    }
    CHECK(outSum < srcSum);
}

// A11E-S13: pad_and_decimate_filtered_pic (temporal_filtering.c:3735-3774)
// over the landed pad/padding/downsample primitives.
TEST_CASE("l9 temporal padAndDecimateFilteredPic gate padding and downsample") {
    using namespace analysis::temporal;
    using analysis::downsampleFilteringInputPicture;
    using analysis::generatePadding;
    using analysis::padToMinBlkSizeDimensions;
    // 100x72 picture, pad_right 4 / pad_bottom 0: (100-4) % 8 == 0 and
    // (72-0) % 8 == 0 -> the min-blk pad gate is OFF. border 8.
    const unsigned w = 100, h = 72, stride = 116, border = 8;
    const unsigned bufW = stride, bufH = h + 2 * border;
    std::vector<std::uint8_t> picY(bufW * bufH, 0);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) picY[(r + border) * bufW + (c + border)] = static_cast<std::uint8_t>((r + c) & 0xFF);
    TfPicDesc pic{};
    pic.yBuffer = picY.data() + border * bufW + border;  // the content origin
    pic.yStride = static_cast<std::uint16_t>(bufW);
    pic.width = static_cast<std::uint16_t>(w);
    pic.height = static_cast<std::uint16_t>(h);
    pic.border = static_cast<std::uint16_t>(border);

    TfPcs centre{};
    centre.ctrls.chromaLvl = 0;  // luma only
    centre.enableHmeFlag = true;
    centre.enableHmeLevel1Flag = true;
    centre.enableHmeLevel0Flag = true;

    // The quarter/sixteenth targets: quarter 50x36 (border 4, stride 60),
    // sixteenth 25x18 (border 2, stride 32).
    const unsigned qw = 50, qh = 36, qstride = 60, qborder = 4;
    std::vector<std::uint8_t> quarter(qstride * (qh + 2 * qborder), 0xAA);
    TfPicDesc qpic{};
    qpic.yBuffer = quarter.data() + qborder * qstride + qborder;
    qpic.yStride = static_cast<std::uint16_t>(qstride);
    qpic.width = static_cast<std::uint16_t>(qw);
    qpic.height = static_cast<std::uint16_t>(qh);
    qpic.border = static_cast<std::uint16_t>(qborder);
    const unsigned sw = 25, sh = 18, sstride = 32, sborder = 2;
    std::vector<std::uint8_t> sixteenth(sstride * (sh + 2 * sborder), 0xAA);
    TfPicDesc spic{};
    spic.yBuffer = sixteenth.data() + sborder * sstride + sborder;
    spic.yStride = static_cast<std::uint16_t>(sstride);
    spic.width = static_cast<std::uint16_t>(sw);
    spic.height = static_cast<std::uint16_t>(sh);
    spic.border = static_cast<std::uint16_t>(sborder);

    padAndDecimateFilteredPic(centre, pic, 4, 0, qpic, spic);

    // The quarter/sixteenth must match a direct drive of the landed
    // downsample driver on the same (post-padding) input.
    std::vector<std::uint8_t> quarter2(quarter.size(), 0xAA), sixteenth2(sixteenth.size(), 0xAA);
    downsampleFilteringInputPicture(pic.yBuffer, pic.yStride, pic.width, pic.height,
                                    quarter2.data() + qborder * qstride + qborder, qstride, qw, qh, qborder,
                                    sixteenth2.data() + sborder * sstride + sborder, sstride, sw, sh, sborder,
                                    true, false, true, false, true, false);
    CHECK(quarter == quarter2);
    CHECK(sixteenth == sixteenth2);
    // The luma border regenerated: the left border column mirrors the
    // first content column.
    CHECK(picY[(border) * bufW + border - 1] == picY[(border) * bufW + border]);
    CHECK(picY[(border) * bufW + border - 2] == picY[(border) * bufW + border]);

    // The gate ON: width 101 (101 - 4 = 97, % 8 != 0) -> the min-blk pad
    // runs: the (content) right column region gets filled to the 8-multiple.
    const unsigned w2 = 101;
    std::vector<std::uint8_t> picY2(bufW * bufH, 0);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w2; ++c)
            picY2[(r + border) * bufW + (c + border)] = static_cast<std::uint8_t>((r + c) & 0xFF);
    TfPicDesc pic2{};
    pic2.yBuffer = picY2.data() + border * bufW + border;
    pic2.yStride = static_cast<std::uint16_t>(bufW);
    pic2.width = static_cast<std::uint16_t>(w2);
    pic2.height = static_cast<std::uint16_t>(h);
    pic2.border = static_cast<std::uint16_t>(border);
    TfPicDesc q3 = qpic, s3 = spic;
    const std::uint8_t fillVal = 0xAA;
    std::fill(quarter.begin(), quarter.end(), fillVal);
    std::fill(sixteenth.begin(), sixteenth.end(), fillVal);
    padAndDecimateFilteredPic(centre, pic2, 4, 0, q3, s3);
    // padToMinBlkSizeDimensions pads to width 104: the columns 101..103 of
    // the content row now carry the edge pixel (the padInputPicture fill).
    CHECK(picY2[(border) * bufW + border + 101] == picY2[(border) * bufW + border + 100]);
    CHECK(picY2[(border) * bufW + border + 103] == picY2[(border) * bufW + border + 100]);

    // The chroma branch: chroma_lvl 1 regenerates the U/V borders too.
    const unsigned cw = 50, ch = 36, cstride = 60;
    std::vector<std::uint8_t> picU2(cstride * (ch + 2 * border), 0);
    std::vector<std::uint8_t> picV2(cstride * (ch + 2 * border), 0);
    for (unsigned r = 0; r < ch; ++r)
        for (unsigned c = 0; c < cw; ++c) {
            picU2[(r + border) * cstride + (c + border)] = static_cast<std::uint8_t>((r * 2 + c + 37) & 0xFF);
            picV2[(r + border) * cstride + (c + border)] = static_cast<std::uint8_t>((r + c * 2 + 53) & 0xFF);
        }
    TfPicDesc picY3 = pic;
    TfPicDesc picU{};
    picU.yBuffer = picU2.data() + border * cstride + border;
    picU.yStride = static_cast<std::uint16_t>(cstride);
    picU.width = static_cast<std::uint16_t>(cw);
    picU.height = static_cast<std::uint16_t>(ch);
    picU.border = static_cast<std::uint16_t>(border);
    TfPicDesc picV = picU;
    picV.yBuffer = picV2.data() + border * cstride + border;
    // A 4:2:0 picture halves the luma dims into the chroma descriptors.
    TfPicDesc lumaForChroma = pic;
    lumaForChroma.uBuffer = picU.yBuffer;
    lumaForChroma.vBuffer = picV.yBuffer;
    lumaForChroma.uStride = picU.yStride;
    lumaForChroma.vStride = picV.yStride;
    TfPcs centreC{};
    centreC.ctrls.chromaLvl = 1;
    TfPicDesc q4 = qpic, s4 = spic;
    padAndDecimateFilteredPic(centreC, lumaForChroma, 4, 0, q4, s4);
    // The chroma left border mirrors the first content column.
    CHECK(picU2[(border) * cstride + border - 1] == picU2[(border) * cstride + border]);
    CHECK(picV2[(border) * cstride + border - 1] == picV2[(border) * cstride + border]);
}

// A11E-S14: save_src_pic_buffers / save_y_src_pic_buffers
// (temporal_filtering.c:3776-3858 / :3860-3906). The ctor walls are
// parked: the saved descriptor is caller-provided, poison-filled, and the
// copy footprints asserted byte for byte.
TEST_CASE("l9 temporal saveSrcPicBuffers copies and unpack footprints") {
    using namespace analysis::temporal;
    // 4:2:0 (colorFormat 1): ss_x = ss_y = 1. src 40x30 in stride 44/24.
    const unsigned w = 40, h = 30, ys = 44, cs = 24;
    std::vector<std::uint8_t> srcY(ys * h), srcU(cs * (h / 2)), srcV(cs * (h / 2));
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) srcY[r * ys + c] = static_cast<std::uint8_t>((r * 3 + c) & 0xFF);
    for (unsigned r = 0; r < h / 2; ++r)
        for (unsigned c = 0; c < w / 2; ++c) {
            srcU[r * cs + c] = static_cast<std::uint8_t>((r + c * 2) & 0xFF);
            srcV[r * cs + c] = static_cast<std::uint8_t>((r * 2 + c + 9) & 0xFF);
        }
    TfPicDesc src{};
    src.yBuffer = srcY.data();
    src.uBuffer = srcU.data();
    src.vBuffer = srcV.data();
    src.yStride = static_cast<std::uint16_t>(ys);
    src.uStride = static_cast<std::uint16_t>(cs);
    src.vStride = static_cast<std::uint16_t>(cs);
    src.width = static_cast<std::uint16_t>(w);
    src.height = static_cast<std::uint16_t>(h);

    // The saved descriptor (the parked ctor's output): strides 40/20. The
    // chroma buffers carry 15 poison rows of SLACK below the real 15 so a
    // wrong ss_y derivation (copying full-height chroma) fails the poison
    // check instead of corrupting the heap.
    std::vector<std::uint8_t> savY(w * h, 0x5A), savU((w / 2) * h, 0x5A), savV((w / 2) * h, 0x5A);
    TfPicDesc sav{};
    sav.yBuffer = savY.data();
    sav.uBuffer = savU.data();
    sav.vBuffer = savV.data();
    sav.yStride = static_cast<std::uint16_t>(w);
    sav.uStride = static_cast<std::uint16_t>(w / 2);
    sav.vStride = static_cast<std::uint16_t>(w / 2);

    saveSrcPicBuffers(src, sav, src, false, 1 /*EB_YUV420*/);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) CHECK(savY[r * w + c] == srcY[r * ys + c]);
    for (unsigned r = 0; r < h / 2; ++r)
        for (unsigned c = 0; c < w / 2; ++c) {
            CHECK(savU[r * (w / 2) + c] == srcU[r * cs + c]);
            CHECK(savV[r * (w / 2) + c] == srcV[r * cs + c]);
        }
    // The chroma slack rows stay poison (the ss_y footprint).
    for (unsigned r = h / 2; r < h; ++r)
        for (unsigned c = 0; c < w / 2; ++c) {
            CHECK(savU[r * (w / 2) + c] == 0x5A);
            CHECK(savV[r * (w / 2) + c] == 0x5A);
        }

    // The 16-bit unpack path: enhanced bit-inc planes -> the saved ones.
    // The inn stride is y_stride_bit_inc / 4 = 44/4 = 11 bytes per row;
    // the out stride is the saved descriptor's y_stride_bit_inc = 40
    // bytes per row (the per-pixel 2-bit plane).
    const unsigned innStrideY = ys / 4, outStrideY = w;
    const unsigned innStrideU = cs / 4, outStrideU = w / 2;
    std::vector<std::uint8_t> incY(innStrideY * h, 0), incU(innStrideU * (h / 2), 0),
        incV(innStrideU * (h / 2), 0);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < innStrideY; ++c) incY[r * innStrideY + c] = static_cast<std::uint8_t>((r * 7 + c * 3) & 0xFF);
    for (unsigned r = 0; r < h / 2; ++r)
        for (unsigned c = 0; c < innStrideU; ++c) {
            incU[r * innStrideU + c] = static_cast<std::uint8_t>((r + c) & 0xFF);
            incV[r * innStrideU + c] = static_cast<std::uint8_t>((r * 2 + c) & 0xFF);
        }
    TfPicDesc enh = src;
    enh.yBufferBitInc = incY.data();
    enh.uBufferBitInc = incU.data();
    enh.vBufferBitInc = incV.data();
    enh.yStrideBitInc = static_cast<std::uint16_t>(ys);
    enh.uStrideBitInc = static_cast<std::uint16_t>(cs);
    enh.vStrideBitInc = static_cast<std::uint16_t>(cs);
    std::vector<std::uint8_t> savIncY(outStrideY * h, 0x5A), savIncU(outStrideU * (h / 2), 0x5A),
        savIncV(outStrideU * (h / 2), 0x5A);
    sav.yBufferBitInc = savIncY.data();
    sav.uBufferBitInc = savIncU.data();
    sav.vBufferBitInc = savIncV.data();
    sav.yStrideBitInc = static_cast<std::uint16_t>(w);
    sav.uStrideBitInc = static_cast<std::uint16_t>(w / 2);
    sav.vStrideBitInc = static_cast<std::uint16_t>(w / 2);

    saveSrcPicBuffers(src, sav, enh, true, 1 /*EB_YUV420*/);
    // The unpack is the landed analysis::packunpack::unpackCompressed10bit
    // - verify against a direct drive on the Y plane.
    std::vector<std::uint8_t> wantIncY(savIncY.size(), 0x5A);
    analysis::packunpack::unpackCompressed10bit(incY.data(), innStrideY, wantIncY.data(), outStrideY, w, h);
    CHECK(savIncY == wantIncY);
    std::vector<std::uint8_t> wantIncU(savIncU.size(), 0x5A);
    analysis::packunpack::unpackCompressed10bit(incU.data(), innStrideU, wantIncU.data(), outStrideU, w / 2, h / 2);
    CHECK(savIncU == wantIncU);
}

TEST_CASE("l9 temporal saveYSrcPicBuffers luma-only footprint") {
    using namespace analysis::temporal;
    const unsigned w = 24, h = 16, ys = 28;
    std::vector<std::uint8_t> srcY(ys * h);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) srcY[r * ys + c] = static_cast<std::uint8_t>((r + c * 5) & 0xFF);
    TfPicDesc src{};
    src.yBuffer = srcY.data();
    src.yStride = static_cast<std::uint16_t>(ys);
    src.width = static_cast<std::uint16_t>(w);
    src.height = static_cast<std::uint16_t>(h);

    std::vector<std::uint8_t> savY(w * h, 0x5A);
    TfPicDesc sav{};
    sav.yBuffer = savY.data();
    sav.yStride = static_cast<std::uint16_t>(w);
    saveYSrcPicBuffers(src, sav, src, false, 1);
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) CHECK(savY[r * w + c] == srcY[r * ys + c]);
}
TEST_CASE("l9 temporal tf64x64InterPrediction single MULTITAP_SHARP call") {
    using namespace analysis::temporal;
    CpFixture fx(false);
    TfCtx ctx{};
    ctx.tfChroma = 1;
    ctx.tf64x64MvX = 37;
    ctx.tf64x64MvY = -41;
    TfPcs pcs{};
    pcs.miRows = 40;
    pcs.miCols = 40;
    TfPcs pcsRef{};
    TfPicDesc picRef{};
    picRef.yStride = 70;
    picRef.uStride = 36;
    picRef.vStride = 36;
    picRef.border = 12;
    picRef.width = 64;
    picRef.height = 64;
    IpRecorder rec;
    tf64x64InterPrediction(ctx, pcs, pcsRef, picRef, IpRecorder::call, &rec, fx.pred, fx.pred16, 128, 192, 1, 8);
    REQUIRE(rec.calls.size() == 1);
    const auto& c = rec.calls[0];
    CHECK(c.mvX == 37);
    CHECK(c.mvY == -41);
    CHECK(c.bsizeGeom == 0);
    CHECK(c.puOriginX == 128);
    CHECK(c.puOriginY == 192);
    CHECK(c.localOriginX == 0);
    CHECK(c.localOriginY == 0);
    CHECK(c.tfChroma == true);
    // packed filters: MULTITAP_SHARP = 2 both axes.
    CHECK(c.interpFilters == (2u | (2u << 16)));
    // edges: mirow = 192>>2 = 48, micol = 128>>2 = 32.
    CHECK(c.blkEdges.mbToTopEdge == -(48 * 32));
    CHECK(c.blkEdges.mbToBottomEdge == ((40 - 16 - 48) * 32));
    CHECK(c.blkEdges.mbToLeftEdge == -(32 * 32));
    CHECK(c.blkEdges.mbToRightEdge == ((40 - 16 - 32) * 32));
    CHECK(c.hasPicRef);
    CHECK(c.prediction.yStride == 64);
}

TEST_CASE("l9 temporal tf32x32InterPrediction split recursion enumeration") {
    using namespace analysis::temporal;
    CpFixture fx(false);
    TfPcs pcs{};
    pcs.miRows = 40;
    pcs.miCols = 40;
    TfPcs pcsRef{};
    TfPicDesc picRef{};
    picRef.yStride = 70;
    picRef.uStride = 36;
    picRef.vStride = 36;
    picRef.border = 12;
    picRef.width = 64;
    picRef.height = 64;

    // (a) unsplit: ONE 32x32 call with the idx-2 mv at the idx-2 pu.
    TfCtx ctx{};
    ctx.idx32x32 = 2;
    ctx.tfChroma = 0;
    ctx.tf32x32BlockSplitFlag[2] = 0;
    ctx.tf32x32MvX[2] = 11;
    ctx.tf32x32MvY[2] = -3;
    IpRecorder rec;
    tf32x32InterPrediction(ctx, pcs, pcsRef, picRef, IpRecorder::call, &rec, fx.pred, fx.pred16, 256, 320, 1, 8);
    REQUIRE(rec.calls.size() == 1);
    CHECK(rec.calls[0].bsizeGeom == 3);
    CHECK(rec.calls[0].mvX == 11);
    CHECK(rec.calls[0].mvY == -3);
    CHECK(rec.calls[0].puOriginX == 256);
    CHECK(rec.calls[0].puOriginY == 352);  // idx_y = 1 -> +32
    CHECK(rec.calls[0].tfChroma == false);

    // (b) split, 16x16 unsplit: FOUR 16x16 calls.
    TfCtx ctxB{};
    ctxB.idx32x32 = 1;
    ctxB.tfChroma = 1;
    ctxB.tf32x32BlockSplitFlag[1] = 1;
    for (int i = 0; i < 4; ++i) ctxB.tf16x16BlockSplitFlag[1][i] = 0;
    for (int i = 0; i < 4; ++i) {
        ctxB.tf16x16MvX[4 + i] = static_cast<std::int16_t>(100 + i);
        ctxB.tf16x16MvY[4 + i] = static_cast<std::int16_t>(-50 - i);
    }
    IpRecorder recB;
    tf32x32InterPrediction(ctxB, pcs, pcsRef, picRef, IpRecorder::call, &recB, fx.pred, fx.pred16, 64, 96, 1, 8);
    REQUIRE(recB.calls.size() == 4);
    for (unsigned k = 0; k < 4; ++k) {
        const std::uint32_t puIndex = idx32x32ToIdx16x16[1][k];
        const std::uint32_t idxY = subblockXy16x16[puIndex][0];
        const std::uint32_t idxX = subblockXy16x16[puIndex][1];
        const auto& c = recB.calls[k];
        CHECK(c.bsizeGeom == 2);
        CHECK(c.mvX == static_cast<std::int16_t>(100 + k));
        CHECK(c.mvY == static_cast<std::int16_t>(-50 - k));
        CHECK(c.puOriginX == 64 + idxX * 16);
        CHECK(c.puOriginY == 96 + idxY * 16);
        CHECK(c.tfChroma == true);
    }

    // (c) split, one 16x16 split: FOUR 8x8 calls for that quadrant and
    // three 16x16 calls for the others = 7 calls, in idx_16x16 order. The
    // 16x16 split flags live in row 2 while a DIFFERENT pattern is planted
    // in row 0, so a row-index mutation is visible.
    TfCtx ctxC{};
    ctxC.idx32x32 = 2;
    ctxC.tfChroma = 0;
    ctxC.tf32x32BlockSplitFlag[2] = 1;
    ctxC.tf16x16BlockSplitFlag[0][0] = 0;  // poisoned decoy row (idx 2 is read)
    ctxC.tf16x16BlockSplitFlag[0][1] = 1;
    ctxC.tf16x16BlockSplitFlag[0][2] = 1;
    ctxC.tf16x16BlockSplitFlag[0][3] = 1;
    ctxC.tf16x16BlockSplitFlag[2][0] = 1;
    ctxC.tf16x16BlockSplitFlag[2][1] = 0;
    ctxC.tf16x16BlockSplitFlag[2][2] = 0;
    ctxC.tf16x16BlockSplitFlag[2][3] = 0;
    for (int i = 0; i < 64; ++i) {
        ctxC.tf8x8MvX[i] = static_cast<std::int16_t>(200 + i);
        ctxC.tf8x8MvY[i] = static_cast<std::int16_t>(-300 - i);
    }
    for (int i = 0; i < 4; ++i) {
        ctxC.tf16x16MvX[2 * 4 + i] = static_cast<std::int16_t>(20 + i);
        ctxC.tf16x16MvY[2 * 4 + i] = static_cast<std::int16_t>(-30 - i);
    }
    IpRecorder recC;
    tf32x32InterPrediction(ctxC, pcs, pcsRef, picRef, IpRecorder::call, &recC, fx.pred, fx.pred16, 512, 256, 1, 8);
    REQUIRE(recC.calls.size() == 7);
    // Quadrant 0 split -> 4x 8x8 first (slots 32..35, the idx-2 base).
    for (unsigned i8 = 0; i8 < 4; ++i8) {
        const std::uint32_t puIndex = idx32x32ToIdx8x8[2][0][i8];
        const std::uint32_t idxY = subblockXy8x8[puIndex][0];
        const std::uint32_t idxX = subblockXy8x8[puIndex][1];
        const auto& c = recC.calls[i8];
        CHECK(c.bsizeGeom == 1);
        CHECK(c.mvX == static_cast<std::int16_t>(200 + 32 + i8));
        CHECK(c.mvY == static_cast<std::int16_t>(-300 - 32 - i8));
        CHECK(c.puOriginX == 512 + idxX * 8);
        CHECK(c.puOriginY == 256 + idxY * 8);
    }
    // Quadrants 1-3 unsplit -> 16x16.
    for (unsigned q = 1; q < 4; ++q) {
        const std::uint32_t puIndex = idx32x32ToIdx16x16[2][q];
        const std::uint32_t idxY = subblockXy16x16[puIndex][0];
        const std::uint32_t idxX = subblockXy16x16[puIndex][1];
        const auto& c = recC.calls[4 + (q - 1)];
        CHECK(c.bsizeGeom == 2);
        CHECK(c.mvX == static_cast<std::int16_t>(20 + q));
        CHECK(c.mvY == static_cast<std::int16_t>(-30 - q));
        CHECK(c.puOriginX == 512 + idxX * 16);
        CHECK(c.puOriginY == 256 + idxY * 16);
    }
}

TEST_CASE("l9 temporal tf32x32InterPrediction hbd descriptor and geometry tags") {
    using namespace analysis::temporal;
    CpFixture fx(true);
    TfCtx ctx{};
    ctx.idx32x32 = 0;
    ctx.tfChroma = 1;
    ctx.tf32x32BlockSplitFlag[0] = 0;
    ctx.tf32x32MvX[0] = 5;
    ctx.tf32x32MvY[0] = 6;
    TfPcs pcs{};
    pcs.miRows = 32;
    pcs.miCols = 32;
    TfPcs pcsRef{};
    std::vector<std::uint16_t> refY(70 * 70, 210);
    std::vector<std::uint16_t> refU(36 * 36, 110);
    std::vector<std::uint16_t> refV(36 * 36, 160);
    pcsRef.altrefBufferHighbd[0] = refY.data();
    pcsRef.altrefBufferHighbd[1] = refU.data();
    pcsRef.altrefBufferHighbd[2] = refV.data();
    TfPicDesc picRef{};
    picRef.yStride = 70;
    picRef.uStride = 36;
    picRef.vStride = 36;
    picRef.border = 16;
    picRef.width = 64;
    picRef.height = 64;
    IpRecorder rec;
    tf32x32InterPrediction(ctx, pcs, pcsRef, picRef, IpRecorder::call, &rec, fx.pred, fx.pred16, 0, 0, 1, 10);
    REQUIRE(rec.calls.size() == 1);
    const auto& c = rec.calls[0];
    CHECK(c.isHighbd == true);
    CHECK(c.encoderBitDepth == 10);
    CHECK(c.picRef.yBuffer == reinterpret_cast<std::uint8_t*>(refY.data() + 16 + 70 * 16));
    CHECK(c.prediction.yBuffer == reinterpret_cast<std::uint8_t*>(fx.predY16.data()));
}

TEST_CASE("createMeContextAndPictureControl writes the six me_ctx field pairs at two geometries") {
    using namespace analysis::temporal;
    // 1:1 target: create_me_context_and_picture_control
    // (temporal_filtering.c:205-259). NOT an allocator - pure field-init.
    // The carrier fields thread the reference's me_context.h types verbatim:
    // void* alt_ref_reference_ptr (:434), EbMeType me_type (:436, ME_MCTF = 1
    // at :38), uint8_t hme_search_method (:388, FULL_SAD_SEARCH = 1,
    // definitions.h:1806), uint8_t* b64_src_ptr/quarter/sixteenth
    // (:359/:362/:364), uint32_t strides (:360/:363/:365 - the reference
    // widens the descriptor's uint16_t y_stride on assignment). The
    // pa_ref_pic_wrapper reads (:211-212 frame's alt-ref, :216-220 centre's
    // three source buffers) stay with the caller; the #ifdef ARCH_X86_64
    // _mm_prefetch block (:230-244) is a stateless cache hint - omitted as a
    // named deviation, so input_picture_ptr_central's height (its only
    // reader, :233-234) is not threaded.
    std::uint8_t sentinel = 0;

    // Geometry 1: blkRow = 1, blkCol = 2 -> origin (y, x) = (64, 128)
    // (TF_BW/TF_BH = 64, temporal_filtering.h:23-24). Strides: input-central
    // 80, padded 64, quarter 32 (ssX = 1, ssY = 2), sixteenth 16 - all
    // distinct so a swapped or dropped shift/stride moves every offset.
    std::uint8_t padded1[5300] = {};
    std::uint8_t quarter1[1100] = {};
    std::uint8_t sixteenth1[300] = {};
    TfMeSetupCarrier c1{};
    createMeContextAndPictureControl(c1, &sentinel, padded1, 64, quarter1, 32, sixteenth1, 16, 80, 1, 2, 1, 2);
    CHECK(c1.altRefReferencePtr == (void*)&sentinel);  // :211-212
    CHECK(c1.meType == 1);                             // :213 ME_MCTF
    CHECK(c1.hmeSearchMethod == 1);                    // :229 FULL_SAD_SEARCH
    // :226 bufferIndex = 64 * 80 + 128 = 5248.
    CHECK(c1.b64SrcPtr == padded1 + 5248);
    CHECK(c1.b64SrcStride == 64);  // :246
    // :249 bufferIndex = (64 >> 2) * 32 + (128 >> 1) = 512 + 64 = 576.
    CHECK(c1.quarterB64Buffer == quarter1 + 576);
    CHECK(c1.quarterB64BufferStride == 32);  // :252
    // :255 bufferIndex = (64 >> 2) * 16 + (128 >> 2) = 256 + 32 = 288.
    CHECK(c1.sixteenthB64Buffer == sixteenth1 + 288);
    CHECK(c1.sixteenthB64BufferStride == 16);  // :258

    // Geometry 2: the discriminating band - blkRow = 3, blkCol = 5 ->
    // origin (192, 320); ssX = 2, ssY = 1 (swapped vs geometry 1, so a
    // shift swap cannot hide); strides input-central 128, padded 256,
    // quarter 64, sixteenth 32.
    std::uint8_t padded2[25000] = {};
    std::uint8_t quarter2[6300] = {};
    std::uint8_t sixteenth2[1700] = {};
    TfMeSetupCarrier c2{};
    createMeContextAndPictureControl(c2, &sentinel, padded2, 256, quarter2, 64, sixteenth2, 32, 128, 3, 5, 2, 1);
    CHECK(c2.altRefReferencePtr == (void*)&sentinel);
    CHECK(c2.meType == 1);
    CHECK(c2.hmeSearchMethod == 1);
    // :226 bufferIndex = 192 * 128 + 320 = 24896.
    CHECK(c2.b64SrcPtr == padded2 + 24896);
    CHECK(c2.b64SrcStride == 256);
    // :249 bufferIndex = (192 >> 1) * 64 + (320 >> 2) = 6144 + 80 = 6224.
    CHECK(c2.quarterB64Buffer == quarter2 + 6224);
    CHECK(c2.quarterB64BufferStride == 64);
    // :255 bufferIndex = (192 >> 2) * 32 + (320 >> 2) = 1536 + 80 = 1616.
    CHECK(c2.sixteenthB64Buffer == sixteenth2 + 1616);
    CHECK(c2.sixteenthB64BufferStride == 32);
}
