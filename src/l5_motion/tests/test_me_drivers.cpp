// A3F tests: the ME/HME driver arithmetic of motion_estimation.c /
// me_sad_calculation.c. Every expectation is pinned against an independent
// test-side scalar transcription of the cited reference span (the A3M
// "second independent transcription" oracle discipline); the landed SAD
// kernels are NOT reused by the oracles - the quadrant SADs are recomputed
// scalar-side so a kernel bug cannot hide a walk bug.
#include <doctest.h>
#include <me_drivers.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

using motion::MeCtx;

namespace {

// motion_estimation.c:323 the ext_all offsets table = raster->z-order map
// for the 16 16x16 blocks of the 64x64.
const std::uint32_t kRasterToZ[16] = {0, 1, 4, 5, 2, 3, 6, 7, 8, 9, 12, 13, 10, 11, 14, 15};

// me_context.h:47/:48/:52/:68 the EbMeTierZeroPu bases the pointer setup
// uses (64x64=0, 32x32_0=1, 16x16_0=5, 8x8_0=21; SQUARE_PU_COUNT=85).
constexpr std::uint32_t kPu64 = 0, kPu32 = 1, kPu16 = 5, kPu8 = 21, kPuCount = 85;

// motion_estimation.h:63 MAX_SAD_VALUE (the landed kMaxSadValue twin).
constexpr std::uint32_t kMaxSadValue = motion::kMaxSadValue;

// The oracle's full best-tree state (me_context.h:367-:387 shape).
struct OracleTree {
    // The best trees start at the same initializeBuffer32bits poison the
    // port's tree carries (MAX_SAD_VALUE); the mv trees start at 0 (the
    // init_me_hme_data zero fill). The scratch arrays start at 0.
    std::uint32_t best64[1] = {kMaxSadValue}, bestMv64[1] = {0};
    std::uint32_t best32[4] = {kMaxSadValue, kMaxSadValue, kMaxSadValue, kMaxSadValue};
    std::uint32_t bestMv32[4] = {0, 0, 0, 0};
    std::uint32_t best16[16] = {};
    std::uint32_t bestMv16[16] = {};
    std::uint32_t best8[64] = {};
    std::uint32_t bestMv8[64] = {};
    std::uint32_t eightSad16[16][8] = {};
    std::uint32_t eightSad32[4][8] = {};
    std::uint32_t sad32[4] = {0, 0, 0, 0};
    std::uint32_t sad16[16] = {};
    std::uint32_t sad8[64] = {};

    OracleTree() {
        for (auto& v : best16) v = kMaxSadValue;
        for (auto& v : best8) v = kMaxSadValue;
    }
};

// The scalar EB_ABS_DIFF loop (compute_sad_c.c:21-40) - the oracle's own
// SAD, independent of the landed nxmSadKernelHelper.
std::uint32_t oSad(const std::uint8_t* src, std::uint32_t ss, const std::uint8_t* ref, std::uint32_t rs,
                   std::uint32_t h, std::uint32_t w) {
    std::uint32_t sad = 0;
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            const std::uint8_t a = src[y * ss + x];
            const std::uint8_t b = ref[y * rs + x];
            sad += a > b ? (std::uint32_t)(a - b) : (std::uint32_t)(b - a);
        }
    }
    return sad;
}

// One 8x8 quadrant with the ext-family sub_sad semantics (8x4 over doubled
// strides, << 1) vs the full 8x8 kernel (motion_estimation.c:106-128).
std::uint32_t oQuad(const std::uint8_t* src, std::uint32_t ss, const std::uint8_t* ref, std::uint32_t rs,
                    bool subSad) {
    if (subSad) {
        return oSad(src, ss * 2, ref, rs * 2, 4, 8) << 1;
    }
    return oSad(src, ss, ref, rs, 8, 8);
}

std::uint32_t oPackMv(std::int16_t y, std::int16_t x) {
    return ((std::uint32_t)(std::uint16_t)y << 16) | (std::uint16_t)x;
}

// ONE search position through the single-point walk (motion_estimation.c
// :456-750): per raster block r (z = kRasterToZ[r]) the four 8x8 quadrants,
// the strict-< best updates with the RAW position mv, the 16/32/64 folds
// over the CURRENT call's sums, and the last-wins p_sad writes.
void oSingle(OracleTree& t, const std::uint8_t* src, std::uint32_t ss, const std::uint8_t* refBase,
             std::uint32_t rs, std::int32_t tl, std::uint32_t mv, bool subSad) {
    std::uint32_t sad16[16];
    for (int by = 0; by < 4; ++by) {
        for (int bx = 0; bx < 4; ++bx) {
            const int r = 4 * by + bx;
            const int z = (int)kRasterToZ[r];
            const std::uint8_t* sblk = src + (by * 16) * ss + bx * 16;
            const std::uint8_t* rblk = refBase + tl + (by * 16) * rs + bx * 16;
            const std::uint32_t q0 = oQuad(sblk, ss, rblk, rs, subSad);
            const std::uint32_t q1 = oQuad(sblk + 8, ss, rblk + 8, rs, subSad);
            const std::uint32_t q2 = oQuad(sblk + 8 * ss, ss, rblk + 8 * rs, rs, subSad);
            const std::uint32_t q3 = oQuad(sblk + 8 * ss + 8, ss, rblk + 8 * rs + 8, rs, subSad);
            const std::uint32_t qs[4] = {q0, q1, q2, q3};
            for (int qq = 0; qq < 4; ++qq) {
                t.sad8[4 * z + qq] = qs[qq];
                if (qs[qq] < t.best8[4 * z + qq]) {
                    t.best8[4 * z + qq] = qs[qq];
                    t.bestMv8[4 * z + qq] = mv;
                }
            }
            sad16[z] = q0 + q1 + q2 + q3;
            t.sad16[z] = sad16[z];
            if (sad16[z] < t.best16[z]) {
                t.best16[z] = sad16[z];
                t.bestMv16[z] = mv;
            }
        }
    }
    for (int quad = 0; quad < 4; ++quad) {
        const std::uint32_t s32 = sad16[4 * quad + 0] + sad16[4 * quad + 1] + sad16[4 * quad + 2] +
            sad16[4 * quad + 3];
        t.sad32[quad] = s32;
        if (s32 < t.best32[quad]) {
            t.best32[quad] = s32;
            t.bestMv32[quad] = mv;
        }
    }
    const std::uint32_t s64 = t.sad32[0] + t.sad32[1] + t.sad32[2] + t.sad32[3];
    if (s64 < t.best64[0]) {
        t.best64[0] = s64;
        t.bestMv64[0] = mv;
    }
}

// ONE GROUP of eight horizontal positions through the eight-point walk
// (motion_estimation.c:408-451): per block, per si 0..7 the four quadrants
// at ref+si, the p_eight_sad16x16 write, and the per-si 32/64 fold with the
// mv+search_index updates.
void oGroup(OracleTree& t, const std::uint8_t* src, std::uint32_t ss, const std::uint8_t* refBase,
            std::uint32_t rs, std::int32_t tl, std::int16_t yMv, std::int16_t xMv, bool subSad) {
    for (int by = 0; by < 4; ++by) {
        for (int bx = 0; bx < 4; ++bx) {
            const int r = 4 * by + bx;
            const int z = (int)kRasterToZ[r];
            const std::uint8_t* sblk = src + (by * 16) * ss + bx * 16;
            const std::uint8_t* rblk = refBase + tl + (by * 16) * rs + bx * 16;
            for (int si = 0; si < 8; ++si) {
                const std::uint32_t q0 = oQuad(sblk, ss, rblk + si, rs, subSad);
                const std::uint32_t q1 = oQuad(sblk + 8, ss, rblk + si + 8, rs, subSad);
                const std::uint32_t q2 = oQuad(sblk + 8 * ss, ss, rblk + si + 8 * rs, rs, subSad);
                const std::uint32_t q3 = oQuad(sblk + 8 * ss + 8, ss, rblk + si + 8 + 8 * rs, rs, subSad);
                const std::uint32_t qs[4] = {q0, q1, q2, q3};
                const std::uint32_t mvSi = oPackMv(yMv, (std::int16_t)(xMv + (std::int16_t)si));
                for (int qq = 0; qq < 4; ++qq) {
                    if (qs[qq] < t.best8[4 * z + qq]) {
                        t.best8[4 * z + qq] = qs[qq];
                        t.bestMv8[4 * z + qq] = mvSi;
                    }
                }
                const std::uint32_t s16 = q0 + q1 + q2 + q3;
                t.eightSad16[z][si] = s16;
                if (s16 < t.best16[z]) {
                    t.best16[z] = s16;
                    t.bestMv16[z] = mvSi;
                }
            }
        }
    }
    for (int si = 0; si < 8; ++si) {
        std::uint32_t s32[4];
        for (int quad = 0; quad < 4; ++quad) {
            s32[quad] = t.eightSad16[4 * quad + 0][si] + t.eightSad16[4 * quad + 1][si] +
                t.eightSad16[4 * quad + 2][si] + t.eightSad16[4 * quad + 3][si];
            t.eightSad32[quad][si] = s32[quad];
            const std::uint32_t mvSi = oPackMv(yMv, (std::int16_t)(xMv + (std::int16_t)si));
            if (s32[quad] < t.best32[quad]) {
                t.best32[quad] = s32[quad];
                t.bestMv32[quad] = mvSi;
            }
        }
        const std::uint32_t s64 = s32[0] + s32[1] + s32[2] + s32[3];
        if (s64 < t.best64[0]) {
            t.best64[0] = s64;
            t.bestMv64[0] = oPackMv(yMv, (std::int16_t)(xMv + (std::int16_t)si));
        }
    }
}

// The fullpel_search_sblock region walk (motion_estimation.c:755-784),
// oracle-side.
void oRegion(OracleTree& t, const std::uint8_t* src, std::uint32_t ss, const std::uint8_t* refBase,
             std::uint32_t rs, std::int32_t stride, std::int16_t xOrigin, std::int16_t yOrigin,
             std::uint32_t w, std::uint32_t h, bool subSad) {
    const std::uint32_t rest = w & 7;
    const std::uint32_t mult = w - rest;
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < mult; x += 8) {
            const std::int32_t tl = (std::int32_t)(x + y * stride);
            oGroup(t, src, ss, refBase, rs, tl, (std::int16_t)(yOrigin + (int)y),
                   (std::int16_t)(xOrigin + (int)x), subSad);
        }
        for (std::uint32_t x = mult; x < w; ++x) {
            const std::int32_t tl = (std::int32_t)(x + y * stride);
            oSingle(t, src, ss, refBase, rs, tl,
                    oPackMv((std::int16_t)(yOrigin + (int)y), (std::int16_t)(xOrigin + (int)x)), subSad);
        }
    }
}

// The shared fixture: a 64x64 source, a wide ref plane, a poisoned-then-
// initialized best tree for (list, ref) = (0, 0), stride 256.
struct DriverFixture {
    static constexpr std::uint32_t kStride = 256;
    static constexpr std::uint32_t kPlaneRows = 160;
    std::vector<std::uint8_t> src;
    std::vector<std::uint8_t> refPlane;
    std::uint32_t sbBest[85], sbMv[85];
    MeCtx me;

    DriverFixture() {
        src.resize(64 * 64);
        for (std::uint32_t i = 0; i < 64 * 64; ++i) {
            src[i] = (std::uint8_t)((i * 37 + 11) % 256);
        }
        refPlane.resize(kStride * kPlaneRows, 0);
        for (std::uint32_t i = 0; i < kStride * kPlaneRows; ++i) {
            refPlane[i] = (std::uint8_t)((i * 53 + 29) % 256);
        }
        for (std::uint32_t i = 0; i < kPuCount; ++i) {
            sbBest[i] = 0xdeadbeef;
            sbMv[i] = 0xdeadbeef;
        }
        me = MeCtx{};
        me.b64SrcPtr = src.data();
        me.b64SrcStride = 64;
        me.meSearchMethod = motion::kFullSadSearch;
        me.interpolatedFullStride[0][0] = kStride;
        me.integerBufferPtr[0][0] = refPlane.data();
        me.pBestSad64x64 = &sbBest[kPu64];
        me.pBestSad32x32 = &sbBest[kPu32];
        me.pBestSad16x16 = &sbBest[kPu16];
        me.pBestSad8x8 = &sbBest[kPu8];
        me.pBestMv64x64 = &sbMv[kPu64];
        me.pBestMv32x32 = &sbMv[kPu32];
        me.pBestMv16x16 = &sbMv[kPu16];
        me.pBestMv8x8 = &sbMv[kPu8];
        for (std::uint32_t i = 0; i < kPuCount; ++i) {
            sbBest[i] = kMaxSadValue;
        }
    }

    // The walkers' ref base: integer_buffer_ptr + tap/2 + (tap/2)*stride.
    const std::uint8_t* refBase() const {
        return me.integerBufferPtr[0][0] + (motion::kMeFilterTap >> 1) +
            ((motion::kMeFilterTap >> 1) * kStride);
    }

    void checkTree(const OracleTree& o) const {
        for (int i = 0; i < 1; ++i) {
            CHECK(me.pBestSad64x64[i] == o.best64[i]);
            CHECK(me.pBestMv64x64[i] == o.bestMv64[i]);
        }
        for (int i = 0; i < 4; ++i) {
            CHECK(me.pBestSad32x32[i] == o.best32[i]);
            CHECK(me.pBestMv32x32[i] == o.bestMv32[i]);
        }
        for (int i = 0; i < 16; ++i) {
            CHECK(me.pBestSad16x16[i] == o.best16[i]);
            CHECK(me.pBestMv16x16[i] == o.bestMv16[i]);
        }
        for (int i = 0; i < 64; ++i) {
            CHECK(me.pBestSad8x8[i] == o.best8[i]);
            CHECK(me.pBestMv8x8[i] == o.bestMv8[i]);
        }
        for (int i = 0; i < 16; ++i) {
            for (int j = 0; j < 8; ++j) {
                CHECK(me.pEightSad16x16[i][j] == o.eightSad16[i][j]);
            }
        }
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 8; ++j) {
                CHECK(me.pEightSad32x32[i][j] == o.eightSad32[i][j]);
            }
        }
        for (int i = 0; i < 4; ++i) {
            CHECK(me.pSad32x32[i] == o.sad32[i]);
        }
        for (int i = 0; i < 16; ++i) {
            CHECK(me.pSad16x16[i] == o.sad16[i]);
        }
        for (int i = 0; i < 64; ++i) {
            CHECK(me.pSad8x8[i] == o.sad8[i]);
        }
    }
};

}  // namespace

TEST_CASE("initializeBuffer32bits fills count128*4 + count32 entries") {
    // me_sad_calculation.c:14-19: the loop bound is count128 * 4 + count32.
    std::uint32_t buf[100];
    for (std::uint32_t& v : buf) {
        v = 0x12345678;
    }
    motion::initializeBuffer32bits(buf, 21, 1, 4242);
    for (std::uint32_t i = 0; i < 85; ++i) {
        CHECK(buf[i] == 4242);
    }
    for (std::uint32_t i = 85; i < 100; ++i) {
        CHECK(buf[i] == 0x12345678);
    }
}

TEST_CASE("openLoopMeFullpelSearchSblock matches the scalar oracle, mixed region") {
    // w = 17 -> two eight-point groups + one single-point tail position;
    // h = 3. FULL_SAD_SEARCH.
    DriverFixture f;
    OracleTree o;
    motion::openLoopMeFullpelSearchSblock(f.me, 0, 0, -9, 5, 17, 3);
    oRegion(o, f.src.data(), 64, f.refBase(), f.kStride, (std::int32_t)f.kStride, -9, 5, 17, 3, false);
    f.checkTree(o);
}

TEST_CASE("openLoopMeFullpelSearchSblock matches the scalar oracle, single point") {
    // The me_8x8_var_ctrls probe shape: w = 1, h = 1.
    DriverFixture f;
    OracleTree o;
    motion::openLoopMeFullpelSearchSblock(f.me, 0, 0, 3, -2, 1, 1);
    oRegion(o, f.src.data(), 64, f.refBase(), f.kStride, (std::int32_t)f.kStride, 3, -2, 1, 1, false);
    f.checkTree(o);
}

TEST_CASE("openLoopMeFullpelSearchSblock matches the scalar oracle, SUB_SAD_SEARCH") {
    // The sub-sad branch: every quadrant is an 8x4 kernel over doubled
    // strides, << 1.
    DriverFixture f;
    f.me.meSearchMethod = motion::kSubSadSearch;
    OracleTree o;
    motion::openLoopMeFullpelSearchSblock(f.me, 0, 0, -4, 1, 8, 2);
    oRegion(o, f.src.data(), 64, f.refBase(), f.kStride, (std::int32_t)f.kStride, -4, 1, 8, 2, true);
    f.checkTree(o);
}

// ---------------------------------------------------------------------------
// hme_level_0 (motion_estimation.c:787-875) - the oracle is a scalar
// transcription of the whole span: the eight-ruple edge corrections, the
// sadLoopKernel sweep semantics, and the *2 /*4 rescales.
// ---------------------------------------------------------------------------

// The reference sweep (C_DEFAULT/compute_sad_c.c:63-101), oracle-side:
// strict-< updates, init 0xffffff, skip branch dead (skip_search_line = 0).
void oSweep(const std::uint8_t* src, std::uint32_t srcStride, const std::uint8_t* ref, std::uint32_t refStride,
            std::uint32_t blockHeight, std::uint32_t blockWidth, std::uint64_t* bestSad, std::int16_t* scX,
            std::int16_t* scY, std::uint32_t strideRaw, std::int16_t saW, std::int16_t saH) {
    *bestSad = 0xffffff;
    for (std::int16_t yi = 0; yi < saH; ++yi) {
        for (std::int16_t xi = 0; xi < saW; ++xi) {
            const std::uint32_t sad = oSad(src, srcStride, ref + xi, refStride, blockHeight, blockWidth);
            if (sad < *bestSad) {
                *bestSad = sad;
                *scX = xi;
                *scY = yi;
            }
        }
        ref += strideRaw;
    }
}

// The shared HME edge-correction skeleton (motion_estimation.c:811-:840
// L0, :902-:933 L1, :995-:1026 L2), oracle-side; pad and picture come from
// the caller so one skeleton serves all three levels.
void oEdgeCorrect(std::int16_t orgX, std::int16_t orgY, std::int16_t* saWidth, std::int16_t* saHeight,
                  std::int16_t* saOriginX, std::int16_t* saOriginY, std::int16_t padWidth, std::int16_t padHeight,
                  std::uint16_t picW, std::uint16_t picH) {
    if (((std::int16_t)(orgX + *saOriginX) < -padWidth)) {
        *saOriginX = (std::int16_t)(-padWidth - orgX);
        *saWidth = (std::int16_t)(*saWidth - (-padWidth - (std::int16_t)(orgX + *saOriginX)));
    }
    if (((std::int16_t)(orgX + *saOriginX) > (std::int16_t)picW - 1)) {
        *saOriginX = (std::int16_t)(*saOriginX - ((std::int16_t)(orgX + *saOriginX) - ((std::int16_t)picW - 1)));
    }
    if (((std::int16_t)(orgX + *saOriginX + *saWidth) > (std::int16_t)picW)) {
        *saWidth = (std::int16_t)std::max<std::int32_t>(
            1, *saWidth - ((std::int16_t)(orgX + *saOriginX + *saWidth) - (std::int16_t)picW));
    }
    *saWidth = (*saWidth < 8) ? *saWidth : (std::int16_t)(*saWidth & ~0x07);
    if (((std::int16_t)(orgY + *saOriginY) < -padHeight)) {
        *saOriginY = (std::int16_t)(-padHeight - orgY);
        *saHeight = (std::int16_t)(*saHeight - (-padHeight - (std::int16_t)(orgY + *saOriginY)));
    }
    if (((std::int16_t)(orgY + *saOriginY) > (std::int16_t)picH - 1)) {
        *saOriginY = (std::int16_t)(*saOriginY - ((std::int16_t)(orgY + *saOriginY) - ((std::int16_t)picH - 1)));
    }
    if ((std::int16_t)(orgY + *saOriginY + *saHeight) > (std::int16_t)picH) {
        *saHeight = (std::int16_t)std::max<std::int32_t>(
            1, *saHeight - ((std::int16_t)(orgY + *saOriginY + *saHeight) - (std::int16_t)picH));
    }
}

// The hme_level_0 oracle body: verbatim edge arithmetic + the sweep +
// the rescales.
void oHmeLevel0(const std::uint8_t* b64, std::uint32_t b64Stride, const std::uint8_t* refY, std::uint32_t refStride,
                std::uint16_t refW, std::uint16_t refH, std::uint16_t border, std::uint8_t hmeMethod,
                std::int16_t orgX, std::int16_t orgY, std::uint32_t blockWidth, std::uint32_t blockHeight,
                std::int16_t saWidth, std::int16_t saHeight, std::uint32_t srW, std::uint32_t srH,
                std::uint16_t numHmeSaW, std::uint16_t numHmeSaH, std::uint64_t* bestSad, std::int16_t* scX,
                std::int16_t* scY) {
    saWidth = (std::int16_t)((saWidth + 7) & ~0x07);
    const std::int16_t padWidth = (std::int16_t)border - 1;
    const std::int16_t padHeight = (std::int16_t)border - 1;

    const std::int16_t xSearchRegionDistance = (std::int16_t)(saWidth * (std::int16_t)srW);
    const std::int16_t ySearchRegionDistance = (std::int16_t)(saHeight * (std::int16_t)srH);
    std::int16_t saOriginX = (std::int16_t)(-(std::int16_t)((saWidth * (std::int16_t)numHmeSaW) >> 1) +
        xSearchRegionDistance);
    std::int16_t saOriginY = (std::int16_t)(-(std::int16_t)((saHeight * (std::int16_t)numHmeSaH) >> 1) +
        ySearchRegionDistance);
    oEdgeCorrect(orgX, orgY, &saWidth, &saHeight, &saOriginX, &saOriginY, padWidth, padHeight, refW, refH);

    const std::int16_t xTopLeft = (std::int16_t)(orgX + saOriginX);
    const std::int16_t yTopLeft = (std::int16_t)(orgY + saOriginY);
    const std::int32_t searchRegionIndex = xTopLeft + yTopLeft * (std::int32_t)refStride;

    const bool full = (hmeMethod == motion::kFullSadSearch);
    oSweep(b64,
           full ? b64Stride : b64Stride * 2,
           refY + searchRegionIndex,
           full ? refStride : refStride * 2,
           full ? blockHeight : blockHeight >> 1,
           blockWidth,
           bestSad,
           scX,
           scY,
           refStride,
           saWidth,
           saHeight);

    *bestSad = full ? *bestSad : *bestSad * 2;
    *scX = (std::int16_t)((*scX + saOriginX) * 4);
    *scY = (std::int16_t)((*scY + saOriginY) * 4);
}

TEST_CASE("hmeLevel0 matches the scalar oracle over the edge grid, both methods") {
    // A sixteenth-resolution picture 64x64 with border 8 in a padded plane;
    // the org grid walks interior, left, right, top, bottom and corner
    // corrections; both FULL and SUB search methods; both search regions
    // (sr_w/sr_h in {0, 1}) with num_hme_sa_w/h = 2.
    constexpr std::uint32_t kStride = 128;
    constexpr std::uint16_t kW = 64, kH = 64, kBorder = 8;
    std::vector<std::uint8_t> plane(kStride * 200, 0);
    for (std::uint32_t i = 0; i < plane.size(); ++i) {
        plane[i] = (std::uint8_t)((i * 61 + 17) % 256);
    }
    std::vector<std::uint8_t> b64(16 * 16);
    for (std::uint32_t i = 0; i < b64.size(); ++i) {
        b64[i] = (std::uint8_t)((i * 29 + 5) % 256);
    }
    motion::RefPic rp;
    rp.yStride = kStride;
    rp.width = kW;
    rp.height = kH;
    rp.border = kBorder;
    rp.yBuffer = plane.data() + kBorder * kStride + kBorder;

    MeCtx me{};
    me.sixteenthB64Buffer = b64.data();
    me.sixteenthB64BufferStride = 16;
    me.numHmeSaW = 2;
    me.numHmeSaH = 2;

    const std::int16_t orgs[] = {0, -7, -8, 20, 56, 63, 64};
    for (std::uint8_t method : {motion::kFullSadSearch, motion::kSubSadSearch}) {
        me.hmeSearchMethod = method;
        for (std::int16_t oy : orgs) {
            for (std::int16_t ox : orgs) {
                for (std::uint32_t srH : {0u, 1u}) {
                    for (std::uint32_t srW : {0u, 1u}) {
                        std::uint64_t sadP = 0, sadO = 0;
                        std::int16_t xP = 0, yP = 0, xO = 0, yO = 0;
                        motion::hmeLevel0(me, ox, oy, 16, 16, 48, 24, rp, srW, srH, &sadP, &xP, &yP);
                        oHmeLevel0(b64.data(), 16, rp.yBuffer, kStride, kW, kH, kBorder, method, ox, oy, 16, 16,
                                   48, 24, srW, srH, 2, 2, &sadO, &xO, &yO);
                        INFO("method=", (int)method, " org=(", (int)ox, ", ", (int)oy, ") sr=(", srW, ", ", srH,
                             ")");
                        CHECK(sadP == sadO);
                        CHECK(xP == xO);
                        CHECK(yP == yO);
                    }
                }
            }
        }
    }
}

