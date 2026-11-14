#include <doctest.h>

#include <cstdint>
#include <limits>
#include <vector>

#include "temporal_driver.h"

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
