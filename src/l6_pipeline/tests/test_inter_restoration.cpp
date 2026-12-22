// CDEF-4d R9: the inter walk (encodeFrameInterQ) emits loop restoration when a
// KeyframeRestorationState is threaded in, mirroring the keyframe walk's hook
// (pipeline.cpp:3100-3102). The emission is the restoration block of
// svt_aom_write_modes_sb (entropy_coding.c:5440-:5463), written BEFORE the
// partition/mode symbols, once per top-level 64x64 SB. rst == nullptr must
// keep the forced-inter emission byte-identical to the pre-R9 walk.
#include <doctest.h>

#include <restoration.h>
#include <header_symbols.h>
#include <restoration_wiring.h>
#include <restoration_emission.h>

#include <pipeline.h>  // rate_est.h macros after the l10/l7 enumerators
#include <coding_loop_driver.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace cl = pipeline::cl;

namespace {

// The forced copy prediction wall (reference copy; the L6-side stand-in for
// the l19 a1 adapter, like test_fs3_emission's callable).
void forcedInterRefCopyCallable(const cl::ClEdCtx& ed, const cl::InterPredictionArgs& a,
                                cl::NeighborArrayUnit*, cl::NeighborArrayUnit*,
                                cl::NeighborArrayUnit*, std::uint8_t* recon_y,
                                std::uint32_t recon_y_stride, std::uint8_t* recon_u,
                                std::uint32_t recon_u_stride, std::uint8_t* recon_v,
                                std::uint32_t recon_v_stride) {
    const std::uint32_t cx = ((a.blk_org_x >> 3) << 3) >> 1;
    const std::uint32_t cy = ((a.blk_org_y >> 3) << 3) >> 1;
    for (std::uint32_t y = 0; y < ed.bheight; ++y)
        for (std::uint32_t x = 0; x < ed.bwidth; ++x)
            recon_y[(a.blk_org_y + y) * recon_y_stride + a.blk_org_x + x] =
                a.ref_pic_l0[(a.blk_org_y + y) * a.ref_l0_stride + a.blk_org_x + x];
    for (std::uint32_t y = 0; y < ed.bheight_uv; ++y)
        for (std::uint32_t x = 0; x < ed.bwidth_uv; ++x) {
            recon_u[(cy + y) * recon_u_stride + cx + x] =
                a.ref_pic_u[(cy + y) * a.ref_u_stride + cx + x];
            recon_v[(cy + y) * recon_v_stride + cx + x] =
                a.ref_pic_v[(cy + y) * a.ref_v_stride + cx + x];
        }
}

static std::int32_t miSizeFlat(int, std::int32_t) { return 16; }

}  // namespace

TEST_CASE("inter walk emits loop restoration when the state is active") {
    namespace R = l10_filters::restoration;
    pixels::Plane srcY(64, 64, 8), srcU(32, 32, 8), srcV(32, 32, 8);
    pixels::Plane refY(64, 64, 8), refU(32, 32, 8), refV(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            srcY.at(x, y) = static_cast<std::uint8_t>((y < 32) ? (x + y + 1) : 0);
            refY.at(x, y) = static_cast<std::uint8_t>((x * 7 + y * 3) & 0xFF);
        }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            srcU.at(x, y) = static_cast<std::uint8_t>((y < 16) ? 2 * (x + y + 2) : 0);
            srcV.at(x, y) = static_cast<std::uint8_t>(255 - srcU.at(x, y));
            refU.at(x, y) = static_cast<std::uint8_t>((x + y + 1) & 0xFF);
            refV.at(x, y) = static_cast<std::uint8_t>((x - y + 17) & 0xFF);
        }

    // The restoration state: luma WIENER, a single 64-pixel unit.
    R::SaverCm cm{};
    cm.frameWidth = 64;
    cm.frameHeight = 64;
    cm.superresUpscaledWidth = 64;
    cm.superresDenominator = 0;
    cm.subsamplingX = 1;
    cm.subsamplingY = 1;
    cm.bitDepth = 8;
    cm.useHighbd = 0;
    R::RestorationInfo rsi[3]{};
    rsi[0].restorationUnitSize = 64;
    rsi[0].unitsPerTile = 1;
    rsi[0].horzUnitsPerTile = 1;
    rsi[0].vertUnitsPerTile = 1;
    rsi[0].frameRestorationType = R::RESTORE_WIENER;
    entropy::RestorationUnitInfo units[1]{};
    units[0].restoration_type = entropy::HD_RESTORE_WIENER;
    units[0].wiener_info.vfilter[0] = 3;
    units[0].wiener_info.vfilter[1] = -2;
    units[0].wiener_info.hfilter[0] = 5;
    const entropy::RestorationUnitInfo* ui[3] = {&units[0], nullptr, nullptr};

    std::int32_t cY[4096] = {0}, cU[1024] = {0}, cV[1024] = {0};
    std::uint16_t eobY[1] = {0}, eobU[1] = {0}, eobV[1] = {0};

    // Encode twice with identical sources/frames: with and without rst.
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<std::uint8_t> tileWith(32768, 0), tileWithout(32768, 0);

    entropy::AomWriter wA{};
    wA.ec.buf = tileWith.data();
    entropy::EcFrameContext fcA{};
    entropy::DcSignLevelCoeffNa naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    entropy::RestorationRunningRefs refs{};
    entropy::resetLoopRestoration(&refs);
    pipeline::KeyframeRestorationState rst{&cm, rsi, ui, &refs, &miSizeFlat};
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, refY, refU, refV, rY, rU, rV, cY, cU, cV,
                               eobY, eobU, eobV, 100, &wA, &fcA, &naY, &naU, &naV,
                               &forcedInterRefCopyCallable, 64, nullptr, nullptr, 0,
                               nullptr, nullptr, nullptr, nullptr, 0, 0, 0, false, &rst);

    pixels::Plane rY0(64, 64, 8), rU0(32, 32, 8), rV0(32, 32, 8);
    entropy::AomWriter wB{};
    wB.ec.buf = tileWithout.data();
    entropy::EcFrameContext fcB{};
    entropy::DcSignLevelCoeffNa naY0, naU0, naV0;
    std::memset(&naY0, 0xFF, sizeof(naY0));
    std::memset(&naU0, 0xFF, sizeof(naU0));
    std::memset(&naV0, 0xFF, sizeof(naV0));
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, refY, refU, refV, rY0, rU0, rV0, cY, cU, cV,
                               eobY, eobU, eobV, 100, &wB, &fcB, &naY0, &naU0, &naV0,
                               &forcedInterRefCopyCallable, 64, nullptr, nullptr, 0,
                               nullptr, nullptr, nullptr, nullptr, 0, 0, 0, false, nullptr);

    // The restored emission is longer (the restoration coefficients are
    // written before the partition symbol) - same sources, same CDF init.
    std::printf("wA.pos=%u wB.pos=%u\n", (unsigned)wA.pos, (unsigned)wB.pos);
    CHECK(wA.pos > wB.pos);
    CHECK(wA.pos > 0);
}