// The hme_level_1 oracle (motion_estimation.c:878-968): origin centred on
// the Level-0 MV, pad = quarter border - 1, *2 MV rescale.
void oHmeLevel1(const std::uint8_t* b64, std::uint32_t b64Stride, const std::uint8_t* refY, std::uint32_t refStride,
                std::uint16_t refW, std::uint16_t refH, std::uint16_t border, std::uint8_t hmeMethod,
                std::int16_t orgX, std::int16_t orgY, std::uint32_t blockWidth, std::uint32_t blockHeight,
                std::int16_t saWidth, std::int16_t saHeight, std::int16_t l0X, std::int16_t l0Y,
                std::uint64_t* bestSad, std::int16_t* scX, std::int16_t* scY) {
    saWidth = (std::int16_t)((saWidth + 7) & ~0x07);
    const std::int16_t padWidth = (std::int16_t)border - 1;
    const std::int16_t padHeight = (std::int16_t)border - 1;

    std::int16_t saOriginX = (std::int16_t)(-(saWidth >> 1) + l0X);
    std::int16_t saOriginY = (std::int16_t)(-(saHeight >> 1) + l0Y);
    oEdgeCorrect(orgX, orgY, &saWidth, &saHeight, &saOriginX, &saOriginY, padWidth, padHeight, refW, refH);

    const std::int16_t xTopLeft = (std::int16_t)(orgX + saOriginX);
    const std::int16_t yTopLeft = (std::int16_t)(orgY + saOriginY);
    const std::int32_t searchRegionIndex = xTopLeft + yTopLeft * (std::int32_t)refStride;

    const bool full = (hmeMethod == motion::kFullSadSearch);
    oSweep(b64,
           full ? b64Stride : b64Stride * 2,
           refY + searchRegionIndex,
           full ? refStride : refStride * 2,
           full ? blockHeight : blockHeight >> 1,
           blockWidth,
           bestSad,
           scX,
           scY,
           refStride,
           saWidth,
           saHeight);

    *bestSad = full ? *bestSad : *bestSad * 2;
    *scX = (std::int16_t)((*scX + saOriginX) * 2);
    *scY = (std::int16_t)((*scY + saOriginY) * 2);
}

// The hme_level_2 oracle (motion_estimation.c:971-1058): origin centred on
// the Level-1 MV, pad fixed at BLOCK_SIZE_64 - 1, NO MV rescale.
void oHmeLevel2(const std::uint8_t* b64, std::uint32_t b64Stride, const std::uint8_t* refY, std::uint32_t refStride,
                std::uint16_t refW, std::uint16_t refH, std::uint8_t hmeMethod, std::int16_t orgX,
                std::int16_t orgY, std::uint32_t blockWidth, std::uint32_t blockHeight, std::int16_t saWidth,
                std::int16_t saHeight, std::int16_t l1X, std::int16_t l1Y, std::uint64_t* bestSad,
                std::int16_t* scX, std::int16_t* scY) {
    saWidth = (std::int16_t)((saWidth + 7) & ~0x07);
    const std::int16_t padWidth = 64 - 1;   // BLOCK_SIZE_64 - 1
    const std::int16_t padHeight = 64 - 1;  // BLOCK_SIZE_64 - 1

    std::int16_t saOriginX = (std::int16_t)(-(saWidth >> 1) + l1X);
    std::int16_t saOriginY = (std::int16_t)(-(saHeight >> 1) + l1Y);
    oEdgeCorrect(orgX, orgY, &saWidth, &saHeight, &saOriginX, &saOriginY, padWidth, padHeight, refW, refH);

    const std::int16_t xTopLeft = (std::int16_t)(orgX + saOriginX);
    const std::int16_t yTopLeft = (std::int16_t)(orgY + saOriginY);
    const std::int32_t searchRegionIndex = xTopLeft + yTopLeft * (std::int32_t)refStride;

    const bool full = (hmeMethod == motion::kFullSadSearch);
    oSweep(b64,
           full ? b64Stride : b64Stride * 2,
           refY + searchRegionIndex,
           full ? refStride : refStride * 2,
           full ? blockHeight : blockHeight >> 1,
           blockWidth,
           bestSad,
           scX,
           scY,
           refStride,
           saWidth,
           saHeight);

    *bestSad = full ? *bestSad : *bestSad * 2;
    *scX = (std::int16_t)(*scX + saOriginX);
    *scY = (std::int16_t)(*scY + saOriginY);
}

TEST_CASE("hmeLevel1 matches the scalar oracle over the edge grid and input-MV band") {
    // A quarter-resolution picture 128x128 with border 8; org grid covers
    // interior/edge/corner corrections; the L0-centre band covers negative,
    // zero and positive input MVs; both search methods.
    constexpr std::uint32_t kStride = 200;
    constexpr std::uint16_t kW = 128, kH = 128, kBorder = 8;
    std::vector<std::uint8_t> plane(kStride * 260, 0);
    for (std::uint32_t i = 0; i < plane.size(); ++i) {
        plane[i] = (std::uint8_t)((i * 89 + 31) % 256);
    }
    std::vector<std::uint8_t> b64(32 * 32);
    for (std::uint32_t i = 0; i < b64.size(); ++i) {
        b64[i] = (std::uint8_t)((i * 23 + 7) % 256);
    }
    motion::RefPic rp;
    rp.yStride = kStride;
    rp.width = kW;
    rp.height = kH;
    rp.border = kBorder;
    rp.yBuffer = plane.data() + kBorder * kStride + kBorder;

    MeCtx me{};
    me.quarterB64Buffer = b64.data();
    me.quarterB64BufferStride = 32;

    const std::int16_t orgs[] = {0, -7, -8, 60, 120, 127, 128};
    const std::int16_t l0s[] = {-40, -10, 0, 10, 40};
    for (std::uint8_t method : {motion::kFullSadSearch, motion::kSubSadSearch}) {
        me.hmeSearchMethod = method;
        for (std::int16_t oy : orgs) {
            for (std::int16_t ox : orgs) {
                for (std::int16_t l0y : l0s) {
                    for (std::int16_t l0x : l0s) {
                        std::uint64_t sadP = 0, sadO = 0;
                        std::int16_t xP = 0, yP = 0, xO = 0, yO = 0;
                        motion::hmeLevel1(me, ox, oy, 32, 32, rp, 40, 40, l0x, l0y, &sadP, &xP, &yP);
                        oHmeLevel1(b64.data(), 32, rp.yBuffer, kStride, kW, kH, kBorder, method, ox, oy, 32, 32,
                                   40, 40, l0x, l0y, &sadO, &xO, &yO);
                        INFO("method=", (int)method, " org=(", (int)ox, ", ", (int)oy, ") l0=(", l0x, ", ", l0y,
                             ")");
                        CHECK(sadP == sadO);
                        CHECK(xP == xO);
                        CHECK(yP == yO);
                    }
                }
            }
        }
    }
}

