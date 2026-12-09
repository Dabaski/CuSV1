#include <doctest.h>
#include <cmath>
#include <gpurt.h>
#include <intra.h>

namespace {

bool runBlockPredict(gpurt::GpuContext& ctx, int mode, int angleDelta, const unsigned char* above, int nTopPx,
                     int nTopRightPx, const unsigned char* left, int nLeftPx, int nBottomLeftPx, int aboveLeft,
                     const unsigned char* expected, int aboveMode = 0, int leftMode = 0, int filterIntraMode = -1,
                     int disableEdgeFilter = 0) {
    (void)ctx;
    const std::string ptx = *gpurt::compileToPtx(intra::predictBlockCuSource(), "compute_61");
    const std::vector<std::string> names = gpurt::ptxEntryNames(ptx);
    const auto it = std::find(names.begin(), names.end(), "predict_block_4x4");
    if (it == names.end()) {
        return false;
    }
    gpurt::Kernel k(ptx, *it);

    gpurt::DeviceBuffer dAbove(nTopPx > 0 ? sizeof(unsigned char) * (nTopPx + nTopRightPx) : 1);
    gpurt::DeviceBuffer dLeft(nLeftPx > 0 ? sizeof(unsigned char) * (nLeftPx + nBottomLeftPx) : 1);
    gpurt::DeviceBuffer dOut(16 * sizeof(unsigned char));
    if (nTopPx > 0) {
        dAbove.uploadFrom(above, sizeof(unsigned char) * (nTopPx + nTopRightPx));
    }
    if (nLeftPx > 0) {
        dLeft.uploadFrom(left, sizeof(unsigned char) * (nLeftPx + nBottomLeftPx));
    }

    int modeArg = mode;
    int deltaArg = angleDelta;
    int amArg = aboveMode;
    int lmArg = leftMode;
    int fiArg = filterIntraMode;
    int defArg = disableEdgeFilter;
    int nTopArg = nTopPx;
    int nTrArg = nTopRightPx;
    int nLeftArg = nLeftPx;
    int nBlArg = nBottomLeftPx;
    int alArg = aboveLeft;
    gpurt::DeviceBuffer dMode(sizeof(modeArg));
    gpurt::DeviceBuffer dDelta(sizeof(deltaArg));
    gpurt::DeviceBuffer dAm(sizeof(amArg));
    gpurt::DeviceBuffer dLm(sizeof(lmArg));
    gpurt::DeviceBuffer dFi(sizeof(fiArg));
    gpurt::DeviceBuffer dDef(sizeof(defArg));
    gpurt::DeviceBuffer dNTop(sizeof(nTopArg));
    gpurt::DeviceBuffer dNTr(sizeof(nTrArg));
    gpurt::DeviceBuffer dNLeft(sizeof(nLeftArg));
    gpurt::DeviceBuffer dNBl(sizeof(nBlArg));
    gpurt::DeviceBuffer dAl(sizeof(alArg));
    dMode.uploadFrom(&modeArg, sizeof(modeArg));
    dDelta.uploadFrom(&deltaArg, sizeof(deltaArg));
    dAm.uploadFrom(&amArg, sizeof(amArg));
    dLm.uploadFrom(&lmArg, sizeof(lmArg));
    dFi.uploadFrom(&fiArg, sizeof(fiArg));
    dDef.uploadFrom(&defArg, sizeof(defArg));
    dNTop.uploadFrom(&nTopArg, sizeof(nTopArg));
    dNTr.uploadFrom(&nTrArg, sizeof(nTrArg));
    dNLeft.uploadFrom(&nLeftArg, sizeof(nLeftArg));
    dNBl.uploadFrom(&nBlArg, sizeof(nBlArg));
    dAl.uploadFrom(&alArg, sizeof(alArg));

    CUdeviceptr pMode = dMode.get();
    CUdeviceptr pDelta = dDelta.get();
    CUdeviceptr pAm = dAm.get();
    CUdeviceptr pLm = dLm.get();
    CUdeviceptr pFi = dFi.get();
    CUdeviceptr pDef = dDef.get();
    CUdeviceptr pAbove = dAbove.get();
    CUdeviceptr pNTop = dNTop.get();
    CUdeviceptr pNTr = dNTr.get();
    CUdeviceptr pLeft = dLeft.get();
    CUdeviceptr pNLeft = dNLeft.get();
    CUdeviceptr pNBl = dNBl.get();
    CUdeviceptr pAl = dAl.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pMode, &pDelta, &pAm,   &pLm,    &pAbove, &pNTop, &pNTr, &pLeft, &pNLeft,
                    &pNBl,  &pAl,   &pFi,   &pDef,   &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    for (int i = 0; i < 16; ++i) {
        if (got[i] != expected[i]) {
            return false;
        }
    }
    return true;
}

}  // namespace

TEST_CASE("edge filter strength is 1 for 4x4 with delta 56") {
    CHECK(intra::edgeFilterStrength(4, 4, 56, 0) == 1);
}

TEST_CASE("edge filter strength pins the 24-band luma thresholds") {
    // The blk_wh <= 24 luma band (edgeFilterStrength bs0+bs1 in (16, 24]):
    // strength 1 at d >= 8, 2 at d >= 16, 3 at d >= 32. The only other direct
    // fixture is (4,4,56,0), so this band was mutation-weak: the 16-threshold
    // boundary needs an exactly-12 and an exactly-16 probe.
    CHECK(intra::edgeFilterStrength(16, 8, 7, 0) == 0);
    CHECK(intra::edgeFilterStrength(16, 8, 8, 0) == 1);
    CHECK(intra::edgeFilterStrength(16, 8, 12, 0) == 1);
    CHECK(intra::edgeFilterStrength(16, 8, 16, 0) == 2);
    CHECK(intra::edgeFilterStrength(16, 8, 32, 0) == 3);
}

TEST_CASE("filt type is 1 when the above neighbor is smooth") {
    // golden: svt_aom_is_smooth (intra_prediction.c:128) + get_filt_type
    // (enc_intra_prediction.c:20): luma plane -> mode is SMOOTH_PRED/V/H
    intra::NeighborContext ctx;
    ctx.aboveMode = intra::SMOOTH_PRED;
    CHECK(intra::filtType(ctx) == 1);
}

TEST_CASE("filt type is 1 when the left neighbor is smooth v") {
    intra::NeighborContext ctx;
    ctx.leftMode = intra::SMOOTH_V_PRED;
    CHECK(intra::filtType(ctx) == 1);
}

TEST_CASE("filt type is 0 for non-smooth neighbors") {
    intra::NeighborContext ctx;
    ctx.aboveMode = intra::PAETH_PRED;
    ctx.leftMode = intra::DC_PRED;
    CHECK(intra::filtType(ctx) == 0);
}

TEST_CASE("builder applies the smooth-neighbor edge filter for d135") {
    // hand-traced: filt_type=1 -> edgeFilterStrength(4,4,45,1)=1 -> 5-tap
    // {0,4,8,4,0} over above+corner {90,100,101,102,103} -> {90,98,101,102,103}
    // -> drZ2 (D135, up=0): r2c3 = above[0] = 98
    const unsigned char above[4] = {100, 101, 102, 103};
    const unsigned char left[4] = {10, 11, 12, 13};
    unsigned char dst[16] = {0};
    intra::NeighborContext ctx;
    ctx.aboveMode = intra::SMOOTH_H_PRED;
    intra::buildIntraPredictors(dst, 4, intra::D135_PRED, 0, 4, 4, 90, above, 4, 0, left, 4, 0, ctx);
    CHECK(dst[2 * 4 + 3] == 98);
}

TEST_CASE("builder skips the edge filter for non-smooth neighbors") {
    const unsigned char above[4] = {100, 101, 102, 103};
    const unsigned char left[4] = {10, 11, 12, 13};
    unsigned char dst[16] = {0};
    intra::NeighborContext ctx;
    ctx.aboveMode = intra::DC_PRED;
    intra::buildIntraPredictors(dst, 4, intra::D135_PRED, 0, 4, 4, 90, above, 4, 0, left, 4, 0, ctx);
    CHECK(dst[2 * 4 + 3] == 100);
}

TEST_CASE("gpu block predictor applies the smooth-neighbor filter like the builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {100, 101, 102, 103};
    const unsigned char left[4] = {10, 11, 12, 13};
    unsigned char ref[16] = {0};
    intra::NeighborContext nctx;
    nctx.aboveMode = intra::SMOOTH_H_PRED;
    intra::buildIntraPredictors(ref, 4, intra::D135_PRED, 0, 4, 4, 90, above, 4, 0, left, 4, 0, nctx);

    bool ok = runBlockPredict(ctx, intra::D135_PRED, 0, above, 4, 0, left, 4, 0, 90, ref,
                              intra::SMOOTH_H_PRED, intra::DC_PRED);
    CHECK(ok);
}

TEST_CASE("filter intra predictor mode dc matches svt golden") {
    // golden: svt_av1_filter_intra_predictor_c (filterintra_c.c:70),
    // FILTER_DC_PRED, corner 10, above {20,30,40,50}, left {21,31,41,51}
    unsigned char ab[6] = {10, 20, 30, 40, 50};
    const unsigned char left[4] = {21, 31, 41, 51};
    unsigned char dst[16] = {0};
    intra::filterIntraPredictor(dst, 4, ab + 1, left, 0, 4, 4);
    CHECK(dst[0] == 25);
}

TEST_CASE("filter intra predictor mode 1 matches svt golden") {
    // golden: svt_av1_filter_intra_predictor_c, FILTER_V_PRED, corner 10,
    // above {20,30,40,50}, left {21,31,41,51}
    unsigned char ab[6] = {10, 20, 30, 40, 50};
    const unsigned char left[4] = {21, 31, 41, 51};
    unsigned char dst[16] = {0};
    intra::filterIntraPredictor(dst, 4, ab + 1, left, 1, 4, 4);
    CHECK(dst[0] == 27);
}

TEST_CASE("filter intra predictor mode 2 matches svt golden") {
    // golden: FILTER_H_PRED, same fixture
    unsigned char ab[6] = {10, 20, 30, 40, 50};
    const unsigned char left[4] = {21, 31, 41, 51};
    unsigned char dst[16] = {0};
    intra::filterIntraPredictor(dst, 4, ab + 1, left, 2, 4, 4);
    CHECK(dst[0] == 26);
}

TEST_CASE("filter intra predictor mode 3 matches svt golden") {
    // golden: FILTER_D157_PRED, same fixture
    unsigned char ab[6] = {10, 20, 30, 40, 50};
    const unsigned char left[4] = {21, 31, 41, 51};
    unsigned char dst[16] = {0};
    intra::filterIntraPredictor(dst, 4, ab + 1, left, 3, 4, 4);
    CHECK(dst[0] == 22);
}

TEST_CASE("filter intra predictor mode 4 matches svt golden") {
    // golden: FILTER_PAETH_PRED, same fixture
    unsigned char ab[6] = {10, 20, 30, 40, 50};
    const unsigned char left[4] = {21, 31, 41, 51};
    unsigned char dst[16] = {0};
    intra::filterIntraPredictor(dst, 4, ab + 1, left, 4, 4, 4);
    CHECK(dst[0] == 28);
}

TEST_CASE("builder routes filter intra to the predictor early-out") {
    // golden: build_intra_predictors with use_filter_intra (mode 0) produces
    // the same 16 pixels as svt_av1_filter_intra_predictor_c on the assembled
    // edges (corner 10, above {20,30,40,50}, left {21,31,41,51})
    const unsigned char above[4] = {20, 30, 40, 50};
    const unsigned char left[4] = {21, 31, 41, 51};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::DC_PRED, 0, 4, 4, 10, above, 4, 0, left, 4, 0,
                                intra::NeighborContext(), 0);
    CHECK(dst[3] == 44);
}

TEST_CASE("gpu block predictor filter intra matches the builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {20, 30, 40, 50};
    const unsigned char left[4] = {21, 31, 41, 51};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::DC_PRED, 0, 4, 4, 10, above, 4, 0, left, 4, 0,
                                intra::NeighborContext(), 1);

    bool ok = runBlockPredict(ctx, intra::DC_PRED, 0, above, 4, 0, left, 4, 0, 10, ref, 0, 0, 1);
    CHECK(ok);
}

