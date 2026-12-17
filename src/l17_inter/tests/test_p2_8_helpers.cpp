// P2-8: the l17 refinement-helper oracles.
//
// 1. modelRdForSbWithCurvfit: compiled-SVT G2 rows (tag mrc_curv, emitted by
//    tools/golden_gen/main_rdo.c Section 12 and committed in
//    tools/golden_gen/expected_rdo.txt). The reference body is the verbatim
//    extract enc_inter_prediction.c:629-679 (+ model_rd_with_curvfit
//    :316-361, av1_model_rd_curvfit :294-312, the curv tables :197-270 and
//    svt_aom_sse_c :615-627) compiled into golden_rdo.
//
// Fixture discipline: the source/prediction buffers are closed-form
// deterministic (the same formula in main_rdo.c and here); the echoed row
// scalars are the only inputs. The EXPECTED outputs travel only through the
// golden file.
#include <doctest.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "enc_prediction.h"

namespace {

struct Golden {
    std::vector<std::string> lines;
    bool load(const char* path) {
        std::ifstream f(path, std::ios::binary);
        if (!f.good()) return false;
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::istringstream is(text);
        std::string line;
        while (std::getline(is, line)) {
            if (!line.empty()) lines.push_back(line);
        }
        return true;
    }
};

// Closed-form fixture shared with main_rdo.c Section 12. The case id salts
// the pattern; case 17 is the zero-SSE (pred == src) row.
void mrcFill(int c, int bw, int bh, int srcStride, int predStride, std::vector<std::uint8_t>& src,
             std::vector<std::uint8_t>& pred) {
    int maxStride = srcStride > predStride ? srcStride : predStride;
    std::size_t n = (std::size_t)bh * (std::size_t)maxStride + (std::size_t)bw + 32;
    src.assign(n, 0xCC);
    pred.assign(n, 0xCC);
    for (int r = 0; r < bh; ++r) {
        for (int col = 0; col < bw; ++col) {
            std::uint8_t s = (std::uint8_t)((r * 31 + col * 7 + c * 13 + 3) & 255);
            std::uint8_t p = (c == 17) ? s : (std::uint8_t)((s + ((r * 3 + col * 5 + c * 11) % 17) - 8) & 255);
            src[(std::size_t)r * srcStride + col] = s;
            pred[(std::size_t)r * predStride + col] = p;
        }
    }
}

std::int64_t tokI(const std::vector<std::string>& t, std::size_t i) {
    return std::strtoll(t[i].c_str(), nullptr, 10);
}

}  // namespace