TEST_CASE("hmeLevel2 matches the scalar oracle over the edge grid and input-MV band") {
    // A full-resolution picture 128x128; pad fixed at BLOCK_SIZE_64 - 1
    // regardless of the picture's own border (the border field here is a
    // decoy 32 to prove the constant pad); no MV rescale.
    constexpr std::uint32_t kStride = 220;
    constexpr std::uint16_t kW = 128, kH = 128, kBorder = 32;
    constexpr std::uint32_t kBufPad = 63;  // hmeLevel2's fixed padHeight/padWidth
    std::vector<std::uint8_t> plane(kStride * 300, 0);
    for (std::uint32_t i = 0; i < plane.size(); ++i) {
        plane[i] = (std::uint8_t)((i * 71 + 3) % 256);
    }
    motion::RefPic rp;
    rp.yStride = kStride;
    rp.width = kW;
    rp.height = kH;
    rp.border = kBorder;
    // The 32 border field is a decoy; hmeLevel2 uses the constant 63 pad.
    // The buffer therefore has to place the picture origin 63 rows/cols in
    // (a 32-pixel border overran the allocation at org=(0,0), l1=(-40,-40):
    // ASan heap-buffer-overflow at motion.cpp:177, 2026-12-25).
    rp.yBuffer = plane.data() + kBufPad * kStride + kBufPad;

    MeCtx me{};
    me.b64SrcPtr = plane.data() + kBufPad * kStride + kBufPad;  // any 64x64 source
    me.b64SrcStride = kStride;

    const std::int16_t orgs[] = {0, -7, -8, 60, 120, 127, 128};
    const std::int16_t l1s[] = {-40, -10, 0, 10, 40};
    for (std::uint8_t method : {motion::kFullSadSearch, motion::kSubSadSearch}) {
        me.hmeSearchMethod = method;
        for (std::int16_t oy : orgs) {
            for (std::int16_t ox : orgs) {
                for (std::int16_t l1y : l1s) {
                    for (std::int16_t l1x : l1s) {
                        std::uint64_t sadP = 0, sadO = 0;
                        std::int16_t xP = 0, yP = 0, xO = 0, yO = 0;
                        motion::hmeLevel2(me, ox, oy, 64, 64, rp, 48, 48, l1x, l1y, &sadP, &xP, &yP);
                        oHmeLevel2(me.b64SrcPtr, kStride, rp.yBuffer, kStride, kW, kH, method, ox, oy, 64, 64,
                                   48, 48, l1x, l1y, &sadO, &xO, &yO);
                        INFO("method=", (int)method, " org=(", (int)ox, ", ", (int)oy, ") l1=(", l1x, ", ", l1y,
                             ")");
                        CHECK(sadP == sadO);
                        CHECK(xP == xO);
                        CHECK(yP == yO);
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// get_me_reference (motion_estimation.c:1128-1149) + prehme_core
// (:1457-1538). The prehme oracle transcribes the span: the edge
// corrections over the sixteenth plane, the sweep with the skip branch
// (compute_sad_c.c:79-:84), the *2 sad and *4 MV rescales, valid = 1.
// ---------------------------------------------------------------------------

// The reference sweep with the skip branch (the prehme path passes
// me_ctx->prehme_ctrl.skip_search_line, which CAN fire at the 16-wide
// pre-HME block).
void oSweepSkip(const std::uint8_t* src, std::uint32_t srcStride, const std::uint8_t* ref, std::uint32_t refStride,
                std::uint32_t blockHeight, std::uint32_t blockWidth, std::uint64_t* bestSad, std::int16_t* scX,
                std::int16_t* scY, std::uint32_t strideRaw, std::uint8_t skipLine, std::int16_t saW,
                std::int16_t saH) {
    *bestSad = 0xffffff;
    for (std::int16_t yi = 0; yi < saH; ++yi) {
        if (blockWidth == 16 && blockHeight <= 16 && skipLine) {
            if ((yi & 1) == 0) {
                ref += strideRaw;
                continue;
            }
        }
        for (std::int16_t xi = 0; xi < saW; ++xi) {
            const std::uint32_t sad = oSad(src, srcStride, ref + xi, refStride, blockHeight, blockWidth);
            if (sad < *bestSad) {
                *bestSad = sad;
                *scX = xi;
                *scY = yi;
            }
        }
        ref += strideRaw;
    }
}

TEST_CASE("getMeReference selects the level's picture and derives dist") {
    // motion_estimation.c:1132-:1134 the three-way level select;
    // :1146-:1147 *dist = ABS(pcs picture_number - ds picture_number).
    static std::uint8_t pics[3] = {11, 22, 33};
    motion::MeDsRef ds{};
    ds.sixteenthPicture.yBuffer = &pics[0];
    ds.quarterPicture.yBuffer = &pics[1];
    ds.picture.yBuffer = &pics[2];
    ds.pictureNumber = 100;

    std::uint16_t dist = 999;
    const motion::RefPic& l0 = motion::getMeReference(ds, 0, 900, &dist);
    CHECK(l0.yBuffer == &pics[0]);
    CHECK(dist == 800);
    dist = 999;
    const motion::RefPic& l1 = motion::getMeReference(ds, 1, 900, &dist);
    CHECK(l1.yBuffer == &pics[1]);
    CHECK(dist == 800);
    dist = 999;
    const motion::RefPic& l2 = motion::getMeReference(ds, 2, 900, &dist);
    CHECK(l2.yBuffer == &pics[2]);
    CHECK(dist == 800);
    dist = 999;
    motion::getMeReference(ds, 2, 40, &dist);
    CHECK(dist == 60);
}

TEST_CASE("prehmeCore matches the scalar oracle over the edge grid, both methods, skip on/off") {
    // The pre-HME block is the 64x64 >> 2 = 16x16; the skip branch is LIVE
    // at this width for skip_search_line = 1.
    constexpr std::uint32_t kStride = 128;
    constexpr std::uint16_t kW = 64, kH = 64, kBorder = 8;
    std::vector<std::uint8_t> plane(kStride * 200, 0);
    for (std::uint32_t i = 0; i < plane.size(); ++i) {
        plane[i] = (std::uint8_t)((i * 47 + 13) % 256);
    }
    std::vector<std::uint8_t> b64(16 * 16);
    for (std::uint32_t i = 0; i < b64.size(); ++i) {
        b64[i] = (std::uint8_t)((i * 41 + 9) % 256);
    }
    motion::RefPic rp;
    rp.yStride = kStride;
    rp.width = kW;
    rp.height = kH;
    rp.border = kBorder;
    rp.yBuffer = plane.data() + kBorder * kStride + kBorder;

    const std::int16_t orgs[] = {0, -7, -8, 20, 56, 63, 64};
    for (std::uint8_t method : {motion::kFullSadSearch, motion::kSubSadSearch}) {
        for (std::uint8_t skip : {(std::uint8_t)0u, (std::uint8_t)1u}) {
            for (std::int16_t oy : orgs) {
                for (std::int16_t ox : orgs) {
                    MeCtx me{};
                    me.hmeSearchMethod = method;
                    me.sixteenthB64Buffer = b64.data();
                    me.sixteenthB64BufferStride = 16;
                    me.prehmeSkipSearchLine = skip;
                    motion::SearchInfo pdP{};
                    pdP.sad = 0xAAAAAAAAAAAAAAAAull;
                    // The port's span: sa sizes come from prehme_data->sa.
                    pdP.sa.width = 48;
                    pdP.sa.height = 24;
                    motion::prehmeCore(me, ox, oy, 16, 16, rp, &pdP);

                    // The oracle.
                    std::int16_t saWidth = 48, saHeight = 24;
                    std::int16_t saOriginX = (std::int16_t)(-(saWidth >> 1));
                    std::int16_t saOriginY = (std::int16_t)(-(saHeight >> 1));
                    oEdgeCorrect(ox, oy, &saWidth, &saHeight, &saOriginX, &saOriginY, (std::int16_t)kBorder - 1,
                                 (std::int16_t)kBorder - 1, kW, kH);
                    const std::int32_t searchRegionIndex =
                        (std::int16_t)(ox + saOriginX) + (std::int16_t)(oy + saOriginY) * (std::int32_t)kStride;
                    const bool full = (method == motion::kFullSadSearch);
                    std::uint64_t sadO = 0;
                    std::int16_t xO = 0, yO = 0;
                    oSweepSkip(b64.data(),
                               full ? 16 : 32,
                               rp.yBuffer + searchRegionIndex,
                               full ? kStride : kStride * 2,
                               full ? 16 : 8,
                               16,
                               &sadO,
                               &xO,
                               &yO,
                               kStride,
                               skip,
                               saWidth,
                               saHeight);
                    sadO = full ? sadO : sadO * 2;
                    xO = (std::int16_t)((xO + saOriginX) * 4);
                    yO = (std::int16_t)((yO + saOriginY) * 4);

                    INFO("method=", (int)method, " skip=", (int)skip, " org=(", (int)ox, ", ", (int)oy, ")");
                    CHECK(pdP.sad == sadO);
                    CHECK(pdP.bestMv.x == xO);
                    CHECK(pdP.bestMv.y == yO);
                    CHECK(pdP.valid == 1);
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// prehme_b64 (motion_estimation.c:1594-1669). The oracle transcribes the
// full decision structure: dist -> hme_sr_factor -> sa sizes -> the
// prehme sweep per (list, ref, sr), the early-exit / do_ref fills, the
// base-layer mirror and the phme prune tail.
// ---------------------------------------------------------------------------

// DIVIDE_AND_CEIL(dist*5, 8) (utility.h:97) - the landed
// getScaledPictureDistance twin, transcribed test-side.
std::uint16_t oScaledDist(std::uint16_t dist) {
    return (std::uint16_t)(((std::uint32_t)dist * 5 + 7) >> 3);
}

// The prehme_core transcription over a fixture plane (the D4 span), used
// by the prehme_b64 oracle below. Returns the filled SearchInfo.
motion::SearchInfo oPrehmeCore(const std::uint8_t* b64, std::uint32_t b64Stride, const std::uint8_t* refY,
                               std::uint32_t refStride, std::uint16_t refW, std::uint16_t refH,
                               std::uint16_t border, std::uint8_t method, std::uint8_t skipLine,
                               std::int16_t orgX, std::int16_t orgY, std::uint16_t saW, std::uint16_t saH) {
    std::int16_t saWidth = (std::int16_t)saW, saHeight = (std::int16_t)saH;
    std::int16_t saOriginX = (std::int16_t)(-(saWidth >> 1));
    std::int16_t saOriginY = (std::int16_t)(-(saHeight >> 1));
    oEdgeCorrect(orgX, orgY, &saWidth, &saHeight, &saOriginX, &saOriginY, (std::int16_t)border - 1,
                 (std::int16_t)border - 1, refW, refH);
    const std::int32_t searchRegionIndex = (std::int16_t)(orgX + saOriginX) + (std::int16_t)(orgY + saOriginY) *
        (std::int32_t)refStride;
    const bool full = (method == motion::kFullSadSearch);
    motion::SearchInfo out{};
    oSweepSkip(b64,
               full ? b64Stride : b64Stride * 2,
               refY + searchRegionIndex,
               full ? refStride : refStride * 2,
               full ? 16 : 8,
               16,
               &out.sad,
               &out.bestMv.x,
               &out.bestMv.y,
               refStride,
               skipLine,
               saWidth,
               saHeight);
    out.sad = full ? out.sad : out.sad * 2;
    out.bestMv.x = (std::int16_t)((out.bestMv.x + saOriginX) * 4);
    out.bestMv.y = (std::int16_t)((out.bestMv.y + saOriginY) * 4);
    out.valid = 1;
    return out;
}

struct OPrehme {
    // [list][ref][sr]
    motion::SearchInfo pd[2][4][2];
    std::uint8_t performed[2][4][2];
    std::uint8_t doRef[2][4];

    OPrehme() {
        for (int l = 0; l < 2; ++l) {
            for (int r = 0; r < 4; ++r) {
                doRef[l][r] = 1;
                performed[l][r][0] = 0;
                performed[l][r][1] = 0;
                for (int s = 0; s < 2; ++s) {
                    pd[l][r][s].sad = 0;
                    pd[l][r][s].bestMv.x = 0;
                    pd[l][r][s].bestMv.y = 0;
                    pd[l][r][s].valid = 0;
                    pd[l][r][s].sa.width = 0;
                    pd[l][r][s].sa.height = 0;
                }
            }
        }
    }
};

// The prehme_b64 oracle (motion_estimation.c:1594-1669): the lists/refs
// walk, the early-exit / do_ref fills, the sweep, the mirror and the
// prune tail.
void oPrehmeB64(OPrehme& t, const OPrehme& start, const motion::MeDsRef (&dsRef)[2][4], std::uint64_t pictureNumber,
                std::uint8_t numOfList, const std::uint8_t (&numOfRef)[2], std::uint8_t temporalLayer,
                std::uint32_t meEarlyExitTh, const std::uint32_t (&zzSad)[2][4], std::uint8_t l1EarlyExit,
                const motion::RefPic (&planes)[2][4], const std::uint8_t* b64, std::uint32_t b64Stride,
                std::uint8_t method, std::uint8_t skipLine, std::int16_t orgX, std::int16_t orgY,
                const motion::SearchAreaMinMax (&saCfg)[2], std::uint32_t phmeSadTh, std::uint16_t phmeSadPct,
                bool frameBoosted) {
    t = start;
    std::uint32_t bestSad = 0xFFFFFFFFu;
    for (int listI = 0; listI < (int)numOfList; ++listI) {
        const std::uint8_t nRefs = numOfRef[listI];
        for (int refI = 0; refI < (int)nRefs; ++refI) {
            std::uint16_t dist = 0;
            const motion::RefPic& sixteenth = getMeReference(dsRef[listI][refI], 0, pictureNumber, &dist);
            (void)sixteenth;
            if (temporalLayer > 0 || listI == 0) {
                const std::uint32_t hmeSrFactor = oScaledDist(dist);
                for (int srI = 0; srI < 2; ++srI) {
                    // check_prehme_early_exit (motion_estimation.c:1566-1592)
                    bool early = false;
                    if (meEarlyExitTh) {
                        if (zzSad[listI][refI] < meEarlyExitTh) {
                            t.pd[listI][refI][srI].bestMv.x = 0;
                            t.pd[listI][refI][srI].bestMv.y = 0;
                            t.pd[listI][refI][srI].sad = 0;
                            t.pd[listI][refI][srI].valid = 1;
                            early = true;
                        }
                    }
                    if (!early && l1EarlyExit) {
                        if (listI == 1 && t.pd[0][refI][srI].valid &&
                            ((t.pd[0][refI][srI].sad < (32 * 32)) ||
                             ((std::abs(t.pd[0][refI][srI].bestMv.x) < 16) &&
                              (std::abs(t.pd[0][refI][srI].bestMv.y) < 16)))) {
                            t.pd[1][refI][srI].bestMv.x = -t.pd[0][refI][srI].bestMv.x;
                            t.pd[1][refI][srI].bestMv.y = -t.pd[0][refI][srI].bestMv.y;
                            t.pd[1][refI][srI].sad = t.pd[0][refI][srI].sad;
                            t.pd[1][refI][srI].valid = 1;
                            early = true;
                        }
                    }
                    if (early) {
                        continue;
                    }
                    if (!t.doRef[listI][refI]) {
                        t.pd[listI][refI][srI].bestMv.x = 0;
                        t.pd[listI][refI][srI].bestMv.y = 0;
                        t.pd[listI][refI][srI].sad = 0xFFFFFFFFu;
                        continue;
                    }
                    t.pd[listI][refI][srI].sa.width = (std::uint16_t)std::min<std::uint32_t>(
                        (std::uint32_t)saCfg[srI].saMin.width * hmeSrFactor, saCfg[srI].saMax.width);
                    t.pd[listI][refI][srI].sa.height = (std::uint16_t)std::min<std::uint32_t>(
                        (std::uint32_t)saCfg[srI].saMin.height * hmeSrFactor, saCfg[srI].saMax.height);
                    {
                        // Field-wise: the sweep result does NOT carry the
                        // sa fields (prehme_core only writes sad / best_mv
                        // / valid over the caller's sa).
                        const motion::SearchInfo swept = oPrehmeCore(
                            b64, b64Stride, planes[listI][refI].yBuffer, planes[listI][refI].yStride,
                            (std::uint16_t)planes[listI][refI].width, (std::uint16_t)planes[listI][refI].height,
                            (std::uint16_t)planes[listI][refI].border, method, skipLine,
                            (std::int16_t)(orgX >> 2), (std::int16_t)(orgY >> 2), t.pd[listI][refI][srI].sa.width,
                            t.pd[listI][refI][srI].sa.height);
                        t.pd[listI][refI][srI].sad = swept.sad;
                        t.pd[listI][refI][srI].bestMv = swept.bestMv;
                        t.pd[listI][refI][srI].valid = swept.valid;
                    }
                    t.performed[listI][refI][srI] = 1;
                }
                const std::uint32_t minSad = (std::uint32_t)std::min<std::uint64_t>(t.pd[listI][refI][0].sad,
                                                                                    t.pd[listI][refI][1].sad);
                bestSad = std::min<std::uint32_t>(bestSad, minSad);
            } else {
                for (int srI = 0; srI < 2; ++srI) {
                    t.pd[1][refI][srI].bestMv.x = -t.pd[0][refI][srI].bestMv.x;
                    t.pd[1][refI][srI].bestMv.y = -t.pd[0][refI][srI].bestMv.y;
                    t.pd[1][refI][srI].sad = t.pd[0][refI][srI].sad;
                }
            }
        }
    }
    if (!frameBoosted && bestSad < phmeSadTh) {
        for (int listI = 0; listI < (int)numOfList; ++listI) {
            for (int refI = 0; refI < (int)numOfRef[listI]; ++refI) {
                if (!t.doRef[listI][refI]) {
                    continue;
                }
                if (refI == 0) {
                    continue;
                }
                const std::uint32_t prhmeTh = phmeSadPct;
                const std::uint32_t prehmeSad = (std::uint32_t)std::min<std::uint64_t>(t.pd[listI][refI][0].sad,
                                                                                       t.pd[listI][refI][1].sad);
                if ((prehmeSad - bestSad) * 100 > (prhmeTh * bestSad)) {
                    t.doRef[listI][refI] = 0;
                }
            }
        }
    }
}

// The prehme_b64 fixture: 1-2 lists, 2 refs, distinct per-ref planes, and
// a per-case driver.
struct PrehmeFixture {
    static constexpr std::uint32_t kStride = 128;
    static constexpr std::uint16_t kW = 64, kH = 64, kBorder = 8;
    std::vector<std::uint8_t> planes[2][4];
    std::vector<std::uint8_t> b64;
    std::vector<std::uint8_t> b64_32;
    std::vector<std::uint8_t> b64_64;
    motion::MeDsRef dsRef[2][4];
    motion::RefPic rp[2][4];

    PrehmeFixture() {
        b64.resize(16 * 16);
        for (std::uint32_t i = 0; i < b64.size(); ++i) {
            b64[i] = (std::uint8_t)((i * 37 + 11) % 256);
        }
        b64_32.resize(32 * 32);
        for (std::uint32_t i = 0; i < b64_32.size(); ++i) {
            b64_32[i] = (std::uint8_t)((i * 53 + 19) % 256);
        }
        b64_64.resize(64 * 64);
        for (std::uint32_t i = 0; i < b64_64.size(); ++i) {
            b64_64[i] = (std::uint8_t)((i * 71 + 23) % 256);
        }
        for (int l = 0; l < 2; ++l) {
            for (int r = 0; r < 4; ++r) {
                planes[l][r].resize(kStride * 200, 0);
                const std::uint8_t seed = (std::uint8_t)(13 + 7 * l + 5 * r);
                for (std::uint32_t i = 0; i < kStride * 200; ++i) {
                    planes[l][r][i] = (std::uint8_t)((i * (37 + 3 * r) + seed) % 256);
                }
                dsRef[l][r] = motion::MeDsRef{};
                dsRef[l][r].sixteenthPicture.yStride = kStride;
                dsRef[l][r].sixteenthPicture.width = kW;
                dsRef[l][r].sixteenthPicture.height = kH;
                dsRef[l][r].sixteenthPicture.border = kBorder;
                dsRef[l][r].sixteenthPicture.yBuffer = planes[l][r].data() + kBorder * kStride + kBorder;
                // The quarter and original planes share the fixture plane
                // (the level kernels consume only yBuffer/stride/width/
                // height/border, and the oracle reads the same values).
                dsRef[l][r].quarterPicture = dsRef[l][r].sixteenthPicture;
                dsRef[l][r].picture = dsRef[l][r].sixteenthPicture;
                dsRef[l][r].pictureNumber = 100 + 10 * r;
                rp[l][r] = dsRef[l][r].sixteenthPicture;
            }
        }
    }

    static motion::SearchAreaMinMax saCfg(std::uint16_t minW, std::uint16_t minH, std::uint16_t maxW,
                                          std::uint16_t maxH) {
        motion::SearchAreaMinMax sa{};
        sa.saMin.width = minW;
        sa.saMin.height = minH;
        sa.saMax.width = maxW;
        sa.saMax.height = maxH;
        return sa;
    }

    void comparePre(const MeCtx& me, const OPrehme& o, std::uint8_t numOfList, const std::uint8_t (&numOfRef)[2]) const {
        for (int l = 0; l < (int)numOfList; ++l) {
            for (int r = 0; r < (int)numOfRef[l]; ++r) {
                for (int s = 0; s < 2; ++s) {
                    INFO("pd[", l, "][", r, "][", s, "]");
                    CHECK(me.prehmeData[l][r][s].sad == o.pd[l][r][s].sad);
                    CHECK(me.prehmeData[l][r][s].bestMv.x == o.pd[l][r][s].bestMv.x);
                    CHECK(me.prehmeData[l][r][s].bestMv.y == o.pd[l][r][s].bestMv.y);
                    CHECK(me.prehmeData[l][r][s].sa.width == o.pd[l][r][s].sa.width);
                    CHECK(me.prehmeData[l][r][s].sa.height == o.pd[l][r][s].sa.height);
                    CHECK(me.prehmeData[l][r][s].valid == o.pd[l][r][s].valid);
                    CHECK(me.performedPhme[l][r][s] == o.performed[l][r][s]);
                }
                CHECK(me.searchResults[l][r].doRef == o.doRef[l][r]);
            }
        }
    }
};

TEST_CASE("prehmeB64 sweeps list0 refs and prunes the pct tail") {
    // temporal_layer_index = 1, one list, two refs: both sweep both
    // regions; the prune tail is LIVE (best_sad < phme_sad_th) and prunes
    // exactly the ref whose sad-deviation exceeds the pct. Ref 0's plane
    // is the tiled b64 source (near-zero best), ref 1's is a distinct
    // pattern, so the fixture precondition below pins the prune's
    // direction before it is asserted.
    PrehmeFixture fx;
    // Ref 0's plane tiles the b64 source so its best sad is tiny.
    for (std::uint32_t y = 0; y < 200; ++y) {
        for (std::uint32_t x = 0; x < PrehmeFixture::kStride; ++x) {
            fx.planes[0][0][y * PrehmeFixture::kStride + x] =
                fx.b64[((y % 16) * 16) + (x % 16)];
        }
    }

    MeCtx me{};
    me.numOfListToSearch = 1;
    me.numOfRefPicToSearch[0] = 2;
    me.numOfRefPicToSearch[1] = 0;
    me.temporalLayerIndex = 1;
    me.meEarlyExitTh = 0;
    me.prehmeL1EarlyExit = 0;
    me.hmeSearchMethod = motion::kFullSadSearch;
    me.prehmeSkipSearchLine = 0;
    me.sixteenthB64Buffer = fx.b64.data();
    me.sixteenthB64BufferStride = 16;
    me.b64Width = 64;
    me.b64Height = 64;
    me.prehmeSaCfg[0] = PrehmeFixture::saCfg(32, 16, 96, 48);
    me.prehmeSaCfg[1] = PrehmeFixture::saCfg(16, 16, 64, 32);
    me.phmeSadTh = 0xFFFFFFFFu;
    me.phmeSadPct = 5;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me.meDsRefArray[l][r] = fx.dsRef[l][r];
            me.searchResults[l][r].doRef = 1;
        }
    }

    OPrehme start{};
    OPrehme o;
    oPrehmeB64(o, start, fx.dsRef, 900, 1, me.numOfRefPicToSearch, 1, 0, me.zzSad, 0, fx.rp, fx.b64.data(), 16,
               motion::kFullSadSearch, 0, 200, 200, me.prehmeSaCfg, 0xFFFFFFFFu, 5, false);

    // Fixture precondition: ref 1's deviation is far beyond the pct so the
    // prune is forced for ref 1 and impossible for ref 0.
    const std::uint32_t s0 = (std::uint32_t)std::min<std::uint64_t>(o.pd[0][0][0].sad, o.pd[0][0][1].sad);
    const std::uint32_t s1 = (std::uint32_t)std::min<std::uint64_t>(o.pd[0][1][0].sad, o.pd[0][1][1].sad);
    const bool precondition = (s0 == 0 && s1 > 0) || (s1 > 2 * s0 && (s1 - s0) * 100 > 5 * s0);
    CHECK(precondition);

    motion::prehmeB64(me, 200, 200, 900, false);
    fx.comparePre(me, o, 1, me.numOfRefPicToSearch);
    // The prune actually fired for ref 1 and never for ref 0.
    CHECK(o.doRef[0][1] == 0);
    CHECK(o.doRef[0][0] == 1);
}

TEST_CASE("prehmeB64 mirrors list1 for base-layer pictures without sweeping") {
    // temporal_layer_index = 0, two lists: list 0 sweeps, list 1 MIRRORS
    // (negated MVs, same sad, performed stays 0).
    PrehmeFixture fx;
    MeCtx me{};
    me.numOfListToSearch = 2;
    me.numOfRefPicToSearch[0] = 1;
    me.numOfRefPicToSearch[1] = 1;
    me.temporalLayerIndex = 0;
    me.meEarlyExitTh = 0;
    me.prehmeL1EarlyExit = 0;
    me.hmeSearchMethod = motion::kFullSadSearch;
    me.prehmeSkipSearchLine = 0;
    me.sixteenthB64Buffer = fx.b64.data();
    me.sixteenthB64BufferStride = 16;
    me.b64Width = 64;
    me.b64Height = 64;
    me.prehmeSaCfg[0] = PrehmeFixture::saCfg(32, 16, 96, 48);
    me.prehmeSaCfg[1] = PrehmeFixture::saCfg(16, 16, 64, 32);
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me.meDsRefArray[l][r] = fx.dsRef[l][r];
            me.searchResults[l][r].doRef = 1;
        }
    }

    OPrehme start{};
    OPrehme o;
    oPrehmeB64(o, start, fx.dsRef, 900, 2, me.numOfRefPicToSearch, 0, 0, me.zzSad, 0, fx.rp, fx.b64.data(), 16,
               motion::kFullSadSearch, 0, 200, 200, me.prehmeSaCfg, 0, 0, false);

    motion::prehmeB64(me, 200, 200, 900, false);
    fx.comparePre(me, o, 2, me.numOfRefPicToSearch);
    // The mirror actually fired: list1's sad equals list0's and its MVs
    // are negated; list1 never performed a sweep.
    CHECK(o.pd[1][0][0].sad == o.pd[0][0][0].sad);
    CHECK(o.pd[1][0][0].bestMv.x == -o.pd[0][0][0].bestMv.x);
    CHECK(o.pd[1][0][0].bestMv.y == -o.pd[0][0][0].bestMv.y);
    CHECK(o.performed[1][0][0] == 0);
    CHECK(o.performed[0][0][0] == 1);
}

TEST_CASE("prehmeB64 fills skipped references and honors the early exits") {
    // (a) do_ref = 0: the fill is mv 0 / sad MAX_U32, no sweep, performed
    //     stays 0. (b) me_early_exit_th with a low zz_sad: both regions
    //     early-exit to mv 0 / sad 0 / valid 1.
    PrehmeFixture fx;
    MeCtx me{};
    me.numOfListToSearch = 1;
    me.numOfRefPicToSearch[0] = 2;
    me.numOfRefPicToSearch[1] = 0;
    me.temporalLayerIndex = 1;
    me.prehmeL1EarlyExit = 0;
    me.hmeSearchMethod = motion::kFullSadSearch;
    me.prehmeSkipSearchLine = 0;
    me.sixteenthB64Buffer = fx.b64.data();
    me.sixteenthB64BufferStride = 16;
    me.b64Width = 64;
    me.b64Height = 64;
    me.prehmeSaCfg[0] = PrehmeFixture::saCfg(32, 16, 96, 48);
    me.prehmeSaCfg[1] = PrehmeFixture::saCfg(16, 16, 64, 32);
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me.meDsRefArray[l][r] = fx.dsRef[l][r];
            me.searchResults[l][r].doRef = 1;
        }
    }

    // (a) do_ref = 0 on ref 1.
    me.searchResults[0][1].doRef = 0;
    OPrehme start{};
    start.doRef[0][1] = 0;
    OPrehme o;
    oPrehmeB64(o, start, fx.dsRef, 900, 1, me.numOfRefPicToSearch, 1, 0, me.zzSad, 0, fx.rp, fx.b64.data(), 16,
               motion::kFullSadSearch, 0, 200, 200, me.prehmeSaCfg, 0, 0, false);
    motion::prehmeB64(me, 200, 200, 900, false);
    fx.comparePre(me, o, 1, me.numOfRefPicToSearch);
    CHECK(o.pd[0][1][0].sad == 0xFFFFFFFFu);
    CHECK(o.pd[0][1][0].bestMv.x == 0);
    CHECK(o.performed[0][1][0] == 0);

    // (b) early exit on ref 0 (zz_sad below the threshold). The me_ctx
    // carries (a)'s sa fields forward - the reference's early exit does
    // not clear them - so the oracle starts from (a)'s end state too.
    me.searchResults[0][1].doRef = 1;
    OPrehme startB = o;
    startB.doRef[0][1] = 1;
    me.meEarlyExitTh = 1000;
    me.zzSad[0][0] = 10;
    OPrehme o2;
    oPrehmeB64(o2, startB, fx.dsRef, 900, 1, me.numOfRefPicToSearch, 1, 1000, me.zzSad, 0, fx.rp, fx.b64.data(),
               16, motion::kFullSadSearch, 0, 200, 200, me.prehmeSaCfg, 0, 0, false);
    motion::prehmeB64(me, 200, 200, 900, false);
    fx.comparePre(me, o2, 1, me.numOfRefPicToSearch);
    CHECK(o2.pd[0][0][0].sad == 0);
    CHECK(o2.pd[0][0][0].bestMv.x == 0);
    CHECK(o2.pd[0][0][0].bestMv.y == 0);
    CHECK(o2.pd[0][0][0].valid == 1);
    // performed stays the (a)-carried 1: the early exit skips the sweep
    // but does not reset the flag (the reference leaves it untouched).
    CHECK(o2.performed[0][0][0] == 1);
}

// ---------------------------------------------------------------------------
// hme_level0_b64 (motion_estimation.c:1768-1889). The oracle transcribes
// the decision structure + the get_hme_l0_search_area span + the
// worst-quadrant replacement.
// ---------------------------------------------------------------------------

// The get_hme_l0_search_area transcription (motion_estimation.c:1673-1731)
// over a mutable sa state.
void oHmeL0Sa(std::uint16_t& saMinW, std::uint16_t& saMinH, std::uint16_t& saMaxW, std::uint16_t& saMaxH,
              std::uint8_t enableSrAdj, std::uint8_t distanceBased, std::uint8_t thMin, std::uint8_t thMax,
              std::uint8_t listIndex, std::uint8_t refPicIndex, std::int16_t l0Mvx, std::int16_t l0Mvy,
              std::uint16_t numHmeSaW, std::uint16_t numHmeSaH, std::uint16_t dist, std::int16_t* saWidth,
              std::int16_t* saHeight) {
    if (enableSrAdj && distanceBased) {
        std::uint8_t isHor = 1, isVer = 1, isStill = 0;
        if (thMin && thMax) {
            if (listIndex || refPicIndex) {
                isVer = (std::abs(l0Mvx) < thMin && std::abs(l0Mvy) > thMax) ? 1 : 0;
                isHor = (std::abs(l0Mvx) > thMax && std::abs(l0Mvy) < thMin) ? 1 : 0;
                isStill = (std::abs(l0Mvx) < (thMin * 3) && std::abs(l0Mvy) < (thMin * 3)) ? 1 : 0;
            }
        }
        std::uint8_t xOffset = 1, yOffset = 1;
        if (!isVer) {
            yOffset = 2;
        }
        if (!isHor) {
            xOffset = 2;
        }
        saMinW = (std::uint16_t)(saMinW / (xOffset + refPicIndex));
        saMinH = (std::uint16_t)(saMinH / (yOffset + refPicIndex));
        saMaxW = (std::uint16_t)(saMaxW / (xOffset + refPicIndex));
        saMaxH = (std::uint16_t)(saMaxH / (yOffset + refPicIndex));
    }

    const std::int32_t hmeSrFactor = oScaledDist(dist);
    std::int16_t searchAreaWidth = (std::int16_t)(saMinW / numHmeSaW);
    searchAreaWidth = (std::int16_t)std::min<std::int32_t>((((searchAreaWidth * hmeSrFactor) + 15) & ~0x0F),
                                                           (((saMaxW / numHmeSaW) + 15) & ~0x0F));
    std::int16_t searchAreaHeight = (std::int16_t)(saMinH / numHmeSaH);
    searchAreaHeight =
        (std::int16_t)std::min<std::int32_t>((searchAreaHeight * hmeSrFactor), saMaxH / numHmeSaH);
    *saWidth = searchAreaWidth;
    *saHeight = searchAreaHeight;
}

struct OHme0 {
    std::int16_t xc[2][4][2][2], yc[2][4][2][2];
    std::uint64_t sad[2][4][2][2];
    std::uint16_t saMinW, saMinH, saMaxW, saMaxH;

    OHme0() {
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r)
                for (int x = 0; x < 2; ++x)
                    for (int y = 0; y < 2; ++y) {
                        xc[l][r][x][y] = 0;
                        yc[l][r][x][y] = 0;
                        sad[l][r][x][y] = 0;
                    }
        saMinW = saMinH = saMaxW = saMaxH = 0;
    }
};

// The hme_level0_b64 oracle (motion_estimation.c:1768-1889).
void oHmeLevel0B64(OHme0& t, const OPrehme& prehme, const motion::MeDsRef (&dsRef)[2][4],
                   std::uint64_t pictureNumber, std::uint8_t numOfList, const std::uint8_t (&numOfRef)[2],
                   std::uint8_t temporalLayer, std::uint32_t meEarlyExitTh, const std::uint32_t (&zzSad)[2][4],
                   std::uint32_t prevStageTh, const std::uint8_t (&doRef)[2][4], std::uint16_t saMinW,
                   std::uint16_t saMinH, std::uint16_t saMaxW, std::uint16_t saMaxH, std::uint8_t enableSrAdj,
                   std::uint8_t distanceBased, std::uint8_t thMin, std::uint8_t thMax, std::uint16_t numHmeSaW,
                   std::uint16_t numHmeSaH, std::uint8_t prehmeEnable, const motion::RefPic (&planes)[2][4],
                   const std::uint8_t* b64, std::uint32_t b64Stride, std::uint8_t method, std::uint32_t orgX,
                   std::uint32_t orgY) {
    // The sa state starts at the base fixture sizes; the base copies feed
    // the end-of-block reset the reference performs.
    t.saMinW = saMinW;
    t.saMinH = saMinH;
    t.saMaxW = saMaxW;
    t.saMaxH = saMaxH;
    const std::uint16_t baseMinW = saMinW, baseMinH = saMinH, baseMaxW = saMaxW, baseMaxH = saMaxH;
    const std::uint32_t blockWidth = 64, blockHeight = 64;
    for (int listIndex = 0; listIndex < (int)numOfList; ++listIndex) {
        for (int refPicIndex = 0; refPicIndex < (int)numOfRef[listIndex]; ++refPicIndex) {
            if (meEarlyExitTh) {
                if (zzSad[listIndex][refPicIndex] < (meEarlyExitTh >> 2)) {
                    for (int sy = 0; sy < (int)numHmeSaH; ++sy)
                        for (int sx = 0; sx < (int)numHmeSaW; ++sx) {
                            t.xc[listIndex][refPicIndex][sx][sy] = 0;
                            t.yc[listIndex][refPicIndex][sx][sy] = 0;
                            t.sad[listIndex][refPicIndex][sx][sy] = 0;
                        }
                    continue;
                }
            }
            if (prevStageTh) {
                const std::uint8_t srI = prehme.pd[listIndex][refPicIndex][0].sad <=
                        prehme.pd[listIndex][refPicIndex][1].sad
                    ? 0
                    : 1;
                if (prehme.performed[listIndex][refPicIndex][srI]) {
                    if (prehme.pd[listIndex][refPicIndex][srI].sad < (prevStageTh >> 4)) {
                        for (int sy = 0; sy < (int)numHmeSaH; ++sy)
                            for (int sx = 0; sx < (int)numHmeSaW; ++sx) {
                                t.xc[listIndex][refPicIndex][sx][sy] =
                                    prehme.pd[listIndex][refPicIndex][srI].bestMv.x;
                                t.yc[listIndex][refPicIndex][sx][sy] =
                                    prehme.pd[listIndex][refPicIndex][srI].bestMv.y;
                                t.sad[listIndex][refPicIndex][sx][sy] =
                                    prehme.pd[listIndex][refPicIndex][srI].sad;
                            }
                        continue;
                    }
                }
            }
            if (!doRef[listIndex][refPicIndex]) {
                for (int sy = 0; sy < (int)numHmeSaH; ++sy)
                    for (int sx = 0; sx < (int)numHmeSaW; ++sx) {
                        t.xc[listIndex][refPicIndex][sx][sy] = 0;
                        t.yc[listIndex][refPicIndex][sx][sy] = 0;
                        t.sad[listIndex][refPicIndex][sx][sy] = 0xFFFFFFFFu;
                    }
                continue;
            }
            if (temporalLayer > 0 || listIndex == 0) {
                std::uint16_t dist = 0;
                getMeReference(dsRef[listIndex][refPicIndex], 0, pictureNumber, &dist);
                std::int16_t saWidth = 0, saHeight = 0;
                oHmeL0Sa(t.saMinW, t.saMinH, t.saMaxW, t.saMaxH, enableSrAdj, distanceBased, thMin, thMax,
                         (std::uint8_t)listIndex, (std::uint8_t)refPicIndex, t.xc[0][0][0][0], t.yc[0][0][0][0],
                         numHmeSaW, numHmeSaH, dist, &saWidth, &saHeight);
                for (int srH = 0; srH < (int)numHmeSaH; ++srH) {
                    for (int srW = 0; srW < (int)numHmeSaW; ++srW) {
                        std::uint64_t sadO = 0;
                        std::int16_t xO = 0, yO = 0;
                        oHmeLevel0(b64, b64Stride, planes[listIndex][refPicIndex].yBuffer,
                                   planes[listIndex][refPicIndex].yStride,
                                   (std::uint16_t)planes[listIndex][refPicIndex].width,
                                   (std::uint16_t)planes[listIndex][refPicIndex].height,
                                   (std::uint16_t)planes[listIndex][refPicIndex].border, method,
                                   (std::int16_t)(orgX >> 2), (std::int16_t)(orgY >> 2), blockWidth >> 2,
                                   blockHeight >> 2, saWidth, saHeight, (std::uint32_t)srW, (std::uint32_t)srH,
                                   numHmeSaW, numHmeSaH, &sadO, &xO, &yO);
                        t.sad[listIndex][refPicIndex][srW][srH] = sadO;
                        t.xc[listIndex][refPicIndex][srW][srH] = xO;
                        t.yc[listIndex][refPicIndex][srW][srH] = yO;
                    }
                }
                if (prehmeEnable) {
                    // get_worst_quadrant (motion_estimation.c:1736-1763).
                    std::uint8_t bestW = 0, bestH = 0;
                    std::uint64_t maxSad = 0;
                    if (t.sad[listIndex][refPicIndex][0][0] > maxSad) {
                        maxSad = t.sad[listIndex][refPicIndex][0][0];
                        bestW = 0;
                        bestH = 0;
                    }
                    if (t.sad[listIndex][refPicIndex][1][0] > maxSad) {
                        maxSad = t.sad[listIndex][refPicIndex][1][0];
                        bestW = 1;
                        bestH = 0;
                    }
                    if (t.sad[listIndex][refPicIndex][0][1] > maxSad) {
                        maxSad = t.sad[listIndex][refPicIndex][0][1];
                        bestW = 0;
                        bestH = 1;
                    }
                    if (t.sad[listIndex][refPicIndex][1][1] > maxSad) {
                        bestW = 1;
                        bestH = 1;
                    }
                    const std::uint8_t srI = prehme.pd[listIndex][refPicIndex][0].sad <=
                            prehme.pd[listIndex][refPicIndex][1].sad
                        ? 0
                        : 1;
                    if (prehme.pd[listIndex][refPicIndex][srI].sad <
                        t.sad[listIndex][refPicIndex][bestW][bestH]) {
                        t.sad[listIndex][refPicIndex][bestW][bestH] = prehme.pd[listIndex][refPicIndex][srI].sad;
                        t.xc[listIndex][refPicIndex][bestW][bestH] =
                            prehme.pd[listIndex][refPicIndex][srI].bestMv.x;
                        t.yc[listIndex][refPicIndex][bestW][bestH] =
                            prehme.pd[listIndex][refPicIndex][srI].bestMv.y;
                    }
                }

                // reset base HME area
                if (enableSrAdj && distanceBased) {
                    t.saMinW = baseMinW;
                    t.saMinH = baseMinH;
                    t.saMaxW = baseMaxW;
                    t.saMaxH = baseMaxH;
                }
            }
        }
    }
}

// The D6 comparator over the full quadrant grid.
void compareHme0(const MeCtx& me, const OHme0& o, std::uint8_t numOfList, const std::uint8_t (&numOfRef)[2],
                 std::uint16_t numHmeSaW, std::uint16_t numHmeSaH) {
    for (int l = 0; l < (int)numOfList; ++l) {
        for (int r = 0; r < (int)numOfRef[l]; ++r) {
            for (int sy = 0; sy < (int)numHmeSaH; ++sy) {
                for (int sx = 0; sx < (int)numHmeSaW; ++sx) {
                    INFO("q[", l, "][", r, "][", sx, "][", sy, "]");
                    CHECK(me.xHmeLevel0SearchCenter[l][r][sx][sy] == o.xc[l][r][sx][sy]);
                    CHECK(me.yHmeLevel0SearchCenter[l][r][sx][sy] == o.yc[l][r][sx][sy]);
                    CHECK(me.hmeLevel0Sad[l][r][sx][sy] == o.sad[l][r][sx][sy]);
                }
            }
        }
    }
    CHECK(me.hmeL0Sa.saMin.width == o.saMinW);
    CHECK(me.hmeL0Sa.saMin.height == o.saMinH);
    CHECK(me.hmeL0Sa.saMax.width == o.saMaxW);
    CHECK(me.hmeL0Sa.saMax.height == o.saMaxH);
}

// The shared D6 fixture.
struct Hme0Fixture {
    PrehmeFixture fx;
    MeCtx me;

    Hme0Fixture() {
        me = MeCtx{};
        me.numOfListToSearch = 1;
        me.numOfRefPicToSearch[0] = 2;
        me.numOfRefPicToSearch[1] = 0;
        me.temporalLayerIndex = 1;
        me.meEarlyExitTh = 0;
        me.prevMeStageBasedExitTh = 0;
        me.hmeSearchMethod = motion::kFullSadSearch;
        me.prehmeSkipSearchLine = 0;
        me.sixteenthB64Buffer = fx.b64.data();
        me.sixteenthB64BufferStride = 16;
        me.b64Width = 64;
        me.b64Height = 64;
        me.numHmeSaW = 2;
        me.numHmeSaH = 2;
        me.hmeL0Sa.saMin.width = 128;
        me.hmeL0Sa.saMin.height = 64;
        me.hmeL0Sa.saMax.width = 512;
        me.hmeL0Sa.saMax.height = 256;
        me.prehmeEnable = 0;
        me.enableMeSrAdjustment = 0;
        me.distanceBasedHmeResizing = 0;
        me.reduceHmeL0SrThMin = 0;
        me.reduceHmeL0SrThMax = 0;
        for (int l = 0; l < 2; ++l) {
            for (int r = 0; r < 4; ++r) {
                me.meDsRefArray[l][r] = fx.dsRef[l][r];
                me.searchResults[l][r].doRef = 1;
            }
        }
    }
};

TEST_CASE("hmeLevel0B64 sweeps the quadrants and resets the base sa") {
    Hme0Fixture f;
    OPrehme start{};
    OHme0 o;
    oHmeLevel0B64(o, start, f.fx.dsRef, 900, 1, f.me.numOfRefPicToSearch, 1, 0, f.me.zzSad, 0, start.doRef, 128,
                  64, 512, 256, 0, 0, 0, 0, 2, 2, 0, f.fx.rp, f.fx.b64.data(), 16, motion::kFullSadSearch, 200,
                  200);
    motion::hmeLevel0B64(f.me, 200, 200, 900);
    compareHme0(f.me, o, 1, f.me.numOfRefPicToSearch, 2, 2);
    // The base sa was reset (the mutation never happened: adjustment off).
    CHECK(f.me.hmeL0Sa.saMin.width == 128);
    CHECK(f.me.hmeL0Sa.saMax.height == 256);
}

TEST_CASE("hmeLevel0B64 honors the early-exit, prev-stage and do-ref fills") {
    // (a) me_early_exit_th: zz < th >> 2 zeroes ref 0's quadrants.
    // (b) prev_me_stage_based_exit_th with a low prehme sad copies it.
    // (c) do_ref = 0 fills sad MAX_U32.
    Hme0Fixture f;
    OPrehme start{};
    start.pd[0][0][0].sad = 100;
    start.pd[0][0][0].bestMv.x = -30;
    start.pd[0][0][0].bestMv.y = -40;
    start.pd[0][0][0].valid = 1;
    start.pd[0][0][1].sad = 200;
    start.performed[0][0][0] = 1;
    start.performed[0][0][1] = 1;
    start.doRef[0][1] = 0;

    f.me.meEarlyExitTh = 4000;
    f.me.zzSad[0][0] = 500;   // < 4000 >> 2 = 1000 -> ref 0 zeroes
    f.me.zzSad[0][1] = 99999; // ref 1 does not early exit
    f.me.prevMeStageBasedExitTh = 8000;  // >> 4 = 500
    f.me.prehmeData[0][0][0] = start.pd[0][0][0];
    f.me.prehmeData[0][0][1] = start.pd[0][0][1];
    f.me.performedPhme[0][0][0] = 1;
    f.me.performedPhme[0][0][1] = 1;
    f.me.searchResults[0][1].doRef = 0;

    OPrehme o;
    OHme0 oH;
    oHmeLevel0B64(oH, start, f.fx.dsRef, 900, 1, f.me.numOfRefPicToSearch, 1, 4000, f.me.zzSad, 8000, start.doRef,
                  128, 64, 512, 256, 0, 0, 0, 0, 2, 2, 0, f.fx.rp, f.fx.b64.data(), 16, motion::kFullSadSearch,
                  200, 200);
    motion::hmeLevel0B64(f.me, 200, 200, 900);
    compareHme0(f.me, oH, 1, f.me.numOfRefPicToSearch, 2, 2);
    // The fills are live: ref 0 zeroed, ref 1 MAX_U32-filled.
    CHECK(oH.sad[0][0][0][0] == 0);
    CHECK(oH.sad[0][1][1][1] == 0xFFFFFFFFu);
}

TEST_CASE("hmeLevel0B64 replaces the worst quadrant from prehme and resizes the sa") {
    // prehme_ctrl.enable = 1 with a LOW prehme sad: the worst quadrant of
    // every ref is replaced. enable_me_sr_adjustment = 1 with
    // distance_based_hme_resizing: the sa mutates per ref then resets.
    Hme0Fixture f;
    OPrehme start{};
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            for (int s = 0; s < 2; ++s) {
                start.pd[l][r][s].sad = 30 + 5 * s;
                start.pd[l][r][s].bestMv.x = (std::int16_t)(-12 - 3 * r);
                start.pd[l][r][s].bestMv.y = (std::int16_t)(9 + 2 * r);
                start.pd[l][r][s].valid = 1;
                start.performed[l][r][s] = 1;
            }
        }
    }
    f.me.prehmeEnable = 1;
    f.me.prehmeData[0][0][0] = start.pd[0][0][0];
    f.me.prehmeData[0][0][1] = start.pd[0][0][1];
    f.me.prehmeData[0][1][0] = start.pd[0][1][0];
    f.me.prehmeData[0][1][1] = start.pd[0][1][1];
    f.me.enableMeSrAdjustment = 1;
    f.me.distanceBasedHmeResizing = 1;
    f.me.reduceHmeL0SrThMin = 8;
    f.me.reduceHmeL0SrThMax = 16;

    OPrehme o;
    OHme0 oH;
    oHmeLevel0B64(oH, start, f.fx.dsRef, 900, 1, f.me.numOfRefPicToSearch, 1, 0, f.me.zzSad, 0, start.doRef, 128,
                  64, 512, 256, 1, 1, 8, 16, 2, 2, 1, f.fx.rp, f.fx.b64.data(), 16, motion::kFullSadSearch, 200,
                  200);
    motion::hmeLevel0B64(f.me, 200, 200, 900);
    compareHme0(f.me, oH, 1, f.me.numOfRefPicToSearch, 2, 2);
    // The replacement actually fired (prehme sad 30 is below any sweep
    // result) and the sa was reset to base afterwards.
    CHECK(f.me.hmeL0Sa.saMin.width == 128);
    CHECK(f.me.hmeL0Sa.saMax.height == 256);
}
// ---------------------------------------------------------------------------
// hme_level1_b64 (motion_estimation.c:1894-1966) + hme_level2_b64
// (:1971-2019). The oracles transcribe the per-level decision structure
// over the D3 kernel transcriptions.
// ---------------------------------------------------------------------------

// The hme_level1_b64 oracle (motion_estimation.c:1894-1966).
void oHmeLevel1B64(OHme0& t, const motion::MeDsRef (&dsRef)[2][4], std::uint64_t pictureNumber,
                   std::uint8_t numOfList, const std::uint8_t (&numOfRef)[2], std::uint8_t temporalLayer,
                   std::uint32_t meEarlyExitTh, const std::uint32_t (&zzSad)[2][4], std::uint32_t prevStageTh,
                   const std::uint8_t (&doRef)[2][4], const OHme0& l0, std::uint16_t l1SaW, std::uint16_t l1SaH,
                   const motion::RefPic (&planes)[2][4], const std::uint8_t* b64, std::uint32_t b64Stride,
                   std::uint8_t method, std::uint32_t orgX, std::uint32_t orgY) {
    const std::uint32_t blockWidth = 64, blockHeight = 64;
    for (int listIndex = 0; listIndex < (int)numOfList; ++listIndex) {
        for (int refPicIndex = 0; refPicIndex < (int)numOfRef[listIndex]; ++refPicIndex) {
            std::uint16_t dist = 0;
            getMeReference(dsRef[listIndex][refPicIndex], 1, pictureNumber, &dist);
            if (temporalLayer > 0 || listIndex == 0) {
                if (meEarlyExitTh) {
                    if (zzSad[listIndex][refPicIndex] < (meEarlyExitTh >> 2)) {
                        for (int sy = 0; sy < 2; ++sy)
                            for (int sx = 0; sx < 2; ++sx) {
                                t.xc[listIndex][refPicIndex][sx][sy] = 0;
                                t.yc[listIndex][refPicIndex][sx][sy] = 0;
                                t.sad[listIndex][refPicIndex][sx][sy] = 0;
                            }
                        continue;
                    }
                }
                if (!doRef[listIndex][refPicIndex]) {
                    for (int sy = 0; sy < 2; ++sy)
                        for (int sx = 0; sx < 2; ++sx) {
                            t.xc[listIndex][refPicIndex][sx][sy] = 0;
                            t.yc[listIndex][refPicIndex][sx][sy] = 0;
                            t.sad[listIndex][refPicIndex][sx][sy] = 0xFFFFFFFFu;
                        }
                    continue;
                }
                for (int srH = 0; srH < 2; ++srH) {
                    for (int srW = 0; srW < 2; ++srW) {
                        if (prevStageTh) {
                            if (l0.sad[listIndex][refPicIndex][srW][srH] < (prevStageTh >> 5)) {
                                t.xc[listIndex][refPicIndex][srW][srH] =
                                    l0.xc[listIndex][refPicIndex][srW][srH];
                                t.yc[listIndex][refPicIndex][srW][srH] =
                                    l0.yc[listIndex][refPicIndex][srW][srH];
                                t.sad[listIndex][refPicIndex][srW][srH] =
                                    l0.sad[listIndex][refPicIndex][srW][srH];
                                continue;
                            }
                        }
                        std::uint64_t sadO = 0;
                        std::int16_t xO = 0, yO = 0;
                        oHmeLevel1(b64, b64Stride, planes[listIndex][refPicIndex].yBuffer,
                                   planes[listIndex][refPicIndex].yStride,
                                   (std::uint16_t)planes[listIndex][refPicIndex].width,
                                   (std::uint16_t)planes[listIndex][refPicIndex].height,
                                   (std::uint16_t)planes[listIndex][refPicIndex].border, method,
                                   (std::int16_t)(orgX >> 1), (std::int16_t)(orgY >> 1), blockWidth >> 1,
                                   blockHeight >> 1, (std::int16_t)l1SaW, (std::int16_t)l1SaH,
                                   (std::int16_t)(l0.xc[listIndex][refPicIndex][srW][srH] >> 1),
                                   (std::int16_t)(l0.yc[listIndex][refPicIndex][srW][srH] >> 1), &sadO, &xO,
                                   &yO);
                        t.sad[listIndex][refPicIndex][srW][srH] = sadO;
                        t.xc[listIndex][refPicIndex][srW][srH] = xO;
                        t.yc[listIndex][refPicIndex][srW][srH] = yO;
                    }
                }
            }
        }
    }
}

// The hme_level2_b64 oracle (motion_estimation.c:1971-2019): no
// early-exit / do-ref fills, only the per-quadrant prev-stage copy.
void oHmeLevel2B64(OHme0& t, const motion::MeDsRef (&dsRef)[2][4], std::uint64_t pictureNumber,
                   std::uint8_t numOfList, const std::uint8_t (&numOfRef)[2], std::uint8_t temporalLayer,
                   std::uint32_t prevStageTh, const OHme0& l1, std::uint16_t l2SaW, std::uint16_t l2SaH,
                   const motion::RefPic (&planes)[2][4], const std::uint8_t* b64, std::uint32_t b64Stride,
                   std::uint8_t method, std::uint32_t orgX, std::uint32_t orgY) {
    const std::uint32_t blockWidth = 64, blockHeight = 64;
    for (int listIndex = 0; listIndex < (int)numOfList; ++listIndex) {
        for (int refPicIndex = 0; refPicIndex < (int)numOfRef[listIndex]; ++refPicIndex) {
            std::uint16_t dist = 0;
            getMeReference(dsRef[listIndex][refPicIndex], 2, pictureNumber, &dist);
            if (temporalLayer > 0 || listIndex == 0) {
                for (int srH = 0; srH < 2; ++srH) {
                    for (int srW = 0; srW < 2; ++srW) {
                        if (prevStageTh) {
                            if (l1.sad[listIndex][refPicIndex][srW][srH] < (prevStageTh >> 2)) {
                                t.xc[listIndex][refPicIndex][srW][srH] =
                                    l1.xc[listIndex][refPicIndex][srW][srH];
                                t.yc[listIndex][refPicIndex][srW][srH] =
                                    l1.yc[listIndex][refPicIndex][srW][srH];
                                t.sad[listIndex][refPicIndex][srW][srH] =
                                    l1.sad[listIndex][refPicIndex][srW][srH];
                                continue;
                            }
                        }
                        std::uint64_t sadO = 0;
                        std::int16_t xO = 0, yO = 0;
                        oHmeLevel2(b64, b64Stride, planes[listIndex][refPicIndex].yBuffer,
                                   planes[listIndex][refPicIndex].yStride,
                                   (std::uint16_t)planes[listIndex][refPicIndex].width,
                                   (std::uint16_t)planes[listIndex][refPicIndex].height, method, (std::int16_t)orgX,
                                   (std::int16_t)orgY, blockWidth, blockHeight, (std::int16_t)l2SaW,
                                   (std::int16_t)l2SaH, l1.xc[listIndex][refPicIndex][srW][srH],
                                   l1.yc[listIndex][refPicIndex][srW][srH], &sadO, &xO, &yO);
                        t.sad[listIndex][refPicIndex][srW][srH] = sadO;
                        t.xc[listIndex][refPicIndex][srW][srH] = xO;
                        t.yc[listIndex][refPicIndex][srW][srH] = yO;
                    }
                }
            }
        }
    }
}

// The L1/L2 grid comparator over the port's x/y/sad grids.
void compareHmeGrid(const MeCtx& me, const OHme0& o, const std::int16_t (&meX)[2][4][2][2],
                    const std::int16_t (&meY)[2][4][2][2], const std::uint64_t (&meSad)[2][4][2][2],
                    std::uint8_t numOfList, const std::uint8_t (&numOfRef)[2]) {
    (void)me;
    for (int l = 0; l < (int)numOfList; ++l) {
        for (int r = 0; r < (int)numOfRef[l]; ++r) {
            for (int sy = 0; sy < 2; ++sy) {
                for (int sx = 0; sx < 2; ++sx) {
                    INFO("g[", l, "][", r, "][", sx, "][", sy, "]");
                    CHECK(meX[l][r][sx][sy] == o.xc[l][r][sx][sy]);
                    CHECK(meY[l][r][sx][sy] == o.yc[l][r][sx][sy]);
                    CHECK(meSad[l][r][sx][sy] == o.sad[l][r][sx][sy]);
                }
            }
        }
    }
}

TEST_CASE("hmeLevel1B64 sweeps, early exits, copies the prev stage, fills skipped refs") {
    // L0 centres/sads are pre-populated (the D6 driver's output state):
    // ref 0's L0 sads sit above the copy band (sweep), ref 1's below
    // th >> 5 (copy); a second sub-state exercises the zz early exit and
    // the do-ref fill.
    PrehmeFixture fx;
    MeCtx me{};
    me.numOfListToSearch = 1;
    me.numOfRefPicToSearch[0] = 2;
    me.numOfRefPicToSearch[1] = 0;
    me.temporalLayerIndex = 1;
    me.meEarlyExitTh = 0;
    me.prevMeStageBasedExitTh = 1000;
    me.hmeSearchMethod = motion::kFullSadSearch;
    me.quarterB64Buffer = fx.b64_32.data();
    me.quarterB64BufferStride = 32;
    me.b64Width = 64;
    me.b64Height = 64;
    me.numHmeSaW = 2;
    me.numHmeSaH = 2;
    me.hmeL1Sa.width = 40;
    me.hmeL1Sa.height = 40;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me.meDsRefArray[l][r] = fx.dsRef[l][r];
            me.searchResults[l][r].doRef = 1;
        }
    }
    // Ref 0's L0 inputs sit at -160: the >>1 input window is [0,40) and
    // the >>2 mutant's window is [40,80) - disjoint - and a zero-SAD patch
    // of the quarter source is placed at [8,40)x[8,40) so only the correct
    // shift finds it. The sharpened discriminator for the input-MV shift.
    for (std::uint32_t y = 8; y < 40; ++y) {
        for (std::uint32_t x = 8; x < 40; ++x) {
            fx.planes[0][0][y * PrehmeFixture::kStride + x] =
                fx.b64_32[((y - 8) * 32) + (x - 8)];
        }
    }
    const std::int16_t x0[2] = {-160, 8};
    const std::int16_t y0[2] = {-160, 6};
    const std::uint64_t s0[2] = {777, 3};
    OHme0 l0;
    for (int sy = 0; sy < 2; ++sy) {
        for (int sx = 0; sx < 2; ++sx) {
            me.xHmeLevel0SearchCenter[0][0][sx][sy] = x0[sx];
            me.yHmeLevel0SearchCenter[0][0][sx][sy] = y0[sy];
            me.hmeLevel0Sad[0][0][sx][sy] = s0[sx] + (std::uint64_t)sy;
            me.xHmeLevel0SearchCenter[0][1][sx][sy] = x0[1 - sx];
            me.yHmeLevel0SearchCenter[0][1][sx][sy] = y0[1 - sy];
            me.hmeLevel0Sad[0][1][sx][sy] = 3 + sx;
            l0.xc[0][0][sx][sy] = x0[sx];
            l0.yc[0][0][sx][sy] = y0[sy];
            l0.sad[0][0][sx][sy] = s0[sx] + (std::uint64_t)sy;
            l0.xc[0][1][sx][sy] = x0[1 - sx];
            l0.yc[0][1][sx][sy] = y0[1 - sy];
            l0.sad[0][1][sx][sy] = 3 + sx;
        }
    }
    std::uint8_t doRef[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};

    OHme0 o;
    oHmeLevel1B64(o, fx.dsRef, 900, 1, me.numOfRefPicToSearch, 1, 0, me.zzSad, 1000, doRef, l0, 40, 40, fx.rp,
                  fx.b64_32.data(), 32, motion::kFullSadSearch, 200, 200);
    motion::hmeLevel1B64(me, 200, 200, 900);
    compareHmeGrid(me, o, me.xHmeLevel1SearchCenter, me.yHmeLevel1SearchCenter, me.hmeLevel1Sad, 1,
                   me.numOfRefPicToSearch);
    // The copy is live: ref 1's quadrants took the L0 values verbatim,
    // ref 0's are fresh sweep results (not the L0 copies).
    CHECK(o.xc[0][1][0][0] == x0[1]);
    CHECK(o.sad[0][1][0][0] == 3);
    // Ref 0 found the patch: zero SAD. The patch is picture-aligned at
    // (0,0) (the fixture's yBuffer sits at plane row/col 8), so the raw
    // hit is (0,0) and the MV is (0 + -100) * 2 = -200.
    CHECK(o.sad[0][0][0][0] == 0);
    CHECK(o.xc[0][0][0][0] == -200);

    // The early exit + the do-ref fill.
    me.meEarlyExitTh = 4000;
    me.zzSad[0][0] = 500;  // < th >> 2 = 1000
    me.zzSad[0][1] = 999999;  // ref 1 does not early exit; the fill discriminates
    me.searchResults[0][1].doRef = 0;
    doRef[0][0] = 1;
    doRef[0][1] = 0;
    OHme0 o2;
    oHmeLevel1B64(o2, fx.dsRef, 900, 1, me.numOfRefPicToSearch, 1, 4000, me.zzSad, 1000, doRef, l0, 40, 40, fx.rp,
                  fx.b64_32.data(), 32, motion::kFullSadSearch, 200, 200);
    motion::hmeLevel1B64(me, 200, 200, 900);
    compareHmeGrid(me, o2, me.xHmeLevel1SearchCenter, me.yHmeLevel1SearchCenter, me.hmeLevel1Sad, 1,
                   me.numOfRefPicToSearch);
    CHECK(o2.sad[0][0][0][0] == 0);
    CHECK(o2.sad[0][1][0][0] == 0xFFFFFFFFu);
}