TEST_CASE("filter intra predictor 8x8 matches svt golden") {
    // golden: svt_av1_filter_intra_predictor_c at TX_8X8, FILTER_V_PRED,
    // corner 10, above {20..90}, left {21,31..91} - the two-column strip case
    // (bw=8, strips at c=1,5). Gate line b5_fiv8.
    unsigned char ab[10] = {10, 20, 30, 40, 50, 60, 70, 80, 90};
    const unsigned char left[8] = {21, 31, 41, 51, 61, 71, 81, 91};
    unsigned char dst[64] = {0};
    intra::filterIntraPredictor(dst, 8, ab + 1, left, 1, 8, 8);
    // dump actual values for debugging
    for (int i = 0; i < 8; ++i) {
        std::uint8_t row[8];
        for (int c = 0; c < 8; ++c) row[c] = dst[i * 8 + c];
        (void)row;
    }
    // full-vector golden from gate line b5_fiv8 (verified identical to host)
    const unsigned char golden[64] = {
        27, 34, 43, 51, 61, 70, 80, 90,
        33, 38, 45, 53, 62, 71, 81, 90,
        39, 42, 48, 54, 63, 71, 81, 90,
        46, 46, 50, 56, 64, 72, 82, 90,
        52, 50, 53, 57, 65, 72, 82, 90,
        59, 54, 55, 59, 66, 73, 83, 90,
        65, 58, 58, 60, 67, 73, 83, 90,
        72, 62, 60, 62, 68, 74, 84, 90};
    bool ok = true;
    for (int i = 0; i < 64; ++i) {
        if (dst[i] != golden[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder v 8x8 matches svt golden") {
    // golden: build_intra_predictors TX_8X8 V_PRED, above {31,12,77,4,50,23,68,15}
    // gate line b5_v8
    const unsigned char above[8] = {31, 12, 77, 4, 50, 23, 68, 15};
    unsigned char dst[64] = {0};
    intra::buildIntraPredictors(dst, 8, intra::V_PRED, 0, 8, 8, 0, above, 8, 0, nullptr, 0, 0);
    const unsigned char golden[64] = {
        31, 12, 77, 4, 50, 23, 68, 15,
        31, 12, 77, 4, 50, 23, 68, 15,
        31, 12, 77, 4, 50, 23, 68, 15,
        31, 12, 77, 4, 50, 23, 68, 15,
        31, 12, 77, 4, 50, 23, 68, 15,
        31, 12, 77, 4, 50, 23, 68, 15,
        31, 12, 77, 4, 50, 23, 68, 15,
        31, 12, 77, 4, 50, 23, 68, 15};
    bool ok = true;
    for (int i = 0; i < 64; ++i) {
        if (dst[i] != golden[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder d67 8x8 exercises the upsample path") {
    // golden: build_intra_predictors TX_8X8 D67_PRED, above (8+8 topright),
    // left {9x8}, corner 7 - blk_wh=16, delta=-23, 0<d<40 -> upsample IS live
    // gate line b5_d67_8
    const unsigned char above[16] = {10, 20, 30, 100, 50, 60, 70, 80, 90, 40, 25, 66, 11, 72, 33, 58};
    const unsigned char left[8] = {9, 9, 9, 9, 9, 9, 9, 9};
    unsigned char dst[64] = {0};
    intra::buildIntraPredictors(dst, 8, intra::D67_PRED, 0, 8, 8, 7, above, 8, 8, left, 8, 0);
    bool ok = true;
    // spot-check from the generator output (full vector too long to inline):
    // gate line b5_d67_8 begins: 14 21 63 82 51 64 74 88 18 27 90 59 57 68 78 90 ...
    const unsigned char goldenHead[16] = {14, 21, 63, 82, 51, 64, 74, 88, 18, 27, 90, 59, 57, 68, 78, 90};
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder dc128 8x8 fills 128 with no neighbors") {
    // golden: build_intra_predictors TX_8X8 DC_PRED, no edges - gate line b5_dc128_8
    unsigned char dst[64] = {0};
    intra::buildIntraPredictors(dst, 8, intra::DC_PRED, 0, 8, 8, 0, nullptr, 0, 0, nullptr, 0, 0);
    bool ok = true;
    for (int i = 0; i < 64; ++i) {
        if (dst[i] != 128) ok = false;
    }
    CHECK(ok);
}

// ---- B16: 16x16 builder (TX_16X16 column) ----------------------------------
// fixture edges shared with the generator (main_primitives.c B16 block):
// above16[0..15] top, above16[16..31] top-right, left16[0..15] left
namespace {
const unsigned char kAbove16[32] = {11, 22, 33, 44, 55, 66, 77, 88,
                                    99, 110, 120, 130, 140, 150, 160, 170,
                                    180, 190, 200, 210, 220, 230, 240, 250,
                                    245, 235, 225, 215, 205, 195, 185, 175};
const unsigned char kLeft16[32] = {5, 15, 25, 35, 45, 55, 65, 75,
                                   85, 95, 105, 115, 125, 135, 145, 155,
                                   165, 175, 185, 195, 205, 215, 225, 235,
                                   245, 250, 240, 230, 220, 210, 200, 190};
}  // namespace

TEST_CASE("builder v 16x16 matches svt golden") {
    // golden: build_intra_predictors TX_16X16 V_PRED, above16[0..15]
    // gate line b16_v
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::V_PRED, 0, 16, 16, 0, kAbove16, 16, 0, nullptr, 0, 0);
    const unsigned char goldenRow[16] = {11, 22, 33, 44, 55, 66, 77, 88,
                                         99, 110, 120, 130, 140, 150, 160, 170};
    bool ok = true;
    for (int r = 0; r < 16; ++r) {
        for (int c = 0; c < 16; ++c) {
            if (dst[r * 16 + c] != goldenRow[c]) ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("builder dc 16x16 averages 32 edge samples") {
    // golden: gate line b16_dc - DC over above16+left16 (sum 2750/32 = 85.94
    // -> 86 with rounding)
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::DC_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
    bool ok = true;
    for (int i = 0; i < 256; ++i) {
        if (dst[i] != 86) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder dc128 16x16 fills 128 with no neighbors") {
    // golden: gate line b16_dc128
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::DC_PRED, 0, 16, 16, 0, nullptr, 0, 0, nullptr, 0, 0);
    bool ok = true;
    for (int i = 0; i < 256; ++i) {
        if (dst[i] != 128) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder d45 16x16 consumes real top-right zone 1") {
    // golden: gate line b16_d45 - need_right at p_angle 45: numTop = 32 from
    // above16+TR; upsample OFF at blk_wh 32 (svt_aom_use_intra_edge_upsample
    // returns 0); edge filter strength 2 (filt_str(16,16,-23,0): d=23 -> 2).
    // head from the gate line: 23 33 44 55 66 77 88 99 110 120 130 140 150
    // 160 170 180 ...
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::D45_PRED, 0, 16, 16, 7, kAbove16, 16, 16, kLeft16, 16, 0);
    const unsigned char goldenHead[16] = {23, 33, 44, 55, 66, 77, 88, 99,
                                          110, 120, 130, 140, 150, 160, 170, 180};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder d135 16x16 zone 2 matches svt golden head") {
    // golden: gate line b16_d135 head
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::D135_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
    const unsigned char goldenHead[16] = {8, 15, 23, 33, 44, 55, 66, 77,
                                          88, 99, 110, 120, 130, 140, 150, 159};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder d203 16x16 zone 3 extends left edge to 32") {
    // golden: gate line b16_d203 head - need_bottom: numLeft = 32 (replication
    // past 16 exercises the extension path)
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::D203_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
    const unsigned char goldenHead[16] = {11, 14, 18, 22, 26, 30, 34, 39,
                                          43, 47, 51, 56, 60, 64, 68, 73};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder smooth 16x16 uses the bs=16 weight row") {
    // golden: gate line b16_sm head - sm_weight_arrays[16..31]
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::SMOOTH_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
    const unsigned char goldenHead[16] = {9, 24, 39, 52, 66, 79, 91, 102,
                                          113, 123, 131, 139, 147, 154, 160, 165};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder paeth 16x16 matches svt golden head") {
    // golden: gate line b16_paeth head (row 0 = above row: pTop wins on the
    // flat corner gradient)
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::PAETH_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
    const unsigned char goldenHead[16] = {11, 22, 33, 44, 55, 66, 77, 88,
                                          99, 110, 120, 130, 140, 150, 160, 170};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder filter-intra 16x16 strips at c=1,5,9,13") {
    // golden: gate line b16_fiv (FILTER_V_PRED at TX_16X16: fb buffer 17x17,
    // row strips rr odd, column strips c=1,5,9,13)
    unsigned char dst[256] = {0};
    intra::buildIntraPredictors(dst, 16, intra::V_PRED, 0, 16, 16, 10, kAbove16 + 1, 16, 0,
                                kLeft16, 16, 0, intra::NeighborContext(),
                                static_cast<int>(intra::FilterIntraMode::FILTER_V_PRED));
    const unsigned char goldenHead[16] = {19, 31, 43, 54, 65, 77, 88, 99,
                                          110, 120, 130, 140, 150, 160, 170, 180};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("16x16 upsample never fires (blk_wh 32 exceeds both limits)") {
    // svt_aom_use_intra_edge_upsample (intra_prediction.c:1773):
    // type ? (blk_wh <= 8) : (blk_wh <= 16); 16+16 = 32 fails both
    CHECK(intra::useIntraEdgeUpsample(16, 16, 0, 0) == 0);
    CHECK(intra::useIntraEdgeUpsample(16, 16, 23, 0) == 0);
    CHECK(intra::useIntraEdgeUpsample(16, 16, 23, 1) == 0);
    CHECK(intra::useIntraEdgeUpsample(16, 16, 39, 0) == 0);
}

TEST_CASE("builder dc128 8x8 fills 128 with no neighbors") {
    // golden: build_intra_predictors TX_8X8 DC_PRED, no edges - gate line b5_dc128_8
    unsigned char dst[64] = {0};
    intra::buildIntraPredictors(dst, 8, intra::DC_PRED, 0, 8, 8, 0, nullptr, 0, 0, nullptr, 0, 0);
    bool ok = true;
    for (int i = 0; i < 64; ++i) {
        if (dst[i] != 128) ok = false;
    }
    CHECK(ok);
}

bool runBlockPredict8x8(gpurt::GpuContext& ctx, int mode, int angleDelta, const unsigned char* above,
                        int nTopPx, int nTopRightPx, const unsigned char* left, int nLeftPx,
                        int nBottomLeftPx, int aboveLeft, const unsigned char* expected,
                        int aboveMode = 0, int leftMode = 0, int filterIntraMode = -1,
                        int disableEdgeFilter = 0) {
    (void)ctx;
    const std::string ptx = *gpurt::compileToPtx(intra::predictBlock8x8CuSource(), "compute_61");
    const std::vector<std::string> names = gpurt::ptxEntryNames(ptx);
    const auto it = std::find(names.begin(), names.end(), "predict_block_8x8");
    if (it == names.end()) {
        return false;
    }
    gpurt::Kernel k(ptx, *it);

    gpurt::DeviceBuffer dAbove(nTopPx > 0 ? sizeof(unsigned char) * (nTopPx + nTopRightPx) : 1);
    gpurt::DeviceBuffer dLeft(nLeftPx > 0 ? sizeof(unsigned char) * (nLeftPx + nBottomLeftPx) : 1);
    gpurt::DeviceBuffer dOut(64);
    if (nTopPx > 0) dAbove.uploadFrom(above, sizeof(unsigned char) * (nTopPx + nTopRightPx));
    if (nLeftPx > 0) dLeft.uploadFrom(left, sizeof(unsigned char) * (nLeftPx + nBottomLeftPx));

    int modeArg = mode, deltaArg = angleDelta, amArg = aboveMode, lmArg = leftMode;
    int fiArg = filterIntraMode, defArg = disableEdgeFilter;
    int nTopArg = nTopPx, nTrArg = nTopRightPx, nLeftArg = nLeftPx, nBlArg = nBottomLeftPx;
    int alArg = aboveLeft;
    gpurt::DeviceBuffer dMode(4), dDelta(4), dAm(4), dLm(4), dFi(4), dDef(4);
    gpurt::DeviceBuffer dNTop(4), dNTr(4), dNLeft(4), dNBl(4), dAl(4);
    dMode.uploadFrom(&modeArg, 4); dDelta.uploadFrom(&deltaArg, 4);
    dAm.uploadFrom(&amArg, 4); dLm.uploadFrom(&lmArg, 4);
    dFi.uploadFrom(&fiArg, 4); dDef.uploadFrom(&defArg, 4);
    dNTop.uploadFrom(&nTopArg, 4); dNTr.uploadFrom(&nTrArg, 4);
    dNLeft.uploadFrom(&nLeftArg, 4); dNBl.uploadFrom(&nBlArg, 4);
    dAl.uploadFrom(&alArg, 4);

    CUdeviceptr pMode = dMode.get(), pDelta = dDelta.get(), pAm = dAm.get(), pLm = dLm.get();
    CUdeviceptr pAbove = dAbove.get(), pNTop = dNTop.get(), pNTr = dNTr.get();
    CUdeviceptr pLeft = dLeft.get(), pNLeft = dNLeft.get(), pNBl = dNBl.get(), pAl = dAl.get();
    CUdeviceptr pFi = dFi.get(), pDef = dDef.get(), pOut = dOut.get();
    void* args[] = {&pMode, &pDelta, &pAm, &pLm, &pAbove, &pNTop, &pNTr, &pLeft, &pNLeft,
                    &pNBl, &pAl, &pFi, &pDef, &pOut};
    k.launch(1, 1, 64, 1, args);

    unsigned char got[64] = {0};
    dOut.downloadTo(got, 64);
    for (int i = 0; i < 64; ++i) {
        if (got[i] != expected[i]) return false;
    }
    return true;
}

bool runBlockPredict16x16(gpurt::GpuContext& ctx, int mode, int angleDelta, const unsigned char* above,
                          int nTopPx, int nTopRightPx, const unsigned char* left, int nLeftPx,
                          int nBottomLeftPx, int aboveLeft, const unsigned char* expected,
                          int aboveMode = 0, int leftMode = 0, int filterIntraMode = -1,
                          int disableEdgeFilter = 0) {
    (void)ctx;
    const std::string ptx = *gpurt::compileToPtx(intra::predictBlock16x16CuSource(), "compute_61");
    const std::vector<std::string> names = gpurt::ptxEntryNames(ptx);
    const auto it = std::find(names.begin(), names.end(), "predict_block_16x16");
    if (it == names.end()) {
        return false;
    }
    gpurt::Kernel k(ptx, *it);

    gpurt::DeviceBuffer dAbove(nTopPx > 0 ? sizeof(unsigned char) * (nTopPx + nTopRightPx) : 1);
    gpurt::DeviceBuffer dLeft(nLeftPx > 0 ? sizeof(unsigned char) * (nLeftPx + nBottomLeftPx) : 1);
    gpurt::DeviceBuffer dOut(256);
    if (nTopPx > 0) dAbove.uploadFrom(above, sizeof(unsigned char) * (nTopPx + nTopRightPx));
    if (nLeftPx > 0) dLeft.uploadFrom(left, sizeof(unsigned char) * (nLeftPx + nBottomLeftPx));

    int modeArg = mode, deltaArg = angleDelta, amArg = aboveMode, lmArg = leftMode;
    int fiArg = filterIntraMode, defArg = disableEdgeFilter;
    int nTopArg = nTopPx, nTrArg = nTopRightPx, nLeftArg = nLeftPx, nBlArg = nBottomLeftPx;
    int alArg = aboveLeft;
    gpurt::DeviceBuffer dMode(4), dDelta(4), dAm(4), dLm(4), dFi(4), dDef(4);
    gpurt::DeviceBuffer dNTop(4), dNTr(4), dNLeft(4), dNBl(4), dAl(4);
    dMode.uploadFrom(&modeArg, 4); dDelta.uploadFrom(&deltaArg, 4);
    dAm.uploadFrom(&amArg, 4); dLm.uploadFrom(&lmArg, 4);
    dFi.uploadFrom(&fiArg, 4); dDef.uploadFrom(&defArg, 4);
    dNTop.uploadFrom(&nTopArg, 4); dNTr.uploadFrom(&nTrArg, 4);
    dNLeft.uploadFrom(&nLeftArg, 4); dNBl.uploadFrom(&nBlArg, 4);
    dAl.uploadFrom(&alArg, 4);

    CUdeviceptr pMode = dMode.get(), pDelta = dDelta.get(), pAm = dAm.get(), pLm = dLm.get();
    CUdeviceptr pAbove = dAbove.get(), pNTop = dNTop.get(), pNTr = dNTr.get();
    CUdeviceptr pLeft = dLeft.get(), pNLeft = dNLeft.get(), pNBl = dNBl.get(), pAl = dAl.get();
    CUdeviceptr pFi = dFi.get(), pDef = dDef.get(), pOut = dOut.get();
    void* args[] = {&pMode, &pDelta, &pAm, &pLm, &pAbove, &pNTop, &pNTr, &pLeft, &pNLeft,
                    &pNBl, &pAl, &pFi, &pDef, &pOut};
    k.launch(1, 1, 256, 1, args);

    unsigned char got[256] = {0};
    dOut.downloadTo(got, 256);
    for (int i = 0; i < 256; ++i) {
        if (got[i] != expected[i]) return false;
    }
    return true;
}

TEST_CASE("gpu block predictor 16x16 matches builder across all zones") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    // zone sweep mirroring the b16 gate fixtures: V (angle 90 collapse),
    // D45 w/ real TR (zone 1, extension + clamp), D135 (zone 2),
    // D203 (zone 3, bottom-left extension), SMOOTH (w16 row), PAETH,
    // DC both-edges, DC-128, filter-intra strip case
    bool okV = true, okD45 = true, okD135 = true, okD203 = true, okSm = true, okPa = true;
    bool okDc = true, okDc128 = true, okFi = true;
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::V_PRED, 0, 16, 16, 0, kAbove16, 16, 0, nullptr, 0, 0);
        okV = runBlockPredict16x16(ctx, intra::V_PRED, 0, kAbove16, 16, 0, nullptr, 0, 0, 0, ref);
    }
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::D45_PRED, 0, 16, 16, 7, kAbove16, 16, 16, kLeft16, 16, 0);
        okD45 = runBlockPredict16x16(ctx, intra::D45_PRED, 0, kAbove16, 16, 16, kLeft16, 16, 0, 7, ref);
    }
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::D135_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
        okD135 = runBlockPredict16x16(ctx, intra::D135_PRED, 0, kAbove16, 16, 0, kLeft16, 16, 0, 7, ref);
    }
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::D203_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
        okD203 = runBlockPredict16x16(ctx, intra::D203_PRED, 0, kAbove16, 16, 0, kLeft16, 16, 0, 7, ref);
    }
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::SMOOTH_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
        okSm = runBlockPredict16x16(ctx, intra::SMOOTH_PRED, 0, kAbove16, 16, 0, kLeft16, 16, 0, 7, ref);
    }
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::PAETH_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
        okPa = runBlockPredict16x16(ctx, intra::PAETH_PRED, 0, kAbove16, 16, 0, kLeft16, 16, 0, 7, ref);
    }
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::DC_PRED, 0, 16, 16, 7, kAbove16, 16, 0, kLeft16, 16, 0);
        okDc = runBlockPredict16x16(ctx, intra::DC_PRED, 0, kAbove16, 16, 0, kLeft16, 16, 0, 7, ref);
    }
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::DC_PRED, 0, 16, 16, 0, nullptr, 0, 0, nullptr, 0, 0);
        okDc128 = runBlockPredict16x16(ctx, intra::DC_PRED, 0, nullptr, 0, 0, nullptr, 0, 0, 0, ref);
    }
    {
        unsigned char ref[256] = {0};
        intra::buildIntraPredictors(ref, 16, intra::V_PRED, 0, 16, 16, 10, kAbove16 + 1, 16, 0,
                                    kLeft16, 16, 0, intra::NeighborContext(),
                                    static_cast<int>(intra::FilterIntraMode::FILTER_V_PRED));
        okFi = runBlockPredict16x16(ctx, intra::V_PRED, 0, kAbove16 + 1, 16, 0, kLeft16, 16, 0, 10, ref,
                                    0, 0, static_cast<int>(intra::FilterIntraMode::FILTER_V_PRED));
    }
    CHECK(okV);
    CHECK(okD45);
    CHECK(okD135);
    CHECK(okD203);
    CHECK(okSm);
    CHECK(okPa);
    CHECK(okDc);
    CHECK(okDc128);
    CHECK(okFi);
}

// ---- HK2: R-series delta enumeration, completed ----------------------------
// ONE loop-driven test per geometry: GPU kernel == host builder for ALL dr
// modes (V_PRED..D67_PRED) x deltas {-3,-2,-1,+1,+2,+3}. 48 combos per
// geometry at 4x4/8x8/16x16 (delta=0 covered by the per-mode zone tests at
// those three sizes); FX1 covers all 56 combos incl. delta 0 at 32x32/64x64.
// HOST-PIN REASONING (stated per the R-series rule): the host builder is
// 1:1-pinned against verbatim-SVT gate goldens at representative
// (mode, delta) combos - b9_vd1_8 / b9_hm1_8 / b9_vd1_4 / b9_hm1_4
// (delta +1 V / -1 H at both geometries, R-series) plus the zone goldens
// b16_d45/b16_d135/b16_d203 and b5_d67_8/b5_d45ef_8 (delta 0 zones 1/2/3).
// This enumeration therefore completes the range rule: any kernel dispatch
// divergence for an untested (mode, delta) pair shows up here as GPU != host
// against a host whose representative points are gate-pinned.
// Edges: above = first 2B of kAbove16 (B above + B top-right), left =
// kLeft16, corner 7, both neighbor modes DC (filt_type 0).

TEST_CASE("hk2 delta enumeration 4x4: gpu == host for all 8 dr modes x deltas -3..3 (excl 0)") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;
    bool allOk = true;
    for (int m = intra::V_PRED; m <= intra::D67_PRED; ++m) {
        for (int delta = -3; delta <= 3; ++delta) {
            if (delta == 0) continue;
            unsigned char ref[16] = {0};
            intra::buildIntraPredictors(ref, 4, static_cast<intra::PredictionMode>(m), delta, 4, 4, 7,
                                        kAbove16, 4, 4, kLeft16, 4, 0);
            const bool ok =
                runBlockPredict(ctx, m, delta, kAbove16, 4, 4, kLeft16, 4, 0, 7, ref);
            if (!ok) allOk = false;
        }
    }
    CHECK(allOk);
}

TEST_CASE("hk2 delta enumeration 8x8: gpu == host for all 8 dr modes x deltas -3..3 (excl 0)") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;
    bool allOk = true;
    for (int m = intra::V_PRED; m <= intra::D67_PRED; ++m) {
        for (int delta = -3; delta <= 3; ++delta) {
            if (delta == 0) continue;
            unsigned char ref[64] = {0};
            intra::buildIntraPredictors(ref, 8, static_cast<intra::PredictionMode>(m), delta, 8, 8, 7,
                                        kAbove16, 8, 8, kLeft16, 8, 0);
            const bool ok =
                runBlockPredict8x8(ctx, m, delta, kAbove16, 8, 8, kLeft16, 8, 0, 7, ref);
            if (!ok) allOk = false;
        }
    }
    CHECK(allOk);
}

TEST_CASE("hk2 delta enumeration 16x16: gpu == host for all 8 dr modes x deltas -3..3 (excl 0)") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;
    bool allOk = true;
    for (int m = intra::V_PRED; m <= intra::D67_PRED; ++m) {
        for (int delta = -3; delta <= 3; ++delta) {
            if (delta == 0) continue;
            unsigned char ref[256] = {0};
            intra::buildIntraPredictors(ref, 16, static_cast<intra::PredictionMode>(m), delta, 16, 16,
                                        7, kAbove16, 16, 16, kLeft16, 16, 0);
            const bool ok =
                runBlockPredict16x16(ctx, m, delta, kAbove16, 16, 16, kLeft16, 16, 0, 7, ref);
            if (!ok) allOk = false;
        }
    }
    CHECK(allOk);
}

// ---- B32: 32x16 builder fixtures (L6) ---------------------------------------
// generator fixture: above64[i] = (11+7i)%251, left64[i] = (5+11i)%251
namespace {
const unsigned char kAbove32[64] = {
    11,  18,  25,  32,  39,  46,  53,  60,  67,  74,  81,  88,  95, 102, 109, 116,
    123, 130, 137, 144, 151, 158, 165, 172, 179, 186, 193, 200, 207, 214, 221, 228,
    235, 242, 249, 5,   12,  19,  26,  33,  40,  47,  54,  61,  68,  75,  82,  89,
    96, 103, 110, 117, 124, 131, 138, 145, 152, 159, 166, 173, 180, 187, 194, 201};
const unsigned char kLeft32[64] = {
    5,  16,  27,  38,  49,  60,  71,  82,  93, 104, 115, 126, 137, 148, 159, 170,
    181, 192, 203, 214, 225, 236, 247, 3,  14,  25,  36,  47,  58,  69,  80,  91,
    102, 113, 124, 135, 146, 157, 168, 179, 190, 201, 212, 223, 234, 245, 0,  11,
    22,  33,  44,  55,  66,  77,  88,  99, 110, 121, 132, 143, 154, 165, 176, 187};
}  // namespace

