// P2-10b: the searched-decision inter emission (artifact A, single 64x64
// leaf).
//
// Oracles:
// 1. forced-equivalence: encodeFrameInterQ with the searched carrier holding
//    the forced leaf plan (LAST/NEARESTMV/MV=0/predmv=0/drl=0) must emit the
//    same tile bytes and the same coeff/recon chain as the forced path
//    (writeSearchedInterLeafSymbols vs writeForcedInterLeafSymbols).
// 2. NEWMV with mv=(0,0): the same prediction/residual/recon chain, but the
//    symbol block differs (newmv=0 + the MV joint symbol instead of
//    NEARESTMV newmv=1/zeromv=1/refmv=0).
// The real fractional-MV artifact path is pinned in l19
// (test_forced_inter_driver.cpp) against the committed artifact and the
// decode gate.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

// Include order: pipeline.h pulls intra.h before its rdlite.h -> rate_est.h
// macros, so it parses first.
#include <pipeline.h>
#include <pixels.h>
#include <entropy.h>
#include <md_core.h>

namespace {

constexpr std::uint32_t kCellQindex = 100;

void fillCs4(pixels::Plane& y, pixels::Plane& u, pixels::Plane& v) {
    for (int yy = 0; yy < 64; ++yy)
        for (int xx = 0; xx < 64; ++xx)
            y.at(xx, yy) = static_cast<std::uint8_t>((yy < 32) ? (xx + yy + 1) : 0);
    for (int yy = 0; yy < 32; ++yy)
        for (int xx = 0; xx < 32; ++xx) {
            const std::uint8_t uu = static_cast<std::uint8_t>((yy < 16) ? 2 * (xx + yy + 2) : 0);
            u.at(xx, yy) = uu;
            v.at(xx, yy) = static_cast<std::uint8_t>(255 - uu);
        }
}

// A trivial prediction wall stub for the emission-equivalence test: copy the
// reference planes at the block origin (MV = 0, EIGHTAP_REGULAR) - enough to
// make the forced and forced-equivalent searched calls produce the same
// residual/recon/coeff chains so the symbol blocks compare directly.
void copyPredStub(const pipeline::cl::ClEdCtx& ed, const pipeline::cl::InterPredictionArgs& a,
                  pipeline::NeighborArrayUnit*, pipeline::NeighborArrayUnit*,
                  pipeline::NeighborArrayUnit*, std::uint8_t* ry, std::uint32_t rys,
                  std::uint8_t* ru, std::uint32_t rus, std::uint8_t* rv, std::uint32_t rvs) {
    (void)ed;
    const int px = (int)a.blk_org_x, py = (int)a.blk_org_y;
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c)
            ry[(std::size_t)(py + r) * rys + px + c] =
                a.ref_pic_l0[(std::size_t)(py + r) * a.ref_l0_stride + px + c];
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) {
            ru[(std::size_t)r * rus + c] = a.ref_pic_u[(std::size_t)r * a.ref_u_stride + c];
            rv[(std::size_t)r * rvs + c] = a.ref_pic_v[(std::size_t)r * a.ref_v_stride + c];
        }
}

struct EmitOut {
    std::vector<unsigned char> tile;
    std::uint32_t size{0};
    std::int32_t cY[4096]{};
    std::int32_t cU[1024]{};
    std::int32_t cV[1024]{};
    std::uint16_t eY[1]{};
    std::uint16_t eU[1]{};
    std::uint16_t eV[1]{};
};

pipeline::cl::ClBlk forcedEquivBlk() {
    pipeline::cl::ClBlk blk{};
    blk.block_mi.mode = l16_rdo::NEARESTMV;
    blk.block_mi.ref_frame[0] = 1;
    blk.block_mi.ref_frame[1] = -1;
    blk.block_mi.mv[0][0] = 0;
    blk.block_mi.mv[0][1] = 0;
    blk.block_mi.interp_filters = 0;
    blk.block_mi.motion_mode = 0;
    blk.predmv[0].x = 0;
    blk.predmv[0].y = 0;
    blk.drl_index = 0;
    blk.inter_mode_ctx = 0;
    blk.qindex = (std::uint8_t)kCellQindex;
    return blk;
}