// ---------------------------------------------------------------------------
// P2-8: model_rd_for_sb_with_curvfit golden rows (G2 Section 12)
// ---------------------------------------------------------------------------
TEST_CASE("golden mrc_curv: model_rd_for_sb_with_curvfit matches compiled SVT C") {
    Golden g;
    REQUIRE(g.load(REPO_ROOT "/tools/golden_gen/expected_rdo.txt"));
    int rows = 0;
    for (const std::string& line : g.lines) {
        std::istringstream is(line);
        std::vector<std::string> tok;
        std::string s;
        while (is >> s) tok.push_back(s);
        if (tok.empty() || tok[0] != "mrc_curv") continue;
        ++rows;
        REQUIRE(tok.size() == 23);  // tag+case + 10 echoes + 11 outputs
        const int c = (int)tokI(tok, 1);
        const int bsize = (int)tokI(tok, 2);
        const int bw = (int)tokI(tok, 3);
        const int bh = (int)tokI(tok, 4);
        const int planeFrom = (int)tokI(tok, 5);
        const int planeTo = (int)tokI(tok, 6);
        const int srcStride = (int)tokI(tok, 7);
        const int predStride = (int)tokI(tok, 8);
        const int quantizer = (int)tokI(tok, 9);
        const int fullLambda = (int)tokI(tok, 10);
        const int hbdMd = (int)tokI(tok, 11);

        std::vector<std::uint8_t> src, pred;
        mrcFill(c, bw, bh, srcStride, predStride, src, pred);

        inter::CurvfitSbCtx fx{};
        fx.bsize = bsize;
        fx.bw = bw;
        fx.bh = bh;
        fx.srcBuf = src.data();
        fx.srcStride = (std::uint32_t)srcStride;
        fx.predBuf = pred.data();
        fx.predStride = (std::uint32_t)predStride;
        fx.planeFrom = planeFrom;
        fx.planeTo = planeTo;
        fx.hbdMd = (std::uint8_t)hbdMd;
        fx.fullLambdaMd[0] = (std::uint32_t)fullLambda;
        fx.fullLambdaMd[1] = (std::uint32_t)fullLambda;
        fx.quantizer = (std::uint16_t)quantizer;

        int rateSum = -1;
        std::int64_t distSum = -1;
        // Fixture zero-init: the reference writes only planes in [from,to];
        // the generator zero-inits the same arrays, so the unwritten cells
        // are pinned at 0 on both sides.
        int planeRate[3] = {0, 0, 0};
        std::int64_t planeSse[3] = {0, 0, 0};
        std::int64_t planeDist[3] = {0, 0, 0};
        inter::modelRdForSbWithCurvfit(fx, &rateSum, &distSum, planeRate, planeSse, planeDist);

        std::int64_t got[11] = {rateSum, distSum, planeRate[0], planeRate[1], planeRate[2],
                                planeSse[0], planeSse[1], planeSse[2],
                                planeDist[0], planeDist[1], planeDist[2]};
        int bad = -1;
        for (int i = 0; i < 11; ++i) {
            if (got[i] != tokI(tok, 12 + i)) {
                bad = i;
                break;
            }
        }
        if (bad >= 0) {
            std::ostringstream os;
            os << "mrc_curv case " << c << ": first mismatch at [" << bad << "] got " << got[bad] << " want "
               << tok[12 + bad];
            CHECK_MESSAGE(false, os.str());
        } else {
            CHECK_MESSAGE(true, "mrc_curv");
        }
    }
    REQUIRE(rows == 18);
}

// ---------------------------------------------------------------------------
// P2-8: calc_target_weighted_pred (enc_inter_prediction.c:1755-1819)
// Test-side transcription oracle: the reference's own walk, written directly
// over the ObmcNbMi grid (independent of the landed foreach_* pair).
// ---------------------------------------------------------------------------
namespace {

const int kMiW[22] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
const int kMiH[22] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16, 32, 16, 32, 4, 1, 8, 2, 16, 4};
const int kObmcMaskLenCheck[6] = {0, 1, 2, 4, 8, 16};
const std::uint8_t kObmcMaskTbl[6][32] = {
    {64},
    {45},
    {45, 64},
    {39, 50, 59, 64},
    {36, 42, 48, 53, 57, 61, 64, 64},
    {34, 37, 40, 43, 46, 49, 52, 54, 56, 58, 60, 61, 64, 64, 64, 64},
};
const int kWideBySize[22] = {4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 32,
                             64, 64, 64, 128, 128, 4, 16, 8, 32, 16, 64};
const int kHighBySize[22] = {4, 8, 4, 8, 16, 8, 16, 32, 16, 32, 64,
                             32, 64, 128, 64, 128, 16, 4, 32, 8, 64, 16};
const int kMaxNb[6] = {0, 1, 2, 3, 4, 4};
const int kWideLog2[22] = {2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6, 7, 7, 2, 4, 3, 5, 4, 6};
const int kHighLog2[22] = {2, 3, 2, 3, 4, 3, 4, 5, 4, 5, 6, 5, 6, 7, 6, 7, 4, 2, 5, 3, 6, 4};

const std::uint8_t* maskAndLen(int overlap, int& len) {
    for (int i = 0; i < 6; ++i) {
        if (kObmcMaskLenCheck[i] == overlap) {
            len = overlap;
            return kObmcMaskTbl[i];
        }
    }
    len = 0;
    return nullptr;
}

struct GridFx {
    std::vector<inter::ObmcNbMi> cells;  // 8x8 mi grid
    int stride = 8;
    int miRow = 2, miCol = 2;
    int n4W = 4, n4H = 4;
    int bsize = 6;  // BLOCK_16X16
    int maxBlk = 64;
    int upAvailable = 1, leftAvailable = 1;
    int miCols = 8, miRows = 8;
    int blkOrgX = 8, blkOrgY = 8;
    std::vector<std::uint8_t> src;
    int srcStride = 32;
    std::vector<std::uint8_t> above, left;
};