TEST_CASE("builder v 32x32 matches svt golden") {
    // golden: gate line b32_v - above64[0..31]
    unsigned char dst[1024] = {0};
    intra::buildIntraPredictors(dst, 32, intra::V_PRED, 0, 32, 32, 0, kAbove32, 32, 0, nullptr, 0, 0);
    const unsigned char goldenRow[16] = {11, 18, 25, 32, 39, 46, 53, 60,
                                         67, 74, 81, 88, 95, 102, 109, 116};
    bool ok = true;
    for (int r = 0; r < 32; ++r) {
        for (int c = 0; c < 32; ++c) {
            if (dst[r * 32 + c] != kAbove32[c]) ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("builder dc 32x32 and dc128 32x32 match svt golden heads") {
    // golden: gate lines b32_dc / b32_dc128
    unsigned char dst[1024] = {0};
    intra::buildIntraPredictors(dst, 32, intra::DC_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
    bool dcOk = true;
    for (int i = 0; i < 1024; ++i) {
        if (dst[i] != 112) dcOk = false;
    }
    CHECK(dcOk);

    unsigned char dst2[1024] = {0};
    intra::buildIntraPredictors(dst2, 32, intra::DC_PRED, 0, 32, 32, 0, nullptr, 0, 0, nullptr, 0, 0);
    bool dc128Ok = true;
    for (int i = 0; i < 1024; ++i) {
        if (dst2[i] != 128) dc128Ok = false;
    }
    CHECK(dc128Ok);
}

TEST_CASE("builder d45 32x16 consumes real top-right zone 1") {
    // golden: gate line b32_d45 head - need_right: numTop = 64; strength 3
    // (filt_str(32,32,-23,0): blkWh 64 > 32 -> 3); upsample OFF (64 > 16)
    unsigned char dst[1024] = {0};
    intra::buildIntraPredictors(dst, 32, intra::D45_PRED, 0, 32, 32, 7, kAbove32, 32, 32, kLeft32, 32, 0);
    const unsigned char goldenHead[16] = {18, 25, 32, 39, 46, 53, 60, 67,
                                          74, 81, 88, 95, 102, 109, 116, 123};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("builder d135/d203 32x32 zones 2/3 match svt golden heads") {
    // golden: gate lines b32_d135 / b32_d203 heads
    unsigned char dst[1024] = {0};
    intra::buildIntraPredictors(dst, 32, intra::D135_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
    const unsigned char golden135[16] = {8, 13, 19, 25, 32, 39, 46, 53,
                                         60, 67, 74, 81, 88, 95, 102, 109};
    bool ok135 = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != golden135[i]) ok135 = false;
    }
    CHECK(ok135);

    unsigned char dst2[1024] = {0};
    intra::buildIntraPredictors(dst2, 32, intra::D203_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
    const unsigned char golden203[16] = {14, 17, 20, 24, 28, 33, 37, 42,
                                         47, 51, 56, 61, 65, 70, 74, 79};
    bool ok203 = true;
    for (int i = 0; i < 16; ++i) {
        if (dst2[i] != golden203[i]) ok203 = false;
    }
    CHECK(ok203);
}

TEST_CASE("builder smooth/paeth 32x32 match svt golden heads") {
    // golden: gate lines b32_sm / b32_paeth heads
    unsigned char dst[1024] = {0};
    intra::buildIntraPredictors(dst, 32, intra::SMOOTH_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
    const unsigned char goldenSm[16] = {9, 19, 29, 39, 48, 58, 67, 76,
                                        84, 93, 101, 110, 118, 125, 132, 140};
    bool okSm = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenSm[i]) okSm = false;
    }
    CHECK(okSm);

    unsigned char dstP[1024] = {0};
    intra::buildIntraPredictors(dstP, 32, intra::PAETH_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
    const unsigned char goldenPa[16] = {11, 18, 25, 32, 39, 46, 53, 60,
                                        67, 74, 81, 88, 95, 102, 109, 116};
    bool okPa = true;
    for (int i = 0; i < 16; ++i) {
        if (dstP[i] != goldenPa[i]) okPa = false;
    }
    CHECK(okPa);
}

TEST_CASE("builder filter-intra 32x32 matches svt golden head") {
    // golden: gate line b32_fiv head (FILTER_V_PRED at TX_32X32)
    unsigned char dst[1024] = {0};
    intra::buildIntraPredictors(dst, 32, intra::V_PRED, 0, 32, 32, 10, kAbove32 + 1, 32, 0,
                                kLeft32, 32, 0, intra::NeighborContext(),
                                static_cast<int>(intra::FilterIntraMode::FILTER_V_PRED));
    const unsigned char goldenHead[16] = {15, 23, 31, 38, 45, 53, 60, 67,
                                          74, 81, 88, 95, 102, 109, 116, 123};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (dst[i] != goldenHead[i]) ok = false;
    }
    CHECK(ok);
}

bool runBlockPredict32x32(gpurt::GpuContext& ctx, int mode, int angleDelta, const unsigned char* above,
                          int nTopPx, int nTopRightPx, const unsigned char* left, int nLeftPx,
                          int nBottomLeftPx, int aboveLeft, const unsigned char* expected,
                          int aboveMode = 0, int leftMode = 0, int filterIntraMode = -1,
                          int disableEdgeFilter = 0) {
    (void)ctx;
    const std::string ptx = *gpurt::compileToPtx(intra::predictBlock32x32CuSource(), "compute_61");
    const std::vector<std::string> names = gpurt::ptxEntryNames(ptx);
    const auto it = std::find(names.begin(), names.end(), "predict_block_32x32");
    if (it == names.end()) {
        return false;
    }
    gpurt::Kernel k(ptx, *it);

    gpurt::DeviceBuffer dAbove(nTopPx > 0 ? sizeof(unsigned char) * (nTopPx + nTopRightPx) : 1);
    gpurt::DeviceBuffer dLeft(nLeftPx > 0 ? sizeof(unsigned char) * (nLeftPx + nBottomLeftPx) : 1);
    gpurt::DeviceBuffer dOut(1024);
    if (nTopPx > 0) dAbove.uploadFrom(above, sizeof(unsigned char) * (nTopPx + nTopRightPx));
    if (nLeftPx > 0) dLeft.uploadFrom(left, sizeof(unsigned char) * (nLeftPx + nBottomLeftPx));

    int modeArg = mode, deltaArg = angleDelta, amArg = aboveMode, lmArg = leftMode;
    int fiArg = filterIntraMode, defArg = disableEdgeFilter;
    int nTopArg = nTopPx, nTrArg = nTopRightPx, nLeftArg = nLeftPx, nBlArg = nBottomLeftPx;
    int alArg = aboveLeft;
    gpurt::DeviceBuffer dMode(4), dDelta(4), dAm(4), dLm(4), dFi(4), dDef(4);
    gpurt::DeviceBuffer dNTop(4), dNTr(4), dNLeft(4), dNBl(4), dAl(4);
    dMode.uploadFrom(&modeArg, 4); dDelta.uploadFrom(&deltaArg, 4);
    dAm.uploadFrom(&amArg, 4); dLm.uploadFrom(&lmArg, 4);
    dFi.uploadFrom(&fiArg, 4); dDef.uploadFrom(&defArg, 4);
    dNTop.uploadFrom(&nTopArg, 4); dNTr.uploadFrom(&nTrArg, 4);
    dNLeft.uploadFrom(&nLeftArg, 4); dNBl.uploadFrom(&nBlArg, 4);
    dAl.uploadFrom(&alArg, 4);

    CUdeviceptr pMode = dMode.get(), pDelta = dDelta.get(), pAm = dAm.get(), pLm = dLm.get();
    CUdeviceptr pAbove = dAbove.get(), pNTop = dNTop.get(), pNTr = dNTr.get();
    CUdeviceptr pLeft = dLeft.get(), pNLeft = dNLeft.get(), pNBl = dNBl.get(), pAl = dAl.get();
    CUdeviceptr pFi = dFi.get(), pDef = dDef.get(), pOut = dOut.get();
    void* args[] = {&pMode, &pDelta, &pAm, &pLm, &pAbove, &pNTop, &pNTr, &pLeft, &pNLeft,
                    &pNBl, &pAl, &pFi, &pDef, &pOut};
    k.launch(1, 1, 1024, 1, args);

    unsigned char got[1024] = {0};
    dOut.downloadTo(got, 1024);
    for (int i = 0; i < 1024; ++i) {
        if (got[i] != expected[i]) return false;
    }
    return true;
}

TEST_CASE("gpu block predictor 32x32 matches builder across all zones") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    bool okV = true, okD45 = true, okD135 = true, okD203 = true, okSm = true, okPa = true;
    bool okDc = true, okDc128 = true, okFi = true;
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::V_PRED, 0, 32, 32, 0, kAbove32, 32, 0, nullptr, 0, 0);
        okV = runBlockPredict32x32(ctx, intra::V_PRED, 0, kAbove32, 32, 0, nullptr, 0, 0, 0, ref);
    }
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::D45_PRED, 0, 32, 32, 7, kAbove32, 32, 32, kLeft32, 32, 0);
        okD45 = runBlockPredict32x32(ctx, intra::D45_PRED, 0, kAbove32, 32, 32, kLeft32, 32, 0, 7, ref);
    }
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::D135_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
        okD135 = runBlockPredict32x32(ctx, intra::D135_PRED, 0, kAbove32, 32, 0, kLeft32, 32, 0, 7, ref);
    }
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::D203_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
        okD203 = runBlockPredict32x32(ctx, intra::D203_PRED, 0, kAbove32, 32, 0, kLeft32, 32, 0, 7, ref);
    }
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::SMOOTH_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
        okSm = runBlockPredict32x32(ctx, intra::SMOOTH_PRED, 0, kAbove32, 32, 0, kLeft32, 32, 0, 7, ref);
    }
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::PAETH_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
        okPa = runBlockPredict32x32(ctx, intra::PAETH_PRED, 0, kAbove32, 32, 0, kLeft32, 32, 0, 7, ref);
    }
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::DC_PRED, 0, 32, 32, 7, kAbove32, 32, 0, kLeft32, 32, 0);
        okDc = runBlockPredict32x32(ctx, intra::DC_PRED, 0, kAbove32, 32, 0, kLeft32, 32, 0, 7, ref);
    }
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::DC_PRED, 0, 32, 32, 0, nullptr, 0, 0, nullptr, 0, 0);
        okDc128 = runBlockPredict32x32(ctx, intra::DC_PRED, 0, nullptr, 0, 0, nullptr, 0, 0, 0, ref);
    }
    {
        unsigned char ref[1024] = {0};
        intra::buildIntraPredictors(ref, 32, intra::V_PRED, 0, 32, 32, 10, kAbove32 + 1, 32, 0,
                                    kLeft32, 32, 0, intra::NeighborContext(),
                                    static_cast<int>(intra::FilterIntraMode::FILTER_V_PRED));
        okFi = runBlockPredict32x32(ctx, intra::V_PRED, 0, kAbove32 + 1, 32, 0, kLeft32, 32, 0, 10, ref,
                                    0, 0, static_cast<int>(intra::FilterIntraMode::FILTER_V_PRED));
    }
    CHECK(okV);
    CHECK(okD45);
    CHECK(okD135);
    CHECK(okD203);
    CHECK(okSm);
    CHECK(okPa);
    CHECK(okDc);
    CHECK(okDc128);
    CHECK(okFi);
}

namespace {
const unsigned char kAbove64[128] = {
    13,  18,  23,  28,  33,  38,  43,  48,  53,  58,  63,  68,  73,  78,  83,  88,
    93,  98, 103, 108, 113, 118, 123, 128, 133, 138, 143, 148, 153, 158, 163, 168,
    173, 178, 183, 188, 193, 198, 203, 208, 213, 218, 223, 228, 233, 238, 243, 248,
    2,   7,  12,  17,  22,  27,  32,  37,  42,  47,  52,  57,  62,  67,  72,  77,
    82,  87,  92,  97, 102, 107, 112, 117, 122, 127, 132, 137, 142, 147, 152, 157,
    162, 167, 172, 177, 182, 187, 192, 197, 202, 207, 212, 217, 222, 227, 232, 237,
    242, 247, 1,   6,  11,  16,  21,  26,  31,  36,  41,  46,  51,  56,  61,  66,
    71,  76,  81,  86,  91,  96, 101, 106, 111, 116, 121, 126, 131, 136, 141, 146};
const unsigned char kLeft64[128] = {
    7,  16,  25,  34,  43,  52,  61,  70,  79,  88,  97, 106, 115, 124, 133, 142,
    151, 160, 169, 178, 187, 196, 205, 214, 223, 232, 241, 250, 8,  17,  26,  35,
    44,  53,  62,  71,  80,  89,  98, 107, 116, 125, 134, 143, 152, 161, 170, 179,
    188, 197, 206, 215, 224, 233, 242, 0,   9,  18,  27,  36,  45,  54,  63,  72,
    81,  90,  99, 108, 117, 126, 135, 144, 153, 162, 171, 180, 189, 198, 207, 216,
    225, 234, 243, 1,  10,  19,  28,  37,  46,  55,  64,  73,  82,  91, 100, 109,
    118, 127, 136, 145, 154, 163, 172, 181, 190, 199, 208, 217, 226, 235, 244, 2,
    11,  20,  29,  38,  47,  56,  65,  74,  83,  92, 101, 110, 119, 128, 137, 146};
}  // namespace

bool runBlockPredict64x64(gpurt::GpuContext& ctx, int mode, int angleDelta, const unsigned char* above,
                          int nTopPx, int nTopRightPx, const unsigned char* left, int nLeftPx,
                          int nBottomLeftPx, int aboveLeft, const unsigned char* expected,
                          int aboveMode = 0, int leftMode = 0, int filterIntraMode = -1,
                          int disableEdgeFilter = 0) {
    (void)ctx;
    const std::string ptx = *gpurt::compileToPtx(intra::predictBlock64x64CuSource(), "compute_61");
    const std::vector<std::string> names = gpurt::ptxEntryNames(ptx);
    const auto it = std::find(names.begin(), names.end(), "predict_block_64x64");
    if (it == names.end()) {
        return false;
    }
    gpurt::Kernel k(ptx, *it);

    gpurt::DeviceBuffer dAbove(nTopPx > 0 ? sizeof(unsigned char) * (nTopPx + nTopRightPx) : 1);
    gpurt::DeviceBuffer dLeft(nLeftPx > 0 ? sizeof(unsigned char) * (nLeftPx + nBottomLeftPx) : 1);
    gpurt::DeviceBuffer dOut(4096);
    if (nTopPx > 0) dAbove.uploadFrom(above, sizeof(unsigned char) * (nTopPx + nTopRightPx));
    if (nLeftPx > 0) dLeft.uploadFrom(left, sizeof(unsigned char) * (nLeftPx + nBottomLeftPx));

    int modeArg = mode, deltaArg = angleDelta, amArg = aboveMode, lmArg = leftMode;
    int fiArg = filterIntraMode, defArg = disableEdgeFilter;
    int nTopArg = nTopPx, nTrArg = nTopRightPx, nLeftArg = nLeftPx, nBlArg = nBottomLeftPx;
    int alArg = aboveLeft;
    gpurt::DeviceBuffer dMode(4), dDelta(4), dAm(4), dLm(4), dFi(4), dDef(4);
    gpurt::DeviceBuffer dNTop(4), dNTr(4), dNLeft(4), dNBl(4), dAl(4);
    dMode.uploadFrom(&modeArg, 4); dDelta.uploadFrom(&deltaArg, 4);
    dAm.uploadFrom(&amArg, 4); dLm.uploadFrom(&lmArg, 4);
    dFi.uploadFrom(&fiArg, 4); dDef.uploadFrom(&defArg, 4);
    dNTop.uploadFrom(&nTopArg, 4); dNTr.uploadFrom(&nTrArg, 4);
    dNLeft.uploadFrom(&nLeftArg, 4); dNBl.uploadFrom(&nBlArg, 4);
    dAl.uploadFrom(&alArg, 4);

    CUdeviceptr pMode = dMode.get(), pDelta = dDelta.get(), pAm = dAm.get(), pLm = dLm.get();
    CUdeviceptr pAbove = dAbove.get(), pNTop = dNTop.get(), pNTr = dNTr.get();
    CUdeviceptr pLeft = dLeft.get(), pNLeft = dNLeft.get(), pNBl = dNBl.get(), pAl = dAl.get();
    CUdeviceptr pFi = dFi.get(), pDef = dDef.get(), pOut = dOut.get();
    void* args[] = {&pMode, &pDelta, &pAm, &pLm, &pAbove, &pNTop, &pNTr, &pLeft, &pNLeft,
                    &pNBl, &pAl, &pFi, &pDef, &pOut};
    k.launch(1, 1, 1024, 1, args);

    unsigned char got[4096] = {0};
    dOut.downloadTo(got, 4096);
    for (int i = 0; i < 4096; ++i) {
        if (got[i] != expected[i]) return false;
    }
    return true;
}

// ---- FX1: HK2 delta enumeration completed at 32x32 and 64x64 ----------------
// Loop-driven: GPU kernel == host builder for ALL dr modes
// (V_PRED..D67_PRED) x ALL deltas {-3,-2,-1,0,+1,+2,+3} = 8 x 7 = 56 combos
// per geometry, 112 total. Delta 0 is INCLUDED (closes the reviewer's gap):
// at delta 0 the V/H entries are the plain V/H paths and D45/D67 exercise
// the zone-1/zone-3 angle paths - this is FULL (mode, delta) coverage at
// both geometries, no zone-test caveat. HOST-PIN REASONING (R-series rule):
// the host builder is gate-pinned against verbatim-SVT goldens at
// representative (mode, delta) combos, so any kernel dispatch divergence at
// an enumerated pair shows up here as GPU != host. Post-R/L steady state:
// expected all-green on first build - verification-by-enumeration, with the
// R-series historical-RED citation per the HK2 precedent (HK2 itself was
// accepted on the same basis). If ANY combo fails: halt and investigate.
// Edges: above = first 2B of kAbove32/kAbove64 (B above + B top-right),
// left = kLeft32/kLeft64, corner 7, both neighbor modes DC (filt_type 0).

TEST_CASE("fx1 delta enumeration 32x32: gpu == host for all 8 dr modes x deltas -3..3 (incl 0)") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;
    bool allOk = true;
    for (int m = intra::V_PRED; m <= intra::D67_PRED; ++m) {
        for (int delta = -3; delta <= 3; ++delta) {
            unsigned char ref[1024] = {0};
            intra::buildIntraPredictors(ref, 32, static_cast<intra::PredictionMode>(m), delta, 32, 32,
                                        7, kAbove32, 32, 32, kLeft32, 32, 0);
            const bool ok =
                runBlockPredict32x32(ctx, m, delta, kAbove32, 32, 32, kLeft32, 32, 0, 7, ref);
            if (!ok) allOk = false;
        }
    }
    CHECK(allOk);
}

TEST_CASE("fx1 delta enumeration 64x64: gpu == host for all 8 dr modes x deltas -3..3 (incl 0)") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;
    bool allOk = true;
    for (int m = intra::V_PRED; m <= intra::D67_PRED; ++m) {
        for (int delta = -3; delta <= 3; ++delta) {
            unsigned char ref[4096] = {0};
            intra::buildIntraPredictors(ref, 64, static_cast<intra::PredictionMode>(m), delta, 64, 64,
                                        7, kAbove64, 64, 64, kLeft64, 64, 0);
            const bool ok =
                runBlockPredict64x64(ctx, m, delta, kAbove64, 64, 64, kLeft64, 64, 0, 7, ref);
            if (!ok) allOk = false;
        }
    }
    CHECK(allOk);
}

TEST_CASE("gpu block predictor 64x64 matches builder across all zones") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    bool okV = true, okD45 = true, okD135 = true, okD203 = true, okSm = true, okPa = true;
    bool okDc = true, okDc128 = true;
    {
        unsigned char ref[4096] = {0};
        intra::buildIntraPredictors(ref, 64, intra::V_PRED, 0, 64, 64, 0, kAbove64, 64, 0, nullptr, 0, 0);
        okV = runBlockPredict64x64(ctx, intra::V_PRED, 0, kAbove64, 64, 0, nullptr, 0, 0, 0, ref);
    }
    {
        unsigned char ref[4096] = {0};
        intra::buildIntraPredictors(ref, 64, intra::D45_PRED, 0, 64, 64, 7, kAbove64, 64, 64, kLeft64, 64, 0);
        okD45 = runBlockPredict64x64(ctx, intra::D45_PRED, 0, kAbove64, 64, 64, kLeft64, 64, 0, 7, ref);
    }
    {
        unsigned char ref[4096] = {0};
        intra::buildIntraPredictors(ref, 64, intra::D135_PRED, 0, 64, 64, 7, kAbove64, 64, 0, kLeft64, 64, 0);
        okD135 = runBlockPredict64x64(ctx, intra::D135_PRED, 0, kAbove64, 64, 0, kLeft64, 64, 0, 7, ref);
    }
    {
        unsigned char ref[4096] = {0};
        intra::buildIntraPredictors(ref, 64, intra::D203_PRED, 0, 64, 64, 7, kAbove64, 64, 0, kLeft64, 64, 0);
        okD203 = runBlockPredict64x64(ctx, intra::D203_PRED, 0, kAbove64, 64, 0, kLeft64, 64, 0, 7, ref);
    }
    {
        unsigned char ref[4096] = {0};
        intra::buildIntraPredictors(ref, 64, intra::SMOOTH_PRED, 0, 64, 64, 7, kAbove64, 64, 0, kLeft64, 64, 0);
        okSm = runBlockPredict64x64(ctx, intra::SMOOTH_PRED, 0, kAbove64, 64, 0, kLeft64, 64, 0, 7, ref);
    }
    {
        unsigned char ref[4096] = {0};
        intra::buildIntraPredictors(ref, 64, intra::PAETH_PRED, 0, 64, 64, 7, kAbove64, 64, 0, kLeft64, 64, 0);
        okPa = runBlockPredict64x64(ctx, intra::PAETH_PRED, 0, kAbove64, 64, 0, kLeft64, 64, 0, 7, ref);
    }
    {
        unsigned char ref[4096] = {0};
        intra::buildIntraPredictors(ref, 64, intra::DC_PRED, 0, 64, 64, 7, kAbove64, 64, 0, kLeft64, 64, 0);
        okDc = runBlockPredict64x64(ctx, intra::DC_PRED, 0, kAbove64, 64, 0, kLeft64, 64, 0, 7, ref);
    }
    {
        unsigned char ref[4096] = {0};
        intra::buildIntraPredictors(ref, 64, intra::DC_PRED, 0, 64, 64, 0, nullptr, 0, 0, nullptr, 0, 0);
        okDc128 = runBlockPredict64x64(ctx, intra::DC_PRED, 0, nullptr, 0, 0, nullptr, 0, 0, 0, ref);
    }
    CHECK(okV);
    CHECK(okD45);
    CHECK(okD135);
    CHECK(okD203);
    CHECK(okSm);
    CHECK(okPa);
    CHECK(okDc);
    CHECK(okDc128);
}

TEST_CASE("gpu block predictor 8x8 v matches builder") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    const unsigned char above[8] = {31, 12, 77, 4, 50, 23, 68, 15};
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::V_PRED, 0, 8, 8, 0, above, 8, 0, nullptr, 0, 0);
    bool ok = runBlockPredict8x8(ctx, intra::V_PRED, 0, above, 8, 0, nullptr, 0, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor 8x8 dc128 matches builder") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::DC_PRED, 0, 8, 8, 0, nullptr, 0, 0, nullptr, 0, 0);
    bool ok = runBlockPredict8x8(ctx, intra::DC_PRED, 0, nullptr, 0, 0, nullptr, 0, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor 8x8 d67 upsample matches builder") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    const unsigned char above[16] = {10, 20, 30, 100, 50, 60, 70, 80, 90, 40, 25, 66, 11, 72, 33, 58};
    const unsigned char left[8] = {9, 9, 9, 9, 9, 9, 9, 9};
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::D67_PRED, 0, 8, 8, 7, above, 8, 8, left, 8, 0);
    bool ok = runBlockPredict8x8(ctx, intra::D67_PRED, 0, above, 8, 8, left, 8, 0, 7, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor 8x8 filter intra matches builder") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    const unsigned char above[9] = {10, 20, 30, 40, 50, 60, 70, 80, 90};
    const unsigned char left[8] = {21, 31, 41, 51, 61, 71, 81, 91};
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::V_PRED, 0, 8, 8, 10, above + 1, 8, 0, left, 8, 0,
                                intra::NeighborContext(), 1);
    bool ok = runBlockPredict8x8(ctx, intra::V_PRED, 0, above + 1, 8, 0, left, 8, 0, 10, ref, 0, 0, 1);
    CHECK(ok);
}

TEST_CASE("gpu block predictor 8x8 paeth matches builder") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    const unsigned char above[8] = {10, 40, 30, 20, 60, 25, 45, 35};
    const unsigned char left[8] = {50, 60, 70, 80, 55, 65, 75, 85};
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::PAETH_PRED, 0, 8, 8, 45, above, 8, 0, left, 8, 0);
    bool ok = runBlockPredict8x8(ctx, intra::PAETH_PRED, 0, above, 8, 0, left, 8, 0, 45, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor 8x8 smooth matches builder") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    const unsigned char above[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    const unsigned char left[8] = {5, 15, 25, 35, 45, 55, 65, 75};
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::SMOOTH_PRED, 0, 8, 8, 0, above, 8, 0, left, 8, 0);
    bool ok = runBlockPredict8x8(ctx, intra::SMOOTH_PRED, 0, above, 8, 0, left, 8, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor 8x8 angle delta d67-1 matches builder") {
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    const unsigned char above[16] = {10, 20, 30, 100, 50, 60, 70, 80, 90, 40, 25, 66, 11, 72, 33, 58};
    const unsigned char left[8] = {9, 9, 9, 9, 9, 9, 9, 9};
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::D67_PRED, -1, 8, 8, 7, above, 8, 8, left, 8, 0);
    bool ok = runBlockPredict8x8(ctx, intra::D67_PRED, -1, above, 8, 8, left, 8, 0, 7, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor 8x8 h matches builder") {
    // QW3 finding: predict_block_8x8's isDr range (m >= 1) wrongly captures
    // H_PRED (m==2): the dr override (pAngle defaults to 90 -> needLeft=0)
    // skipped the left fill, so H read zeroed shared memory. The 4x4 kernel
    // and the host (kExtendModes + kModeToAngle[2]=180) are correct.
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char left[8] = {14, 3, 8, 13, 17, 9, 19, 26};
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::H_PRED, 0, 8, 8, 0, left, 0, 0, left, 8, 0);
    bool okNoTop = runBlockPredict8x8(ctx, intra::H_PRED, 0, left, 0, 0, left, 8, 0, 0, ref);
    CHECK(okNoTop);

    const unsigned char above[16] = {31, 12, 77, 4, 50, 23, 68, 15, 9, 41, 27, 63, 11, 55, 38, 72};
    for (int i = 0; i < 64; ++i) ref[i] = 0;
    intra::buildIntraPredictors(ref, 8, intra::H_PRED, 0, 8, 8, 7, above, 8, 8, left, 8, 0);
    bool okWithTop = runBlockPredict8x8(ctx, intra::H_PRED, 0, above, 8, 8, left, 8, 0, 7, ref);
    CHECK(okWithTop);
}

