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
    std::vector<std::uint8_t> plane(kStride * 300, 0);
    for (std::uint32_t i = 0; i < plane.size(); ++i) {
        plane[i] = (std::uint8_t)((i * 71 + 3) % 256);
    }
    motion::RefPic rp;
    rp.yStride = kStride;
    rp.width = kW;
    rp.height = kH;
    rp.border = kBorder;
    rp.yBuffer = plane.data() + kBorder * kStride + kBorder;

    MeCtx me{};
    me.b64SrcPtr = plane.data() + kBorder * kStride + kBorder;  // any 64x64 source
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