TEST_CASE("P2-10 searched emission: forced-equivalent decision == forced tile; NEWMV writes the mv symbols") {
    pixels::Plane src0Y{64, 64, 8}, src0U{32, 32, 8}, src0V{32, 32, 8};
    fillCs4(src0Y, src0U, src0V);
    pixels::Plane refY{64, 64, 8}, refU{32, 32, 8}, refV{32, 32, 8};
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            refY.at(x, y) = (std::uint8_t)((y < 32) ? ((x + y + 5) & 255) : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            refU.at(x, y) = (std::uint8_t)((x * 3 + y * 5) & 255);
            refV.at(x, y) = (std::uint8_t)(255 - refU.at(x, y));
        }

    EmitOut forced, searchedForced, searchedNew;
    auto runOne = [&](EmitOut& out, const pipeline::cl::ClBlk* searched) {
        out.tile.assign(32768, 0);
        entropy::AomWriter w{};
        w.ec.buf = out.tile.data();
        entropy::EcFrameContext fc;
        entropy::DcSignLevelCoeffNa naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        pixels::Plane rY{64, 64, 8}, rU{32, 32, 8}, rV{32, 32, 8};
        pipeline::encodeFrameInterQ(src0Y, src0U, src0V, refY, refU, refV, rY, rU, rV, out.cY,
                                    out.cU, out.cV, out.eY, out.eU, out.eV, kCellQindex, &w, &fc,
                                    &naY, &naU, &naV, &copyPredStub, 64, searched);
        out.size = w.pos;
    };
    runOne(forced, nullptr);
    const pipeline::cl::ClBlk equiv = forcedEquivBlk();
    runOne(searchedForced, &equiv);
    REQUIRE(forced.size > 0);
    CHECK(searchedForced.size == forced.size);
    CHECK(std::memcmp(searchedForced.tile.data(), forced.tile.data(), forced.size) == 0);
    CHECK(std::memcmp(searchedForced.cY, forced.cY, sizeof(forced.cY)) == 0);
    CHECK(std::memcmp(searchedForced.cU, forced.cU, sizeof(forced.cU)) == 0);
    CHECK(std::memcmp(searchedForced.cV, forced.cV, sizeof(forced.cV)) == 0);
    CHECK(searchedForced.eY[0] == forced.eY[0]);
    CHECK(searchedForced.eU[0] == forced.eU[0]);
    CHECK(searchedForced.eV[0] == forced.eV[0]);

    // NEWMV (mv 8, predmv 0): the stub prediction is still the origin copy, so
    // the recon/coeff chains stay identical; the symbol block differs
    // (newmv=0 + the MV joint/class symbols for diff 8 instead of NEARESTMV's
    // newmv=1/zeromv=1/refmv=0) and is longer.
    pipeline::cl::ClBlk newBlk = forcedEquivBlk();
    newBlk.block_mi.mode = l16_rdo::NEWMV;
    newBlk.block_mi.mv[0][0] = 8;
    runOne(searchedNew, &newBlk);
    REQUIRE(searchedNew.size > 0);
    const std::size_t n = std::min(searchedNew.size, forced.size);
    CHECK(std::memcmp(searchedNew.tile.data(), forced.tile.data(), n) != 0);
    // The first divergence is in the mode/MV symbol block near the start
    // (partition/skip/is_inter/ref-frames symbols precede it); the coefficient
    // chains below are the same values (recon/coeff equality above).
    std::size_t firstDiff = 0;
    while (firstDiff < n && searchedNew.tile[firstDiff] == forced.tile[firstDiff]) ++firstDiff;
    CHECK(firstDiff < 8);
    CHECK(std::memcmp(searchedNew.cY, forced.cY, sizeof(forced.cY)) == 0);
    CHECK(std::memcmp(searchedNew.cU, forced.cU, sizeof(forced.cU)) == 0);
    CHECK(std::memcmp(searchedNew.cV, forced.cV, sizeof(forced.cV)) == 0);
}

}  // namespace