TEST_CASE("gpu block predictor honors angle delta in zone 2 for v and h at 8x8") {
    // R-series: kernel isDr parity. goldens: golden_gen b9_vd1_8 / b9_hm1_8
    // (verbatim build_intra_predictors, pAngle = mode_to_angle_map + delta*3:
    // V delta=+1 -> 93 zone 2; H delta=-1 -> 177 zone 2). The pre-R1 kernels
    // ignored delta for V/H (isDr started at m>=3), so GPU != host here.
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[16] = {31, 12, 77, 4, 50, 23, 68, 15, 9, 41, 27, 63, 11, 55, 38, 72};
    const unsigned char left[8] = {14, 3, 8, 13, 17, 9, 19, 26};

    {
        // golden: golden_gen b9_vd1_8
        const unsigned char ref[64] = {
            30, 13, 74, 8, 48, 24, 66, 18, 29, 13, 72, 11, 45, 26, 64, 20,
            28, 14, 69, 15, 43, 27, 62, 23, 27, 15, 66, 18, 40, 28, 60, 26,
            26, 15, 63, 22, 38, 30, 58, 29, 25, 16, 61, 25, 35, 31, 56, 31,
            24, 17, 58, 29, 33, 32, 54, 34, 23, 17, 55, 33, 31, 34, 52, 37};
        unsigned char host[64] = {0};
        intra::buildIntraPredictors(host, 8, intra::V_PRED, 1, 8, 8, 7, above, 8, 8, left, 8, 0);
        bool hostOk = true;
        for (int i = 0; i < 64; ++i) {
            if (host[i] != ref[i]) hostOk = false;
        }
        CHECK(hostOk);
        bool gpuOk = runBlockPredict8x8(ctx, intra::V_PRED, 1, above, 8, 8, left, 8, 0, 7, host);
        CHECK(gpuOk);
    }
    {
        // golden: golden_gen b9_hm1_8 (pAngle 177, zone 2)
        const unsigned char ref[64] = {
            14, 13, 13, 13, 13, 12, 12, 12, 4,  4,  5,  5,  6,  6,  7,  8,
            8,  7,  7,  7,  7,  6,  6,  6,  13, 13, 12, 12, 12, 12, 12, 12,
            17, 17, 17, 17, 17, 16, 16, 16, 9,  10, 10, 11, 11, 11, 12, 12,
            18, 18, 17, 17, 16, 16, 15, 15, 26, 25, 25, 25, 25, 24, 24, 24};
        unsigned char host[64] = {0};
        intra::buildIntraPredictors(host, 8, intra::H_PRED, -1, 8, 8, 7, above, 8, 8, left, 8, 0);
        bool hostOk = true;
        for (int i = 0; i < 64; ++i) {
            if (host[i] != ref[i]) hostOk = false;
        }
        CHECK(hostOk);
        bool gpuOk = runBlockPredict8x8(ctx, intra::H_PRED, -1, above, 8, 8, left, 8, 0, 7, host);
        CHECK(gpuOk);
    }
}

TEST_CASE("gpu block predictor honors angle delta for v and h at 4x4") {
    // R-series: 4x4 kernel parity (goldens: golden_gen b9_vd1_4 / b9_hm1_4)
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[16] = {31, 12, 77, 4, 50, 23, 68, 15, 9, 41, 27, 63, 11, 55, 38, 72};
    const unsigned char left[4] = {14, 3, 8, 13};

    {
        // golden: golden_gen b9_vd1_4
        const unsigned char ref[16] = {30, 13, 74, 8, 29, 13, 72, 12, 28, 14, 69, 16, 27, 15, 66, 19};
        unsigned char host[16] = {0};
        intra::buildIntraPredictors(host, 4, intra::V_PRED, 1, 4, 4, 7, above, 4, 4, left, 4, 0);
        bool hostOk = true;
        for (int i = 0; i < 16; ++i) {
            if (host[i] != ref[i]) hostOk = false;
        }
        CHECK(hostOk);
        bool gpuOk = runBlockPredict(ctx, intra::V_PRED, 1, above, 4, 4, left, 4, 0, 7, host);
        CHECK(gpuOk);
    }
    {
        // golden: golden_gen b9_hm1_4 (pAngle 177, zone 2)
        const unsigned char ref[16] = {14, 13, 13, 13, 4, 4, 5, 5, 8, 7, 7, 7, 13, 13, 12, 12};
        unsigned char host[16] = {0};
        intra::buildIntraPredictors(host, 4, intra::H_PRED, -1, 4, 4, 7, above, 4, 4, left, 4, 0);
        bool hostOk = true;
        for (int i = 0; i < 16; ++i) {
            if (host[i] != ref[i]) hostOk = false;
        }
        CHECK(hostOk);
        bool gpuOk = runBlockPredict(ctx, intra::H_PRED, -1, above, 4, 4, left, 4, 0, 7, host);
        CHECK(gpuOk);
    }
}

TEST_CASE("gpu block predictor 8x8 d45 edge filtered matches builder") {
    // coverage fold-in from B6: filt_edge8 at strength 1 (delta=-45, d>=40)
    if (gpurt::deviceCount() == 0) { MESSAGE("SKIP: no CUDA device"); return; }
    gpurt::GpuContext ctx;
    const unsigned char above[16] = {10, 20, 30, 40, 50, 60, 70, 80, 90, 15, 25, 35, 45, 55, 65, 75};
    const unsigned char left[8] = {12, 22, 32, 42, 52, 62, 72, 82};
    unsigned char ref[64] = {0};
    intra::buildIntraPredictors(ref, 8, intra::D45_PRED, 0, 8, 8, 5, above, 8, 8, left, 8, 0);
    bool ok = runBlockPredict8x8(ctx, intra::D45_PRED, 0, above, 8, 8, left, 8, 0, 5, ref);
    CHECK(ok);
}

TEST_CASE("builder applies edge filtering for d67 by default") {
    // golden: svt_av1_transform_two_d-style harness, build_intra_predictors
    // D67 4x4, corner 7, above {10,20,30,100,50,60,70,80} (n_top=4, n_tr=4),
    // disable_edge_filter=0 -> upsample applies; r0c1 = 21
    const unsigned char above[8] = {10, 20, 30, 100, 50, 60, 70, 80};
    const unsigned char left[4] = {9, 9, 9, 9};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::D67_PRED, 0, 4, 4, 7, above, 4, 4, left, 4, 0,
                                intra::NeighborContext(), -1, false);
    CHECK(dst[1] == 21);
}

TEST_CASE("builder skips the edge filter/upsample when disabled") {
    // golden: same harness, disable_edge_filter=1 -> raw z1 (no upsample);
    // r0c1 = 24. The two goldens differ at this pixel, so this test fails if
    // the !disable_edge_filter wrap is removed (the flag would be ignored).
    const unsigned char above[8] = {10, 20, 30, 100, 50, 60, 70, 80};
    const unsigned char left[4] = {9, 9, 9, 9};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::D67_PRED, 0, 4, 4, 7, above, 4, 4, left, 4, 0,
                                intra::NeighborContext(), -1, true);
    CHECK(dst[1] == 24);
}

TEST_CASE("intra edge upsample enabled for 4x4 with delta 23") {
    CHECK(intra::useIntraEdgeUpsample(4, 4, 23, 0) == 1);
}

TEST_CASE("intra edge upsample fires at the delta-39 boundary") {
    // svt_aom_use_intra_edge_upsample returns 0 for delta >= 40; 39 is the
    // last delta that reaches the blk_wh test. The (16,16,39,0) probe cannot
    // see the bound (both branches return 0 there), only the small-block one
    // can: a lower bound (e.g. >= 39) flips exactly this probe.
    CHECK(intra::useIntraEdgeUpsample(4, 4, 39, 0) == 1);
}

TEST_CASE("intra edge upsample honors filt type at 8x8 geometry") {
    // svt_aom_use_intra_edge_upsample: type ? (blk_wh <= 8) : (blk_wh <= 16).
    // At 8x8 (blk_wh = 16) the two branches disagree, so this unit test is the
    // proof the filt_type wire reaches the upsample decision; the 4x4 builder
    // path cannot observe it (both branches true at blk_wh = 8).
    CHECK(intra::useIntraEdgeUpsample(8, 8, 23, 1) == 0);
}

TEST_CASE("intra edge upsample stays enabled for luma at 8x8 geometry") {
    CHECK(intra::useIntraEdgeUpsample(8, 8, 23, 0) == 1);
}

TEST_CASE("edge filter strength 1 filters the last edge sample") {
    unsigned char p[5] = {10, 20, 30, 40, 50};
    intra::filterIntraEdge(p, 5, 1);
    CHECK(p[4] == 48);
}

TEST_CASE("intra edge upsample interpolates the first half sample") {
    // the 2-byte prefix: upsampleIntraEdge writes p[-2] (the SVT reference
    // svt_av1_upsample_intra_edge_c:53), so the fixture must provide 2 bytes
    // before p (the prior buf[16] with p = buf + 1 gave only 1 - the /RTC1
    // stack-corruption trigger in Debug builds)
    unsigned char buf[18] = {0, 7, 10, 20, 30, 40, 50, 60, 70, 80};
    unsigned char* p = buf + 2;
    intra::upsampleIntraEdge(p, 8);
    CHECK(p[1] == 15);
}

TEST_CASE("dr z1 predicts the first pixel from the above row") {
    const unsigned char above[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    unsigned char dst[16] = {0};
    intra::drZ1(dst, 4, 4, 4, above, nullptr, 0, 27, 1);
    CHECK(dst[0] == 14);
}

TEST_CASE("dr z2 steals the first left sample for d135") {
    unsigned char a[9] = {90, 100, 101, 102, 103, 104, 105, 106, 107};
    unsigned char l[9] = {90, 10, 11, 12, 13, 14, 15, 16, 17};
    unsigned char dst[16] = {0};
    intra::drZ2(dst, 4, 4, 4, a + 1, l + 1, 0, 0, 64, 64);
    CHECK(dst[1 * 4 + 0] == 10);
}

TEST_CASE("dr z3 predicts the first pixel from the left column") {
    const unsigned char left[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    unsigned char dst[16] = {0};
    intra::drZ3(dst, 4, 4, 4, nullptr, left, 0, 1, 27);
    CHECK(dst[0] == 14);
}

TEST_CASE("angle 45 maps to step 64 in x") {
    CHECK(intra::getDx(45) == 64);
}

TEST_CASE("angle 157 maps to step 27 in y") {
    CHECK(intra::getDy(157) == 27);
}

TEST_CASE("dr predictor dispatches angle 45 to zone 1") {
    const unsigned char above[8] = {3, 1, 4, 1, 5, 9, 2, 6};
    unsigned char dst[16] = {0};
    intra::drPredictor(dst, 4, 4, 4, above, nullptr, 0, 0, 45);
    CHECK(dst[1 * 4 + 2] == 5);
}

TEST_CASE("smooth prediction weights all four edges") {
    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char dst[16] = {0};
    intra::smoothPredict(dst, 4, 4, 4, above, left);
    CHECK(dst[0] == 8);
}

TEST_CASE("smooth v weights the vertical trend") {
    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char dst[16] = {0};
    intra::smoothVPredict(dst, 4, 4, 4, above, left);
    CHECK(dst[0] == 10);
}

TEST_CASE("smooth h weights the horizontal trend") {
    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char dst[16] = {0};
    intra::smoothHPredict(dst, 4, 4, 4, above, left);
    CHECK(dst[0] == 5);
}

TEST_CASE("dr predictor treats angle 90 as vertical") {
    const unsigned char above[4] = {3, 7, 11, 15};
    unsigned char dst[16] = {0};
    intra::drPredictor(dst, 4, 4, 4, above, nullptr, 0, 0, 90);
    CHECK(dst[2 * 4 + 1] == 7);
}

TEST_CASE("dr predictor treats angle 180 as horizontal") {
    const unsigned char left[4] = {5, 6, 7, 8};
    unsigned char dst[16] = {0};
    intra::drPredictor(dst, 4, 4, 4, nullptr, left, 0, 0, 180);
    CHECK(dst[2 * 4 + 3] == 7);
}

TEST_CASE("builder predicts dc from both edges") {
    const unsigned char above[4] = {10, 10, 10, 10};
    const unsigned char left[4] = {20, 20, 20, 20};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::DC_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0);
    CHECK(dst[0] == 15);
}

TEST_CASE("builder predicts vertical from the above row") {
    const unsigned char above[4] = {3, 7, 11, 15};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::V_PRED, 0, 4, 4, 0, above, 4, 0, nullptr, 0, 0);
    CHECK(dst[2 * 4 + 1] == 7);
}

TEST_CASE("builder predicts horizontal from the left column") {
    const unsigned char left[4] = {5, 6, 7, 8};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::H_PRED, 0, 4, 4, 0, nullptr, 0, 0, left, 4, 0);
    CHECK(dst[2 * 4 + 3] == 7);
}

TEST_CASE("builder predicts paeth from the closest gradient neighbor") {
    const unsigned char above[4] = {10, 40, 30, 20};
    const unsigned char left[4] = {50, 60, 70, 80};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::PAETH_PRED, 0, 4, 4, 45, above, 4, 0, left, 4, 0);
    CHECK(dst[2 * 4 + 1] == 70);
}

TEST_CASE("builder predicts smooth from all four edges") {
    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::SMOOTH_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0);
    CHECK(dst[0] == 8);
}

TEST_CASE("builder predicts d45 through the dr pipeline") {
    const unsigned char above[8] = {3, 1, 4, 1, 5, 9, 2, 6};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::D45_PRED, 0, 4, 4, 0, above, 4, 4, nullptr, 0, 0);
    CHECK(dst[1 * 4 + 2] == 5);
}

TEST_CASE("builder suspects upsample for d67 before predicting") {
    const unsigned char above[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    const unsigned char left[4] = {9, 9, 9, 9};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::D67_PRED, 0, 4, 4, 7, above, 4, 4, left, 4, 0);
    CHECK(dst[0] == 14);
}

TEST_CASE("builder predicts d135 through zone 2") {
    const unsigned char above[8] = {100, 101, 102, 103, 104, 105, 106, 107};
    const unsigned char left[8] = {10, 11, 12, 13, 14, 15, 16, 17};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::D135_PRED, 0, 4, 4, 90, above, 4, 4, left, 4, 4);
    CHECK(dst[1 * 4 + 0] == 10);
}

TEST_CASE("builder suspects upsample for d203 too") {
    const unsigned char above[4] = {9, 9, 9, 9};
    const unsigned char left[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::D203_PRED, 0, 4, 4, 7, above, 4, 0, left, 4, 4);
    CHECK(dst[0] == 14);
}

TEST_CASE("builder upsamples above then predicts d113 through zone 2") {
    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::D113_PRED, 0, 4, 4, 7, above, 4, 0, left, 4, 0);
    CHECK(dst[3] == 37);
}

TEST_CASE("builder upsamples left then predicts d157 through zone 2") {
    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::D157_PRED, 0, 4, 4, 7, above, 4, 0, left, 4, 0);
    CHECK(dst[1] == 6);
}