TEST_CASE("hmeLevel2B64 sweeps with the prev-stage copy and no fills") {
    // L1 centres/sads pre-populated: ref 0's sads above the copy band
    // (sweep at full resolution), ref 1's below th >> 2 = 250 (copy).
    PrehmeFixture fx;
    MeCtx me{};
    me.numOfListToSearch = 1;
    me.numOfRefPicToSearch[0] = 2;
    me.numOfRefPicToSearch[1] = 0;
    me.temporalLayerIndex = 1;
    me.prevMeStageBasedExitTh = 1000;
    me.hmeSearchMethod = motion::kFullSadSearch;
    me.b64SrcPtr = fx.b64_64.data();
    me.b64SrcStride = 64;
    me.b64Width = 64;
    me.b64Height = 64;
    me.numHmeSaW = 2;
    me.numHmeSaH = 2;
    me.hmeL2Sa.width = 48;
    me.hmeL2Sa.height = 48;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me.meDsRefArray[l][r] = fx.dsRef[l][r];
            me.searchResults[l][r].doRef = 1;
        }
    }
    OHme0 l1;
    for (int sy = 0; sy < 2; ++sy) {
        for (int sx = 0; sx < 2; ++sx) {
            const std::int16_t xv = (std::int16_t)(-30 + 40 * sx);
            const std::int16_t yv = (std::int16_t)(20 - 50 * sy);
            me.xHmeLevel1SearchCenter[0][0][sx][sy] = xv;
            me.yHmeLevel1SearchCenter[0][0][sx][sy] = yv;
            me.hmeLevel1Sad[0][0][sx][sy] = 5000 + 100 * sx + 7 * sy;
            me.xHmeLevel1SearchCenter[0][1][sx][sy] = (std::int16_t)(5 + sx);
            me.yHmeLevel1SearchCenter[0][1][sx][sy] = (std::int16_t)(-7 + sy);
            me.hmeLevel1Sad[0][1][sx][sy] = 100 + sx;
            l1.xc[0][0][sx][sy] = xv;
            l1.yc[0][0][sx][sy] = yv;
            l1.sad[0][0][sx][sy] = 5000 + 100 * sx + 7 * sy;
            l1.xc[0][1][sx][sy] = (std::int16_t)(5 + sx);
            l1.yc[0][1][sx][sy] = (std::int16_t)(-7 + sy);
            l1.sad[0][1][sx][sy] = 100 + sx;
        }
    }

    OHme0 o;
    oHmeLevel2B64(o, fx.dsRef, 900, 1, me.numOfRefPicToSearch, 1, 1000, l1, 48, 48, fx.rp, fx.b64_64.data(), 64,
                  motion::kFullSadSearch, 200, 200);
    motion::hmeLevel2B64(me, 200, 200, 900);
    compareHmeGrid(me, o, me.xHmeLevel2SearchCenter, me.yHmeLevel2SearchCenter, me.hmeLevel2Sad, 1,
                   me.numOfRefPicToSearch);
    CHECK(o.sad[0][1][0][0] == 100);
    CHECK(o.sad[0][0][0][0] != 5000);
}

