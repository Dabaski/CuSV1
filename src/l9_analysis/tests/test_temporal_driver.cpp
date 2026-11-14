#include <doctest.h>

#include <cstdint>
#include <limits>
#include <vector>

#include "temporal_driver.h"
#include "temporal_filter.h"
#include "analysis.h"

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
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    CHECK(rec.mvXs.empty());
    CHECK(bestDist == 1000);

    // (b) best_dist == 0 cannot be beaten: :1441-1443.
    sp.subpelPelMode = 1;
    bestDist = 0;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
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
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    CHECK(rec.mvXs.empty());
    CHECK(bestDist == 8000);

    // (d) same threshold, dist at the bound: the search proceeds.
    bestDist = 8192;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    REQUIRE(rec.mvXs.size() == 1);
    CHECK(rec.mvXs[0] == 0);
    CHECK(rec.mvYs[0] == 0);
    CHECK(rec.clips[0] == 0);  // xd == 0 && yd == 0 -> subsampling_shift = 0
    // (e) the tie: probe the candidate's exact distortion, then re-offer it
    // as bestDist - the strict-< update must keep the OLD mv.
    std::uint64_t probe = ~0ull;
    std::int16_t px = 0, py = 0;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &probe, &px, &py);
    const std::uint64_t candDist = probe;
    REQUIRE(candDist != ~0ull);
    bestDist = candDist;
    bestMvX = 7;
    bestMvY = -9;
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    CHECK(bestMvX == 7);
    CHECK(bestMvY == -9);
    CHECK(bestDist == candDist);
}

TEST_CASE("l9 temporal checkPosition mv resolution clip and strict improvement") {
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
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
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
    using analysis::temporal::TfCtx;
    using analysis::temporal::TfSubpelSearchParams;
    using analysis::temporal::checkPosition;
    using analysis::variance8x4;
    using analysis::variance16x8;
    using analysis::variance32x16;
    using analysis::variance32x32;
    using analysis::variance64x32;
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
        checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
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
    checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
                  fx.strideSrc, &bestDist, &bestMvX, &bestMvY);
    std::uint32_t sse = 0;
    const std::uint8_t* predPtr = fx.pred[0] + 16 * 1 * fx.stridePred[0] + 16 * 1;
    const std::uint8_t* srcPtr = fx.src[0] + 16 * 1 * fx.strideSrc[0] + 16 * 1;
    std::uint64_t expect = static_cast<std::uint64_t>(variance16x16TwoBuf(predPtr, fx.stridePred[0], srcPtr,
                                                                          fx.strideSrc[0], &sse));
    CHECK(bestDist == expect);
}

TEST_CASE("l9 temporal checkPosition hbd dispatch matches the HIGHBD_VAR instances") {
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
        checkPosition(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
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
    tfSubpelSearch(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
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
    tfSubpelSearch(ctx, &sp, UnipredRecorder::call, &rec, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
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
    tfSubpelSearch(ctxQ, &sp, UnipredRecorder::call, &recQ, fx.pred, fx.pred16, fx.stridePred, fx.src, fx.src16,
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