TEST_CASE("gpu dr z1 matches host reference") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    const int dx = 27;
    const int upsampleAbove = 0;
    unsigned char ref[16] = {0};
    intra::drZ1(ref, 4, 4, 4, above, nullptr, upsampleAbove, dx, 1);

    const std::string ptx = *gpurt::compileToPtx(intra::drZ1CuSource(), "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    gpurt::DeviceBuffer dAbove(sizeof(above));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(above, sizeof(above));

    int dxArg = dx;
    int upArg = upsampleAbove;
    gpurt::DeviceBuffer dDx(sizeof(dxArg));
    gpurt::DeviceBuffer dUp(sizeof(upArg));
    dDx.uploadFrom(&dxArg, sizeof(dxArg));
    dUp.uploadFrom(&upArg, sizeof(upArg));

    CUdeviceptr pAbove = dAbove.get();
    CUdeviceptr pDx = dDx.get();
    CUdeviceptr pUp = dUp.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pDx, &pUp, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu dr z1 matches host reference with upsampled edge") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    unsigned char raw[20] = {0};
    unsigned char* p = raw + 2;
    p[-1] = 7;
    for (int i = 0; i < 8; ++i) {
        p[i] = (unsigned char)(10 * (i + 1));
    }
    intra::upsampleIntraEdge(p, 8);
    const unsigned char* above = raw;

    const int dx = 27;
    const int upsampleAbove = 1;
    unsigned char ref[16] = {0};
    intra::drZ1(ref, 4, 4, 4, above, nullptr, upsampleAbove, dx, 1);

    const std::string ptx = *gpurt::compileToPtx(intra::drZ1CuSource(), "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    gpurt::DeviceBuffer dAbove(sizeof(raw));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(raw, sizeof(raw));

    int dxArg = dx;
    int upArg = upsampleAbove;
    gpurt::DeviceBuffer dDx(sizeof(dxArg));
    gpurt::DeviceBuffer dUp(sizeof(upArg));
    dDx.uploadFrom(&dxArg, sizeof(dxArg));
    dUp.uploadFrom(&upArg, sizeof(upArg));

    CUdeviceptr pAbove = dAbove.get();
    CUdeviceptr pDx = dDx.get();
    CUdeviceptr pUp = dUp.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pDx, &pUp, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu dr z3 matches host reference") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char left[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    const int dy = 27;
    const int upsampleLeft = 0;
    unsigned char ref[16] = {0};
    intra::drZ3(ref, 4, 4, 4, nullptr, left, upsampleLeft, 1, dy);

    const std::string ptx = *gpurt::compileToPtx(intra::drZ3CuSource(), "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    gpurt::DeviceBuffer dLeft(sizeof(left));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dLeft.uploadFrom(left, sizeof(left));

    int dyArg = dy;
    int upArg = upsampleLeft;
    gpurt::DeviceBuffer dDy(sizeof(dyArg));
    gpurt::DeviceBuffer dUp(sizeof(upArg));
    dDy.uploadFrom(&dyArg, sizeof(dyArg));
    dUp.uploadFrom(&upArg, sizeof(upArg));

    CUdeviceptr pLeft = dLeft.get();
    CUdeviceptr pDy = dDy.get();
    CUdeviceptr pUp = dUp.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pLeft, &pDy, &pUp, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu dr z2 matches host reference") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    unsigned char a[9] = {90, 100, 101, 102, 103, 104, 105, 106, 107};
    unsigned char l[9] = {90, 10, 11, 12, 13, 14, 15, 16, 17};
    unsigned char ref[16] = {0};
    intra::drZ2(ref, 4, 4, 4, a + 1, l + 1, 0, 0, 64, 64);

    const int dx = 64;
    const int dy = 64;
    const int upsampleAbove = 0;
    const int upsampleLeft = 0;
    const std::string ptx = *gpurt::compileToPtx(intra::drZ2CuSource(), "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    gpurt::DeviceBuffer dAbove(sizeof(a));
    gpurt::DeviceBuffer dLeft(sizeof(l));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(a, sizeof(a));
    dLeft.uploadFrom(l, sizeof(l));

    int dxArg = dx;
    int dyArg = dy;
    int upAArg = upsampleAbove;
    int upLArg = upsampleLeft;
    gpurt::DeviceBuffer dDx(sizeof(dxArg));
    gpurt::DeviceBuffer dDy(sizeof(dyArg));
    gpurt::DeviceBuffer dUpA(sizeof(upAArg));
    gpurt::DeviceBuffer dUpL(sizeof(upLArg));
    dDx.uploadFrom(&dxArg, sizeof(dxArg));
    dDy.uploadFrom(&dyArg, sizeof(dyArg));
    dUpA.uploadFrom(&upAArg, sizeof(upAArg));
    dUpL.uploadFrom(&upLArg, sizeof(upLArg));

    CUdeviceptr pAbove = dAbove.get() + 1;
    CUdeviceptr pLeft = dLeft.get() + 1;
    CUdeviceptr pDx = dDx.get();
    CUdeviceptr pDy = dDy.get();
    CUdeviceptr pUpA = dUpA.get();
    CUdeviceptr pUpL = dUpL.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pLeft, &pDx, &pDy, &pUpA, &pUpL, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu dr z2 matches host reference with upsampled above") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    unsigned char aboveRaw[16];
    unsigned char leftRaw[16];
    for (int i = 0; i < 16; ++i) {
        aboveRaw[i] = 200;
        leftRaw[i] = 200;
    }
    unsigned char* ap = aboveRaw + 8;
    unsigned char* lp = leftRaw + 8;
    ap[-1] = 7;
    ap[0] = 10;
    ap[1] = 20;
    ap[2] = 30;
    ap[3] = 40;
    lp[-1] = 7;
    lp[0] = 5;
    lp[1] = 15;
    lp[2] = 25;
    lp[3] = 35;
    intra::upsampleIntraEdge(ap, 4);

    unsigned char ref[16] = {0};
    intra::drZ2(ref, 4, 4, 4, ap, lp, 1, 0, 27, 151);

    const int dx = 27;
    const int dy = 151;
    const int upsampleAbove = 1;
    const int upsampleLeft = 0;
    const std::string ptx = *gpurt::compileToPtx(intra::drZ2CuSource(), "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    gpurt::DeviceBuffer dAbove(sizeof(aboveRaw));
    gpurt::DeviceBuffer dLeft(sizeof(leftRaw));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(aboveRaw, sizeof(aboveRaw));
    dLeft.uploadFrom(leftRaw, sizeof(leftRaw));

    int dxArg = dx;
    int dyArg = dy;
    int upAArg = upsampleAbove;
    int upLArg = upsampleLeft;
    gpurt::DeviceBuffer dDx(sizeof(dxArg));
    gpurt::DeviceBuffer dDy(sizeof(dyArg));
    gpurt::DeviceBuffer dUpA(sizeof(upAArg));
    gpurt::DeviceBuffer dUpL(sizeof(upLArg));
    dDx.uploadFrom(&dxArg, sizeof(dxArg));
    dDy.uploadFrom(&dyArg, sizeof(dyArg));
    dUpA.uploadFrom(&upAArg, sizeof(upAArg));
    dUpL.uploadFrom(&upLArg, sizeof(upLArg));

    CUdeviceptr pAbove = dAbove.get() + 8;
    CUdeviceptr pLeft = dLeft.get() + 8;
    CUdeviceptr pDx = dDx.get();
    CUdeviceptr pDy = dDy.get();
    CUdeviceptr pUpA = dUpA.get();
    CUdeviceptr pUpL = dUpL.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pLeft, &pDx, &pDy, &pUpA, &pUpL, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu dr dispatch matches host predictor for angle 45") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    unsigned char above[16] = {0};
    for (int i = 0; i < 16; ++i) {
        above[i] = 200;
    }
    unsigned char* ap = above + 4;
    ap[0] = 3;
    ap[1] = 1;
    ap[2] = 4;
    ap[3] = 1;
    ap[4] = 5;
    ap[5] = 9;
    ap[6] = 2;
    ap[7] = 6;
    unsigned char left[16] = {0};
    for (int i = 0; i < 16; ++i) {
        left[i] = 200;
    }
    unsigned char* lp = left + 4;
    lp[-1] = 0;
    lp[0] = 5;

    unsigned char ref[16] = {0};
    const int angle = 45;
    intra::drPredictor(ref, 4, 4, 4, ap, lp, 0, 0, angle);

    const int dx = 64;
    const int dy = 1;
    const int upsampleAbove = 0;
    const int upsampleLeft = 0;
    const std::string ptx = *gpurt::compileToPtx(intra::drPredictCuSource(), "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    gpurt::DeviceBuffer dAbove(sizeof(above));
    gpurt::DeviceBuffer dLeft(sizeof(left));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(above, sizeof(above));
    dLeft.uploadFrom(left, sizeof(left));

    int dxArg = dx;
    int dyArg = dy;
    int upAArg = upsampleAbove;
    int upLArg = upsampleLeft;
    int angleArg = angle;
    gpurt::DeviceBuffer dDx(sizeof(dxArg));
    gpurt::DeviceBuffer dDy(sizeof(dyArg));
    gpurt::DeviceBuffer dUpA(sizeof(upAArg));
    gpurt::DeviceBuffer dUpL(sizeof(upLArg));
    gpurt::DeviceBuffer dAngle(sizeof(angleArg));
    dDx.uploadFrom(&dxArg, sizeof(dxArg));
    dDy.uploadFrom(&dyArg, sizeof(dyArg));
    dUpA.uploadFrom(&upAArg, sizeof(upAArg));
    dUpL.uploadFrom(&upLArg, sizeof(upLArg));
    dAngle.uploadFrom(&angleArg, sizeof(angleArg));

    CUdeviceptr pAbove = dAbove.get() + 4;
    CUdeviceptr pLeft = dLeft.get() + 4;
    CUdeviceptr pDx = dDx.get();
    CUdeviceptr pDy = dDy.get();
    CUdeviceptr pUpA = dUpA.get();
    CUdeviceptr pUpL = dUpL.get();
    CUdeviceptr pAngle = dAngle.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pLeft, &pDx, &pDy, &pUpA, &pUpL, &pAngle, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu dr dispatch matches host predictor for angle 135") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    unsigned char above[16];
    unsigned char left[16];
    for (int i = 0; i < 16; ++i) {
        above[i] = 200;
        left[i] = 200;
    }
    unsigned char* ap = above + 4;
    unsigned char* lp = left + 4;
    ap[-1] = 90;
    for (int i = 0; i < 8; ++i) {
        ap[i] = (unsigned char)(100 + i);
    }
    lp[-1] = 90;
    for (int i = 0; i < 8; ++i) {
        lp[i] = (unsigned char)(10 + i);
    }

    unsigned char ref[16] = {0};
    const int angle = 135;
    intra::drPredictor(ref, 4, 4, 4, ap, lp, 0, 0, angle);

    const int dx = 64;
    const int dy = 64;
    const int upsampleAbove = 0;
    const int upsampleLeft = 0;
    const std::string ptx = *gpurt::compileToPtx(intra::drPredictCuSource(), "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    gpurt::DeviceBuffer dAbove(sizeof(above));
    gpurt::DeviceBuffer dLeft(sizeof(left));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(above, sizeof(above));
    dLeft.uploadFrom(left, sizeof(left));

    int dxArg = dx;
    int dyArg = dy;
    int upAArg = upsampleAbove;
    int upLArg = upsampleLeft;
    int angleArg = angle;
    gpurt::DeviceBuffer dDx(sizeof(dxArg));
    gpurt::DeviceBuffer dDy(sizeof(dyArg));
    gpurt::DeviceBuffer dUpA(sizeof(upAArg));
    gpurt::DeviceBuffer dUpL(sizeof(upLArg));
    gpurt::DeviceBuffer dAngle(sizeof(angleArg));
    dDx.uploadFrom(&dxArg, sizeof(dxArg));
    dDy.uploadFrom(&dyArg, sizeof(dyArg));
    dUpA.uploadFrom(&upAArg, sizeof(upAArg));
    dUpL.uploadFrom(&upLArg, sizeof(upLArg));
    dAngle.uploadFrom(&angleArg, sizeof(angleArg));

    CUdeviceptr pAbove = dAbove.get() + 4;
    CUdeviceptr pLeft = dLeft.get() + 4;
    CUdeviceptr pDx = dDx.get();
    CUdeviceptr pDy = dDy.get();
    CUdeviceptr pUpA = dUpA.get();
    CUdeviceptr pUpL = dUpL.get();
    CUdeviceptr pAngle = dAngle.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pLeft, &pDx, &pDy, &pUpA, &pUpL, &pAngle, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu smooth matches reference weights") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char ref[16] = {0};
    intra::smoothPredict(ref, 4, 4, 4, above, left);

    const std::string ptx = *gpurt::compileToPtx(intra::smoothPredictCuSourceRef(), "compute_61");
    const std::string entry = gpurt::ptxEntryNames(ptx).at(0);
    gpurt::Kernel k(ptx, entry);

    gpurt::DeviceBuffer dAbove(sizeof(above));
    gpurt::DeviceBuffer dLeft(sizeof(left));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(above, sizeof(above));
    dLeft.uploadFrom(left, sizeof(left));

    CUdeviceptr pAbove = dAbove.get();
    CUdeviceptr pLeft = dLeft.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pLeft, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu smooth v matches reference weights") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char ref[16] = {0};
    intra::smoothVPredict(ref, 4, 4, 4, above, left);

    const std::string ptx = *gpurt::compileToPtx(intra::smoothPredictCuSourceRef(), "compute_61");
    const std::vector<std::string> names = gpurt::ptxEntryNames(ptx);
    const auto it = std::find(names.begin(), names.end(), "smooth_v_4x4");
    REQUIRE(it != names.end());
    gpurt::Kernel k(ptx, *it);

    gpurt::DeviceBuffer dAbove(sizeof(above));
    gpurt::DeviceBuffer dLeft(sizeof(left));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(above, sizeof(above));
    dLeft.uploadFrom(left, sizeof(left));

    CUdeviceptr pAbove = dAbove.get();
    CUdeviceptr pLeft = dLeft.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pLeft, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu smooth h matches reference weights") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char ref[16] = {0};
    intra::smoothHPredict(ref, 4, 4, 4, above, left);

    const std::string ptx = *gpurt::compileToPtx(intra::smoothPredictCuSourceRef(), "compute_61");
    const std::vector<std::string> names = gpurt::ptxEntryNames(ptx);
    const auto it = std::find(names.begin(), names.end(), "smooth_h_4x4");
    REQUIRE(it != names.end());
    gpurt::Kernel k(ptx, *it);

    gpurt::DeviceBuffer dAbove(sizeof(above));
    gpurt::DeviceBuffer dLeft(sizeof(left));
    gpurt::DeviceBuffer dOut(sizeof(ref));
    dAbove.uploadFrom(above, sizeof(above));
    dLeft.uploadFrom(left, sizeof(left));

    CUdeviceptr pAbove = dAbove.get();
    CUdeviceptr pLeft = dLeft.get();
    CUdeviceptr pOut = dOut.get();
    void* args[] = {&pAbove, &pLeft, &pOut};
    k.launch(1, 1, 16, 1, args);

    unsigned char got[16] = {0};
    dOut.downloadTo(got, sizeof(got));

    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (got[i] != ref[i]) {
            ok = false;
        }
    }
    CHECK(ok);
}

TEST_CASE("gpu block predictor dc matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 10, 10, 10};
    const unsigned char left[4] = {20, 20, 20, 20};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::DC_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::DC_PRED, 0, above, 4, 0, left, 4, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor vertical matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {3, 7, 11, 15};
    const unsigned char left[4] = {0, 0, 0, 0};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::V_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::V_PRED, 0, above, 4, 0, left, 4, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor horizontal matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {0, 0, 0, 0};
    const unsigned char left[4] = {5, 6, 7, 8};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::H_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::H_PRED, 0, above, 4, 0, left, 4, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor paeth matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 40, 30, 20};
    const unsigned char left[4] = {50, 60, 70, 80};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::PAETH_PRED, 0, 4, 4, 45, above, 4, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::PAETH_PRED, 0, above, 4, 0, left, 4, 0, 45, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor smooth matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::SMOOTH_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::SMOOTH_PRED, 0, above, 4, 0, left, 4, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor d45 matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[8] = {3, 1, 4, 1, 5, 9, 2, 6};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D45_PRED, 0, 4, 4, 0, above, 4, 4, nullptr, 0, 0);

    bool ok = runBlockPredict(ctx, intra::D45_PRED, 0, above, 4, 4, nullptr, 0, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor d67 matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    const unsigned char left[4] = {9, 9, 9, 9};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D67_PRED, 0, 4, 4, 7, above, 4, 4, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::D67_PRED, 0, above, 4, 4, left, 4, 0, 7, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor d203 matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {9, 9, 9, 9};
    const unsigned char left[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D203_PRED, 0, 4, 4, 7, above, 4, 0, left, 4, 4);

    bool ok = runBlockPredict(ctx, intra::D203_PRED, 0, above, 4, 0, left, 4, 4, 7, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor d135 matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[8] = {100, 101, 102, 103, 104, 105, 106, 107};
    const unsigned char left[8] = {10, 11, 12, 13, 14, 15, 16, 17};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D135_PRED, 0, 4, 4, 90, above, 4, 4, left, 4, 4);

    bool ok = runBlockPredict(ctx, intra::D135_PRED, 0, above, 4, 4, left, 4, 4, 90, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor d113 matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D113_PRED, 0, 4, 4, 7, above, 4, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::D113_PRED, 0, above, 4, 0, left, 4, 0, 7, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor d157 matches builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D157_PRED, 0, 4, 4, 7, above, 4, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::D157_PRED, 0, above, 4, 0, left, 4, 0, 7, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor honors angle delta") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    const unsigned char left[4] = {9, 9, 9, 9};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D67_PRED, -1, 4, 4, 7, above, 4, 4, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::D67_PRED, -1, above, 4, 4, left, 4, 0, 7, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor honors angle delta in zone 2") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 20, 30, 40};
    const unsigned char left[4] = {5, 15, 25, 35};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D135_PRED, -1, 4, 4, 7, above, 4, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::D135_PRED, -1, above, 4, 0, left, 4, 0, 7, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor skips edge filtering when disabled like the builder") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[8] = {10, 20, 30, 100, 50, 60, 70, 80};
    const unsigned char left[4] = {9, 9, 9, 9};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D67_PRED, 0, 4, 4, 7, above, 4, 4, left, 4, 0,
                                intra::NeighborContext(), -1, true);

    bool ok = runBlockPredict(ctx, intra::D67_PRED, 0, above, 4, 4, left, 4, 0, 7, ref, 0, 0, -1, 1);
    CHECK(ok);
}

TEST_CASE("builder dc falls back to dc top when left is missing") {
    const unsigned char above[4] = {10, 20, 30, 40};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::DC_PRED, 0, 4, 4, 0, above, 4, 0, nullptr, 0, 0);
    CHECK(dst[0] == 25);
}

TEST_CASE("builder dc falls back to dc left when top is missing") {
    const unsigned char left[4] = {20, 40, 60, 80};
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::DC_PRED, 0, 4, 4, 0, nullptr, 0, 0, left, 4, 0);
    CHECK(dst[0] == 50);
}

TEST_CASE("builder dc fills 128 when both edges are missing") {
    unsigned char dst[16] = {0};
    intra::buildIntraPredictors(dst, 4, intra::DC_PRED, 0, 4, 4, 0, nullptr, 0, 0, nullptr, 0, 0);
    CHECK(dst[0] == 128);
}

TEST_CASE("gpu block predictor dc falls back to dc top") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char above[4] = {10, 20, 30, 40};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::DC_PRED, 0, 4, 4, 0, above, 4, 0, nullptr, 0, 0);

    bool ok = runBlockPredict(ctx, intra::DC_PRED, 0, above, 4, 0, nullptr, 0, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor dc falls back to dc left with top missing") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char left[4] = {20, 40, 60, 80};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::DC_PRED, 0, 4, 4, 0, nullptr, 0, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::DC_PRED, 0, nullptr, 0, 0, left, 4, 0, 0, ref);
    CHECK(ok);
}

TEST_CASE("gpu block predictor dc fills 128 with no edges") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::DC_PRED, 0, 4, 4, 0, nullptr, 0, 0, nullptr, 0, 0);

    bool ok = runBlockPredict(ctx, intra::DC_PRED, 0, nullptr, 0, 0, nullptr, 0, 0, 0, ref);
    CHECK(ok);
}




TEST_CASE("gpu block predictor dr corner fill derives above-left from left edge when top missing") {
    // B8 finding: enc_intra_prediction.c fill at lines 572-582 - with nTopPx==0
    // and nLeftPx>0, aboveRow[-1] = leftRef[0], NOT the raw aboveLeft arg.
    // D113 z2 reads leftCol[-1] for column 0, so a raw 0 corner corrupts it.
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;

    const unsigned char left[4] = {14, 3, 8, 13};
    unsigned char ref[16] = {0};
    intra::buildIntraPredictors(ref, 4, intra::D113_PRED, 0, 4, 4, 0, nullptr, 0, 0, left, 4, 0);

    bool ok = runBlockPredict(ctx, intra::D113_PRED, 0, nullptr, 0, 0, left, 4, 0, 0, ref);
    CHECK(ok);
}

// ---- CH1: chroma (UV) prediction - fold + size-generic builder -------------
// SVT chroma flow: uv_mode folds to the LUMA primitive set via g_uv2y
// (get_uv_mode, common_utils.h:130-133; UV_CFL_PRED -> DC_PRED,
// common_utils.c:28) and chroma NEVER uses filter-intra
// (enc_intra_prediction.c:641 passes FILTER_INTRA_MODES for plane != 0).
// The predictors themselves are plane-agnostic.

TEST_CASE("chroma uv2y fold table matches svt golden full vector") {
    // golden: golden_gen uv2y (g_uv2y, common_utils.c:14-31 verbatim): the 13
    // UV modes fold identity to luma 0..12, UV_CFL_PRED -> DC_PRED, and the
    // sentinels UV_INTRA_MODES/UV_MODE_INVALID -> INTRA_INVALID (25).
    const std::int32_t golden[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0, 25, 25};
    bool ok = true;
    for (int i = 0; i < 16; ++i) {
        if (intra::uv2y(static_cast<intra::UvPredictionMode>(i)) != golden[i]) ok = false;
    }
    CHECK(ok);
}

TEST_CASE("chroma builder 4x4 matches the bc4 generator goldens") {
    // goldens: golden_gen bc4_* lines. Fixture matches the generator:
    // aboveUV[8] = (5+3i)%237, leftUV[8] = (11+7i)%237, corner 13. Every
    // call goes through the fold + FILTER_INTRA_MODES like SVT's plane loop
    // (enc_intra_prediction.c:587-588, :641).
    const std::uint8_t aboveUV[8] = {5, 8, 11, 14, 17, 20, 23, 26};
    const std::uint8_t leftUV[8] = {11, 18, 25, 32, 39, 46, 53, 60};
    {
        const std::uint8_t golden[16] = {5, 8, 11, 14, 5, 8, 11, 14, 5, 8, 11, 14, 5, 8, 11, 14};
        std::uint8_t dst[16] = {0};
        intra::buildIntraPredictorsUv(dst, 4, intra::UV_V_PRED, 0, 4, 4, 0, aboveUV, 4, 0, nullptr, 0, 0);
        bool ok = true;
        for (int i = 0; i < 16; ++i) if (dst[i] != golden[i]) ok = false;
        CHECK(ok);
    }
    {
        const std::uint8_t golden[16] = {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16};
        std::uint8_t dst[16] = {0};
        intra::buildIntraPredictorsUv(dst, 4, intra::UV_DC_PRED, 0, 4, 4, 13, aboveUV, 4, 0, leftUV, 4, 0);
        bool ok = true;
        for (int i = 0; i < 16; ++i) if (dst[i] != golden[i]) ok = false;
        CHECK(ok);
    }
    {
        const std::uint8_t golden[16] = {8, 11, 14, 17, 11, 14, 17, 20, 14, 17, 20, 23, 17, 20, 23, 26};
        std::uint8_t dst[16] = {0};
        intra::buildIntraPredictorsUv(dst, 4, intra::UV_D45_PRED, 0, 4, 4, 13, aboveUV, 4, 4, leftUV, 4, 0);
        bool ok = true;
        for (int i = 0; i < 16; ++i) if (dst[i] != golden[i]) ok = false;
        CHECK(ok);
    }
    {
        const std::uint8_t golden[16] = {8, 11, 14, 17, 12, 15, 18, 21, 15, 18, 21, 24, 18, 21, 24, 26};
        std::uint8_t dst[16] = {0};
        intra::buildIntraPredictorsUv(dst, 4, intra::UV_D45_PRED, -1, 4, 4, 13, aboveUV, 4, 4, leftUV, 4, 0);
        bool ok = true;
        for (int i = 0; i < 16; ++i) if (dst[i] != golden[i]) ok = false;
        CHECK(ok);
    }
    {
        const std::uint8_t golden[16] = {10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10};
        std::uint8_t dst[16] = {0};
        intra::buildIntraPredictorsUv(dst, 4, intra::UV_CFL_PRED, 0, 4, 4, 0, aboveUV, 4, 0, nullptr, 0, 0);
        bool ok = true;
        for (int i = 0; i < 16; ++i) if (dst[i] != golden[i]) ok = false;
        CHECK(ok);
    }
    {
        const std::uint8_t golden[16] = {8, 10, 12, 14, 17, 17, 18, 18, 24, 22, 21, 21, 29, 25, 23, 23};
        std::uint8_t dst[16] = {0};
        intra::buildIntraPredictorsUv(dst, 4, intra::UV_SMOOTH_PRED, 0, 4, 4, 13, aboveUV, 4, 0, leftUV, 4, 0);
        bool ok = true;
        for (int i = 0; i < 16; ++i) if (dst[i] != golden[i]) ok = false;
        CHECK(ok);
    }
    {
        const std::uint8_t golden[16] = {5, 8, 11, 11, 13, 13, 18, 18, 13, 25, 25, 25, 32, 32, 32, 32};
        std::uint8_t dst[16] = {0};
        intra::buildIntraPredictorsUv(dst, 4, intra::UV_PAETH_PRED, 0, 4, 4, 13, aboveUV, 4, 0, leftUV, 4, 0);
        bool ok = true;
        for (int i = 0; i < 16; ++i) if (dst[i] != golden[i]) ok = false;
        CHECK(ok);
    }
}
// ---- CH2: GPU chroma prediction --------------------------------------------
// ENUMERATION OF WHAT CHANGES (stated per the outline): NOTHING in the
// kernels. The predict_block_* kernels take a luma mode + angleDelta +
// filterIntraMode; SVT's chroma path is the same primitives fed the FOLDED
// mode at the call site (enc_intra_prediction.c:587-588 folds uv_mode before
// svt_av1_predict_intra_block; :641 passes FILTER_INTRA_MODES for plane != 0).
// The GPU chroma test therefore folds uv2y HOST-side (exactly the SVT call
// site) and drives the UNCHANGED 4x4/8x8 kernels. Coverage: all 14 UV modes
// at delta 0 (incl. UV_CFL_PRED -> the DC fold) + the 8 dr modes at deltas
// -1/+1 = 30 combos per size, 60 total. Verification-by-enumeration (FX1
// precedent, R-series historical-RED citation); the kernel math itself is
// already HK2/FX1-enumerated at the luma level.