void buildGrid(GridFx& f, bool onlyAbove, bool onlyLeft) {
    f.cells.assign(64, inter::ObmcNbMi{});
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            inter::ObmcNbMi& m = f.cells[r * 8 + c];
            m.refFrame0 = 0;  // INTRA: not overlappable by default
            m.bsize = 0;      // BLOCK_4X4
        }
    }
    // row 1 (above): 8x8 at cols 0..1 accepted; 8x8 at 2..3 accepted;
    // 4x4 pair at 4..5 accepted (the pair walk); 4x4 at 6..7 intra.
    f.cells[1 * 8 + 0].bsize = 3;  // BLOCK_8X8
    f.cells[1 * 8 + 1].bsize = 3;
    f.cells[1 * 8 + 0].refFrame0 = 1;
    f.cells[1 * 8 + 1].refFrame0 = 1;
    f.cells[1 * 8 + 2].bsize = 3;
    f.cells[1 * 8 + 3].bsize = 3;
    f.cells[1 * 8 + 2].refFrame0 = 1;
    f.cells[1 * 8 + 3].refFrame0 = 1;
    f.cells[1 * 8 + 4].bsize = 0;
    f.cells[1 * 8 + 5].bsize = 0;
    f.cells[1 * 8 + 4].refFrame0 = 1;
    f.cells[1 * 8 + 5].refFrame0 = 1;
    // col 1 (left): rows 2..3 8x8 accepted; rows 4..5 4x4 pair accepted.
    f.cells[2 * 8 + 1].bsize = 3;
    f.cells[3 * 8 + 1].bsize = 3;
    f.cells[2 * 8 + 1].refFrame0 = 1;
    f.cells[3 * 8 + 1].refFrame0 = 1;
    f.cells[4 * 8 + 1].bsize = 0;
    f.cells[5 * 8 + 1].bsize = 0;
    f.cells[4 * 8 + 1].refFrame0 = 1;
    f.cells[5 * 8 + 1].refFrame0 = 1;
    f.upAvailable = onlyLeft ? 0 : 1;
    f.leftAvailable = onlyAbove ? 0 : 1;
}