// ---------------------------------------------------------------------------
// set_final_search_centre_sb (motion_estimation.c:2025-2189). The oracle
// transcribes the per-level quadrant scan ([1][0] start, row-major,
// strict <) and the best-(list, ref) tracking.
// ---------------------------------------------------------------------------

// The per-level scan oracle (motion_estimation.c:2064-:2092 shape):
// seeds [0][0], scans w=1.. then rows, strict <.
void oScanLevel(const std::uint64_t (&sad)[2][2], const std::int16_t (&xc)[2][2], const std::int16_t (&yc)[2][2],
                std::int16_t* xOut, std::int16_t* yOut, std::uint64_t* sadOut) {
    std::int16_t x = xc[0][0], y = yc[0][0];
    std::uint64_t best = sad[0][0];
    std::uint32_t w = 1, h = 0;
    while (h < 2) {
        while (w < 2) {
            if (sad[w][h] < best) {
                x = xc[w][h];
                y = yc[w][h];
                best = sad[w][h];
            }
            ++w;
        }
        w = 0;
        ++h;
    }
    *xOut = x;
    *yOut = y;
    *sadOut = best;
}

// The set_final_search_centre_sb oracle. NOTE: hmeMvSad lives OUTSIDE the
// loops like the reference's local - the base-layer list 1 inherits the
// stale list-0 value (the reference's own "not valid in all cases" quirk).
void oSetFinal(OHme0& l0, OHme0& l1, OHme0& l2, std::uint8_t numOfList, const std::uint8_t (&numOfRef)[2],
               std::uint8_t temporalLayer, bool enableHme, bool e0, bool e1, bool e2,
               std::int16_t outX[2][4], std::int16_t outY[2][4], std::uint64_t outSad[2][4],
               std::uint8_t* bestList, std::uint8_t* bestRef) {
    std::uint64_t bestCost = ~0ull;
    std::uint64_t hmeMvSad = 0;
    *bestList = 0;
    *bestRef = 0;
    for (int listIndex = 0; listIndex < (int)numOfList; ++listIndex) {
        for (int refPicIndex = 0; refPicIndex < (int)numOfRef[listIndex]; ++refPicIndex) {
            std::int16_t xCenter = 0, yCenter = 0;
            if (temporalLayer > 0 || listIndex == 0) {
                if (enableHme) {
                    // The three sequential if-blocks: the LAST enabled
                    // level's scan output stands.
                    if (e0 && !e1 && !e2) {
                        oScanLevel(l0.sad[listIndex][refPicIndex], l0.xc[listIndex][refPicIndex],
                                   l0.yc[listIndex][refPicIndex], &xCenter, &yCenter, &hmeMvSad);
                    }
                    if (e1 && !e2) {
                        oScanLevel(l1.sad[listIndex][refPicIndex], l1.xc[listIndex][refPicIndex],
                                   l1.yc[listIndex][refPicIndex], &xCenter, &yCenter, &hmeMvSad);
                    }
                    if (e2) {
                        oScanLevel(l2.sad[listIndex][refPicIndex], l2.xc[listIndex][refPicIndex],
                                   l2.yc[listIndex][refPicIndex], &xCenter, &yCenter, &hmeMvSad);
                    }
                }
            } else {
                xCenter = 0;
                yCenter = 0;
            }
            outX[listIndex][refPicIndex] = xCenter;
            outY[listIndex][refPicIndex] = yCenter;
            outSad[listIndex][refPicIndex] = hmeMvSad;
            if (hmeMvSad < bestCost) {
                bestCost = hmeMvSad;
                *bestList = (std::uint8_t)listIndex;
                *bestRef = (std::uint8_t)refPicIndex;
            }
        }
    }
}

TEST_CASE("setFinalSearchCentreSb picks the enabled level's best quadrant") {
    // Distinct quadrant sads at every level; the scan order is [0][0]
    // seed then [1][0], [0][1], [1][1] with strict <; L2 beats L1 beats
    // L0 when several levels are enabled; base-layer list 1 zeroes; the
    // best (list, ref) tracks the smallest sad.
    PrehmeFixture fx;
    MeCtx me{};
    me.numOfListToSearch = 2;
    me.numOfRefPicToSearch[0] = 2;
    me.numOfRefPicToSearch[1] = 1;
    me.temporalLayerIndex = 1;
    me.enableHmeFlag = true;
    me.enableHmeLevel0Flag = true;
    me.enableHmeLevel1Flag = false;
    me.enableHmeLevel2Flag = false;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me.meDsRefArray[l][r] = fx.dsRef[l][r];
        }
    }

    OHme0 l0, l1, l2;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            for (int sy = 0; sy < 2; ++sy) {
                for (int sx = 0; sx < 2; ++sx) {
                    l0.sad[l][r][sx][sy] = 1000 + 100 * r + 10 * sx + sy;
                    l0.xc[l][r][sx][sy] = (std::int16_t)(-3 * sx);
                    l0.yc[l][r][sx][sy] = (std::int16_t)(7 * sy);
                    l1.sad[l][r][sx][sy] = 2000 + 100 * r + 10 * sx + sy;
                    l1.xc[l][r][sx][sy] = (std::int16_t)(-5 * sx);
                    l1.yc[l][r][sx][sy] = (std::int16_t)(11 * sy);
                    l2.sad[l][r][sx][sy] = 3000 + 100 * r + 10 * sx + sy;
                    l2.xc[l][r][sx][sy] = (std::int16_t)(-9 * sx);
                    l2.yc[l][r][sx][sy] = (std::int16_t)(13 * sy);
                }
            }
            me.xHmeLevel0SearchCenter[l][r][0][0] = l0.xc[l][r][0][0];
            me.xHmeLevel0SearchCenter[l][r][1][0] = l0.xc[l][r][1][0];
            me.xHmeLevel0SearchCenter[l][r][0][1] = l0.xc[l][r][0][1];
            me.xHmeLevel0SearchCenter[l][r][1][1] = l0.xc[l][r][1][1];
            me.yHmeLevel0SearchCenter[l][r][0][0] = l0.yc[l][r][0][0];
            me.yHmeLevel0SearchCenter[l][r][1][0] = l0.yc[l][r][1][0];
            me.yHmeLevel0SearchCenter[l][r][0][1] = l0.yc[l][r][0][1];
            me.yHmeLevel0SearchCenter[l][r][1][1] = l0.yc[l][r][1][1];
            me.hmeLevel0Sad[l][r][0][0] = l0.sad[l][r][0][0];
            me.hmeLevel0Sad[l][r][1][0] = l0.sad[l][r][1][0];
            me.hmeLevel0Sad[l][r][0][1] = l0.sad[l][r][0][1];
            me.hmeLevel0Sad[l][r][1][1] = l0.sad[l][r][1][1];
            me.xHmeLevel1SearchCenter[l][r][0][0] = l1.xc[l][r][0][0];
            me.xHmeLevel1SearchCenter[l][r][1][0] = l1.xc[l][r][1][0];
            me.xHmeLevel1SearchCenter[l][r][0][1] = l1.xc[l][r][0][1];
            me.xHmeLevel1SearchCenter[l][r][1][1] = l1.xc[l][r][1][1];
            me.yHmeLevel1SearchCenter[l][r][0][0] = l1.yc[l][r][0][0];
            me.yHmeLevel1SearchCenter[l][r][1][0] = l1.yc[l][r][1][0];
            me.yHmeLevel1SearchCenter[l][r][0][1] = l1.yc[l][r][0][1];
            me.yHmeLevel1SearchCenter[l][r][1][1] = l1.yc[l][r][1][1];
            me.hmeLevel1Sad[l][r][0][0] = l1.sad[l][r][0][0];
            me.hmeLevel1Sad[l][r][1][0] = l1.sad[l][r][1][0];
            me.hmeLevel1Sad[l][r][0][1] = l1.sad[l][r][0][1];
            me.hmeLevel1Sad[l][r][1][1] = l1.sad[l][r][1][1];
            me.xHmeLevel2SearchCenter[l][r][0][0] = l2.xc[l][r][0][0];
            me.xHmeLevel2SearchCenter[l][r][1][0] = l2.xc[l][r][1][0];
            me.xHmeLevel2SearchCenter[l][r][0][1] = l2.xc[l][r][0][1];
            me.xHmeLevel2SearchCenter[l][r][1][1] = l2.xc[l][r][1][1];
            me.yHmeLevel2SearchCenter[l][r][0][0] = l2.yc[l][r][0][0];
            me.yHmeLevel2SearchCenter[l][r][1][0] = l2.yc[l][r][1][0];
            me.yHmeLevel2SearchCenter[l][r][0][1] = l2.yc[l][r][0][1];
            me.yHmeLevel2SearchCenter[l][r][1][1] = l2.yc[l][r][1][1];
            me.hmeLevel2Sad[l][r][0][0] = l2.sad[l][r][0][0];
            me.hmeLevel2Sad[l][r][1][0] = l2.sad[l][r][1][0];
            me.hmeLevel2Sad[l][r][0][1] = l2.sad[l][r][0][1];
            me.hmeLevel2Sad[l][r][1][1] = l2.sad[l][r][1][1];
        }
    }

    std::int16_t ox[2][4], oy[2][4];
    std::uint64_t osad[2][4];
    std::uint8_t obList = 0, obRef = 0;
    oSetFinal(l0, l1, l2, 2, me.numOfRefPicToSearch, 1, true, true, false, false, ox, oy, osad, &obList, &obRef);
    motion::setFinalSearchCentreSb(me);
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < (int)me.numOfRefPicToSearch[l]; ++r) {
            INFO("sc[", l, "][", r, "]");
            CHECK(me.searchResults[l][r].hmeScX == ox[l][r]);
            CHECK(me.searchResults[l][r].hmeScY == oy[l][r]);
            CHECK(me.searchResults[l][r].hmeSad == osad[l][r]);
        }
    }
    CHECK(me.bestListIdx == obList);
    CHECK(me.bestRefIdx == obRef);
    // The L0 min is at [0][0] (1000): the winner is list 0 ref 0.
    CHECK(me.bestListIdx == 0);
    CHECK(me.bestRefIdx == 0);

    // L1 + L2 enabled: L2 wins; the winner's sad is L2's.
    me.enableHmeLevel1Flag = true;
    me.enableHmeLevel2Flag = true;
    oSetFinal(l0, l1, l2, 2, me.numOfRefPicToSearch, 1, true, true, true, true, ox, oy, osad, &obList, &obRef);
    motion::setFinalSearchCentreSb(me);
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < (int)me.numOfRefPicToSearch[l]; ++r) {
            INFO("sc2[", l, "][", r, "]");
            CHECK(me.searchResults[l][r].hmeScX == ox[l][r]);
            CHECK(me.searchResults[l][r].hmeScY == oy[l][r]);
            CHECK(me.searchResults[l][r].hmeSad == osad[l][r]);
        }
    }

    // HME off: the centers zero and the sad stays 0.
    me.enableHmeFlag = false;
    oSetFinal(l0, l1, l2, 2, me.numOfRefPicToSearch, 1, false, true, true, true, ox, oy, osad, &obList, &obRef);
    motion::setFinalSearchCentreSb(me);
    CHECK(me.searchResults[0][0].hmeScX == 0);
    CHECK(me.searchResults[0][0].hmeSad == 0);

    // Base-layer list 1 zeroes even with HME on (temporalLayerIndex = 0).
    me.enableHmeFlag = true;
    me.temporalLayerIndex = 0;
    oSetFinal(l0, l1, l2, 2, me.numOfRefPicToSearch, 0, true, true, true, true, ox, oy, osad, &obList, &obRef);
    motion::setFinalSearchCentreSb(me);
    CHECK(me.searchResults[1][0].hmeScX == 0);
    CHECK(me.searchResults[1][0].hmeScY == 0);
    // The hme_sad is the STALE list-0 value (the reference does not reset
    // hmeMvSad in the else branch; its own comment: "not valid in all
    // cases").
    CHECK(me.searchResults[1][0].hmeSad == osad[1][0]);
    // With L2 enabled the stale value is list 0 ref 1's L2 scan result.
    CHECK(me.searchResults[1][0].hmeSad == 3100);
    CHECK(me.searchResults[0][0].hmeScX == l2.xc[0][0][0][0]);
    CHECK(me.searchResults[0][0].hmeSad == l2.sad[0][0][0][0]);
}

TEST_CASE("setFinalSearchCentreSb scan order: first minimum wins, seed on ties") {
    // All four quadrants equal: strict < keeps the [0][0] seed's x/y.
    // A later minimum displaces it in the [1][0], [0][1], [1][1] order.
    PrehmeFixture fx;
    MeCtx me{};
    me.numOfListToSearch = 1;
    me.numOfRefPicToSearch[0] = 1;
    me.numOfRefPicToSearch[1] = 0;
    me.temporalLayerIndex = 1;
    me.enableHmeFlag = true;
    me.enableHmeLevel0Flag = true;
    me.enableHmeLevel1Flag = false;
    me.enableHmeLevel2Flag = false;
    me.numHmeSaW = 2;
    me.numHmeSaH = 2;
    me.meDsRefArray[0][0] = fx.dsRef[0][0];

    // (a) all equal -> seed.
    for (int sy = 0; sy < 2; ++sy) {
        for (int sx = 0; sx < 2; ++sx) {
            me.xHmeLevel0SearchCenter[0][0][sx][sy] = (std::int16_t)(10 * sx);
            me.yHmeLevel0SearchCenter[0][0][sx][sy] = (std::int16_t)(20 * sy);
            me.hmeLevel0Sad[0][0][sx][sy] = 500;
        }
    }
    motion::setFinalSearchCentreSb(me);
    CHECK(me.searchResults[0][0].hmeScX == 0);
    CHECK(me.searchResults[0][0].hmeScY == 0);
    CHECK(me.searchResults[0][0].hmeSad == 500);

    // (b) [0][1] is the unique minimum.
    me.hmeLevel0Sad[0][0][0][1] = 400;
    motion::setFinalSearchCentreSb(me);
    CHECK(me.searchResults[0][0].hmeScX == 0);
    CHECK(me.searchResults[0][0].hmeScY == 20);
    CHECK(me.searchResults[0][0].hmeSad == 400);

    // (c) [1][0] is the unique minimum (scanned before [0][1]).
    me.hmeLevel0Sad[0][0][0][1] = 500;
    me.hmeLevel0Sad[0][0][1][0] = 300;
    motion::setFinalSearchCentreSb(me);
    CHECK(me.searchResults[0][0].hmeScX == 10);
    CHECK(me.searchResults[0][0].hmeScY == 0);
    CHECK(me.searchResults[0][0].hmeSad == 300);
}

// ---------------------------------------------------------------------------
// init_zz_sad (motion_estimation.c:2192-2243) + hme_b64 (:2248-2287).
// ---------------------------------------------------------------------------

// The get_zz_sad transcription (motion_estimation.c:1540-1561): the nxm
// SAD at the b64 origin over the ORIGINAL picture with both strides
// doubled and the height halved, then << 1.
std::uint32_t oZzSad(const std::uint8_t* src, std::uint32_t srcStride, const std::uint8_t* refY,
                     std::uint32_t refStride, std::int16_t orgX, std::int16_t orgY, std::uint32_t w,
                     std::uint32_t h) {
    const std::int32_t idx = orgX + orgY * (std::int32_t)refStride;
    return oSad(src, srcStride << 1, refY + idx, refStride << 1, h >> 1, w) << 1;
}

// The init_zz_sad oracle (motion_estimation.c:2192-2243): the temporal
// gate, the normalization, the zz prune tail and the safe-limit branch.
struct OZz {
    std::uint32_t zz[2][4] = {};
    std::uint8_t doRef[2][4] = {};
};

void oInitZzSad(OZz& t, const motion::MeDsRef (&dsRef)[2][4], std::uint8_t numOfList,
                const std::uint8_t (&numOfRef)[2], std::uint8_t temporalLayer,
                std::uint32_t b64W, std::uint32_t b64H, std::uint32_t orgX, std::uint32_t orgY,
                const std::uint8_t* b64, std::uint32_t b64Stride, bool frameBoosted, std::uint32_t zzSadTh,
                std::uint16_t zzSadPct, std::uint32_t safeLimitTh, bool frameLeaf, std::uint8_t hierLevels,
                bool similarBrightness, std::uint8_t (&doRef)[2][4]) {
    std::uint32_t bestZzSad = 0xFFFFFFFFu;
    for (int listI = 0; listI < (int)numOfList; ++listI) {
        for (int refI = 0; refI < (int)numOfRef[listI]; ++refI) {
            if (temporalLayer > 0 || listI == 0) {
                const std::uint32_t raw =
                    oZzSad(b64, b64Stride, dsRef[listI][refI].picture.yBuffer,
                           dsRef[listI][refI].picture.yStride, (std::int16_t)orgX, (std::int16_t)orgY, b64W, b64H);
                const std::uint32_t zz = (std::uint32_t)(((std::uint64_t)raw * 64 * 64) / (b64W * b64H));
                t.zz[listI][refI] = zz;
                bestZzSad = std::min<std::uint32_t>(bestZzSad, zz);
            }
        }
    }
    if (!frameBoosted && bestZzSad < zzSadTh) {
        for (int listI = 0; listI < (int)numOfList; ++listI) {
            for (int refI = 0; refI < (int)numOfRef[listI]; ++refI) {
                if (refI == 0) {
                    continue;
                }
                if ((t.zz[listI][refI] - bestZzSad) * 100 > ((std::uint32_t)zzSadPct * bestZzSad)) {
                    doRef[listI][refI] = 0;
                }
            }
        }
    }
    if (safeLimitTh) {
        bool meSafeLimitRefs = false;
        if (hierLevels > 0 && numOfList == 2 && frameLeaf && similarBrightness && t.zz[0][0] < safeLimitTh &&
            t.zz[1][0] < safeLimitTh) {
            meSafeLimitRefs = true;
        }
        for (int listI = 0; listI < (int)numOfList; ++listI) {
            for (int refI = 0; refI < (int)numOfRef[listI]; ++refI) {
                if (meSafeLimitRefs && refI > 0) {
                    doRef[listI][refI] = 0;
                }
            }
        }
    }
}

TEST_CASE("initZzSad normalizes, prunes by pct and applies the safe limit") {
    // b64Width = 32 exercises the (sad * 64 * 64) / (w * h) normalization
    // (x2 for a half-width block). The original pictures carry distinct
    // planes so ref 1's zz deviates beyond the pct; the safe-limit
    // conjuncts are enumerated.
    PrehmeFixture fx;
    // Distinct original pictures per (list, ref): the picture RefPic is
    // the same plane; content identical would zero the zz - use different
    // plane offsets via distinct seeds already in fx.
    MeCtx me{};
    me.numOfListToSearch = 2;
    me.numOfRefPicToSearch[0] = 2;
    me.numOfRefPicToSearch[1] = 2;
    me.temporalLayerIndex = 1;
    me.sixteenthB64Buffer = fx.b64.data();
    me.sixteenthB64BufferStride = 16;
    me.b64SrcPtr = fx.b64_64.data();
    me.b64SrcStride = 32;
    me.b64Width = 32;
    me.b64Height = 64;
    me.zzSadTh = 0xFFFFFFFFu;
    me.zzSadPct = 10;
    me.meSafeLimitZzTh = 0;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me.meDsRefArray[l][r] = fx.dsRef[l][r];
            me.searchResults[l][r].doRef = 1;
        }
    }

    OZz o;
    std::uint8_t oDoRef[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
    oInitZzSad(o, fx.dsRef, 2, me.numOfRefPicToSearch, 1, 32, 64, 16, 16, fx.b64_64.data(), 32, false, 0xFFFFFFFFu,
               10, 0, false, 0, false, oDoRef);

    motion::initZzSad(me, 16, 16, false, false, 0, false);
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < (int)me.numOfRefPicToSearch[l]; ++r) {
            INFO("zz[", l, "][", r, "]");
            CHECK(me.zzSad[l][r] == o.zz[l][r]);
            CHECK(me.searchResults[l][r].doRef == oDoRef[l][r]);
        }
    }
    // The normalization is live: a 32-wide b64 doubles the raw sad.
    CHECK(o.zz[0][0] > 0);
    // The pct prune, derived from the oracle's own zz values (pct = 10
    // here): a ref prunes iff (zz - best) * 100 > 10 * best.
    const std::uint32_t bestAll = std::min(std::min(o.zz[0][0], o.zz[0][1]),
                                           std::min(o.zz[1][0], o.zz[1][1]));
    const std::uint32_t dev01 = o.zz[0][1] > bestAll ? (o.zz[0][1] - bestAll) * 100 : 0;
    const std::uint32_t dev11 = o.zz[1][1] > bestAll ? (o.zz[1][1] - bestAll) * 100 : 0;
    const std::uint8_t want01 = dev01 > 10 * bestAll ? 0 : 1;
    const std::uint8_t want11 = dev11 > 10 * bestAll ? 0 : 1;
    CHECK(oDoRef[0][1] == want01);
    CHECK(oDoRef[1][1] == want11);

    // The safe-limit branch: all five conjuncts true -> refs > 0 pruned.
    MeCtx me2{};
    me2.numOfListToSearch = 2;
    me2.numOfRefPicToSearch[0] = 2;
    me2.numOfRefPicToSearch[1] = 2;
    me2.temporalLayerIndex = 0;
    me2.sixteenthB64Buffer = fx.b64.data();
    me2.sixteenthB64BufferStride = 16;
    me2.b64SrcPtr = fx.b64_64.data();
    me2.b64SrcStride = 64;
    me2.b64Width = 64;
    me2.b64Height = 64;
    me2.zzSadTh = 0;
    me2.meSafeLimitZzTh = 0xFFFFFFFFu;
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me2.meDsRefArray[l][r] = fx.dsRef[l][r];
            me2.searchResults[l][r].doRef = 1;
        }
    }
    // Make both list-0 zz values small: list 1 mirrors nothing here - the
    // safe limit needs zz[0][0] and zz[1][0] small. The planes differ per
    // (l, r), so instead pin the conjunct set: hierarchicalLevels = 1,
    // frameLeaf, similarBrightness true. zz[0][0] / zz[1][0] use the
    // picture planes of (0,0) / (1,0); whether they fall below the huge
    // threshold is irrelevant - it is 0xFFFFFFFF.
    std::uint8_t doRef2[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
    OZz o2;
    oInitZzSad(o2, fx.dsRef, 2, me2.numOfRefPicToSearch, 0, 64, 64, 16, 16, fx.b64_64.data(), 64, false, 0,
               0, 0xFFFFFFFFu, true, 1, true, doRef2);
    motion::initZzSad(me2, 16, 16, false, true, 1, true);
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < (int)me2.numOfRefPicToSearch[l]; ++r) {
            CHECK(me2.zzSad[l][r] == o2.zz[l][r]);
            CHECK(me2.searchResults[l][r].doRef == doRef2[l][r]);
        }
    }
    CHECK(doRef2[0][1] == 0);
    CHECK(doRef2[1][1] == 0);
    CHECK(doRef2[0][0] == 1);
    CHECK(doRef2[1][0] == 1);

    // One conjunct broken (frameLeaf false): no pruning.
    MeCtx me3 = me2;
    me3.searchResults[0][1].doRef = 1;
    me3.searchResults[1][1].doRef = 1;
    std::uint8_t doRef3[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
    OZz o3;
    oInitZzSad(o3, fx.dsRef, 2, me3.numOfRefPicToSearch, 0, 64, 64, 16, 16, fx.b64_64.data(), 64, false, 0, 0,
               0xFFFFFFFFu, false, 1, true, doRef3);
    motion::initZzSad(me3, 16, 16, false, false, 1, true);
    CHECK(me3.searchResults[0][1].doRef == 1);
    CHECK(me3.searchResults[1][1].doRef == 1);
    CHECK(doRef3[0][1] == 1);
}