TEST_CASE("chroma gpu 4x4 == host for all 14 uv modes (delta 0) + dr at -1/+1") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;
    const std::uint8_t aboveUV[8] = {5, 8, 11, 14, 17, 20, 23, 26};
    const std::uint8_t leftUV[8] = {11, 18, 25, 32, 39, 46, 53, 60};
    bool allOk = true;
    for (int m = 0; m < intra::UV_CFL_PRED + 1; ++m) {
        const auto uvMode = static_cast<intra::UvPredictionMode>(m);
        const int deltas[3] = {-1, 0, 1};
        for (int di = 0; di < 3; ++di) {
            const int delta = deltas[di];
            const bool isDr = m >= intra::UV_V_PRED && m <= intra::UV_D67_PRED;
            if (delta != 0 && !isDr) continue;  // angle delta only signalable on dr modes
            const int folded = intra::uv2y(uvMode);
            std::uint8_t ref[16] = {0};
            intra::buildIntraPredictorsUv(ref, 4, uvMode, delta, 4, 4, 13, aboveUV, 4, 4, leftUV, 4, 0);
            const bool ok = runBlockPredict(ctx, folded, delta, aboveUV, 4, 4, leftUV, 4, 0, 13, ref);
            if (!ok) allOk = false;
        }
    }
    CHECK(allOk);
}

TEST_CASE("chroma gpu 8x8 == host for all 14 uv modes (delta 0) + dr at -1/+1") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    gpurt::GpuContext ctx;
    const std::uint8_t aboveUV[16] = {5, 8, 11, 14, 17, 20, 23, 26, 29, 32, 35, 38, 41, 44, 47, 50};
    const std::uint8_t leftUV[16] = {11, 18, 25, 32, 39, 46, 53, 60, 67, 74, 81, 88, 95, 102, 109, 116};
    bool allOk = true;
    for (int m = 0; m < intra::UV_CFL_PRED + 1; ++m) {
        const auto uvMode = static_cast<intra::UvPredictionMode>(m);
        const int deltas[3] = {-1, 0, 1};
        for (int di = 0; di < 3; ++di) {
            const int delta = deltas[di];
            const bool isDr = m >= intra::UV_V_PRED && m <= intra::UV_D67_PRED;
            if (delta != 0 && !isDr) continue;
            const int folded = intra::uv2y(uvMode);
            std::uint8_t ref[64] = {0};
            intra::buildIntraPredictorsUv(ref, 8, uvMode, delta, 8, 8, 13, aboveUV, 8, 8, leftUV, 8, 0);
            const bool ok = runBlockPredict8x8(ctx, folded, delta, aboveUV, 8, 8, leftUV, 8, 0, 13, ref);
            if (!ok) allOk = false;
        }
    }
    CHECK(allOk);
}
// CS1: svt_cfl_predict_lbd_c (C_DEFAULT/cfl_c.c:26-40). dst = clip(
// ROUND_POWER_OF_TWO_SIGNED(alpha_q3 * pred_buf_q3, 6) + pred). Fixture:
// alpha_q3 = 4, pred_buf_q3 = {64, -64}, pred = {100, 100} ->
// scaled {4, -4} -> dst {104, 96}.
TEST_CASE("cflPredictLbd scales ac by alpha and adds dc pred") {
    std::int16_t buf[2] = {64, -64};
    std::uint8_t pred[2] = {100, 100};
    std::uint8_t dst[2] = {0, 0};
    intra::cflPredictLbd(buf, pred, 2, dst, 2, 4, 8, 2, 1);
    CHECK(dst[0] == 104);
    CHECK(dst[1] == 96);
}

// HB1: svt_cfl_predict_hbd_c (C_DEFAULT/cfl_c.c:46-59), the hbd twin of
// the landed cflPredictLbd: uint16 pred + dst, the same signed q0 scaling
// (get_scaled_luma_q0, :17-20) and clip_pixel_highbd(.., bd). One alpha
// per call (the reference signature). Two-row fixture, pred/dst stride 6,
// the q3 buffer advancing by CFL_BUF_LINE (32), not predStride,
// alpha_q3 = -4 throughout:
//   row 0 buf {64, -64, 32, -32} -> scaled {-4, 4, -2, 2}
//        pred {100, 90, 200, 50} -> dst {96, 94, 198, 52}
//   row 1 buf {64, -64, 16, -16} -> scaled {-4, 4, -1, 1}
//        pred {90, 100, 60, 70}  -> dst {86, 104, 59, 71}
TEST_CASE("cflPredictHbd at bd 8 equals cflPredictLbd on the same inputs") {
    std::int16_t buf[64] = {0};
    buf[0] = 64;  buf[1] = -64; buf[2] = 32;  buf[3] = -32;
    buf[32] = 64; buf[33] = -64; buf[34] = 16; buf[35] = -16;
    std::uint16_t pred[12] = {100, 90, 200, 50, 777, 888,
                              90, 100, 60, 70, 777, 888};
    std::uint16_t dstHbd[12] = {0, 0, 0, 0, 777, 888, 0, 0, 0, 0, 777, 888};
    intra::cflPredictHbd(buf, pred, 6, dstHbd, 6, -4, 8, 4, 2);
    CHECK(dstHbd[0] == 96);
    CHECK(dstHbd[1] == 94);
    CHECK(dstHbd[2] == 198);
    CHECK(dstHbd[3] == 52);
    CHECK(dstHbd[6] == 86);
    CHECK(dstHbd[7] == 104);
    CHECK(dstHbd[8] == 59);
    CHECK(dstHbd[9] == 71);
    CHECK(dstHbd[4] == 777);   // the dst stride gaps are untouched
    CHECK(dstHbd[5] == 888);
    CHECK(dstHbd[10] == 777);
    CHECK(dstHbd[11] == 888);

    // the derivation-relationship fixture (the CDEF1 pattern): same pred
    // values below 256, same alpha, bd 8 - the hbd result must equal the
    // landed lbd result element for element.
    std::uint8_t pred8[12] = {100, 90, 200, 50, 77, 88, 90, 100, 60, 70, 77, 88};
    std::uint8_t dstLbd[12] = {0};
    intra::cflPredictLbd(buf, pred8, 6, dstLbd, 6, -4, 8, 4, 2);
    // the written pixels only (the gaps differ by construction: the hbd
    // fixture pre-seeds them, the lbd one zero-fills)
    for (int i = 0; i < 4; ++i) {
        CHECK(dstHbd[i] == dstLbd[i]);
        CHECK(dstHbd[6 + i] == dstLbd[6 + i]);
    }
}

// HB1: the 10-bit absolute fixture. alpha_q3 = 4: buf 64 -> scaled 4.
// pred 1000 -> 1004 (<= 1023, kept); pred 1023 with alpha_q3 = 8 ->
// scaled 8 -> 1031 > 1023 -> clipped to 1023.
TEST_CASE("cflPredictHbd scales into the 10-bit range and clips at bd") {
    std::int16_t buf[64] = {0};
    buf[0] = 64;
    buf[32] = 64;
    std::uint16_t pred[2] = {1000, 1023};
    std::uint16_t dst[2] = {0, 0};
    intra::cflPredictHbd(buf, pred, 1, dst, 1, 4, 10, 1, 2);
    CHECK(dst[0] == 1004);
    std::uint16_t pred2[2] = {1023, 0};
    std::uint16_t dst2[2] = {0, 0};
    intra::cflPredictHbd(buf, pred2, 1, dst2, 1, 8, 10, 1, 2);
    CHECK(dst2[0] == 1023);
    CHECK(dst2[1] == 8);
}

// HB1: svt_av1_upsample_intra_edge_high_c
// (C_DEFAULT/intra_prediction_c.c:15-37), the hbd twin of the landed
// upsampleIntraEdge: uint16 edge, the (s+8)>>4 kernel, and
// clip_pixel_highbd(s, bd) (MAX_UPSAMPLE_SZ = 16, definitions.h:1208).
// Hand oracle, sz 4, p[-1] = 2, edge {10, 20, 30, 40}, bd 8:
//   in = {2, 2, 10, 20, 30, 40, 40}
//   p[-2] = 2;  s0 = -2+18+90-20 = 86 -> (86+8)>>4 = 5   -> p[-1] = 5
//   s1 = -2+90+180-30 = 238 -> 246>>4 = 15 -> p[1] = 15; p[0] = 10
//   s2 = -10+180+270-40 = 400 -> 408>>4 = 25 -> p[3] = 25; p[2] = 20
//   s3 = -20+270+360-40 = 570 -> 578>>4 = 36 -> p[5] = 36; p[4] = 30
//   p[6] = 40.
TEST_CASE("upsampleIntraEdgeHigh at bd 8 equals the 8-bit upsample widened") {
    std::uint16_t buf[9] = {0, 2, 10, 20, 30, 40, 111, 111, 111};
    std::uint16_t* p = buf + 2;
    intra::upsampleIntraEdgeHigh(p, 4, 8);
    CHECK(p[-2] == 2);
    CHECK(p[-1] == 5);
    CHECK(p[0] == 10);
    CHECK(p[1] == 15);
    CHECK(p[2] == 20);
    CHECK(p[3] == 25);
    CHECK(p[4] == 30);
    CHECK(p[5] == 36);
    CHECK(p[6] == 40);

    // the derivation-relationship fixture (the CDEF1 pattern): the same
    // edge below 256 at bd 8 must equal the landed 8-bit upsample.
    std::uint8_t buf8[9] = {0, 2, 10, 20, 30, 40, 111, 111, 111};
    std::uint8_t* p8 = buf8 + 2;
    intra::upsampleIntraEdge(p8, 4);
    for (int i = -2; i <= 6; ++i) {
        CHECK(p[i] == p8[i]);
    }
}

// HB1: the 10-bit fixture - a constant 300 edge stays 300 (the 8-bit twin
// clamps the same edge to 255). sz 4, all 300.
TEST_CASE("upsampleIntraEdgeHigh preserves 10-bit values the 8-bit twin clamps") {
    std::uint16_t buf[9] = {0, 300, 300, 300, 300, 300, 111, 111, 111};
    std::uint16_t* p = buf + 2;
    intra::upsampleIntraEdgeHigh(p, 4, 10);
    CHECK(p[-2] == 300);
    CHECK(p[-1] == 300);
    CHECK(p[0] == 300);
    CHECK(p[1] == 300);
    CHECK(p[2] == 300);
    CHECK(p[3] == 300);
    CHECK(p[4] == 300);
    CHECK(p[5] == 300);
    CHECK(p[6] == 300);
}

// HB1: svt_av1_highbd_dr_prediction_z3_c
// (C_DEFAULT/intra_prediction_c.c:64-92), the hbd twin of the landed
// drZ3: uint16 dst/above/left, clip_pixel_highbd(val, bd). The kernel
// contract is dx == 1, dy > 0; zone 3 dy values are the nonzero entries
// of drIntraDerivative (intra.cpp:337-366, getDy: dy = der[270-angle]),
// enumerated here COMPLETELY - 27 values - with upsampleLeft 0 and 1.
// At bd 8 the hbd result must equal the landed 8-bit drZ3 on every pair
// (the derivation-relationship fixture, the CDEF1 pattern).
TEST_CASE("hbdDrZ3 at bd 8 equals drZ3 over the full enumerated dy surface") {
    const int dys[27] = {1023, 547, 372, 273, 215, 178, 151, 132, 116, 102,
                         90,  80,  71,  64,  57,  51,  45,  40,  35,  31,
                         27,  23,  19,  15,  11,  7,   3};
    std::uint8_t left8[15];
    std::uint16_t left16[15];
    for (int i = 0; i < 15; ++i) {
        left8[i] = static_cast<std::uint8_t>((i * 37 + 11) & 0xFF);
        left16[i] = left8[i];
    }
    bool allOk = true;
    for (int up = 0; up <= 1; ++up) {
        for (int k = 0; k < 27; ++k) {
            std::uint8_t dst8[16] = {0};
            std::uint16_t dst16[16] = {0};
            intra::drZ3(dst8, 4, 4, 4, nullptr, left8, up, 1, dys[k]);
            intra::hbdDrZ3(dst16, 4, 4, 4, nullptr, left16, up, 1, dys[k], 8);
            for (int i = 0; i < 16; ++i) {
                allOk = allOk && (dst16[i] == dst8[i]);
            }
        }
    }
    CHECK(allOk);
}

// HB1: the 10-bit absolute fixture. dy = 64: shift = 0, so the
// interpolation returns left[base] exactly: dst[r][c] = left[c + 1 + r]
// while base < max_base_y (4x4: max_base_y = 7), else left[7]:
//   row 0 {300, 500, 900, 1023}  row 1 {500, 900, 1023, 200}
//   row 2 {900, 1023, 200, 300}  row 3 {1023, 200, 300, 400}
// 10-bit left values pass through unclamped; the 8-bit twin clamps them.
TEST_CASE("hbdDrZ3 preserves 10-bit left values the 8-bit twin clamps") {
    const std::uint16_t left[9] = {10, 300, 500, 900, 1023, 200, 300, 400, 0};
    std::uint16_t dst[16] = {0};
    intra::hbdDrZ3(dst, 4, 4, 4, nullptr, left, 0, 1, 64, 10);
    CHECK(dst[0] == 300);
    CHECK(dst[1] == 500);
    CHECK(dst[3] == 1023);
    CHECK(dst[4] == 500);
    CHECK(dst[6] == 1023);
    CHECK(dst[9] == 1023);
    CHECK(dst[10] == 200);
    CHECK(dst[13] == 200);
    CHECK(dst[15] == 400);
}

// A2a: svt_av1_highbd_dr_prediction_z1_c (intra_prediction.c:2367-2401), the
// hbd twin of the landed drZ1: uint16 dst/above, clip_pixel_highbd(val, bd).
// Contract dy == 1, dx > 0 (zone 1). The zone-1 dx surface is the nonzero
// entries of drIntraDerivative - getDx (intra.cpp:401) indexes the same table
// HB1 enumerated for z3's dy - with upsampleAbove 0 and 1. At bd 8 the hbd
// result must equal the landed 8-bit drZ1 on every pair (the derivation-
// relationship fixture, the HB1 z3 pattern).
TEST_CASE("hbdDrZ1 at bd 8 equals drZ1 over the full enumerated dx surface") {
    const int dxs[27] = {1023, 547, 372, 273, 215, 178, 151, 132, 116, 102,
                         90,  80,  71,  64,  57,  51,  45,  40,  35,  31,
                         27,  23,  19,  15,  11,  7,   3};
    std::uint8_t above8[15];
    std::uint16_t above16[15];
    for (int i = 0; i < 15; ++i) {
        above8[i] = static_cast<std::uint8_t>((i * 37 + 11) & 0xFF);
        above16[i] = above8[i];
    }
    bool allOk = true;
    for (int up = 0; up <= 1; ++up) {
        for (int k = 0; k < 27; ++k) {
            std::uint8_t dst8[16] = {0};
            std::uint16_t dst16[16] = {0};
            intra::drZ1(dst8, 4, 4, 4, above8, nullptr, up, dxs[k], 1);
            intra::hbdDrZ1(dst16, 4, 4, 4, above16, nullptr, up, dxs[k], 1, 8);
            for (int i = 0; i < 16; ++i) {
                allOk = allOk && (dst16[i] == dst8[i]);
            }
        }
    }
    CHECK(allOk);
}

// A2a: the 10-bit absolute fixture. dx = 1, upsampleAbove = 0: row 0 has
// x = 1, base = 0, shift = 0, so it is the pure copy above[0..3]; the 10-bit
// values pass through unclamped where the 8-bit twin would clamp them to 255.
TEST_CASE("hbdDrZ1 preserves 10-bit above values the 8-bit twin clamps") {
    const std::uint16_t above[9] = {300, 500, 900, 1023, 200, 300, 400, 0, 0};
    std::uint16_t dst[16] = {0};
    intra::hbdDrZ1(dst, 4, 4, 4, above, nullptr, 0, 1, 1, 10);
    CHECK(dst[0] == 300);
    CHECK(dst[1] == 500);
    CHECK(dst[2] == 900);
    CHECK(dst[3] == 1023);
}

// A2b: svt_av1_highbd_dr_prediction_z2_c (intra_prediction.c:2404-2435), the
// hbd twin of the landed drZ2: uint16 dst/above/left, clip_pixel_highbd(val,
// bd). z2 is the only zone that reads BOTH above and left (the per-pixel
// base1/base2 branch) and takes dx, dy and both upsample flags. Contract
// dx > 0, dy > 0 (zone 2). The z2 admissible angles are the 27 where BOTH
// getDx (intra.cpp:446, der[180-angle]) and getDy (intra.cpp:456,
// der[angle-90]) are nonzero; the drIntraDerivative table (intra.cpp:413) is
// symmetric around index 45 (k and 90-k both nonzero), so the pairs are
// (der[90-k], der[k]) over the 27 nonzero entries, with upsampleAbove and
// upsampleLeft each 0 and 1. At bd 8 the hbd result must equal the landed
// 8-bit drZ2 on every pair (the derivation-relationship fixture, HB1/A2a).
TEST_CASE("hbdDrZ2 at bd 8 equals drZ2 over the full enumerated z2 surface") {
    const int dxs[27] = {3, 7, 11, 15, 19, 23, 27, 31, 35, 40, 45, 51, 57, 64,
                         71, 80, 90, 102, 116, 132, 151, 178, 215, 273, 372, 547, 1023};
    const int dys[27] = {1023, 547, 372, 273, 215, 178, 151, 132, 116, 102, 90,
                         80, 71, 64, 57, 51, 45, 40, 35, 31, 27, 23, 19, 15, 11, 7, 3};
    std::uint8_t a8[32], l8[32];
    std::uint16_t a16[32], l16[32];
    for (int i = 0; i < 32; ++i) {
        a8[i] = static_cast<std::uint8_t>((i * 37 + 11) & 0xFF);
        l8[i] = static_cast<std::uint8_t>((i * 53 + 7) & 0xFF);
        a16[i] = a8[i];
        l16[i] = l8[i];
    }
    // min_base reaches -2 at upsample 1, so two padding elements are the
    // floor; offset 8 leaves margin for the largest positive base the surface
    // admits (base 5 at dx 3 / upsample 1)
    const std::uint8_t* above8 = a8 + 8;
    const std::uint8_t* left8 = l8 + 8;
    const std::uint16_t* above16 = a16 + 8;
    const std::uint16_t* left16 = l16 + 8;
    bool allOk = true;
    for (int ua = 0; ua <= 1; ++ua) {
        for (int ul = 0; ul <= 1; ++ul) {
            for (int k = 0; k < 27; ++k) {
                std::uint8_t dst8[16] = {0};
                std::uint16_t dst16[16] = {0};
                intra::drZ2(dst8, 4, 4, 4, above8, left8, ua, ul, dxs[k], dys[k]);
                intra::hbdDrZ2(dst16, 4, 4, 4, above16, left16, ua, ul, dxs[k], dys[k], 8);
                for (int i = 0; i < 16; ++i) {
                    allOk = allOk && (dst16[i] == dst8[i]);
                }
            }
        }
    }
    CHECK(allOk);
}

// A2b: the 10-bit absolute fixture. dx = dy = 64, both upsample 0: x and y are
// multiples of 64 on both branches, so shift is 0 and the interpolation returns
// the boundary sample exactly. dst[0][3] is the above branch (base 2 ->
// above[2]) and dst[3][0] is the left branch (base2 2 -> left[2]); the 10-bit
// values pass through unclamped where the 8-bit twin would clamp them to 255.
TEST_CASE("hbdDrZ2 preserves 10-bit above/left values the 8-bit twin clamps") {
    std::uint16_t a16[32] = {0};
    std::uint16_t l16[32] = {0};
    a16[10] = 900;   // above[2] at offset 8
    l16[10] = 1023;  // left[2] at offset 8
    std::uint16_t dst[16] = {0};
    intra::hbdDrZ2(dst, 4, 4, 4, a16 + 8, l16 + 8, 0, 0, 64, 64, 10);
    CHECK(dst[0 * 4 + 3] == 900);
    CHECK(dst[3 * 4 + 0] == 1023);
}

// A2c: the derivation-relationship fixture. hbdFilterIntraEdge is the hbd twin
// of the landed filterIntraEdge (svt_av1_filter_intra_edge_high_c,
// intra_prediction.c:2459-2480, against svt_av1_filter_intra_edge_c :156-178).
// Each kernel row sums to 16 and (s + 8) >> 4 maps the [0, V] input range back
// into [0, V], so with no clip on either side the hbd twin must equal the 8-bit
// twin at bd 8 over the FULLY ENUMERATED strength surface (0 = the early-out,
// 1-3 select kernel rows 0-2) across every edge length.
TEST_CASE("hbdFilterIntraEdge at bd 8 equals filterIntraEdge over the enumerated strength surface") {
    bool allOk = true;
    for (int strength = 0; strength <= 3; ++strength) {
        for (int sz = 1; sz <= 16; ++sz) {
            std::uint8_t p8[16] = {0};
            std::uint16_t p16[16] = {0};
            for (int i = 0; i < sz; ++i) {
                p8[i] = static_cast<std::uint8_t>((i * 37 + strength * 11) & 0xFF);
                p16[i] = p8[i];
            }
            intra::filterIntraEdge(p8, sz, strength);
            intra::hbdFilterIntraEdge(p16, sz, strength);
            for (int i = 0; i < sz; ++i) {
                allOk = allOk && (p16[i] == p8[i]);
            }
        }
    }
    CHECK(allOk);
}