void oracleTargetWeightedPred(const GridFx& f, std::int32_t* maskBuf, std::int32_t* wsrcBuf) {
    const int bsize = f.bsize;
    if (kWideBySize[bsize] > f.maxBlk || kHighBySize[bsize] > f.maxBlk) return;
    const int bw = f.n4W << 2;
    const int bh = f.n4H << 2;
    std::memset(wsrcBuf, 0, sizeof(std::int32_t) * bw * bh);
    for (int i = 0; i < bw * bh; ++i) maskBuf[i] = 64;
    const bool is16bit = false;
    (void)is16bit;
    if (f.upAvailable) {
        const int overlap = (kHighBySize[bsize] < kHighBySize[12] ? kHighBySize[bsize] : kHighBySize[12]) >> 1;
        const int nbMax = kMaxNb[kWideLog2[bsize]];
        const int aboveStride = bw;
        int nbCount = 0;
        const inter::ObmcNbMi* prevRow = &f.cells[(f.miRow - 1) * f.stride];
        const int endCol = f.miCol + f.n4W < f.miCols ? f.miCol + f.n4W : f.miCols;
        for (int aboveMiCol = f.miCol; aboveMiCol < endCol && nbCount < nbMax;) {
            const inter::ObmcNbMi* aboveMi = prevRow + aboveMiCol;
            int miStep = kMiW[aboveMi->bsize] < kMiW[12] ? kMiW[aboveMi->bsize] : kMiW[12];
            if (miStep == 1) {
                aboveMiCol &= ~1;
                aboveMi = prevRow + aboveMiCol + 1;
                miStep = 2;
            }
            if (aboveMi->refFrame0 > 0) {
                ++nbCount;
                const int relMiCol = aboveMiCol - f.miCol;
                const int nbMiWidth = f.n4W < miStep ? f.n4W : miStep;
                const int len = 0;
                (void)len;
                int mlen = 0;
                const std::uint8_t* mask1d = maskAndLen(overlap, mlen);
                std::int32_t* wsrc = wsrcBuf + relMiCol * 4;
                std::int32_t* mask = maskBuf + relMiCol * 4;
                const std::uint8_t* tmp = f.above.data() + relMiCol * 4;
                for (int row = 0; row < overlap; ++row) {
                    const std::uint8_t m0 = mask1d[row];
                    const std::uint8_t m1 = (std::uint8_t)(64 - m0);
                    for (int col = 0; col < nbMiWidth * 4; ++col) {
                        wsrc[col] = m1 * tmp[col];
                        mask[col] = m0;
                    }
                    wsrc += bw;
                    mask += bw;
                    tmp += aboveStride;
                }
            }
            aboveMiCol += miStep;
        }
    }
    for (int i = 0; i < bw * bh; ++i) {
        wsrcBuf[i] *= 64;
        maskBuf[i] *= 64;
    }
    if (f.leftAvailable) {
        const int overlap = (kWideBySize[bsize] < kWideBySize[12] ? kWideBySize[bsize] : kWideBySize[12]) >> 1;
        const int nbMax = kMaxNb[kHighLog2[bsize]];
        const int leftStride = bw;
        int nbCount = 0;
        // reference: xd->mi - 1 - mi_row * xd->mi_stride, where xd->mi is the current cell.
        const inter::ObmcNbMi* prevCol = &f.cells[f.miRow * f.stride + f.miCol] - 1 - f.miRow * f.stride;
        const int endRow = f.miRow + f.n4H < f.miRows ? f.miRow + f.n4H : f.miRows;
        for (int leftMiRow = f.miRow; leftMiRow < endRow && nbCount < nbMax;) {
            const inter::ObmcNbMi* leftMi = prevCol + leftMiRow * f.stride;
            int miStep = kMiH[leftMi->bsize] < kMiH[12] ? kMiH[leftMi->bsize] : kMiH[12];
            if (miStep == 1) {
                leftMiRow &= ~1;
                leftMi = prevCol + (leftMiRow + 1) * f.stride;
                miStep = 2;
            }
            if (leftMi->refFrame0 > 0) {
                ++nbCount;
                const int relMiRow = leftMiRow - f.miRow;
                const int nbMiHeight = f.n4H < miStep ? f.n4H : miStep;
                int mlen = 0;
                const std::uint8_t* mask1d = maskAndLen(overlap, mlen);
                std::int32_t* wsrc = wsrcBuf + relMiRow * 4 * bw;
                std::int32_t* mask = maskBuf + relMiRow * 4 * bw;
                const std::uint8_t* tmp = f.left.data() + relMiRow * 4 * leftStride;
                for (int row = 0; row < nbMiHeight * 4; ++row) {
                    for (int col = 0; col < overlap; ++col) {
                        const std::uint8_t m0 = mask1d[col];
                        const std::uint8_t m1 = (std::uint8_t)(64 - m0);
                        wsrc[col] = (wsrc[col] >> 6) * m0 + ((std::int32_t)tmp[col] << 6) * m1;
                        mask[col] = (mask[col] >> 6) * m0;
                    }
                    wsrc += bw;
                    mask += bw;
                    tmp += leftStride;
                }
            }
            leftMiRow += miStep;
        }
    }
    const std::uint8_t* src = f.src.data() + f.blkOrgX + f.blkOrgY * f.srcStride;
    for (int row = 0; row < bh; ++row) {
        for (int col = 0; col < bw; ++col) {
            wsrcBuf[col] = src[col] * 4096 - wsrcBuf[col];
        }
        wsrcBuf += bw;
        src += f.srcStride;
    }
}