TEST_CASE("hmeB64 orchestrates zz init, prehme, levels, final centre and MCTF counting") {
    // A full pass: temporal layer 1, one list, one ref; L0 enabled with
    // controlled quadrant sads; prehme disabled; then the MCTF counter
    // variant with a known hme_sc.
    PrehmeFixture fx;
    MeCtx me{};
    me.numOfListToSearch = 1;
    me.numOfRefPicToSearch[0] = 1;
    me.numOfRefPicToSearch[1] = 0;
    me.temporalLayerIndex = 1;
    me.hmeSearchMethod = motion::kFullSadSearch;
    me.sixteenthB64Buffer = fx.b64.data();
    me.sixteenthB64BufferStride = 16;
    me.quarterB64Buffer = fx.b64_32.data();
    me.quarterB64BufferStride = 32;
    me.b64SrcPtr = fx.b64_64.data();
    me.b64SrcStride = 64;
    me.b64Width = 64;
    me.b64Height = 64;
    me.numHmeSaW = 2;
    me.numHmeSaH = 2;
    me.hmeL0Sa.saMin.width = 128;
    me.hmeL0Sa.saMin.height = 64;
    me.hmeL0Sa.saMax.width = 512;
    me.hmeL0Sa.saMax.height = 256;
    me.hmeL1Sa.width = 40;
    me.hmeL1Sa.height = 40;
    me.hmeL2Sa.width = 48;
    me.hmeL2Sa.height = 48;
    me.enableHmeFlag = true;
    me.enableHmeLevel0Flag = true;
    me.enableHmeLevel1Flag = false;
    me.enableHmeLevel2Flag = false;
    me.prehmeEnable = 0;
    me.meEarlyExitTh = 0;
    me.meSafeLimitZzTh = 0;
    me.meType = 0;  // not ME_MCTF
    for (int l = 0; l < 2; ++l) {
        for (int r = 0; r < 4; ++r) {
            me.meDsRefArray[l][r] = fx.dsRef[l][r];
            me.searchResults[l][r].doRef = 1;
        }
    }

    motion::hmeB64(me, 192, 192, 900, false, false, 0, false);
    // The L0 sweep ran (nonzero centres/sads at all four quadrants) and
    // set_final wrote the hme_sc.
    CHECK(me.hmeLevel0Sad[0][0][0][0] != 0);
    CHECK(me.hmeLevel0Sad[0][0][1][1] != 0);
    CHECK(me.searchResults[0][0].hmeSad != 0);
    const bool centreMoved = me.searchResults[0][0].hmeScX != 0 || me.searchResults[0][0].hmeScY != 0;
    CHECK(centreMoved);
    // MCTF off: the counters untouched.
    CHECK(me.tfTotHorzBlks == 0);
    CHECK(me.tfTotVertBlks == 0);

    // MCTF variant: the counters count the horizontal/vertical motion of
    // the final centre.
    MeCtx me2 = me;
    me2.meType = motion::kMeMctf;
    me2.tfTotHorzBlks = 0;
    me2.tfTotVertBlks = 0;
    motion::hmeB64(me2, 192, 192, 900, false, false, 0, false);
    const std::int16_t scx = me2.searchResults[0][0].hmeScX;
    const std::int16_t scy = me2.searchResults[0][0].hmeScY;
    if (std::abs(scx) > std::abs(scy)) {
        CHECK(me2.tfTotHorzBlks == 1);
        CHECK(me2.tfTotVertBlks == 0);
    } else {
        CHECK(me2.tfTotHorzBlks == 0);
        CHECK(me2.tfTotVertBlks == 1);
    }

    // The zz init ran because me_early_exit_th is set: a low zz prunes
    // nothing here (single ref) but the zz value itself is written.
    MeCtx me3 = me;
    me3.meEarlyExitTh = 0;
    me3.meSafeLimitZzTh = 1;
    // PrehmeFixture's dsRef pictures are 64x64 with an 8-px border; the zz
    // init reads the reference at (orgX, orgY), so 192,192 indexed far past
    // the plane (ASan heap-buffer-overflow at motion.cpp:223 via
    // getZzSad/initZzSad, 2026-12-25). Use the picture origin.
    motion::hmeB64(me3, 0, 0, 900, false, false, 0, false);
    const std::uint32_t zz3 = me3.zzSad[0][0];
    CHECK(zz3 != 0);  // init ran (the safe-limit gate)
}

// ---------------------------------------------------------------------------
// integer_search_b64 (motion_estimation.c:1184-1408). The oracle
// transcribes the whole span over the D1 walk oracles + a check_00_centre
// transcription.
// ---------------------------------------------------------------------------

// The check_00_center transcription (motion_estimation.c:1060-1123).
std::uint64_t oCheck00Center(const std::uint8_t* src, std::uint32_t srcStride, const std::uint8_t* refY,
                             std::uint32_t refStride, std::uint16_t refW, std::uint16_t refH,
                             std::uint32_t meEarlyExitTh, std::uint32_t zzSad, std::uint32_t sbOriginX,
                             std::uint32_t sbOriginY, std::uint32_t sbW, std::uint32_t sbH,
                             std::int16_t* xSc, std::int16_t* ySc) {
    const std::int16_t orgX = (std::int16_t)sbOriginX;
    const std::int16_t orgY = (std::int16_t)sbOriginY;
    const int subsampleSad = 1;
    const std::int16_t padWidth = 64 - 1;
    const std::int16_t padHeight = 64 - 1;
    std::int32_t searchRegionIndex = orgX + orgY * (std::int32_t)refStride;
    std::uint64_t zeroMvSad;
    if (meEarlyExitTh) {
        zeroMvSad = zzSad;
    } else {
        zeroMvSad = oSad(src, srcStride << subsampleSad, refY + searchRegionIndex, refStride << subsampleSad,
                         sbH >> subsampleSad, sbW);
    }
    zeroMvSad = zeroMvSad << subsampleSad;
    *xSc = ((std::int16_t)(orgX + *xSc) < -padWidth) ? (std::int16_t)(-padWidth - orgX) : *xSc;
    *xSc = ((std::int16_t)(orgX + *xSc) > (std::int16_t)refW - 1)
        ? (std::int16_t)(*xSc - ((std::int16_t)(orgX + *xSc) - ((std::int16_t)refW - 1)))
        : *xSc;
    *ySc = ((std::int16_t)(orgY + *ySc) < -padHeight) ? (std::int16_t)(-padHeight - orgY) : *ySc;
    *ySc = ((std::int16_t)(orgY + *ySc) > (std::int16_t)refH - 1)
        ? (std::int16_t)(*ySc - ((std::int16_t)(orgY + *ySc) - ((std::int16_t)refH - 1)))
        : *ySc;
    const std::uint64_t zeroMvCost = zeroMvSad << 8;
    searchRegionIndex = orgX + *xSc + (orgY + *ySc) * (std::int32_t)refStride;
    std::uint64_t hmeMvSad =
        oSad(src, srcStride << subsampleSad, refY + searchRegionIndex, refStride << subsampleSad,
             sbH >> subsampleSad, sbW) << subsampleSad;
    const std::uint64_t hmeMvCost = hmeMvSad << 8;
    const std::uint64_t searchCenterCost = zeroMvCost < hmeMvCost ? zeroMvCost : hmeMvCost;
    *xSc = (searchCenterCost == zeroMvCost) ? 0 : *xSc;
    *ySc = (searchCenterCost == zeroMvCost) ? 0 : *ySc;
    return hmeMvSad;
}

// The 8x8-variance probe transcription (the single-point tree + the
// sum-of-squares over the 64 8x8 slots).
std::uint32_t oProbeVar(const OracleTree& t) {
    const std::uint32_t meanDist = t.best64[0] / 64;
    std::uint32_t sumOfsq = 0;
    for (int i = 0; i < 64; ++i) {
        const std::int32_t diff = (std::int32_t)t.best8[i] - (std::int32_t)meanDist;
        sumOfsq += (std::uint32_t)(diff * diff);
    }
    return sumOfsq / 64;
}

// The integer_search_b64 oracle.
void oIntegerSearchB64(OracleTree& t, const motion::MeDsRef (&dsRef)[2][4], std::uint8_t numOfList,
                       const std::uint8_t (&numOfRef)[2], const std::uint8_t (&doRef)[2][4],
                       const std::int16_t (&hmeScX)[2][4], const std::int16_t (&hmeScY)[2][4],
                       const std::uint64_t (&hmeSad)[2][4], std::uint32_t meEarlyExitTh,
                       const std::uint32_t (&zzSad)[2][4], std::uint8_t meTypeMctf,
                       const motion::SearchAreaMinMax& meSa, std::uint8_t enableSrAdj2, std::uint8_t isRef,
                       const motion::MeCtx::MvBasedSearchAdj& mvAdj, std::uint8_t scClassMeBoost,
                       std::uint32_t ahdError, std::uint32_t enhW, std::uint32_t enhH,
                       std::uint8_t inputResolution, const motion::MeCtx::Me8x8VarCtrls& varCtrls,
                       const std::uint32_t (&reduceDiv)[2][4], std::uint16_t pictureW, std::uint16_t pictureH,
                       std::uint64_t pictureNumber, std::uint32_t b64OriginX, std::uint32_t b64OriginY,
                       std::uint32_t b64W, std::uint32_t b64H, const std::uint8_t* b64Src,
                       std::uint32_t b64SrcStride, bool subSad,
                       std::int32_t* intBufIdx, std::uint32_t* intStride) {
    for (int listIndex = 0; listIndex < (int)numOfList; ++listIndex) {
        for (int refPicIndex = 0; refPicIndex < (int)numOfRef[listIndex]; ++refPicIndex) {
            std::uint16_t dist = 0;
            const motion::RefPic& refPic = getMeReference(dsRef[listIndex][refPicIndex], 2, pictureNumber, &dist);
            if (doRef[listIndex][refPicIndex] == 0) {
                continue;
            }
            std::int16_t xSearchCenter = hmeScX[listIndex][refPicIndex];
            std::int16_t ySearchCenter = hmeScY[listIndex][refPicIndex];
            std::int16_t saWidth = (std::int16_t)meSa.saMin.width;
            std::int16_t saHeight = (std::int16_t)meSa.saMin.height;
            if (!meTypeMctf) {
                dist = oScaledDist(dist);
            }
            saWidth = (std::int16_t)std::min<std::int32_t>(saWidth * dist, (std::int16_t)meSa.saMax.width);
            saHeight = (std::int16_t)std::min<std::int32_t>(saHeight * dist, (std::int16_t)meSa.saMax.height);
            if (mvAdj.enabled && (!mvAdj.nearestRefOnly || refPicIndex == 0)) {
                if (std::abs(xSearchCenter) > mvAdj.mvSizeTh) {
                    saWidth = (std::int16_t)(saWidth * mvAdj.saMultiplier);
                }
                if (std::abs(ySearchCenter) > mvAdj.mvSizeTh) {
                    saHeight = (std::int16_t)(saHeight * mvAdj.saMultiplier);
                }
            }
            if (scClassMeBoost &&
                (ahdError == 0xFFFFFFFFu ||
                 ahdError < ((((20 * enhW * enhH) / 128)) * (std::uint32_t)(7 - inputResolution)))) {
                motion::applyMeSaBoost(&saWidth, &saHeight, hmeSad[listIndex][refPicIndex], scClassMeBoost);
            }
            saWidth = (std::int16_t)((std::max<std::int32_t>(1, saWidth / reduceDiv[listIndex][refPicIndex]) + 7) &
                                     ~0x07);
            saHeight = (std::int16_t)std::max<std::int32_t>(3, saHeight / reduceDiv[listIndex][refPicIndex]);
            const std::int16_t saHeightBefore = saHeight;
            std::uint64_t bestHmeSad = (std::uint64_t)~0;
            if (meEarlyExitTh) {
                if (zzSad[listIndex][refPicIndex] < (meEarlyExitTh / 6)) {
                    saWidth = 1;
                    saHeight = 1;
                }
            } else {
                std::uint8_t hmeIsAccurate = 1;
                if ((xSearchCenter != 0 || ySearchCenter != 0) && isRef) {
                    bestHmeSad = oCheck00Center(b64Src, b64SrcStride, refPic.yBuffer, refPic.yStride,
                                                (std::uint16_t)refPic.width, (std::uint16_t)refPic.height,
                                                meEarlyExitTh, zzSad[listIndex][refPicIndex], b64OriginX,
                                                b64OriginY, b64W, b64H, &xSearchCenter, &ySearchCenter);
                    if (xSearchCenter == 0 && ySearchCenter == 0) {
                        hmeIsAccurate = 0;
                    }
                }
                if (enableSrAdj2 == 2) {
                    if ((hmeIsAccurate && bestHmeSad < (24 * 24)) ||
                        (isRef && hmeSad[listIndex][refPicIndex] < (24 * 24))) {
                        saHeight = (std::int16_t)(saHeight / 2);
                    }
                    if (listIndex || refPicIndex) {
                        if (t.best64[0] < 5000) {  // p_sb_best_sad[0][0][0]
                            if (saHeight == saHeightBefore) {
                                saHeight = (std::int16_t)(saHeight >> 1);
                                saWidth = (std::int16_t)(saWidth >> 1);
                            }
                        }
                    }
                }
            }
            // initializeBuffer32bits(p_sb_best_sad[list][ref], 21, 1,
            // MAX_SAD_VALUE): the oracle tree re-poisons.
            for (int i = 0; i < 1; ++i) t.best64[i] = kMaxSadValue;
            for (auto& v : t.best32) v = kMaxSadValue;
            for (auto& v : t.best16) v = kMaxSadValue;
            for (auto& v : t.best8) v = kMaxSadValue;

            if (varCtrls.enabled && (saWidth * saHeight > 24)) {
                std::int16_t xOrigin = xSearchCenter;
                std::int16_t yOrigin = ySearchCenter;
                const std::int32_t probeIdx = ((std::int16_t)b64OriginX - (motion::kMeFilterTap >> 1) + xOrigin) +
                    ((std::int16_t)b64OriginY - (motion::kMeFilterTap >> 1) + yOrigin) *
                        (std::int32_t)refPic.yStride;
                *intBufIdx = probeIdx;
                *intStride = refPic.yStride;
                const std::uint8_t* probeBase = refPic.yBuffer + probeIdx + (motion::kMeFilterTap >> 1) +
                    (motion::kMeFilterTap >> 1) * refPic.yStride;
                // The probe writes into the MAIN tree (the port's walker
                // writes through the p_best_* pointers into
                // p_sb_best_sad); the variance reads the post-probe state.
                oSingle(t, b64Src, b64SrcStride, probeBase, refPic.yStride, 0, oPackMv(yOrigin, xOrigin), subSad);
                const std::uint32_t var = oProbeVar(t);
                if (var > varCtrls.meSrMult2Th) {
                    saWidth = (std::int16_t)((std::max<std::int32_t>(1, saWidth * 3 / 2) + 7) & ~0x7);
                    saHeight = (std::int16_t)std::max<std::int32_t>(1, saHeight * 3 / 2);
                }
                if (var < varCtrls.meSrDiv4Th) {
                    saWidth = (std::int16_t)((std::max<std::int32_t>(1, saWidth >> 2) + 7) & ~0x7);
                    saHeight = (std::int16_t)std::max<std::int32_t>(1, saHeight >> 2);
                    saHeight = (std::int16_t)std::max<std::int32_t>(3, saHeight);
                } else if (var < varCtrls.meSrDiv2Th) {
                    saWidth = (std::int16_t)((std::min<std::int32_t>(saWidth, saWidth >> 1) + 7) & ~0x7);
                    saHeight = (std::int16_t)std::min<std::int32_t>(saHeight, saHeight >> 1);
                    saHeight = (std::int16_t)std::max<std::int32_t>(3, saHeight);
                }
            }
            std::int16_t xSearchAreaOrigin = (std::int16_t)(xSearchCenter - (saWidth >> 1));
            std::int16_t ySearchAreaOrigin = (std::int16_t)(ySearchCenter - (saHeight >> 1));
            xSearchAreaOrigin = ((std::int16_t)(b64OriginX + xSearchAreaOrigin) < -63)
                ? (std::int16_t)(-63 - (std::int16_t)b64OriginX)
                : xSearchAreaOrigin;
            saWidth = ((std::int16_t)(b64OriginX + xSearchAreaOrigin) < -63)
                ? (std::int16_t)(saWidth - (-63 - (std::int16_t)(b64OriginX + xSearchAreaOrigin)))
                : saWidth;
            xSearchAreaOrigin = ((std::int16_t)(b64OriginX + xSearchAreaOrigin) > (std::int16_t)pictureW - 1)
                ? (std::int16_t)(xSearchAreaOrigin -
                    ((std::int16_t)(b64OriginX + xSearchAreaOrigin) - ((std::int16_t)pictureW - 1)))
                : xSearchAreaOrigin;
            saWidth = ((std::int16_t)(b64OriginX + xSearchAreaOrigin + saWidth) > (std::int16_t)pictureW)
                ? (std::int16_t)std::max<std::int32_t>(1, saWidth - ((std::int16_t)(b64OriginX + xSearchAreaOrigin +
                                                                              saWidth) -
                                                                     (std::int16_t)pictureW))
                : saWidth;
            saWidth = (saWidth < 8) ? saWidth : (std::int16_t)(saWidth & ~0x07);
            ySearchAreaOrigin = ((std::int16_t)(b64OriginY + ySearchAreaOrigin) < -63)
                ? (std::int16_t)(-63 - (std::int16_t)b64OriginY)
                : ySearchAreaOrigin;
            saHeight = ((std::int16_t)(b64OriginY + ySearchAreaOrigin) < -63)
                ? (std::int16_t)(saHeight - (-63 - (std::int16_t)(b64OriginY + ySearchAreaOrigin)))
                : saHeight;
            ySearchAreaOrigin = ((std::int16_t)(b64OriginY + ySearchAreaOrigin) > (std::int16_t)pictureH - 1)
                ? (std::int16_t)(ySearchAreaOrigin -
                    ((std::int16_t)(b64OriginY + ySearchAreaOrigin) - ((std::int16_t)pictureH - 1)))
                : ySearchAreaOrigin;
            saHeight = (std::int16_t)(b64OriginY + ySearchAreaOrigin + saHeight) > (std::int16_t)pictureH
                ? (std::int16_t)std::max<std::int32_t>(1, saHeight - ((std::int16_t)(b64OriginY + ySearchAreaOrigin +
                                                                              saHeight) -
                                                                     (std::int16_t)pictureH))
                : saHeight;
            const std::int32_t regionIdx = ((std::int16_t)b64OriginX - (motion::kMeFilterTap >> 1) +
                xSearchAreaOrigin) +
                ((std::int16_t)b64OriginY - (motion::kMeFilterTap >> 1) + ySearchAreaOrigin) *
                    (std::int32_t)refPic.yStride;
            *intBufIdx = regionIdx;
            *intStride = refPic.yStride;
            const std::uint8_t* regionBase = refPic.yBuffer + regionIdx + (motion::kMeFilterTap >> 1) +
                (motion::kMeFilterTap >> 1) * refPic.yStride;
            oRegion(t, b64Src, b64SrcStride, regionBase, refPic.yStride, (std::int32_t)refPic.yStride,
                    xSearchAreaOrigin, ySearchAreaOrigin, (std::uint32_t)saWidth, (std::uint32_t)saHeight, subSad);
        }
    }
}

// The integer_search_b64 fixture: 1 list, up to 2 refs, 64x64 b64 at
// origin (16, 16), picture 64x64.
struct IntSearchFixture {
    PrehmeFixture fx;
    MeCtx me;
    std::uint32_t ahdError = 0;
    std::uint32_t enhW = 64, enhH = 64;
    std::uint8_t inputResolution = 2;
    std::uint16_t pictureW = 64, pictureH = 64;
    std::uint64_t pictureNumber = 900;

    IntSearchFixture() {
        me = MeCtx{};
        me.numOfListToSearch = 1;
        me.numOfRefPicToSearch[0] = 1;
        me.numOfRefPicToSearch[1] = 0;
        me.temporalLayerIndex = 1;
        me.meSearchMethod = motion::kFullSadSearch;
        me.hmeSearchMethod = motion::kFullSadSearch;
        me.b64SrcPtr = fx.b64_64.data();
        me.b64SrcStride = 64;
        me.b64Width = 64;
        me.b64Height = 64;
        me.meEarlyExitTh = 0;
        me.isRef = false;
        me.meType = 0;
        me.scClassMeBoost = 0;
        me.me8x8VarCtrls = {0, 0, 0, 0};
        motion::MeCtx::MvBasedSearchAdj adj{};
        adj.enabled = false;
        me.mvBasedSaAdj = adj;
        me.meSa.saMin.width = 8;
        me.meSa.saMin.height = 8;
        me.meSa.saMax.width = 16;
        me.meSa.saMax.height = 16;
        for (int l = 0; l < 2; ++l) {
            for (int r = 0; r < 4; ++r) {
                me.meDsRefArray[l][r] = fx.dsRef[l][r];
                me.searchResults[l][r].doRef = 1;
                me.reduceMeSrDivisor[l][r] = 1;
                me.interpolatedFullStride[l][r] = 0;
                me.integerBufferPtr[l][r] = nullptr;
            }
        }
        me.searchResults[0][0].hmeScX = 3;
        me.searchResults[0][0].hmeScY = -2;
        me.searchResults[0][0].hmeSad = 5000;
        me.zzSad[0][0] = 40000;
        me.pBestSad64x64 = &me.pSbBestSad[0][0][0];
        me.pBestSad32x32 = &me.pSbBestSad[0][0][1];
        me.pBestSad16x16 = &me.pSbBestSad[0][0][5];
        me.pBestSad8x8 = &me.pSbBestSad[0][0][21];
        me.pBestMv64x64 = &me.pSbBestMv[0][0][0];
        me.pBestMv32x32 = &me.pSbBestMv[0][0][1];
        me.pBestMv16x16 = &me.pSbBestMv[0][0][5];
        me.pBestMv8x8 = &me.pSbBestMv[0][0][21];
    }

    void compareTree(const OracleTree& o, const std::uint8_t* refY, std::int32_t intBufIdx,
                     std::uint32_t intStride, int tag) const {
        INFO("case ", tag);
        CHECK(me.pBestSad64x64[0] == o.best64[0]);
        CHECK(me.pBestMv64x64[0] == o.bestMv64[0]);
        for (int i = 0; i < 4; ++i) {
            CHECK(me.pBestSad32x32[i] == o.best32[i]);
            CHECK(me.pBestMv32x32[i] == o.bestMv32[i]);
        }
        for (int i = 0; i < 16; ++i) {
            CHECK(me.pBestSad16x16[i] == o.best16[i]);
            CHECK(me.pBestMv16x16[i] == o.bestMv16[i]);
        }
        for (int i = 0; i < 64; ++i) {
            CHECK(me.pBestSad8x8[i] == o.best8[i]);
            CHECK(me.pBestMv8x8[i] == o.bestMv8[i]);
        }
        // The walker base: integer_buffer_ptr + tap/2 + (tap/2)*stride
        // must equal refYBuffer + intBufIdx + the same offsets.
        const std::uint8_t* portBase = me.integerBufferPtr[0][0] + (motion::kMeFilterTap >> 1) +
            (motion::kMeFilterTap >> 1) * me.interpolatedFullStride[0][0];
        CHECK(portBase == refY + intBufIdx + (motion::kMeFilterTap >> 1) +
                (motion::kMeFilterTap >> 1) * intStride);
        CHECK(me.interpolatedFullStride[0][0] == intStride);
    }
};