// A2c: the 10-bit absolute fixture. Each kernel row sums to 16 and (s + 8) >> 4
// maps [0, 1023] back into [0, 1023], so a 10-bit edge passes through the
// filter unclamped where the 8-bit twin would wrap it mod 256. Hand-computed
// with strength 1 (kernel {0, 4, 8, 4, 0}), sz 4, input {100, 900, 200, 300}:
//   i=1: 4*100 + 8*900 + 4*200 = 8400 -> (8400 + 8) >> 4 = 525
//   i=2: 4*900 + 8*200 + 4*300 = 6400 -> (6400 + 8) >> 4 = 400
//   i=3: 4*200 + 8*300 + 4*300 = 4400 -> (4400 + 8) >> 4 = 275
// p[0] is untouched because the loop starts at i = 1.
TEST_CASE("hbdFilterIntraEdge preserves 10-bit edge values the 8-bit twin wraps") {
    std::uint16_t p[4] = {100, 900, 200, 300};
    intra::hbdFilterIntraEdge(p, 4, 1);
    CHECK(p[0] == 100);
    CHECK(p[1] == 525);
    CHECK(p[2] == 400);
    CHECK(p[3] == 275);
}

// A2e: the derivation-relationship fixture. hbdFilterIntraPredictor is the hbd
// twin of the landed filterIntraPredictor (svt_aom_highbd_filter_intra_predictor,
// intra_prediction.c:2549-2595, the hbd twin of svt_av1_filter_intra_predictor_c,
// C_DEFAULT/filterintra_c.c:70). The 7-tap arithmetic and the kFilterIntraTaps
// table are width-independent, so at bd 8 the hbd twin must equal the 8-bit twin
// over the FULLY ENUMERATED mode (0-4) x (bw, bh) surface with bw, bh in
// {4, 8, 16, 32} and identical 0/255-adversarial neighbor patterns that drive
// both clipPixelHighbd directions (negative sums clamp to 0, large sums to 255).
TEST_CASE("hbdFilterIntraPredictor at bd 8 equals filterIntraPredictor over the enumerated mode and size surface") {
    bool allOk = true;
    const int sizes[4] = {4, 8, 16, 32};
    for (int mode = 0; mode < 5; ++mode) {
        for (int si = 0; si < 4; ++si) {
            for (int sj = 0; sj < 4; ++sj) {
                const int bw = sizes[si];
                const int bh = sizes[sj];
                std::uint8_t ab8[33] = {};
                std::uint8_t left8[33] = {};
                std::uint16_t ab16[33] = {};
                std::uint16_t left16[33] = {};
                std::uint8_t dst8[1024] = {};
                std::uint16_t dst16[1024] = {};
                for (int i = 0; i <= bw; ++i) {
                    ab8[i] = static_cast<std::uint8_t>((i & 1) ? 0 : 255);
                }
                ab8[0] = 255;  // the corner pixel at above[-1]
                for (int i = 0; i < bh; ++i) {
                    left8[i] = static_cast<std::uint8_t>((i & 1) ? 255 : 0);
                }
                for (int i = 0; i <= bw; ++i) {
                    ab16[i] = ab8[i];
                }
                for (int i = 0; i < bh; ++i) {
                    left16[i] = left8[i];
                }
                intra::filterIntraPredictor(dst8, bw, ab8 + 1, left8, mode, bw, bh);
                intra::hbdFilterIntraPredictor(dst16, bw, ab16 + 1, left16, mode, bw, bh, 8);
                for (int r = 0; r < bh; ++r) {
                    for (int c = 0; c < bw; ++c) {
                        allOk = allOk && (dst16[r * bw + c] == dst8[r * bw + c]);
                    }
                }
            }
        }
    }
    CHECK(allOk);
}

// A2e: the 10-bit absolute fixture. clipPixelHighbd(v, bd) clamps to
// [0, (1 << bd) - 1], so at bd 10 a value in (255, 1023] passes through
// unclamped where the 8-bit twin's clipPixelHighbd(v, 8) would clamp it to 255.
// Hand-computed with mode 0 (FILTER_DC_PRED), 4x4, corner 100,
// above {500, 600, 700, 800}, left {900, 100, 100, 100}; p0..p6 are
// buffer[0][0..4], buffer[1][0], buffer[2][0]:
//   k=0: taps {-6,10,0,0,0,12,0} -> -600 + 5000 + 10800 = 15200
//     -> (15200 + 8) >> 4 = 950 -> clip 950
//   k=1: taps {-5,2,10,0,0,9,0} -> -500 + 1000 + 6000 + 8100 = 14600
//     -> (14600 + 8) >> 4 = 913 -> clip 913
TEST_CASE("hbdFilterIntraPredictor preserves 10-bit values the 8-bit twin clamps") {
    std::uint16_t ab[5] = {100, 500, 600, 700, 800};
    const std::uint16_t left[4] = {900, 100, 100, 100};
    std::uint16_t dst[16] = {0};
    intra::hbdFilterIntraPredictor(dst, 4, ab + 1, left, 0, 4, 4, 10);
    CHECK(dst[0] == 950);
    CHECK(dst[1] == 913);
}

// A2f: the derivation-relationship fixture. hbdDrPredictor is the hbd twin of the
// landed drPredictor (svt_aom_highbd_dr_predictor, intra_prediction.c:2437-2457,
// the hbd twin of the 8-bit drPredictor). The dispatch is width-independent, so
// at bd 8 the hbd twin must equal the 8-bit twin over the FULLY ENUMERATED angle
// surface 1-269 (the assert-admissible range) with 0/255-adversarial neighbor
// patterns that drive both clipPixelHighbd directions inside the z-twins.
TEST_CASE("hbdDrPredictor at bd 8 equals drPredictor over the enumerated angle surface") {
    bool allOk = true;
    std::uint8_t above8[40] = {};
    std::uint8_t left8[40] = {};
    std::uint16_t above16[40] = {};
    std::uint16_t left16[40] = {};
    for (int i = 0; i < 40; ++i) {
        above8[i] = static_cast<std::uint8_t>((i & 1) ? 255 : 0);
        left8[i] = static_cast<std::uint8_t>((i & 1) ? 0 : 255);
        above16[i] = above8[i];
        left16[i] = left8[i];
    }
    const std::uint8_t* a8 = above8 + 8;
    const std::uint8_t* l8 = left8 + 8;
    const std::uint16_t* a16 = above16 + 8;
    const std::uint16_t* l16 = left16 + 8;
    for (int angle = 1; angle < 270; ++angle) {
        std::uint8_t dst8[64] = {};
        std::uint16_t dst16[64] = {};
        intra::drPredictor(dst8, 8, 8, 8, a8, l8, 1, 1, angle);
        intra::hbdDrPredictor(dst16, 8, 8, 8, a16, l16, 1, 1, angle, 8);
        for (int i = 0; i < 64; ++i) {
            allOk = allOk && (dst16[i] == dst8[i]);
        }
    }
    CHECK(allOk);
}

// A2f: the 10-bit routing fixture. At bd 10 a z1 angle (30) must route to
// hbdDrZ1 with the same dx/dy/upsample/bd the dispatcher derives, so the two
// outputs are identical. Neighbor values sit in (255, 1023] so a dispatcher that
// dropped bd to 8 would clip where hbdDrZ1(bd 10) does not - this is the fixture
// that pins the bd pass-through the bd-8 derivation sweep cannot see.
TEST_CASE("hbdDrPredictor routes a z1 angle to hbdDrZ1 at bd 10") {
    std::uint16_t above[12] = {900, 950, 800, 850, 900, 950, 800, 850, 900, 950, 800, 850};
    std::uint16_t left[12] = {800, 850, 900, 950, 800, 850, 900, 950, 800, 850, 900, 950};
    const std::uint16_t* a = above + 4;
    const std::uint16_t* l = left + 4;
    std::uint16_t dstPred[16] = {};
    std::uint16_t dstZ1[16] = {};
    intra::hbdDrPredictor(dstPred, 4, 4, 4, a, l, 1, 1, 30, 10);
    intra::hbdDrZ1(dstZ1, 4, 4, 4, a, l, 1, intra::getDx(30), intra::getDy(30), 10);
    bool allOk = true;
    for (int i = 0; i < 16; ++i) {
        allOk = allOk && (dstPred[i] == dstZ1[i]);
    }
    CHECK(allOk);
}

// A2d: the derivation-relationship fixture. hbdFilterIntraEdgeCorner is the hbd
// twin of the 8-bit filterIntraEdgeCorner (filter_intra_edge_corner_high,
// intra_prediction.c:2482-2489, the hbd twin of filter_intra_edge_corner
// :2356-2363). The blend is width-independent, so at 8-bit-range inputs the hbd
// twin must equal the 8-bit twin over the FULLY ENUMERATED corner-input surface
// (left[0], above[-1], above[0] each over an 8-value spread crossing both clip
// boundaries). Both write above[-1] + left[-1].
TEST_CASE("hbdFilterIntraEdgeCorner at bd 8 equals filterIntraEdgeCorner over the enumerated corner surface") {
    bool allOk = true;
    const int vals[8] = {0, 1, 64, 127, 128, 192, 254, 255};
    for (int li = 0; li < 8; ++li) {
        for (int mi = 0; mi < 8; ++mi) {
            for (int ai = 0; ai < 8; ++ai) {
                std::uint8_t aboveBuf8[16] = {};
                std::uint8_t leftBuf8[16] = {};
                aboveBuf8[1] = static_cast<std::uint8_t>(vals[mi]);  // above[-1] corner
                aboveBuf8[2] = static_cast<std::uint8_t>(vals[ai]);  // above[0]
                leftBuf8[2] = static_cast<std::uint8_t>(vals[li]);   // left[0]
                std::uint8_t* a8 = aboveBuf8 + 2;
                std::uint8_t* l8 = leftBuf8 + 2;
                intra::filterIntraEdgeCorner(a8, l8);
                std::uint16_t aboveBuf16[16] = {};
                std::uint16_t leftBuf16[16] = {};
                aboveBuf16[1] = static_cast<std::uint16_t>(vals[mi]);
                aboveBuf16[2] = static_cast<std::uint16_t>(vals[ai]);
                leftBuf16[2] = static_cast<std::uint16_t>(vals[li]);
                std::uint16_t* a16 = aboveBuf16 + 2;
                std::uint16_t* l16 = leftBuf16 + 2;
                intra::hbdFilterIntraEdgeCorner(a16, l16);
                allOk = allOk && (a8[-1] == a16[-1]) && (l8[-1] == l16[-1]);
            }
        }
    }
    CHECK(allOk);
}

// A2d: the 10-bit fixture. left[0] 500, above[-1] 600, above[0] 700 ->
// s = 500*5 + 600*6 + 700*5 = 9600, (9600 + 8) >> 4 = 600, written to both
// above[-1] and left[-1]. 600 > 255, so an implementation that wrapped to uint8
// would store 88 instead - this pins the uint16 range the 8-bit twin cannot hold.
TEST_CASE("hbdFilterIntraEdgeCorner preserves 10-bit corner blends") {
    std::uint16_t aboveBuf[16] = {};
    std::uint16_t leftBuf[16] = {};
    aboveBuf[1] = 600;  // above[-1] corner
    aboveBuf[2] = 700;  // above[0]
    leftBuf[2] = 500;   // left[0]
    std::uint16_t* a = aboveBuf + 2;
    std::uint16_t* l = leftBuf + 2;
    intra::hbdFilterIntraEdgeCorner(a, l);
    CHECK(a[-1] == 600);
    CHECK(l[-1] == 600);
}

// A2 (W29 S1): build_intra_predictors_high (enc_intra_prediction.c:227-431), the
// hbd twin of buildIntraPredictors. S1 = the no-neighbour early return
// (ref :289-301). H_PRED (mode 2): kModeToAngle[2]=180 -> p_angle>=180 ->
// need_above=0, need_left=1 (ref :276-278). n_top_px=0 and n_left_px=0 fire the
// early return (ref :289): need_left=1 and n_top_px=0 -> val = base+1 (ref
// :292). bd=10 -> base = 128 << (10-8) = 512 (ref :261), so every one of the
// 4x4 dst samples = 513.
TEST_CASE("hbd builder fills base+1 when H_PRED has no neighbours") {
    std::uint16_t dst[16] = {0};
    const std::uint16_t above[4] = {0, 0, 0, 0};
    const std::uint16_t left[4] = {0, 0, 0, 0};
    intra::NeighborContext ctx;
    intra::buildIntraPredictorsHigh(dst, 4, intra::H_PRED, 0, 4, 4, 0, above, 0, 0, left, 0, 0, ctx, -1, false, 10);
    for (int i = 0; i < 16; ++i) {
        CHECK(dst[i] == 513);
    }
}

// A2 (W29 S2): the highbd DC predictor across the neighbour-availability matrix.
// Reference: build_intra_predictors_high DC path (enc_intra_prediction.c:426-427)
// -> svt_aom_dc_pred_high[has_left][has_top] (intra_prediction.c:1829-1832):
//   [0][0] dc_128 = 128<<(bd-8) (base, :1342); [1][0] left = avg(left),
//   (sum+(bh>>1))/bh (:1356); [0][1] top = avg(above), (sum+(bw>>1))/bw (:1373);
//   [1][1] both = avg(above+left), (sum+((bw+bh)>>1))/(bw+bh) (:1393). The
//   neighbour fill (ref :303-377) copies aboveRef/leftRef into the above_row /
//   left_col buffers the DC reads. bd=10 -> base = 128<<2 = 512.
TEST_CASE("hbd dc predictor matches the four neighbour-availability cases") {
    intra::NeighborContext ctx;  // DC: non-directional, need_above_left = 0
    const int stride = 4;
    // (a) no neighbours -> base 512
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t above[4] = {0, 0, 0, 0};
        const std::uint16_t left[4] = {0, 0, 0, 0};
        intra::buildIntraPredictorsHigh(dst, stride, intra::DC_PRED, 0, 4, 4, 0, above, 0, 0, left, 0, 0, ctx, -1,
                                        false, 10);
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == 512);
        }
    }
    // (b) top only -> avg(above) = (1000 + 2)/4 = 250
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        const std::uint16_t left[4] = {7, 7, 7, 7};
        intra::buildIntraPredictorsHigh(dst, stride, intra::DC_PRED, 0, 4, 4, 0, above, 4, 0, left, 0, 0, ctx, -1,
                                        false, 10);
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == 250);
        }
    }
    // (c) left only -> avg(left) = (100 + 2)/4 = 25
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t above[4] = {9, 9, 9, 9};
        const std::uint16_t left[4] = {10, 20, 30, 40};
        intra::buildIntraPredictorsHigh(dst, stride, intra::DC_PRED, 0, 4, 4, 0, above, 0, 0, left, 4, 0, ctx, -1,
                                        false, 10);
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == 25);
        }
    }
    // (d) both -> avg(above+left) = (1100 + 4)/8 = 138
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        const std::uint16_t left[4] = {10, 20, 30, 40};
        intra::buildIntraPredictorsHigh(dst, stride, intra::DC_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0, ctx, -1,
                                        false, 10);
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == 138);
        }
    }
}
// A2 (W29 S3): the highbd PAETH predictor in build_intra_predictors_high via
// highbd_paeth_predictor (intra_prediction.c:1248-1258): base = above+left-
// topLeft; the sample with the smallest |s-base| wins, tie-breaking left,
// then top, then topLeft (the reference order, paeth_predictor_single
// intra_prediction.c:1226-1234). Case (a): topLeft=0 makes base = above+left
// so the rule degenerates to max(above,left) per pixel (verified below).
// Case (b): base == topLeft -> topLeft wins (pTopLeft = 0).
TEST_CASE("hbd paeth predictor matches the gradient selection") {
    intra::NeighborContext ctx;  // PAETH: need_above_left = 1
    const int stride = 4;
    // (a) topLeft = 0, above = {100,60,150,80}, left = {120,90,60,130};
    //     per-pixel rule = max(above[c], left[r])
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t topLeft = 0;
        const std::uint16_t above[4] = {100, 60, 150, 80};
        const std::uint16_t left[4] = {120, 90, 60, 130};
        const std::uint16_t exp[16] = {120, 120, 150, 120, 100, 90, 150, 90,
                                       100, 60, 150, 80,  130, 130, 150, 130};
        intra::buildIntraPredictorsHigh(dst, stride, intra::PAETH_PRED, 0, 4, 4, topLeft, above, 4, 0, left, 4, 0,
                                        ctx, -1, false, 10);
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == exp[i]);
        }
    }
    // (b) topLeft = 150, above = 100x4, left = 200x4 -> base = 150 == topLeft,
    //     pTopLeft = 0 beats pLeft = pTop = 50, so every sample is 150
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t topLeft = 150;
        const std::uint16_t above[4] = {100, 100, 100, 100};
        const std::uint16_t left[4] = {200, 200, 200, 200};
        intra::buildIntraPredictorsHigh(dst, stride, intra::PAETH_PRED, 0, 4, 4, topLeft, above, 4, 0, left, 4, 0,
                                        ctx, -1, false, 10);
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == 150);
        }
    }
}
// A2 (W29 S4): the filter-intra early-out in build_intra_predictors_high
// (enc_intra_prediction.c:378-381: use_filter_intra -> return after
// svt_aom_highbd_filter_intra_predictor) dispatches to the landed
// hbdFilterIntraPredictor (intra.cpp:1178, the port of
// svt_aom_highbd_filter_intra_predictor). The builder's useFilterIntra forces
// need_left/need_above/need_above_left, so the corner fill has set
// aboveRow[-1]/leftCol[-1] before the early-out can fire; the helper reads
// above[c-1] for c = 0..bw-1 (so above[-1] is the corner) and left[r], which
// is exactly those buffers.
// Oracle: the direct helper on the same (above, left, corner) inputs; no
// filter taps are transcribed here. mode is PAETH_PRED on purpose: without
// the early-out the builder falls through to PAETH, which on this fixture
// (base = 100 + 900 - 150 = 850, left distance 50 wins) writes all-900,
// while the 7-tap V filter blends the 100s/150/900s instead.
TEST_CASE("hbd builder filter-intra early-out matches hbdFilterIntraPredictor") {
    intra::NeighborContext ctx;  // useFilterIntra forces all three needs
    const int stride = 4;
    const std::uint16_t topLeft = 150;
    const std::uint16_t above[4] = {100, 100, 100, 100};
    const std::uint16_t left[4] = {900, 900, 900, 900};
    std::uint16_t dst[16] = {0};
    intra::buildIntraPredictorsHigh(dst, stride, intra::PAETH_PRED, 0, 4, 4, topLeft, above, 4, 0, left, 4, 0, ctx,
                                    1, false, 10);
    // Oracle: the helper wants above[-1]/left[-1] = corner, so pass it
    // corner-prefixed arrays one past their start.
    const std::uint16_t aboveCorner[5] = {topLeft, above[0], above[1], above[2], above[3]};
    const std::uint16_t leftCorner[5] = {topLeft, left[0], left[1], left[2], left[3]};
    std::uint16_t ref[16] = {0};
    intra::hbdFilterIntraPredictor(ref, stride, aboveCorner + 1, leftCorner + 1, 1, 4, 4, 10);
    for (int i = 0; i < 16; ++i) {
        CHECK(dst[i] == ref[i]);
    }
}

// A2 (S5a): the highbd SMOOTH_PRED fill. Reference: build_intra_predictors_high
// non-directional path (enc_intra_prediction.c:428-430) ->
// svt_aom_pred_high[SMOOTH_PRED][tx_size] -> highbd_smooth_predictor
// (intra_prediction.c:1260-1286): four-tap blend of {above[c], left[bh-1],
// left[r], above[bw-1]} with weights {sm_w_h[r], 256 - sm_w_h[r], sm_w_w[c],
// 256 - sm_w_w[c]}, where sm_w_w = sm_weight_arrays + bw and sm_w_h =
// sm_weight_arrays + bh (the bs=4 block {255,149,85,64} lives at indices 4-7,
// the bs=8 block {255,197,146,105,73,50,37,32} at indices 8-15), log2_scale =
// 1 + 8 = 9 (:1268), result = divide_round(sum, 9) = (sum + 256) >> 9 (:1283),
// uint16, no clip. kExtendModes[SMOOTH_PRED] = need_left | need_above
// (intra.cpp:635), so the S2 fill copies both neighbour arrays verbatim and no
// corner sample is read. Constants transcribed from the reference formula; the
// 4x8 subcase pins the +bw vs +bh weight-table offsets (both are +4 at 4x4, so
// a width/height swap would be invisible there).
TEST_CASE("hbd smooth builder fills the four-tap blend") {
    intra::NeighborContext ctx;
    // (a) 4x4, both neighbours: above={100,200,300,400}, left={50,100,150,200}
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        const std::uint16_t left[4] = {50, 100, 150, 200};
        intra::buildIntraPredictorsHigh(dst, 4, intra::SMOOTH_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0, ctx, -1,
                                        false, 10);
        const std::uint16_t expected[16] = {76,  198, 292, 356, 121, 213, 279, 321,
                                            159, 227, 275, 302, 188, 242, 279, 300};
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == expected[i]);
        }
    }
    // (b) 4x8 non-square: belowPred = left[7] = 420 != rightPred = above[3] =
    // 400 (distinct preds keep a below/right swap detectable); width weights
    // come from the bs=4 block, height weights from the bs=8 block.
    {
        std::uint16_t dst[32] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        const std::uint16_t left[8] = {50, 100, 150, 200, 250, 300, 350, 420};
        intra::buildIntraPredictorsHigh(dst, 4, intra::SMOOTH_PRED, 0, 4, 8, 0, above, 4, 0, left, 8, 0, ctx, -1,
                                        false, 10);
        const std::uint16_t expected[32] = {76,  199, 292, 356, 137, 238, 314, 365,
                                            194, 275, 334, 373, 245, 307, 352, 381,
                                            290, 335, 368, 388, 329, 359, 382, 396,
                                            362, 380, 393, 402, 400, 402, 406, 411};
        for (int i = 0; i < 32; ++i) {
            CHECK(dst[i] == expected[i]);
        }
    }
}