void runTargetWeightedPred(const GridFx& f) {
    const int bw = f.n4W << 2;
    const int bh = f.n4H << 2;
    inter::ObmcXd xd{};
    xd.mi = &f.cells[f.miRow * f.stride + f.miCol];
    xd.miStride = f.stride;
    xd.n4W = f.n4W;
    xd.n4H = f.n4H;
    xd.upAvailable = f.upAvailable;
    xd.leftAvailable = f.leftAvailable;
    xd.bsize = f.bsize;
    inter::TargetWeightedPredCtx c{};
    c.bsize = f.bsize;
    c.maxBlkSizeToRefine = f.maxBlk;
    c.blkOrgX = f.blkOrgX;
    c.blkOrgY = f.blkOrgY;
    c.srcBuf = f.src.data();
    c.srcStride = f.srcStride;
    c.maskBuf = nullptr;
    c.wsrcBuf = nullptr;
    c.miCols = f.miCols;
    c.miRows = f.miRows;
    std::vector<std::int32_t> maskGot(bw * bh + 64, 0x1234);
    std::vector<std::int32_t> wsrcGot(bw * bh + 64, 0x1234);
    std::vector<std::int32_t> maskWant(bw * bh + 64, 0x1234);
    std::vector<std::int32_t> wsrcWant(bw * bh + 64, 0x1234);
    c.maskBuf = maskGot.data();
    c.wsrcBuf = wsrcGot.data();
    inter::calcTargetWeightedPred(c, &xd, f.miRow, f.miCol, f.above.data(), bw, f.left.data(), bw);
    oracleTargetWeightedPred(f, maskWant.data(), wsrcWant.data());
    for (int i = 0; i < bw * bh + 64; ++i) {
        if (maskGot[i] != maskWant[i] || wsrcGot[i] != wsrcWant[i]) {
            std::ostringstream os;
            os << "calcTargetWeightedPred mismatch at [" << i << "] mask got " << maskGot[i] << " want "
               << maskWant[i] << " wsrc got " << wsrcGot[i] << " want " << wsrcWant[i];
            CHECK_MESSAGE(false, os.str());
            return;
        }
    }
    CHECK_MESSAGE(true, "calcTargetWeightedPred");
}

}  // namespace

TEST_CASE("calc_target_weighted_pred matches the reference transcription over the OBMC grid") {
    // A: above + left over a 16x16 current block; accepted neighbors: 8x8
    // (2..3), 8x8 (4..5) above and 8x8 (2..3), 4x4 pair (4..5) left.
    {
        GridFx f;
        buildGrid(f, false, false);
        f.src.assign((std::size_t)f.srcStride * 40 + 64, 0);
        for (int r = 0; r < 40; ++r)
            for (int c = 0; c < 40; ++c) f.src[(std::size_t)r * f.srcStride + c] = (std::uint8_t)((r * 11 + c * 5 + 7) & 255);
        f.above.assign(64 * 40, 0);
        f.left.assign(64 * 40, 0);
        for (std::size_t i = 0; i < f.above.size(); ++i) f.above[i] = (std::uint8_t)((i * 3 + 1) & 255);
        for (std::size_t i = 0; i < f.left.size(); ++i) f.left[i] = (std::uint8_t)((i * 7 + 2) & 255);
        runTargetWeightedPred(f);
    }
    // B: only above, 8x8 current block at (2,2): the left column stays
    // unwritten; the above walk covers the 8x8 neighbor at row 1 cols 2..3.
    {
        GridFx f;
        buildGrid(f, false, false);
        f.miRow = 2;
        f.miCol = 2;
        f.n4W = 2;
        f.n4H = 2;
        f.bsize = 3;  // BLOCK_8X8
        f.upAvailable = 1;
        f.leftAvailable = 0;
        f.src.assign((std::size_t)f.srcStride * 40 + 64, 0);
        for (std::size_t i = 0; i < f.src.size(); ++i) f.src[i] = (std::uint8_t)((i * 13 + 5) & 255);
        f.above.assign(64 * 40, 0);
        f.left.assign(64 * 40, 0);
        for (std::size_t i = 0; i < f.above.size(); ++i) f.above[i] = (std::uint8_t)((i * 5 + 3) & 255);
        for (std::size_t i = 0; i < f.left.size(); ++i) f.left[i] = (std::uint8_t)(i & 255);
        runTargetWeightedPred(f);
    }
    // C: only left, 8x8 current block at (2,2).
    {
        GridFx f;
        buildGrid(f, false, false);
        f.miRow = 2;
        f.miCol = 2;
        f.n4W = 2;
        f.n4H = 2;
        f.bsize = 3;  // BLOCK_8X8
        f.upAvailable = 0;
        f.leftAvailable = 1;
        f.src.assign((std::size_t)f.srcStride * 40 + 64, 0);
        for (std::size_t i = 0; i < f.src.size(); ++i) f.src[i] = (std::uint8_t)((i * 17 + 9) & 255);
        f.above.assign(64 * 40, 0);
        f.left.assign(64 * 40, 0);
        for (std::size_t i = 0; i < f.above.size(); ++i) f.above[i] = (std::uint8_t)(i & 255);
        for (std::size_t i = 0; i < f.left.size(); ++i) f.left[i] = (std::uint8_t)((i * 11 + 4) & 255);
        runTargetWeightedPred(f);
    }
    // D: size gate - 16x16 current block, max_blk_size_to_refine = 8: both
    // buffers stay poisoned (early return before any write).
    {
        GridFx f;
        buildGrid(f, false, false);
        f.maxBlk = 8;
        f.src.assign((std::size_t)f.srcStride * 40 + 64, 0);
        f.above.assign(64 * 40, 0);
        f.left.assign(64 * 40, 0);
        runTargetWeightedPred(f);
    }
}