TEST_CASE("integerSearchB64 derives the search area and sweeps - plain, early exit, centre, var probe, boost") {
    IntSearchFixture f;
    const std::uint8_t* refY = f.fx.dsRef[0][0].picture.yBuffer;

    // (a) plain: dist = scaled(800) = 500 clamps the sa to the 16x16 max;
    // the divisor is 1.
    {
        OracleTree t;
        std::int32_t idx = 0;
        std::uint32_t stride = 0;
        std::uint8_t doRef[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
        std::int16_t scX[2][4] = {};
        std::int16_t scY[2][4] = {};
        std::uint64_t sad[2][4] = {};
        scX[0][0] = 3;
        scY[0][0] = -2;
        sad[0][0] = 5000;
        oIntegerSearchB64(t, f.fx.dsRef, 1, f.me.numOfRefPicToSearch, doRef, scX, scY, sad, 0, f.me.zzSad, 0,
                          f.me.meSa, 0, 0, f.me.mvBasedSaAdj, 0, 0, f.enhW, f.enhH, f.inputResolution,
                          f.me.me8x8VarCtrls, f.me.reduceMeSrDivisor, f.pictureW, f.pictureH, f.pictureNumber, 16,
                          16, 64, 64, f.fx.b64_64.data(), 64, false, &idx, &stride);
        motion::integerSearchB64(f.me, 16, 16, f.pictureW, f.pictureH, f.pictureNumber, f.ahdError, f.enhW, f.enhH,
                                 f.inputResolution);
        f.compareTree(t, refY, idx, stride, 1);
    }

    // (b) the early-exit band boundary: zz 700 vs th 3000 -> th/6 = 500:
    // 700 is ABOVE the threshold, so the sa stays 16 (a /3 mutant's
    // th/3 = 1000 would take the sa = 1 branch and diverge).
    {
        IntSearchFixture f2;
        const std::uint8_t* refY2 = f2.fx.dsRef[0][0].picture.yBuffer;
        f2.me.meEarlyExitTh = 3000;
        f2.me.zzSad[0][0] = 700;
        OracleTree t;
        std::int32_t idx = 0;
        std::uint32_t stride = 0;
        std::uint8_t doRef[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
        std::int16_t scX[2][4] = {};
        std::int16_t scY[2][4] = {};
        std::uint64_t sad[2][4] = {};
        scX[0][0] = 3;
        scY[0][0] = -2;
        sad[0][0] = 5000;
        oIntegerSearchB64(t, f2.fx.dsRef, 1, f2.me.numOfRefPicToSearch, doRef, scX, scY, sad, 3000, f2.me.zzSad, 0,
                          f2.me.meSa, 0, 0, f2.me.mvBasedSaAdj, 0, 0, f2.enhW, f2.enhH, f2.inputResolution,
                          f2.me.me8x8VarCtrls, f2.me.reduceMeSrDivisor, f2.pictureW, f2.pictureH, f2.pictureNumber,
                          16, 16, 64, 64, f2.fx.b64_64.data(), 64, false, &idx, &stride);
        motion::integerSearchB64(f2.me, 16, 16, f2.pictureW, f2.pictureH, f2.pictureNumber, f2.ahdError, f2.enhW,
                                 f2.enhH, f2.inputResolution);
        f2.compareTree(t, refY2, idx, stride, 2);
    }

    // (b2) inside the early-exit band: zz 100 < 3000/6 = 500 -> the sa is
    // 1x1 (the branch's own coverage).
    {
        IntSearchFixture f2b;
        const std::uint8_t* refY2b = f2b.fx.dsRef[0][0].picture.yBuffer;
        f2b.me.meEarlyExitTh = 3000;
        f2b.me.zzSad[0][0] = 100;
        OracleTree t;
        std::int32_t idx = 0;
        std::uint32_t stride = 0;
        std::uint8_t doRef[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
        std::int16_t scX[2][4] = {};
        std::int16_t scY[2][4] = {};
        std::uint64_t sad[2][4] = {};
        scX[0][0] = 3;
        scY[0][0] = -2;
        sad[0][0] = 5000;
        oIntegerSearchB64(t, f2b.fx.dsRef, 1, f2b.me.numOfRefPicToSearch, doRef, scX, scY, sad, 3000, f2b.me.zzSad,
                          0, f2b.me.meSa, 0, 0, f2b.me.mvBasedSaAdj, 0, 0, f2b.enhW, f2b.enhH,
                          f2b.inputResolution, f2b.me.me8x8VarCtrls, f2b.me.reduceMeSrDivisor, f2b.pictureW,
                          f2b.pictureH, f2b.pictureNumber, 16, 16, 64, 64, f2b.fx.b64_64.data(), 64, false, &idx,
                          &stride);
        motion::integerSearchB64(f2b.me, 16, 16, f2b.pictureW, f2b.pictureH, f2b.pictureNumber, f2b.ahdError,
                                 f2b.enhW, f2b.enhH, f2b.inputResolution);
        f2b.compareTree(t, refY2b, idx, stride, 6);
    }

    // (c) check_00_centre: isRef = 1 with a nonzero centre -> the centre
    // corrections run; the sr-adjustment-2 halvings stay off.
    {
        IntSearchFixture f3;
        const std::uint8_t* refY3 = f3.fx.dsRef[0][0].picture.yBuffer;
        f3.me.isRef = true;
        f3.me.searchResults[0][0].hmeScX = 10;
        f3.me.searchResults[0][0].hmeScY = 5;
        OracleTree t;
        std::int32_t idx = 0;
        std::uint32_t stride = 0;
        std::uint8_t doRef[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
        std::int16_t scX[2][4] = {};
        std::int16_t scY[2][4] = {};
        std::uint64_t sad[2][4] = {};
        scX[0][0] = 10;
        scY[0][0] = 5;
        sad[0][0] = 5000;
        oIntegerSearchB64(t, f3.fx.dsRef, 1, f3.me.numOfRefPicToSearch, doRef, scX, scY, sad, 0, f3.me.zzSad, 0,
                          f3.me.meSa, 0, 1, f3.me.mvBasedSaAdj, 0, 0, f3.enhW, f3.enhH, f3.inputResolution,
                          f3.me.me8x8VarCtrls, f3.me.reduceMeSrDivisor, f3.pictureW, f3.pictureH, f3.pictureNumber,
                          16, 16, 64, 64, f3.fx.b64_64.data(), 64, false, &idx, &stride);
        motion::integerSearchB64(f3.me, 16, 16, f3.pictureW, f3.pictureH, f3.pictureNumber, f3.ahdError, f3.enhW,
                                 f3.enhH, f3.inputResolution);
        f3.compareTree(t, refY3, idx, stride, 3);
    }

    // (d) the 8x8-variance probe with me_sr_mult2_th = 0: every nonzero
    // variance multiplies the sa by 3/2 before the sweep.
    {
        IntSearchFixture f4;
        const std::uint8_t* refY4 = f4.fx.dsRef[0][0].picture.yBuffer;
        f4.me.me8x8VarCtrls.enabled = 1;
        f4.me.me8x8VarCtrls.meSrMult2Th = 0;
        f4.me.me8x8VarCtrls.meSrDiv4Th = 0;
        f4.me.me8x8VarCtrls.meSrDiv2Th = 0;
        OracleTree t;
        std::int32_t idx = 0;
        std::uint32_t stride = 0;
        std::uint8_t doRef[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
        std::int16_t scX[2][4] = {};
        std::int16_t scY[2][4] = {};
        std::uint64_t sad[2][4] = {};
        scX[0][0] = 3;
        scY[0][0] = -2;
        sad[0][0] = 5000;
        oIntegerSearchB64(t, f4.fx.dsRef, 1, f4.me.numOfRefPicToSearch, doRef, scX, scY, sad, 0, f4.me.zzSad, 0,
                          f4.me.meSa, 0, 0, f4.me.mvBasedSaAdj, 0, 0, f4.enhW, f4.enhH, f4.inputResolution,
                          f4.me.me8x8VarCtrls, f4.me.reduceMeSrDivisor, f4.pictureW, f4.pictureH, f4.pictureNumber,
                          16, 16, 64, 64, f4.fx.b64_64.data(), 64, false, &idx, &stride);
        motion::integerSearchB64(f4.me, 16, 16, f4.pictureW, f4.pictureH, f4.pictureNumber, f4.ahdError, f4.enhW,
                                 f4.enhH, f4.inputResolution);
        f4.compareTree(t, refY4, idx, stride, 4);
    }

    // (e) the mv-based adjustment and the SA boost: mv threshold 1 with
    // multiplier 2 (both axes exceed) and the boost gate with ahd ~0.
    {
        IntSearchFixture f5;
        const std::uint8_t* refY5 = f5.fx.dsRef[0][0].picture.yBuffer;
        motion::MeCtx::MvBasedSearchAdj adj{};
        adj.enabled = true;
        adj.nearestRefOnly = false;
        adj.mvSizeTh = 1;
        adj.saMultiplier = 2;
        f5.me.mvBasedSaAdj = adj;
        f5.me.scClassMeBoost = 1;
        f5.ahdError = 0xFFFFFFFFu;
        OracleTree t;
        std::int32_t idx = 0;
        std::uint32_t stride = 0;
        std::uint8_t doRef[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
        std::int16_t scX[2][4] = {};
        std::int16_t scY[2][4] = {};
        std::uint64_t sad[2][4] = {};
        scX[0][0] = 3;
        scY[0][0] = -2;
        sad[0][0] = 5000;
        oIntegerSearchB64(t, f5.fx.dsRef, 1, f5.me.numOfRefPicToSearch, doRef, scX, scY, sad, 0, f5.me.zzSad, 0,
                          f5.me.meSa, 0, 0, f5.me.mvBasedSaAdj, 1, 0xFFFFFFFFu, f5.enhW, f5.enhH,
                          f5.inputResolution, f5.me.me8x8VarCtrls, f5.me.reduceMeSrDivisor, f5.pictureW,
                          f5.pictureH, f5.pictureNumber, 16, 16, 64, 64, f5.fx.b64_64.data(), 64, false,
                          &idx, &stride);
        motion::integerSearchB64(f5.me, 16, 16, f5.pictureW, f5.pictureH, f5.pictureNumber, f5.ahdError, f5.enhW,
                                 f5.enhH, f5.inputResolution);
        f5.compareTree(t, refY5, idx, stride, 5);
    }
}
// ===========================================================================
// P2-5: perform_gm_detection (motion_estimation.c:2636-2735)
// ===========================================================================
namespace {

// coefficients.c:291-303 / :304-310, verbatim test-side transcription.
const std::uint8_t kMeIdx85To16[64] = {
    5, 5, 6, 6, 7, 7, 8, 8,
    5, 5, 6, 6, 7, 7, 8, 8,
    9, 9, 10, 10, 11, 11, 12, 12,
    9, 9, 10, 10, 11, 11, 12, 12,
    13, 13, 14, 14, 15, 15, 16, 16,
    13, 13, 14, 14, 15, 15, 16, 16,
    17, 17, 18, 18, 19, 19, 20, 20,
    17, 17, 18, 18, 19, 19, 20, 20,
};
const std::uint8_t kMeIdx16To32[16] = {
    1, 1, 2, 2,
    1, 1, 2, 2,
    3, 3, 4, 4,
    3, 3, 4, 4,
};

// The independent transcription of perform_gm_detection (motion_estimation.c:
// 2636-2735): the 480p 64-iteration (8x8/16x16/32x32) and >480p 16-iteration
// (16x16/32x32) candidate walks, the direction->(list, ref) pick, the active
// thresholds 4 / 32 applied to (int16)mv * 4, and the per-(list,ref,comp,side)
// count > tot_cnt/2 gate.
std::uint8_t oPerformGmDetection(const std::uint32_t (&pSbBestMv)[2][4][85],
                                 const motion::MeCandidate* cand, std::uint32_t maxCand, bool res480,
                                 bool en8, bool en16) {
    std::uint64_t perSig[2][4][2][2] = {};
    std::uint64_t tot = 0;
    const std::uint32_t nIter = res480 ? 64u : 16u;
    for (std::uint32_t i = 0; i < nIter; ++i) {
        std::uint8_t nIdx = (std::uint8_t)((res480 ? 21u : 5u) + i);
        if (res480 && !en8) {
            if (nIdx >= 21) nIdx = kMeIdx85To16[nIdx - 21];
            if (!en16) {
                if (nIdx >= 5) nIdx = kMeIdx16To32[nIdx - 5];
            }
        } else if (!res480 && !en16) {
            if (nIdx >= 5) nIdx = kMeIdx16To32[nIdx - 5];
        }
        const motion::MeCandidate* mc = &cand[nIdx * maxCand];
        const std::uint32_t listIndex = (mc->direction == 0 || mc->direction == 2) ? mc->ref0List : mc->ref1List;
        const std::uint32_t refPicIndex =
            (mc->direction == 0 || mc->direction == 2) ? mc->refIdxL0 : mc->refIdxL1;
        const int activeTh = res480 ? 4 : 32;
        const std::uint32_t mv = pSbBestMv[listIndex][refPicIndex][nIdx];
        const int mx = (int)(std::int16_t)(mv & 0xFFFFu) * 4;
        if (mx < -activeTh) {
            perSig[listIndex][refPicIndex][0][0]++;
        } else if (mx > activeTh) {
            perSig[listIndex][refPicIndex][0][1]++;
        }
        const int my = (int)(std::int16_t)(mv >> 16) * 4;
        if (my < -activeTh) {
            perSig[listIndex][refPicIndex][1][0]++;
        } else if (my > activeTh) {
            perSig[listIndex][refPicIndex][1][1]++;
        }
        tot++;
    }
    for (std::uint32_t l = 0; l < 2; ++l) {
        for (std::uint32_t r = 0; r < 4; ++r) {
            for (std::uint32_t c = 0; c < 2; ++c) {
                for (std::uint32_t s = 0; s < 2; ++s) {
                    if (perSig[l][r][c][s] > (tot / 2)) {
                        return 1;
                    }
                }
            }
        }
    }
    return 0;
}

struct GmFixture {
    std::uint32_t mv[2][4][85] = {};
    motion::MeCandidate cand[85 * 4] = {};
    motion::Mv mvPool[85 * 4] = {};
    std::uint8_t totalIdx[85] = {};
    std::uint8_t allowGm[4] = {0, 0, 0, 0};
    motion::MeSbResults sb{};
    motion::MeCtx me{};
    motion::PcsCtx pcs{};

    GmFixture() {
        sb.totalMeCandidateIndex = totalIdx;
        sb.meCandidateArray = &cand[0];
        sb.meMvArray = &mvPool[0];
        pcs.enableMe8x8 = 1;
        pcs.enableMe16x16 = 1;
        pcs.maxNumberOfPusPerSb = 85;
        pcs.maxCand = 4;
        pcs.maxRefs = 8;
        pcs.maxL0 = 4;
        pcs.sbResults = &sb;
        pcs.onlyLBwd = false;
        pcs.rcMeAllowGm = allowGm;
        pcs.gmEnabled = 1;
    }

    void candAt(int nIdx, int dir, int r0List, int r1List, int r0, int r1) {
        motion::MeCandidate& c = cand[nIdx * 4];
        c.direction = (std::uint8_t)dir;
        c.ref0List = (std::uint8_t)r0List;
        c.ref1List = (std::uint8_t)r1List;
        c.refIdxL0 = (std::uint8_t)r0;
        c.refIdxL1 = (std::uint8_t)r1;
    }
    void mvAt(int list, int ref, int nIdx, int x, int y) {
        mv[list][ref][nIdx] = ((std::uint32_t)(std::uint16_t)y << 16) | (std::uint32_t)(std::uint16_t)x;
    }
    std::uint8_t check(bool res480, bool en8, bool en16, int b64Index = 0) {
        for (int l = 0; l < 2; ++l) {
            for (int r = 0; r < 4; ++r) {
                for (int i = 0; i < 85; ++i) me.pSbBestMv[l][r][i] = mv[l][r][i];
            }
        }
        pcs.enableMe8x8 = (std::uint8_t)en8;
        pcs.enableMe16x16 = (std::uint8_t)en16;
        pcs.inputResolution480pOrBelow = res480;
        const std::uint8_t expect = oPerformGmDetection(mv, &cand[0], 4u, res480, en8, en16);
        motion::performGmDetection(pcs, (std::uint32_t)b64Index, me);
        CHECK(allowGm[b64Index] == expect);
        return allowGm[b64Index];
    }
};

// Fill the 480p 8x8-PU fixture: dir0 list0/ref0, x MV for the first `count`
// PUs and rest at 0.
void fill480p8x8(GmFixture& f, int count, int x, int y) {
    for (int i = 0; i < 64; ++i) {
        const int n = 21 + i;
        f.candAt(n, 0, 0, 1, 0, 0);
        if (i < count) {
            f.mvAt(0, 0, n, x, y);
        }
    }
}

}  // namespace

TEST_CASE("performGmDetection active-block counts match the transcribed reference") {
    // (a) 480p 8x8 PUs, active_th = 4: (int16)mv * 4 -> count 32 is NOT > 32,
    // 33 is; x = 1 (mx = 4) is NOT > 4, x = 2 (mx = 8) is; the negative side
    // mirrors with < -4 / < -active_th.
    {
        GmFixture f;
        fill480p8x8(f, 64, 2, 0);
        CHECK(f.check(true, true, true) == 1);
    }
    {
        GmFixture f;
        fill480p8x8(f, 33, 2, 0);
        CHECK(f.check(true, true, true) == 1);
    }
    {
        GmFixture f;
        fill480p8x8(f, 32, 2, 0);
        CHECK(f.check(true, true, true) == 0);
    }
    {
        GmFixture f;
        fill480p8x8(f, 64, 1, 0);  // mx = 4 exactly: no count
        CHECK(f.check(true, true, true) == 0);
    }
    {
        GmFixture f;
        fill480p8x8(f, 64, -1, 0);  // mx = -4 exactly: no count
        CHECK(f.check(true, true, true) == 0);
    }
    {
        GmFixture f;
        fill480p8x8(f, 33, -2, 0);
        CHECK(f.check(true, true, true) == 1);
    }
    {
        GmFixture f;
        fill480p8x8(f, 32, -2, 0);
        CHECK(f.check(true, true, true) == 0);
    }
    {
        GmFixture f;
        fill480p8x8(f, 64, 0, 1);  // my = 4 exactly: no count
        CHECK(f.check(true, true, true) == 0);
    }
    {
        GmFixture f;
        fill480p8x8(f, 33, 0, 2);
        CHECK(f.check(true, true, true) == 1);
    }
    {
        GmFixture f;
        fill480p8x8(f, 32, 0, 2);
        CHECK(f.check(true, true, true) == 0);
    }
    {
        GmFixture f;
        fill480p8x8(f, 33, 0, -2);
        CHECK(f.check(true, true, true) == 1);
    }

    // (b) 480p, enable_me_8x8 = 0, enable_me_16x16 = 1: the 64 iterations map
    // through me_idx_85_8x8_to_16x16_conversion to the 16x16 candidates/MVs.
    // Each 16x16 index is hit 4 times, so the active set 5..13 gives 36 counts
    // (> 32 -> allow) while a mapping shifted by one (6..14) gives 32 (-> no
    // allow): the case pins the table values, not just "some conversion".
    {
        GmFixture f;
        for (int n = 5; n <= 20; ++n) {
            f.candAt(n, 0, 0, 1, 0, 0);
        }
        for (int n = 5; n <= 13; ++n) {
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, false, true) == 1);
    }
    {
        GmFixture f;  // all 16x16 candidates active
        for (int n = 5; n <= 20; ++n) {
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, false, true) == 1);
    }
    {
        GmFixture f;  // negative control: active MVs only at the 8x8 indices
        for (int n = 21; n < 85; ++n) {
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, false, true) == 0);
    }

    // (c) 480p, en8 = 0, en16 = 0: both conversions land on the 32x32 parents
    // 1..4; the count is still over the 64 iterations (tot_cnt = 64). Active
    // parents 1..3 = 48 counts -> allow; a conv2 shifted by one shifts index 3
    // to the inactive parent 4 and drops the count to 32 -> no allow.
    {
        GmFixture f;
        for (int n = 1; n <= 4; ++n) {
            f.candAt(n, 0, 0, 1, 0, 0);
        }
        for (int n = 1; n <= 3; ++n) {
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, false, false) == 1);
    }
    {
        GmFixture f;  // all four parents active
        for (int n = 1; n <= 4; ++n) {
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, false, false) == 1);
    }
    {
        GmFixture f;  // negative control: active MVs only at the 16x16 indices
        for (int n = 5; n <= 20; ++n) {
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, false, false) == 0);
    }

    // (d) >480p: 16 iterations, active_th = 32; 8 of 16 is NOT > 8, 9 is;
    // y = 8 (my = 32) is NOT > 32, y = 9 (my = 36) is.
    {
        GmFixture f;
        for (int i = 0; i < 16; ++i) {
            const int n = 5 + i;
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 0, i < 9 ? 9 : 0);
        }
        CHECK(f.check(false, true, true) == 1);
    }
    {
        GmFixture f;
        for (int i = 0; i < 16; ++i) {
            const int n = 5 + i;
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 0, i < 8 ? 9 : 0);
        }
        CHECK(f.check(false, true, true) == 0);
    }
    {
        GmFixture f;
        for (int i = 0; i < 16; ++i) {
            const int n = 5 + i;
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 0, 8);  // my = 32 exactly: no count
        }
        CHECK(f.check(false, true, true) == 0);
    }
    {
        GmFixture f;
        for (int i = 0; i < 16; ++i) {
            const int n = 5 + i;
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, i < 9 ? 9 : 0, 0);
        }
        CHECK(f.check(false, true, true) == 1);
    }
    {
        GmFixture f;
        for (int i = 0; i < 16; ++i) {
            const int n = 5 + i;
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, i < 9 ? -9 : 0, 0);
        }
        CHECK(f.check(false, true, true) == 1);
    }
    {
        GmFixture f;
        for (int i = 0; i < 16; ++i) {
            const int n = 5 + i;
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 0, i < 9 ? -9 : 0);
        }
        CHECK(f.check(false, true, true) == 1);
    }

    // (e) >480p, enable_me_16x16 = 0: 5..20 map to 1..4 (4 iterations each);
    // 8 counts is not > 8, 12 is.
    {
        GmFixture f;
        for (int n = 1; n <= 3; ++n) {
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 9, 0);
        }
        CHECK(f.check(false, false, false) == 1);
        GmFixture g;
        for (int n = 1; n <= 2; ++n) {
            g.candAt(n, 0, 0, 1, 0, 0);
            g.mvAt(0, 0, n, 9, 0);
        }
        CHECK(g.check(false, false, false) == 0);
    }
    {
        GmFixture f;  // negative control: active MVs only at the 16x16 indices
        for (int n = 5; n <= 20; ++n) {
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 9, 0);
        }
        CHECK(f.check(false, false, false) == 0);
    }

    // (f) direction routing: 0 / 2 read ref0_list / ref_idx_l0, 1 / 3 read
    // ref1_list / ref_idx_l1; the counts are per (list, ref) bucket.
    {
        GmFixture f;  // 33 active in (list1, ref2) via direction 1, 31 in (0,0)
        for (int i = 0; i < 33; ++i) {
            const int n = 21 + i;
            f.candAt(n, 1, 0, 1, 0, 2);
            f.mvAt(1, 2, n, 2, 0);
        }
        for (int i = 33; i < 64; ++i) {
            const int n = 21 + i;
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, true, true) == 1);
    }
    {
        GmFixture f;  // 32 + 32 across two buckets: neither > 32
        for (int i = 0; i < 32; ++i) {
            const int n = 21 + i;
            f.candAt(n, 1, 0, 1, 0, 2);
            f.mvAt(1, 2, n, 2, 0);
        }
        for (int i = 32; i < 64; ++i) {
            const int n = 21 + i;
            f.candAt(n, 0, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, true, true) == 0);
    }
    {
        GmFixture f;  // direction 2 reads the list0 fields
        for (int i = 0; i < 33; ++i) {
            const int n = 21 + i;
            f.candAt(n, 2, 0, 1, 0, 0);
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, true, true) == 1);
    }
    {
        GmFixture f;  // direction 2 with active MVs only on the list1 fields
        for (int i = 0; i < 33; ++i) {
            const int n = 21 + i;
            f.candAt(n, 2, 0, 1, 0, 1);
            f.mvAt(1, 1, n, 2, 0);
        }
        CHECK(f.check(true, true, true) == 0);
    }
    {
        GmFixture f;  // direction 3 falls to the list1 fields (the else arm)
        for (int i = 0; i < 33; ++i) {
            const int n = 21 + i;
            f.candAt(n, 3, 0, 1, 0, 1);
            f.mvAt(1, 1, n, 2, 0);
        }
        CHECK(f.check(true, true, true) == 1);
    }
    {
        GmFixture f;  // direction 3 with active MVs only on list0
        for (int i = 0; i < 33; ++i) {
            const int n = 21 + i;
            f.candAt(n, 3, 0, 1, 0, 1);
            f.mvAt(0, 0, n, 2, 0);
        }
        CHECK(f.check(true, true, true) == 0);
    }

    // (g) the write goes to rc_me_allow_gm[b64_index] only.
    {
        GmFixture f;
        fill480p8x8(f, 33, -2, 0);
        std::memset(f.allowGm, 0xEE, sizeof(f.allowGm));
        CHECK(f.check(true, true, true, 2) == 1);
        CHECK(f.allowGm[0] == 0xEE);
        CHECK(f.allowGm[1] == 0xEE);
        CHECK(f.allowGm[2] == 1);
        CHECK(f.allowGm[3] == 0xEE);
    }
}