// A2 (S5b): the highbd SMOOTH_V_PRED fill. Reference: the non-directional
// path (enc_intra_prediction.c:428-430) -> svt_aom_pred_high[SMOOTH_V_PRED]
// -> highbd_smooth_v_predictor (intra_prediction.c:1288-1310): two-tap blend
// of {above[c], belowPred = left[bh-1]} with weights {sm_w[r], 256 - sm_w[r]}
// where sm_w = sm_weight_arrays + bh (the bs=8 block {255,197,146,105,73,50,
// 37,32} at indices 8-15), log2_scale = 8 (:1294), result = divide_round(sum,
// 8) = (sum + 128) >> 8 (:1307), uint16, no clip. The 4x8 subcase pins the
// bs=8 height block at bh=8 (the 4x4 case only reaches indices 4-7).
// Hand-verified samples: 4x4 (2,0): 85*100 + 171*200 = 42700 -> (42700+128)>>8
// = 167; 4x8 (1,1): 197*200 + 59*420 = 64180 -> (64180+128)>>8 = 251.
TEST_CASE("hbd smooth v builder weights the vertical trend") {
    intra::NeighborContext ctx;
    // (a) 4x4, both neighbours
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        const std::uint16_t left[4] = {50, 100, 150, 200};
        intra::buildIntraPredictorsHigh(dst, 4, intra::SMOOTH_V_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0, ctx, -1,
                                        false, 10);
        const std::uint16_t expected[16] = {100, 200, 300, 399, 142, 200, 258, 316,
                                            167, 200, 233, 266, 175, 200, 225, 250};
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == expected[i]);
        }
    }
    // (b) 4x8 non-square: belowPred = left[7] = 420, height weights from the
    // bs=8 block.
    {
        std::uint16_t dst[32] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        const std::uint16_t left[8] = {50, 100, 150, 200, 250, 300, 350, 420};
        intra::buildIntraPredictorsHigh(dst, 4, intra::SMOOTH_V_PRED, 0, 4, 8, 0, above, 4, 0, left, 8, 0, ctx, -1,
                                        false, 10);
        const std::uint16_t expected[32] = {101, 201, 300, 400, 174, 251, 328, 405,
                                            238, 295, 352, 409, 289, 330, 371, 412,
                                            329, 357, 386, 414, 358, 377, 397, 416,
                                            374, 388, 403, 417, 380, 393, 405, 418};
        for (int i = 0; i < 32; ++i) {
            CHECK(dst[i] == expected[i]);
        }
    }
}

// A2 (S5c): the highbd SMOOTH_H_PRED fill. Reference: the non-directional
// path (enc_intra_prediction.c:428-430) -> svt_aom_pred_high[SMOOTH_H_PRED]
// -> highbd_smooth_h_predictor (intra_prediction.c:1312-1334): two-tap blend
// of {left[r], rightPred = above[bw-1]} with weights {sm_w[c], 256 - sm_w[c]}
// where sm_w = sm_weight_arrays + bw (the bs=4 block {255,149,85,64} at
// indices 4-7), log2_scale = 8 (:1318), result = divide_round(sum, 8) =
// (sum + 128) >> 8 (:1331), uint16, no clip. The 4x8 subcase rows 0-3
// necessarily equal the 4x4 case (same bs=4 width block, same first four
// left values); rows 4-7 pin the bh=8 row loop against left[4..7] = {250,
// 300, 350, 420}. Hand-verified samples: 4x4 (0,0): 255*50 + 1*400 = 13150
// -> (13150+128)>>8 = 51; 4x8 (7,3): 64*420 + 192*400 = 103680 ->
// (103680+128)>>8 = 405.
TEST_CASE("hbd smooth h builder weights the horizontal trend") {
    intra::NeighborContext ctx;
    // (a) 4x4, both neighbours
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        const std::uint16_t left[4] = {50, 100, 150, 200};
        intra::buildIntraPredictorsHigh(dst, 4, intra::SMOOTH_H_PRED, 0, 4, 4, 0, above, 4, 0, left, 4, 0, ctx, -1,
                                        false, 10);
        const std::uint16_t expected[16] = {51, 196, 284, 313, 101, 225, 300, 325,
                                            151, 254, 317, 338, 201, 284, 334, 350};
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == expected[i]);
        }
    }
    // (b) 4x8 non-square: rightPred = above[3] = 400, width weights from the
    // bs=4 block, rows 4-7 new left values.
    {
        std::uint16_t dst[32] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        const std::uint16_t left[8] = {50, 100, 150, 200, 250, 300, 350, 420};
        intra::buildIntraPredictorsHigh(dst, 4, intra::SMOOTH_H_PRED, 0, 4, 8, 0, above, 4, 0, left, 8, 0, ctx, -1,
                                        false, 10);
        const std::uint16_t expected[32] = {51, 196, 284, 313, 101, 225, 300, 325,
                                            151, 254, 317, 338, 201, 284, 334, 350,
                                            251, 313, 350, 363, 300, 342, 367, 375,
                                            350, 371, 383, 388, 420, 412, 407, 405};
        for (int i = 0; i < 32; ++i) {
            CHECK(dst[i] == expected[i]);
        }
    }
}

// A2 (S6): the directional path of build_intra_predictors_high
// (enc_intra_prediction.c:382-423), the hbd twin of the lowbd dr block
// (intra.cpp:889-934). Axis angles take the no-filter/no-upsample route into
// hbdDrPredictor's inline fills: V_PRED (kModeToAngle=90, angleDelta=0 ->
// p_angle 90 -> the <=90 band: need_above=1, need_left=0, need_above_left=1)
// fills every row from the above row; H_PRED (p_angle 180 -> the >=180 band:
// need_above=0, need_left=1) fills every row with left[r]. Hand-traced:
// (a) dst[r][c] = above[c]; (b) dst[r][c] = left[r].
TEST_CASE("hbd dr builder fills V and H at the axis angles") {
    intra::NeighborContext ctx;  // DC/DC defaults; unused by the axis paths
    const std::uint16_t dummy[4] = {0, 0, 0, 0};
    // (a) V_PRED 4x4, above only
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t above[4] = {100, 200, 300, 400};
        intra::buildIntraPredictorsHigh(dst, 4, intra::V_PRED, 0, 4, 4, 0, above, 4, 0, dummy, 0, 0, ctx, -1, false,
                                        10);
        const std::uint16_t expected[16] = {100, 200, 300, 400, 100, 200, 300, 400,
                                            100, 200, 300, 400, 100, 200, 300, 400};
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == expected[i]);
        }
    }
    // (b) H_PRED 4x4, left only
    {
        std::uint16_t dst[16] = {0};
        const std::uint16_t left[4] = {50, 100, 150, 200};
        intra::buildIntraPredictorsHigh(dst, 4, intra::H_PRED, 0, 4, 4, 0, dummy, 0, 0, left, 4, 0, ctx, -1, false,
                                        10);
        const std::uint16_t expected[16] = {50, 50, 50, 50, 100, 100, 100, 100,
                                            150, 150, 150, 150, 200, 200, 200, 200};
        for (int i = 0; i < 16; ++i) {
            CHECK(dst[i] == expected[i]);
        }
    }
}

// A2 (S6, continued): the off-axis dr decisions - edge filter, upsample and
// the disable_edge_filter gate (enc_intra_prediction.c:385-421). Fixture:
// 8x8 V_PRED with angleDelta=2 -> p_angle = 90 + 2*3 = 96 (ANGLE_STEP=3), the
// 90<p_angle<180 band (need_above=need_left=need_above_left=1), filt_type = 0
// (default DC/DC NeighborContext -> filtType). Per the reference: the corner
// blend guard (txwpx+txhpx >= 24, ref :392) is FALSE at 16; the above filter
// (ref :395-399) takes strength = svt_aom_intra_edge_filter_strength(8, 8,
// 96-90=6, 0) = 0 (blk_wh 16 ladder needs d >= 40) -> no-op over n_px = 8+1+0
// = 9; the left filter (ref :400-405) takes strength = (8, 8, 96-180=-84 ->
// d=84, 0) = 1 -> fires over n_px = 9; upsample_above =
// svt_aom_use_intra_edge_upsample(8, 8, 6, 0) = 1 (0 < d < 40, blk_wh 16 <=
// 16) over n_px = 8; upsample_left sees d=84 >= 40 -> 0. Then
// svt_aom_highbd_dr_predictor(..., upsample_above=1, upsample_left=0, 96, bd)
// -> zone 2. The oracle below transcribes ref :382-423 over copies of the
// filled neighbour buffers calling the SAME landed primitives (strength table
// and Z-walk math are independently tested elsewhere; this oracle pins the
// wiring: guards, argument order, n_px extents, flags, bd). Subcase (b) pins
// the !disable_edge_filter gate: with the flag set the reference skips the
// whole :385-421 block, so the expectation is hbdDrPredictor over the UNFILTERED
// fill with flags 0/0 - which differs from subcase (a)'s filtered output.
TEST_CASE("hbd dr builder filters upsamples and gates on disable") {
    intra::NeighborContext ctx;
    const std::uint16_t above[8] = {100, 200, 300, 400, 500, 600, 700, 800};
    const std::uint16_t left[8]  = {800, 700, 600, 500, 400, 300, 200, 100};
    const std::uint16_t corner   = 555;
    const int           stride   = 8;
    // (a) edge filtering + above upsample enabled
    {
        std::uint16_t dst[64] = {0};
        intra::buildIntraPredictorsHigh(dst, stride, intra::V_PRED, 2, 8, 8, corner, above, 8, 0, left, 8, 0, ctx, -1,
                                        false, 10);
        // Filled-buffer state after the S2 fill: both neighbours present ->
        // corner = aboveLeft (ref :366-377 region; the port's fill).
        std::uint16_t abuf[160] = {0};
        std::uint16_t lbuf[160] = {0};
        std::uint16_t* const arow = abuf + 16;
        std::uint16_t* const lcol = lbuf + 16;
        for (int j = 0; j < 8; ++j) {
            arow[j] = above[j];
            lcol[j] = left[j];
        }
        arow[-1] = corner;
        lcol[-1] = corner;
        // ref :382-423 transcription (filt_type = 0)
        const int pAngle     = 96;
        const int needRight  = pAngle < 90;   // 0
        const int needBottom = pAngle > 180;  // 0
        const int abLe       = 1;             // needAboveLeft
        // ref :392: corner blend guarded by txwpx+txhpx >= 24 -> 16, skipped.
        const int strengthA = intra::edgeFilterStrength(8, 8, pAngle - 90, 0);   // 0
        intra::hbdFilterIntraEdge(arow - abLe, 8 + abLe + (needRight ? 8 : 0), strengthA);
        const int strengthL = intra::edgeFilterStrength(8, 8, pAngle - 180, 0);  // 1
        intra::hbdFilterIntraEdge(lcol - abLe, 8 + abLe + (needBottom ? 8 : 0), strengthL);
        const int upA = intra::useIntraEdgeUpsample(8, 8, pAngle - 90, 0);    // 1
        if (upA) {
            intra::upsampleIntraEdgeHigh(arow, 8 + (needRight ? 8 : 0), 10);
        }
        const int upL = intra::useIntraEdgeUpsample(8, 8, pAngle - 180, 0);  // 0
        if (upL) {
            intra::upsampleIntraEdgeHigh(lcol, 8 + (needBottom ? 8 : 0), 10);
        }
        std::uint16_t ref[64] = {0};
        intra::hbdDrPredictor(ref, stride, 8, 8, arow, lcol, upA, upL, pAngle, 10);
        CHECK(upA == 1);
        CHECK(upL == 0);
        CHECK(strengthA == 0);
        CHECK(strengthL == 1);
        for (int i = 0; i < 64; ++i) {
            CHECK(dst[i] == ref[i]);
        }
    }
    // (b) disable_edge_filter=true: the whole ref :385-421 block is skipped,
    // dr predictor sees the raw fill with flags 0/0.
    {
        std::uint16_t dst[64] = {0};
        intra::buildIntraPredictorsHigh(dst, stride, intra::V_PRED, 2, 8, 8, corner, above, 8, 0, left, 8, 0, ctx, -1,
                                        true, 10);
        std::uint16_t abuf[160] = {0};
        std::uint16_t lbuf[160] = {0};
        std::uint16_t* const arow = abuf + 16;
        std::uint16_t* const lcol = lbuf + 16;
        for (int j = 0; j < 8; ++j) {
            arow[j] = above[j];
            lcol[j] = left[j];
        }
        arow[-1] = corner;
        lcol[-1] = corner;
        std::uint16_t ref[64] = {0};
        intra::hbdDrPredictor(ref, stride, 8, 8, arow, lcol, 0, 0, 96, 10);
        for (int i = 0; i < 64; ++i) {
            CHECK(dst[i] == ref[i]);
        }
    }
}

// A2 (S7): svt_aom_filter_intra_edge (intra_prediction.c:2597-2652), the
// cu_origin-driven edge-filter driver (lbd). The oracle below transcribes the
// reference over copies of identically seeded buffers, calling the SAME landed
// primitives (filterIntraEdgeCorner, filterIntraEdge, edgeFilterStrength,
// useIntraEdgeUpsample - all declared in intra.h); the extend_modes flags are
// hardcoded from the reference table (intra_prediction.c:477-491, cross-checked
// entry-for-entry against the port kExtendModes on 2026-12-09). Reference
// quirks pinned here: filt_type is hardcoded 0 (:2611, smooth detection
// commented out); the upsample branches are structurally dead at TX_16X16
// dimensions (blk_wh 32 > the 16 limit of useIntraEdgeUpsample type 0) - the
// CHECKs below pin that deadness so the oracle may omit the calls; the AOMMIN
// clamps never bind below 16 for valid origins (effective selector = the
// cu_origin edge test), so frame 64x64 with interior/edge origins suffices;
// the corner blend is guarded by the NEEDS, not the pixel counts, so it fires
// even when both filters are skipped at a zero origin. Fixtures: (a) D45
// p_angle=45 interior (need_right extends the top filter to n_px 33); (b)
// D135 p_angle=135 interior (corner + both filters, strength 3 both sides);
// (c) V_PRED p_angle=90 interior (axis angle -> complete no-op); (d) PAETH
// p_angle=45 interior (non-directional: flags from extend_modes[12] =
// LEFT|ABOVE|ABOVELEFT, band override does NOT apply); (e) D135 cu=(16,0)
// top edge (n_top_px=0 skips the top filter; the corner STILL fires; the left
// filter runs).
TEST_CASE("filter intra edge driver matches the cu_origin reference transcription") {
    // Deadness pin: at the driver's fixed 16+16 dimensions, type 0 never
    // upsamples (ref :2641/:2646 -> useIntraEdgeUpsample blk_wh limit 16).
    CHECK(intra::useIntraEdgeUpsample(16, 16, 45 - 90, 0) == 0);
    CHECK(intra::useIntraEdgeUpsample(16, 16, 135 - 180, 0) == 0);

    // Oracle: verbatim transcription of ref :2597-2651 (see header comment).
    auto oracle = [](int mode, int maxFrameWidth, int maxFrameHeight, int pAngle, int cuOriginX, int cuOriginY,
                     std::uint8_t* aboveRow, std::uint8_t* leftCol) {
        const int mbStride = (maxFrameWidth + 15) / 16;   // ref :2599
        const int mbHeight = (maxFrameHeight + 15) / 16;  // ref :2600
        const int txwpx    = 16;                          // tx_size_wide[TX_16X16], ref :2601
        const int txhpx    = 16;                          // ref :2602
        const int needRight  = pAngle < 90;               // ref :2603
        const int needBottom = pAngle > 180;              // ref :2604
        int needLeft       = 0;
        int needAbove      = 0;
        int needAboveLeft  = 0;
        switch (mode) {  // extend_modes[mode], ref :477-491
            case 0:
                needAbove = 1;
                needLeft  = 1;
                break;  // DC
            case 1:
                needAbove = 1;
                break;  // V
            case 2:
                needLeft = 1;
                break;  // H
            case 3:
                needAbove = 1;
                break;  // D45 (+ABOVERIGHT, unused here)
            case 4:
            case 5:
            case 6:
                needLeft = 1;
                needAbove = 1;
                needAboveLeft = 1;
                break;  // D135/D113/D157
            case 7:
                needLeft = 1;
                break;  // D203 (+BOTTOMLEFT, unused here)
            case 8:
                needAbove = 1;
                break;  // D67 (+ABOVERIGHT, unused here)
            case 9:
            case 10:
            case 11:
                needLeft = 1;
                needAbove = 1;
                break;  // SMOOTH*
            case 12:
                needLeft      = 1;
                needAbove     = 1;
                needAboveLeft = 1;
                break;  // PAETH
        }
        if (mode >= 1 && mode <= 8) {  // av1_is_directional_mode, ref :2615-2623
            if (pAngle <= 90) {
                needAbove = 1;
                needLeft = 0;
                needAboveLeft = 1;
            } else if (pAngle < 180) {
                needAbove = 1;
                needLeft = 1;
                needAboveLeft = 1;
            } else {
                needAbove = 0;
                needLeft = 1;
                needAboveLeft = 1;
            }
        }
        const int clampTop  = mbStride * 16 - cuOriginX + txwpx;  // ref :2612
        const int clampLeft = mbHeight * 16 - cuOriginY + txhpx;  // ref :2613
        const int nTopPx    = cuOriginY > 0 ? (clampTop < txwpx ? clampTop : txwpx) : 0;
        const int nLeftPx   = cuOriginX > 0 ? (clampLeft < txhpx ? clampLeft : txhpx) : 0;
        if (pAngle != 90 && pAngle != 180) {  // ref :2625
            const int abLe = needAboveLeft ? 1 : 0;
            if (needAbove && needLeft && (txwpx + txhpx >= 24)) {
                intra::filterIntraEdgeCorner(aboveRow, leftCol);  // ref :2628
            }
            if (needAbove && nTopPx > 0) {  // ref :2630-2634
                const int strength = intra::edgeFilterStrength(txwpx, txhpx, pAngle - 90, 0);
                intra::filterIntraEdge(aboveRow - abLe, nTopPx + abLe + (needRight ? txhpx : 0), strength);
            }
            if (needLeft && nLeftPx > 0) {  // ref :2635-2639
                const int strength = intra::edgeFilterStrength(txhpx, txwpx, pAngle - 180, 0);
                intra::filterIntraEdge(leftCol - abLe, nLeftPx + abLe + (needBottom ? txwpx : 0), strength);
            }
        }
        // ref :2641-2650 upsample branches: structurally dead at these
        // dimensions (pinned by the CHECKs above); omitted here, called
        // faithfully by the port.
    };

    auto seedBuf = [](std::uint8_t* buf, int mul, int salt) {
        for (int i = 0; i < 64; ++i) {
            buf[i] = static_cast<std::uint8_t>((i * mul + salt) & 0xFF);
        }
    };

    struct Fixture {
        int mode;
        int pAngle;
        int cuX;
        int cuY;
    };
    // Fixtures (a)-(e) pin the corner guard, the n_top edge skip, the
    // need_right extension, the axis-90 no-op, and the non-directional path.
    // (f) D203 p_angle=203: the >180 band (need_above=0, need_left=1), the
    // need_bottom extension (left n_px 33), and the corner SKIP asymmetry
    // (corner needs both). (g) H_PRED p_angle=180: the second axis skip.
    // (h)/(i) p_angle=91/94 at blk_wh 32: the strength ladder MIDDLE bands -
    // d=1 -> strength 1 and d=4 -> strength 2 on the above side while the left
    // side saturates at 3 (d=89/86). Without these, every fixture delta
    // saturates at strength 3 and a side-swap or filt_type mutation would be
    // invisible (mutation-hole audit, 2026-12-09).
    const Fixture fixtures[9] = {{3, 45, 16, 16},  {4, 135, 16, 16}, {1, 90, 16, 16},
                                 {12, 45, 16, 16}, {4, 135, 16, 0},  {7, 203, 16, 16},
                                 {2, 180, 16, 16}, {1, 91, 16, 16},  {1, 94, 16, 16}};

    // Separate above/left buffers per side (the reference caller's layout):
    // each gets 20 bytes of headroom so the top filter's need_right extension
    // (writes above[-1 .. above+31]) and the left filter (left[-1 .. left+31
    // with need_bottom) never cross-talk; full-buffer comparison catches stray
    // writes.
    for (int f = 0; f < 9; ++f) {
        std::uint8_t abufA[64] = {0};
        std::uint8_t lbufA[64] = {0};
        std::uint8_t abufB[64] = {0};
        std::uint8_t lbufB[64] = {0};
        seedBuf(abufA, 37, 11);
        seedBuf(lbufA, 53, 29);
        seedBuf(abufB, 37, 11);
        seedBuf(lbufB, 53, 29);
        std::uint8_t* const arowA = abufA + 20;
        std::uint8_t* const lcolA = lbufA + 20;
        std::uint8_t* const arowB = abufB + 20;
        std::uint8_t* const lcolB = lbufB + 20;
        arowA[-1] = 200;
        lcolA[-1] = 150;
        arowB[-1] = 200;
        lcolB[-1] = 150;
        intra::filterIntraEdgeCuOrigin(fixtures[f].mode, 64, 64, fixtures[f].pAngle, fixtures[f].cuX, fixtures[f].cuY,
                                       arowA, lcolA);
        oracle(fixtures[f].mode, 64, 64, fixtures[f].pAngle, fixtures[f].cuX, fixtures[f].cuY, arowB, lcolB);
        bool ok = true;
        for (int i = 0; i < 64; ++i) {
            if (abufA[i] != abufB[i] || lbufA[i] != lbufB[i]) {
                ok = false;
            }
        }
        CHECK(ok);
    }
}