// ---------------------------------------------------------------------------
// P2-8: pick_interintra_wedge (mode_decision.c:314-341)
// Test-side transcription oracle: subtract residual1/diff10, then the
// fixed-sign-0 wedge argmin with the strict-< first-min rule. The mask/sse
// primitives it calls are the A3E-tested landed ones (test_inter.cpp's
// independent mask and pick_wedge_fixed_sign argmin oracles).
// ---------------------------------------------------------------------------
namespace {

const int kPiwWedgeBits[22] = {0, 0, 0, 4, 4, 4, 4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 4, 4, 0, 0};

struct PiwOracle {
    std::int64_t rd = 0;
    int index = -1;
};

PiwOracle piwOracle(int bsize, const std::uint8_t* p0, const std::uint8_t* p1, const std::uint8_t* src,
                    int srcStride, const inter::WedgePickCtx& ctx, const int* cost) {
    const int bw = inter::kBlockSizeWide[bsize];
    const int bh = inter::kBlockSizeHigh[bsize];
    const int n = bw * bh;
    std::vector<std::int16_t> residual1(n), diff10(n);
    for (int r = 0; r < bh; ++r) {
        for (int c = 0; c < bw; ++c) {
            residual1[r * bw + c] = (std::int16_t)(src[r * srcStride + c] - p1[r * bw + c]);
            diff10[r * bw + c] = (std::int16_t)(p1[r * bw + c] - p0[r * bw + c]);
        }
    }
    const std::uint32_t fullLambda = ctx.hbdMd ? ctx.fullLambdaMd[1] : ctx.fullLambdaMd[0];
    const int wedgeTypes = 1 << kPiwWedgeBits[bsize];
    std::int64_t bestRd = INT64_MAX;
    int bestIdx = -1;
    for (int idx = 0; idx < wedgeTypes; ++idx) {
        const std::uint8_t* mask = inter::getContiguousSoftMask(idx, 0, bsize);
        std::uint64_t sse = inter::wedgeSseFromResiduals(residual1.data(), diff10.data(), mask, n);
        std::int64_t rd = (std::int64_t)sse;
        if (ctx.useRdModel) {
            int rate = 0;
            std::int64_t dist = 0;
            inter::modelRdWithCurvfit(bsize, (std::int64_t)sse, n, ctx.quantizer, fullLambda,
                                      (std::uint32_t*)&rate, (std::uint64_t*)&dist);
            rate += cost[idx];
            rd = inter::rdCost(fullLambda, rate, dist);
        }
        if (rd < bestRd) {
            bestRd = rd;
            bestIdx = idx;
        }
    }
    PiwOracle o;
    o.rd = bestRd;
    o.index = bestIdx;
    return o;
}

void piwFill(int c, int bsize, int srcStride, std::vector<std::uint8_t>& src, std::vector<std::uint8_t>& p0,
             std::vector<std::uint8_t>& p1, bool zeroResidual) {
    const int bw = inter::kBlockSizeWide[bsize];
    const int bh = inter::kBlockSizeHigh[bsize];
    src.assign((std::size_t)bh * srcStride + 32, 0);
    p0.assign((std::size_t)bh * bw + 32, 0);
    p1.assign((std::size_t)bh * bw + 32, 0);
    for (int r = 0; r < bh; ++r) {
        for (int col = 0; col < bw; ++col) {
            const std::uint8_t s = (std::uint8_t)((r * 29 + col * 13 + c * 7 + 5) & 255);
            const std::uint8_t q0 = zeroResidual ? s
                                                 : (std::uint8_t)((r * 5 + col * 3 + c * 2 + 11) & 255);
            const std::uint8_t q1 = zeroResidual ? s
                                                 : (std::uint8_t)((r * 17 + col * 19 + c * 3 + 41) & 255);
            src[(std::size_t)r * srcStride + col] = s;
            p0[(std::size_t)r * bw + col] = q0;
            p1[(std::size_t)r * bw + col] = q1;
        }
    }
}

void runPiw(int bsize, int srcStride, bool zeroResidual, bool useRdModel, int quantizer, int fullLambda,
            const std::vector<int>& cost) {
    std::vector<std::uint8_t> src, p0, p1;
    piwFill(bsize, bsize, srcStride, src, p0, p1, zeroResidual);
    inter::WedgePickCtx ctx{};
    ctx.hbdMd = 0;
    ctx.fullLambdaMd[0] = (std::uint32_t)fullLambda;
    ctx.fullLambdaMd[1] = (std::uint32_t)fullLambda;
    ctx.useRate = 0;
    ctx.useRdModel = useRdModel ? 1 : 0;
    ctx.quantizer = (std::int16_t)quantizer;
    std::int8_t gotIdx = -1;
    const std::int64_t gotRd = inter::pickInterintraWedge(ctx, bsize, p0.data(), p1.data(), src.data(),
                                                          (std::uint32_t)srcStride, cost.data(), &gotIdx);
    const PiwOracle want = piwOracle(bsize, p0.data(), p1.data(), src.data(), srcStride, ctx, cost.data());
    std::ostringstream os;
    os << "pickInterintraWedge bsize " << bsize << " rdModel " << useRdModel << ": got rd " << gotRd << " idx "
       << (int)gotIdx << " want rd " << want.rd << " idx " << want.index;
    const bool ok = (gotRd == want.rd) && ((int)gotIdx == want.index);
    CHECK_MESSAGE(ok, os.str());
}

}  // namespace