// ===========================================================================
// P2-5: svt_aom_motion_estimation_b64 (motion_estimation.c:2888-2963)
// ===========================================================================
namespace {

// The ME-entry fixture: a 64x64 gradient source, per-(list, ref) planes either
// all-zero or a +2/+1 shifted copy of the gradient (so the full-pel search
// minimum is at MV (-2,-1) with SAD 0), and the PcsCtx/MeSbResults pools.
struct MeEntryFixture {
    static constexpr std::uint32_t kStride = 128;
    static constexpr std::uint16_t kW = 64, kH = 64, kBorder = 8;
    std::vector<std::uint8_t> planes[2][4];
    std::vector<std::uint8_t> src64, src32, src16;
    motion::MeDsRef dsRef[2][4];
    motion::MeCandidate cand[85 * 4] = {};
    motion::Mv mvPool[85 * 8] = {};
    std::uint8_t totalIdx[85] = {};
    std::uint8_t allowGm[4] = {};
    std::uint32_t me8x8Var[4] = {};
    std::uint32_t rcMeDist[4] = {};
    std::uint32_t me64Dist[4] = {};
    std::uint32_t me32Dist[4] = {};
    std::uint32_t me16Dist[4] = {};
    std::uint32_t me8Dist[4] = {};
    motion::B64Geom geom[4] = {};
    motion::MeSbResults sb{};
    motion::MeCtx me{};
    motion::PcsCtx pcs{};
    motion::MeEntryCtx frame{};

    static std::uint8_t grad(int x, int y) { return (std::uint8_t)((x * 7 + y * 13 + 31) & 255); }

    void buildSrc(bool gradient) {
        src64.assign(64 * 64, 0);
        src32.assign(32 * 32, 0);
        src16.assign(16 * 16, 0);
        if (gradient) {
            for (int y = 0; y < 64; ++y) {
                for (int x = 0; x < 64; ++x) src64[y * 64 + x] = grad(x, y);
            }
            for (int y = 0; y < 32; ++y) {
                for (int x = 0; x < 32; ++x) src32[y * 32 + x] = grad(2 * x, 2 * y);
            }
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) src16[y * 16 + x] = grad(4 * x, 4 * y);
            }
        }
    }

    // kind[l][r] = 0: zero plane; 1: shifted gradient refRel(x,y) = grad(x+2, y+1).
    void buildPlanes(const int (&kind)[2][4]) {
        for (int l = 0; l < 2; ++l) {
            for (int r = 0; r < 4; ++r) {
                planes[l][r].assign(kStride * 200, 0);
                if (kind[l][r] == 1) {
                    for (int y = 0; y < 200; ++y) {
                        for (int x = 0; x < 128; ++x) {
                            planes[l][r][y * kStride + x] =
                                grad(x - (int)kBorder + 2, y - (int)kBorder + 1);
                        }
                    }
                }
                dsRef[l][r] = motion::MeDsRef{};
                motion::RefPic& p = dsRef[l][r].picture;
                p.yStride = kStride;
                p.width = kW;
                p.height = kH;
                p.border = kBorder;
                p.yBuffer = planes[l][r].data() + kBorder * kStride + kBorder;
                dsRef[l][r].quarterPicture = p;
                dsRef[l][r].sixteenthPicture = p;
                dsRef[l][r].pictureNumber = 900;
            }
        }
    }

    void resetState() {
        me = motion::MeCtx{};
        me.numOfListToSearch = 1;
        me.numOfRefPicToSearch[0] = 1;
        me.numOfRefPicToSearch[1] = 0;
        me.temporalLayerIndex = 1;
        me.meSearchMethod = motion::kFullSadSearch;
        me.hmeSearchMethod = motion::kFullSadSearch;
        me.b64SrcPtr = src64.data();
        me.b64SrcStride = 64;
        me.b64Width = 64;
        me.b64Height = 64;
        me.dsRef00 = dsRef[0][0].picture;
        me.meSa.saMin.width = 8;
        me.meSa.saMin.height = 8;
        me.meSa.saMax.width = 8;
        me.meSa.saMax.height = 8;
        for (int l = 0; l < 2; ++l) {
            for (int r = 0; r < 4; ++r) {
                me.meDsRefArray[l][r] = dsRef[l][r];
                me.reduceMeSrDivisor[l][r] = 1;
            }
        }
        std::memset(&sb, 0, sizeof(sb));
        sb.totalMeCandidateIndex = totalIdx;
        sb.meCandidateArray = cand;
        sb.meMvArray = mvPool;
        std::memset(totalIdx, 0xEE, sizeof(totalIdx));
        std::memset(cand, 0xEE, sizeof(cand));
        std::memset(mvPool, 0xEE, sizeof(mvPool));
        std::memset(allowGm, 0xEE, sizeof(allowGm));
        for (int i = 0; i < 4; ++i) {
            me8x8Var[i] = 0xAAu;
            rcMeDist[i] = 0xAAu;
            me64Dist[i] = 0xAAu;
            me32Dist[i] = 0xAAu;
            me16Dist[i] = 0xAAu;
            me8Dist[i] = 0xAAu;
            geom[i] = motion::B64Geom{0, 0, 64, 64, 1};
        }
        pcs = motion::PcsCtx{};
        pcs.enableMe8x8 = 1;
        pcs.enableMe16x16 = 1;
        pcs.maxNumberOfPusPerSb = 85;
        pcs.maxCand = 4;
        pcs.maxRefs = 8;
        pcs.maxL0 = 4;
        pcs.sbResults = &sb;
        pcs.onlyLBwd = false;
        pcs.b64Geom = geom;
        pcs.me8x8CostVariance = me8x8Var;
        pcs.rcMeDistortion = rcMeDist;
        pcs.me64x64Distortion = me64Dist;
        pcs.me32x32Distortion = me32Dist;
        pcs.me16x16Distortion = me16Dist;
        pcs.me8x8Distortion = me8Dist;
        pcs.inputResolution480pOrBelow = true;
        pcs.rcMeAllowGm = allowGm;
        pcs.gmEnabled = 0;
        frame = motion::MeEntryCtx{};
        frame.pictureNumber = 900;
        frame.inputWidth = 64;
        frame.inputHeight = 64;
        frame.alignedWidth = 64;
        frame.alignedHeight = 64;
        frame.ahdError = 0;
        frame.enhancedPicW = 64;
        frame.enhancedPicH = 64;
        frame.inputResolution = 2;
        frame.frameBoosted = false;
        frame.frameLeaf = false;
        frame.hierarchicalLevels = 0;
        frame.similarBrightnessRefs = false;
    }

    // Packed full-pel MV (-2, -1): the shifted-gradient match.
    static std::uint32_t matchMv() {
        return ((std::uint32_t)(std::uint16_t)(-1) << 16) | (std::uint32_t)(std::uint16_t)(-2);
    }
};

}  // namespace

TEST_CASE("motionEstimationB64 static bypass: extent, init, band fill, candidate branch, distortion, GM gate") {
    // (a) single-ref branch (numOfRef [1,0]); static source/ref (SAD 0).
    {
        MeEntryFixture f;
        f.buildSrc(false);
        int kind[2][4] = {};
        f.buildPlanes(kind);
        f.resetState();
        f.me.meStaticB64Th = 1000000;
        f.me.pSbBestMv[1][1][77] = 0xDEADBEEFu;  // stale MV from a previous b64
        f.me.searchResults[0][0].hmeScX = 77;
        f.me.searchResults[0][0].hmeScY = -77;
        f.me.searchResults[0][0].doRef = 0;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.b64Width == 64);
        CHECK(f.me.b64Height == 64);
        // init_me_hme_data ran even on the bypass: the stale MV is zeroed and
        // every do_ref is re-initialised to 1. With numOfRef [1,0] the bypass
        // loop only walks the searched (list, ref) slots, so l0/r0 stays 1 and
        // the out-of-range slots keep the init value; the disabling is pinned
        // in (a2)/(a3) where the farther refs are inside the search window.
        CHECK(f.me.pSbBestMv[1][1][77] == 0);
        CHECK(f.me.searchResults[0][0].doRef == 1);
        CHECK(f.me.searchResults[0][1].doRef == 1);
        CHECK(f.me.searchResults[1][0].doRef == 1);
        CHECK(f.me.searchResults[1][1].doRef == 1);
        // HME/integer search were skipped: the preset centre survives.
        CHECK(f.me.searchResults[0][0].hmeScX == 77);
        CHECK(f.me.searchResults[0][0].hmeScY == -77);
        // Zero-MV bands from the bypass (zz_sad == 0).
        CHECK(f.me.zzSad[0][0] == 0);
        for (int i = 0; i < 85; ++i) CHECK(f.me.pSbBestSad[0][0][i] == 0);
        // single_ref candidate branch: one direction-0 candidate per PU.
        for (int pu = 0; pu < 85; ++pu) {
            CHECK(f.totalIdx[pu] == 1);
            CHECK(f.cand[pu * 4].direction == 0);
            CHECK(f.cand[pu * 4].ref0List == 0);
            CHECK(f.cand[pu * 4].refIdxL0 == 0);
            CHECK(f.mvPool[pu * 8 + 0].as_int == 0);
        }
        // Distortion outputs written (all zero for a zero-SAD bypass).
        CHECK(f.me8x8Var[0] == 0);
        CHECK(f.rcMeDist[0] == 0);
        CHECK(f.me64Dist[0] == 0);
        CHECK(f.me32Dist[0] == 0);
        CHECK(f.me16Dist[0] == 0);
        CHECK(f.me8Dist[0] == 0);
        // The entry clears rc_me_allow_gm[b64_index] before the GM gate; with
        // gm disabled the preset 0xEE is replaced by 0.
        CHECK(f.allowGm[0] == 0);
        CHECK(f.allowGm[1] == 0xEE);
        CHECK(f.allowGm[2] == 0xEE);
        CHECK(f.allowGm[3] == 0xEE);
    }

    // (a2) general branch (numOfRef [2,1]) with static bypass: the bypass's
    // do_ref = 0 on every farther reference keeps the candidate array at one
    // unipred list0/ref0 candidate (not 3).
    {
        MeEntryFixture f;
        f.buildSrc(false);
        int kind[2][4] = {};
        f.buildPlanes(kind);
        f.resetState();
        f.me.meStaticB64Th = 1000000;
        f.me.numOfListToSearch = 2;
        f.me.numOfRefPicToSearch[0] = 2;
        f.me.numOfRefPicToSearch[1] = 1;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.searchResults[0][0].doRef == 1);
        CHECK(f.me.searchResults[0][1].doRef == 0);
        CHECK(f.me.searchResults[1][0].doRef == 0);
        for (int pu = 0; pu < 85; ++pu) {
            CHECK(f.totalIdx[pu] == 1);
            CHECK(f.cand[pu * 4].direction == 0);
            CHECK(f.cand[pu * 4].refIdxL0 == 0);
        }
    }

    // (a3) mrp-off branch (numOfRef [1,1]) with static bypass: list1 is
    // disabled, so only the list0 unipred candidate survives (count 1, not 3).
    {
        MeEntryFixture f;
        f.buildSrc(false);
        int kind[2][4] = {};
        f.buildPlanes(kind);
        f.resetState();
        f.me.meStaticB64Th = 1000000;
        f.me.numOfListToSearch = 2;
        f.me.numOfRefPicToSearch[0] = 1;
        f.me.numOfRefPicToSearch[1] = 1;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.searchResults[0][0].doRef == 1);
        CHECK(f.me.searchResults[1][0].doRef == 0);
        for (int pu = 0; pu < 85; ++pu) {
            CHECK(f.totalIdx[pu] == 1);
            CHECK(f.cand[pu * 4].direction == 0);
        }
    }

    // (a4) partial-extent b64: input 60x52 aligns to 64x56 -> b64 64x56 at
    // origin (0,0) (the extent comes from the ALIGNED input, not inputWidth);
    // distortion normalises by the geom's width*height; b64_index selects the
    // output slot.
    {
        MeEntryFixture f;
        f.buildSrc(false);
        int kind[2][4] = {};
        f.buildPlanes(kind);
        f.resetState();
        f.me.meStaticB64Th = 1000000;
        f.frame.inputWidth = 60;
        f.frame.inputHeight = 52;
        f.frame.alignedWidth = 64;
        f.frame.alignedHeight = 56;
        f.geom[2] = motion::B64Geom{0, 0, 64, 56, 0};
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 2, 0, 0, f.me, f.frame);
        CHECK(f.me.b64Width == 64);
        CHECK(f.me.b64Height == 56);
        CHECK(f.me8x8Var[2] == 0);
        CHECK(f.rcMeDist[2] == 0);
        CHECK(f.me64Dist[2] == 0);
        // The other slots were not written.
        CHECK(f.me8x8Var[0] == 0xAAu);
        CHECK(f.allowGm[0] == 0xEE);
        CHECK(f.allowGm[2] == 0);
    }
}

TEST_CASE("motionEstimationB64 non-bypass: full-pel search, candidate branches, GM active write, prune arm, MCTF") {
    // (b) single-ref [1,0] on the shifted-gradient fixture: the full-pel
    // search finds MV (-2,-1) with SAD 0 for all 85 PUs; hmeB64's
    // set_final_search_centre runs; GM (480p, 8x8 PUs) sees 64 active -x
    // blocks (mx = -8 < -4) and sets rc_me_allow_gm[0] = 1.
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.meStaticB64Th = 0;
        f.me.enableHmeFlag = false;
        f.pcs.gmEnabled = 1;
        f.me.searchResults[0][0].hmeScX = 77;  // overwritten by setFinalSearchCentreSb
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.searchResults[0][0].hmeScX == 0);
        CHECK(f.me.searchResults[0][0].hmeScY == 0);
        CHECK(f.me.searchResults[0][0].hmeSad == 0);
        CHECK(f.me.zzSad[0][0] == (std::uint32_t)~0);  // init only; no zz init ran
        for (int i = 0; i < 85; ++i) {
            CHECK(f.me.pSbBestSad[0][0][i] == 0);
            CHECK(f.me.pSbBestMv[0][0][i] == MeEntryFixture::matchMv());
        }
        CHECK(f.totalIdx[0] == 1);
        CHECK(f.cand[0].direction == 0);
        CHECK(f.mvPool[0].as_int == MeEntryFixture::matchMv());
        CHECK(f.allowGm[0] == 1);
        CHECK(f.allowGm[1] == 0xEE);
    }

    // (b2) same fixture, GM disabled: detection does not run; the entry clears
    // the slot to 0.
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.enableHmeFlag = false;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.allowGm[0] == 0);
        CHECK(f.me.pSbBestMv[0][0][21] == MeEntryFixture::matchMv());
    }

    // (c) mrp-off branch (numOfRef [1,1]): both refs match -> 3 candidates per
    // PU (list0, list1, BI_PRED); the list-1 MV lands at maxL0. With
    // use_best_unipred_cand_only = 1 the mrp-off path keeps only the better
    // (here: list1, since ties pick list1) unipred candidate plus the bipred
    // candidate -> 2 candidates starting with direction 1; the general path
    // ignores that flag and would still emit 3 (the split is discriminated
    // here).
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.numOfListToSearch = 2;
        f.me.numOfRefPicToSearch[0] = 1;
        f.me.numOfRefPicToSearch[1] = 1;
        f.me.useBestUnipredCandOnly = 1;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.searchResults[0][0].doRef == 1);
        CHECK(f.me.searchResults[1][0].doRef == 1);
        CHECK(f.totalIdx[0] == 2);
        CHECK(f.cand[0].direction == 1);
        CHECK(f.cand[1].direction == 2);
        CHECK(f.cand[1].ref0List == 0);
        CHECK(f.cand[1].ref1List == 1);
        CHECK(f.mvPool[0].as_int == MeEntryFixture::matchMv());  // the saved list0 MV
        CHECK(f.mvPool[4].as_int == MeEntryFixture::matchMv());  // maxL0 = 4
        CHECK(f.totalIdx[21] == 2);
    }

    // (c2) mrp-off branch, use_best_unipred_cand_only = 0: the plain 3-candidate
    // form (list0, list1, BI_PRED).
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.numOfListToSearch = 2;
        f.me.numOfRefPicToSearch[0] = 1;
        f.me.numOfRefPicToSearch[1] = 1;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.totalIdx[0] == 3);
        CHECK(f.cand[0].direction == 0);
        CHECK(f.cand[1].direction == 1);
        CHECK(f.cand[2].direction == 2);
        CHECK(f.cand[2].ref0List == 0);
        CHECK(f.cand[2].ref1List == 1);
        CHECK(f.mvPool[0].as_int == MeEntryFixture::matchMv());
        CHECK(f.mvPool[4].as_int == MeEntryFixture::matchMv());  // maxL0 = 4
        // 8x8 PU 21 -> z-to-raster 21 (pu 21).
        CHECK(f.totalIdx[21] == 3);
        CHECK(f.mvPool[21 * 8 + 4].as_int == MeEntryFixture::matchMv());
    }

    // (d) general branch (numOfRef [2,0]): both refs unipred -> 2 candidates
    // per PU, ref indices 0 then 1.
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.numOfListToSearch = 1;
        f.me.numOfRefPicToSearch[0] = 2;
        f.me.numOfRefPicToSearch[1] = 0;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.totalIdx[0] == 2);
        CHECK(f.cand[0].direction == 0);
        CHECK(f.cand[0].refIdxL0 == 0);
        CHECK(f.cand[1].direction == 0);
        CHECK(f.cand[1].refIdxL0 == 1);
        CHECK(f.mvPool[0].as_int == MeEntryFixture::matchMv());
        CHECK(f.mvPool[1].as_int == MeEntryFixture::matchMv());
        CHECK(f.totalIdx[21] == 2);
    }

    // (e) prune arm: enable_hme_flag=1 (all HME levels off), two list0 refs,
    // ref0 matches (SAD 0) and ref1 is a zero plane (large SAD). With
    // enable_me_hme_ref_pruning=1 and the deviation threshold 0, me_prune_ref
    // disables ref1 before the candidate construction -> only the ref0
    // candidate survives (count 1, do_ref 1 = 0).
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        kind[0][1] = 0;
        f.buildPlanes(kind);
        f.resetState();
        f.me.numOfListToSearch = 1;
        f.me.numOfRefPicToSearch[0] = 2;
        f.me.numOfRefPicToSearch[1] = 0;
        f.me.enableHmeFlag = true;
        f.me.enableHmeLevel0Flag = false;
        f.me.enableHmeLevel1Flag = false;
        f.me.enableHmeLevel2Flag = false;
        f.me.enableMeHmeRefPruning = 1;
        f.me.pruneRefIfMeSadDevBiggerThanTh = 0;
        f.me.pruneRefIfHmeSadDevBiggerThanTh = 0;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.searchResults[0][0].doRef == 1);
        CHECK(f.me.searchResults[0][1].doRef == 0);
        CHECK(f.totalIdx[0] == 1);
        CHECK(f.cand[0].direction == 0);
        CHECK(f.cand[0].refIdxL0 == 0);
        CHECK(f.mvPool[0].as_int == MeEntryFixture::matchMv());
        // me_prune_ref's hme_sad fold: ref0 is the zero-SAD sum, ref1 is not.
        CHECK(f.me.searchResults[0][0].hmeSad == 0);
        CHECK(f.me.searchResults[0][1].hmeSad > 0);
    }

    // (e2) enable_hme_flag = 0 -> prune_ref is false: neither hme_prune nor
    // me_prune_ref runs; ref1 stays in the candidate array (count 2).
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        kind[0][1] = 0;
        f.buildPlanes(kind);
        f.resetState();
        f.me.numOfListToSearch = 1;
        f.me.numOfRefPicToSearch[0] = 2;
        f.me.numOfRefPicToSearch[1] = 0;
        f.me.enableHmeFlag = false;
        f.me.enableMeHmeRefPruning = 1;
        f.me.pruneRefIfMeSadDevBiggerThanTh = 0;
        f.me.pruneRefIfHmeSadDevBiggerThanTh = 0;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.searchResults[0][1].doRef == 1);
        CHECK(f.totalIdx[0] == 2);
        CHECK(f.cand[1].refIdxL0 == 1);
    }

    // (e3) enable_me_hme_ref_pruning = 0 -> the me_prune_ref block is gated
    // off even with enable_hme_flag = 1; ref1 stays (count 2).
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        kind[0][1] = 0;
        f.buildPlanes(kind);
        f.resetState();
        f.me.numOfListToSearch = 1;
        f.me.numOfRefPicToSearch[0] = 2;
        f.me.numOfRefPicToSearch[1] = 0;
        f.me.enableHmeFlag = true;
        f.me.enableMeHmeRefPruning = 0;
        f.me.pruneRefIfMeSadDevBiggerThanTh = 0;
        f.me.pruneRefIfHmeSadDevBiggerThanTh = 0;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.searchResults[0][1].doRef == 1);
        CHECK(f.totalIdx[0] == 2);
    }

    // (e4) the prune_ref arm also calls hme_prune_ref_and_adjust_sr: with
    // enable_me_sr_adjustment = 1 and the stationary-HME threshold met (hme_sad
    // 0 < 100), the stationary divisor 2 lands in reduce_me_sr_divisor BEFORE
    // the integer search.
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.enableHmeFlag = true;
        f.me.enableMeSrAdjustment = 1;
        f.me.reduceMeSrBasedOnMvLengthTh = 0;
        f.me.stationaryHmeSadAbsTh = 100;
        f.me.stationaryMeSrDivisor = 2;
        f.me.enableMeHmeRefPruning = 0;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.reduceMeSrDivisor[0][0] == 2);
    }
    {
        MeEntryFixture f;  // negative control: enable_hme_flag = 0 gates the call
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.enableHmeFlag = false;
        f.me.enableMeSrAdjustment = 1;
        f.me.reduceMeSrBasedOnMvLengthTh = 0;
        f.me.stationaryHmeSadAbsTh = 100;
        f.me.stationaryMeSrDivisor = 2;
        f.pcs.gmEnabled = 0;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.reduceMeSrDivisor[0][0] == 1);
    }

    // (f) MCTF early exit: hme_sad (0, HME off) < tf_me_exit_th (1) -> the
    // predicate is set and the entry returns before integer search, candidate
    // construction, distortion, the allow_gm clear and GM detection.
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.meType = motion::kMeMctf;
        f.me.enableHmeFlag = true;
        f.me.tfMeExitTh = 1;
        f.me.tfUsePred64x64OnlyTh = 0x5A;
        f.pcs.gmEnabled = 1;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.tfUsePred64x64OnlyTh == 0xFF);
        CHECK(f.me.searchResults[0][0].hmeSad == 0);
        CHECK(f.me.pSbBestMv[0][0][0] == 0);  // integer search did not run
        CHECK(f.totalIdx[0] == 0xEE);         // candidate construction skipped
        CHECK(f.allowGm[0] == 0xEE);          // clear + GM skipped
        CHECK(f.me8x8Var[0] == 0xAAu);
    }

    // (f2) MCTF with tf_me_exit_th = 0: the early exit does not fire, the
    // integer search runs, but the me_type != ME_MCTF guard skips candidates,
    // distortion, the allow_gm clear and GM.
    {
        MeEntryFixture f;
        f.buildSrc(true);
        int kind[2][4];
        for (int l = 0; l < 2; ++l)
            for (int r = 0; r < 4; ++r) kind[l][r] = 1;
        f.buildPlanes(kind);
        f.resetState();
        f.me.meType = motion::kMeMctf;
        f.me.enableHmeFlag = true;
        f.me.tfMeExitTh = 0;
        f.me.tfUsePred64x64OnlyTh = 0x5A;
        f.pcs.gmEnabled = 1;
        motion::motionEstimationB64(f.pcs, 0, 0, 0, f.me, f.frame);
        CHECK(f.me.tfUsePred64x64OnlyTh == 0x5A);
        CHECK(f.me.pSbBestSad[0][0][0] == 0);
        CHECK(f.me.pSbBestMv[0][0][0] == MeEntryFixture::matchMv());
        CHECK(f.totalIdx[0] == 0xEE);
        CHECK(f.allowGm[0] == 0xEE);
        CHECK(f.me8x8Var[0] == 0xAAu);
    }
}