TEST_CASE("pick_interintra_wedge matches the fixed-sign wedge transcription") {
    inter::initWedgeMasks();
    // Zero cost rows for the pure-SSE fixtures.
    std::vector<int> zeroCost(16, 0);
    std::vector<int> rampCost(16);
    for (int i = 0; i < 16; ++i) rampCost[i] = i * 37 + (i == 3 ? 0 : 11);
    std::vector<int> flatCost(16, 50);

    // 1: 8x8, use_rd_model = 0 (pure SSE argmin), zero cost row.
    runPiw(3 /*BLOCK_8X8*/, 24, false, false, 80, 100000, zeroCost);
    // 2: 16x16, use_rd_model = 1 with the ramp cost row (rate term bites).
    runPiw(6 /*BLOCK_16X16*/, 40, false, true, 80, 100000, rampCost);
    // 3: 32x32, use_rd_model = 1.
    runPiw(9 /*BLOCK_32X32*/, 56, false, true, 120, 200000, rampCost);
    // 4: 32x8 rectangular, use_rd_model = 1.
    runPiw(19 /*BLOCK_32X8*/, 56, false, true, 56, 150000, rampCost);
    // 5: 8x32 rectangular, use_rd_model = 0.
    runPiw(18 /*BLOCK_8X32*/, 24, false, false, 100, 90000, zeroCost);
    // 6: tie fixture - zero residual, pure SSE: EVERY wedge rd is 0; the
    // reference's strict-< keeps the FIRST index (a <= mutation picks 15).
    runPiw(6 /*BLOCK_16X16*/, 32, true, false, 80, 100000, zeroCost);
    // 7: tie fixture with the model on and a flat cost row: all RDCOSTs are
    // equal, strict-< still keeps index 0.
    runPiw(6 /*BLOCK_16X16*/, 32, true, true, 80, 100000, flatCost);
}

