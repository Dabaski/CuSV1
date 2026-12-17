// FS3: the per-size emission walk (4x4/8x8/32x32) bit-exact vs the FS2 gate
// lines. Single-TU SxS frames with the FS2 fixture (the top-half ramp);
// the production encodeFrameAuto*Q loops emit the full per-block symbol
// walk [partition iff read][skip=0][kf][FI iff][tokens] and the tile bytes
// must equal fs2S_bytes.
#include <doctest.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include <pipeline.h>
#include <inter_emission.h>
#include <entropy.h>
#include <coding_loop_driver.h>

namespace cl = pipeline::cl;

namespace {

// the gate-line loader: loadGate("fs24_bytes ") -> the line's ints
// cap: fs264_coeffs = 4096 values + the count
struct Fs2Line {
    int n = 0;
    long long v[4200];
};

Fs2Line loadGate(const char* tag, int base = 10) {
    Fs2Line out;
    FILE* f = nullptr;
    // derive the repo root from __FILE__ (the CWD under ctest differs per
    // target; the l8 test precedent, test_bitstream.cpp tuFilePath)
    static const std::string gatePath = []() {
        const std::string f = __FILE__;
        std::string dir = f.substr(0, f.find_last_of("/\\") + 1);
        // src/l6_pipeline/tests/ -> repo root (3 up)
        for (int k = 0; k < 4; ++k) dir = dir.substr(0, dir.find_last_of("/\\"));
        return dir + "/tools/golden_gen/expected_primitives.txt";
    }();
    fopen_s(&f, gatePath.c_str(), "r");
    if (!f) {
        fprintf(stderr, "FS3 loader: gate file NOT FOUND: %s\n", gatePath.c_str());
        return out;
    }
    char line[16384];
    const size_t tlen = strlen(tag);
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, tag, tlen) == 0) {
            char* p = line + tlen;
            char* ctx = nullptr;
            char* tok = strtok_s(p, " \t\r\n", &ctx);
            while (tok) {
                if (out.n < 4200) out.v[out.n++] = strtoll(tok, nullptr, base);
                tok = strtok_s(nullptr, " \t\r\n", &ctx);
            }
            break;
        }
    }
    fclose(f);
    if (out.n == 0) fprintf(stderr, "FS3 loader: tag [%s] not matched (file opened)\n", tag);
    return out;
}

}  // namespace

TEST_CASE("FS3: per-size emission walk bit-exact vs the FS2 gate lines (4x4/8x8/32x32/64x64)") {
    struct Geo {
        int S;
        const char* tag;      // "fs24" etc
    };
    const Geo geos[4] = {
        {4, "fs24"},
        {8, "fs28"},
        {32, "fs232"},
        {64, "fs264"},
    };

    for (int g = 0; g < 4; ++g) {
        const int S = geos[g].S;
        const int n = S * S;

        pixels::Plane plane(S, S, 4);
        pixels::Plane recon(S, S, 4);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x)
                plane.at(x, y) = static_cast<std::uint8_t>((y < S / 2) ? (4 * (x + y + 1)) : 0);

        std::int32_t coeffs[4096] = {0};
        std::uint8_t modes[1] = {0};
        entropy::EcFrameContext fc;
        entropy::AomWriter w{};
        unsigned char tileBuf[1024];
        memset(tileBuf, 0, sizeof(tileBuf));
        w.ec.buf = tileBuf;
        entropy::DcSignLevelCoeffNa na;
        memset(&na, 0xFF, sizeof(na));

        if (S == 4) {
            pipeline::encodeFrameAuto4x4Q(plane, recon, coeffs, modes, 100,
                                          &w, &fc, &na);
        } else if (S == 8) {
            pipeline::encodeFrameAuto8x8Q(plane, recon, coeffs, modes, 100,
                                          &w, &fc, &na);
        } else if (S == 32) {
            pipeline::encodeFrameAuto32x32Q(plane, recon, coeffs, modes, 100,
                                            &w, &fc, &na);
        } else {
            pipeline::encodeFrameAuto64x64Q(plane, recon, coeffs, modes, 100,
                                            &w, &fc, &na);
        }

        // the modes vs fs2S_modes
        char tag[40];
        snprintf(tag, sizeof(tag), "%s_modes", geos[g].tag);
        const Fs2Line wantM = loadGate(tag);
        REQUIRE(wantM.n == 1);
        CHECK((int)modes[0] == (int)wantM.v[0]);

        // the bytes vs fs2S_bytes
        snprintf(tag, sizeof(tag), "%s_bytes ", geos[g].tag);
        const Fs2Line wantB = loadGate(tag, 16);
        REQUIRE(wantB.n == 1 + (int)w.pos);  // the first value = the byte count
        for (int i = 0; i < (int)w.pos; ++i)
            CHECK((int)tileBuf[i] == (int)wantB.v[1 + i]);

        // the coeffs vs fs2S_coeffs
        snprintf(tag, sizeof(tag), "%s_coeffs", geos[g].tag);
        const Fs2Line wantC = loadGate(tag);
        REQUIRE(wantC.n == n);
        for (int i = 0; i < n; ++i) CHECK(coeffs[i] == (std::int32_t)wantC.v[i]);

        // the recon vs fs2S_recon
        snprintf(tag, sizeof(tag), "%s_recon", geos[g].tag);
        const Fs2Line wantR = loadGate(tag);
        REQUIRE(wantR.n == n);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x)
                CHECK((int)recon.at(x, y) == (int)wantR.v[y * S + x]);
    }
}

TEST_CASE("FS5: 2x2 grid of 32x32 at 64x64 matches the fs5g32 gate (running partition ctxs)") {
    // The grid fixture: the fs2 64x64 fixture on a 64x64 frame, 2x2 raster of
    // 32x32 blocks, q100. The gate (svtd_fs5_grid_drive) emits the RUNNING
    // partition contexts (ecpart_update_ctx after each coded block) and the
    // running coefficient NA (mi-unit bookkeeping). RED slice: the production
    // loop still emits a fresh INVALID partition ctx per block and passes
    // pixel-based mi args to writeBlockCoeffs - the walk must diverge at
    // block 2+.
    const int S = 64;
    const int n = S * S;

    pixels::Plane plane(S, S, 4);
    pixels::Plane recon(S, S, 4);
    for (int y = 0; y < S; ++y)
        for (int x = 0; x < S; ++x)
            plane.at(x, y) = static_cast<std::uint8_t>((y < S / 2) ? (4 * (x + y + 1)) : 0);

    std::int32_t coeffs[4096] = {0};
    std::uint8_t modes[4] = {0};
    entropy::EcFrameContext fc;
    entropy::AomWriter w{};
    unsigned char tileBuf[1024];
    memset(tileBuf, 0, sizeof(tileBuf));
    w.ec.buf = tileBuf;
    entropy::DcSignLevelCoeffNa na;
    memset(&na, 0xFF, sizeof(na));

    pipeline::encodeFrameAuto32x32Q(plane, recon, coeffs, modes, 100,
                                    &w, &fc, &na);

    const Fs2Line wantM = loadGate("fs5g32_modes");
    REQUIRE(wantM.n == 4);
    for (int b = 0; b < 4; ++b) CHECK((int)modes[b] == (int)wantM.v[b]);

    const Fs2Line wantB = loadGate("fs5g32_bytes ", 16);
    REQUIRE(wantB.n == 1 + (int)w.pos);
    for (int i = 0; i < (int)w.pos; ++i)
        CHECK((int)tileBuf[i] == (int)wantB.v[1 + i]);

    const Fs2Line wantC = loadGate("fs5g32_coeffs");
    REQUIRE(wantC.n == 4096);
    for (int i = 0; i < 4096; ++i) CHECK(coeffs[i] == (std::int32_t)wantC.v[i]);

    const Fs2Line wantR = loadGate("fs5g32_recon");
    REQUIRE(wantR.n == n);
    for (int y = 0; y < S; ++y)
        for (int x = 0; x < S; ++x)
            CHECK((int)recon.at(x, y) == (int)wantR.v[y * S + x]);
}

// ---------------------------------------------------------------------------
// M1-a4b: the forced inter emission walk (single 64x64 leaf). Frame 0 is the
// CS4 S=32 (c32) keyframe walk; frame 1 is pipeline::encodeFrameInterQ with
// the forced decision LAST/NEARESTMV/MV=(0,0)/skip=0 and the frame-0 recon as
// the reference. l6 cannot link l19, so this test binds a test-side forced
// ref-copy callable (MV=0 EIGHTTAP_REGULAR prediction = the reference copy)
// and records its arguments; the l19 driver test and the decode gate prove
// the real a1 adapter path. The gate is the generator's independent walk:
// inter64_tile, inter64_eobs, inter64_recon_y/u/v.
// ---------------------------------------------------------------------------
namespace {

struct InterCapture {
    int calls;
    cl::InterPredictionArgs a;
    cl::ClEdCtx ed;
    cl::ClBlk blk;
    // M1-a4c: per-call leaf origin + mb edges (the 2x2 walk calls the wall four
    // times, one per 32x32 leaf, in Z-order).
    int orgX[8];
    int orgY[8];
    int mbLeft[8];
    int mbRight[8];
    int mbTop[8];
    int mbBottom[8];
};
InterCapture g_interCap;

void interRefCopyCallable(const cl::ClEdCtx& ed, const cl::InterPredictionArgs& a,
                          cl::NeighborArrayUnit*, cl::NeighborArrayUnit*,
                          cl::NeighborArrayUnit*, std::uint8_t* recon_y,
                          std::uint32_t recon_y_stride, std::uint8_t* recon_u,
                          std::uint32_t recon_u_stride, std::uint8_t* recon_v,
                          std::uint32_t recon_v_stride) {
    const int ci = g_interCap.calls;
    if (ci < 8) {
        g_interCap.orgX[ci] = (int)a.blk_org_x;
        g_interCap.orgY[ci] = (int)a.blk_org_y;
        g_interCap.mbLeft[ci] = (int)a.mb_to_left_edge;
        g_interCap.mbRight[ci] = (int)a.mb_to_right_edge;
        g_interCap.mbTop[ci] = (int)a.mb_to_top_edge;
        g_interCap.mbBottom[ci] = (int)a.mb_to_bottom_edge;
    }
    ++g_interCap.calls;
    g_interCap.a = a;
    g_interCap.ed = ed;
    g_interCap.blk = *a.blk;
    // forced MV=0 EIGHTTAP_REGULAR prediction = reference copy at the block
    // origin; chroma at the ROUND_UV origin (definitions.h:327: ((x>>3)<<3)),
    // halved for 4:2:0 (the a3c4 chroma contract).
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

}  // namespace

TEST_CASE("inter64: the forced inter emission walk matches the inter64 gate tile/recon") {
    pixels::Plane srcY(64, 64, 8), srcU(32, 32, 8), srcV(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY.at(x, y) = static_cast<std::uint8_t>((y < 32) ? (x + y + 1) : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const std::uint8_t u = static_cast<std::uint8_t>((y < 16) ? 2 * (x + y + 2) : 0);
            srcU.at(x, y) = u;
            srcV.at(x, y) = static_cast<std::uint8_t>(255 - u);
        }

    // Frame 0: the CS4 S=32 (c32) keyframe walk; its recon is frame 1's ref.
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    static std::int32_t c0Y[4096], c0U[1024], c0V[1024];
    static std::uint8_t m0Y[64], m0U[64], m0V[64];
    static std::uint16_t e0Y[64], e0U[64], e0V[64];
    memset(c0Y, 0, sizeof(c0Y)); memset(c0U, 0, sizeof(c0U)); memset(c0V, 0, sizeof(c0V));
    memset(m0Y, 0, sizeof(m0Y)); memset(m0U, 0, sizeof(m0U)); memset(m0V, 0, sizeof(m0V));
    memset(e0Y, 0, sizeof(e0Y)); memset(e0U, 0, sizeof(e0U)); memset(e0V, 0, sizeof(e0V));
    entropy::AomWriter w0{};
    static unsigned char tile0[32768];
    memset(tile0, 0, sizeof(tile0));
    w0.ec.buf = tile0;
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa naY0, naU0, naV0;
    memset(&naY0, 0xFF, sizeof(naY0)); memset(&naU0, 0xFF, sizeof(naU0)); memset(&naV0, 0xFF, sizeof(naV0));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y, c0U, c0V,
                                 m0Y, m0U, m0V, e0Y, e0U, e0V, 100, 64, &w0, &fc0, &naY0,
                                 &naU0, &naV0);

    // Frame 1: forced inter; reference = frame-0 recon.
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    static std::int32_t c1Y[4096], c1U[1024], c1V[1024];
    static std::uint16_t e1Y[1], e1U[1], e1V[1];
    memset(c1Y, 0, sizeof(c1Y)); memset(c1U, 0, sizeof(c1U)); memset(c1V, 0, sizeof(c1V));
    e1Y[0] = 0; e1U[0] = 0; e1V[0] = 0;
    entropy::AomWriter w1{};
    static unsigned char tile1[32768];
    memset(tile1, 0, sizeof(tile1));
    w1.ec.buf = tile1;
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa naY1, naU1, naV1;
    memset(&naY1, 0xFF, sizeof(naY1)); memset(&naU1, 0xFF, sizeof(naU1)); memset(&naV1, 0xFF, sizeof(naV1));
    g_interCap = InterCapture();
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, f0Y, f0U, f0V, rY, rU, rV, c1Y, c1U, c1V,
                                e1Y, e1U, e1V, 100, &w1, &fc1, &naY1, &naU1, &naV1,
                                &interRefCopyCallable);

    // the tile bytes vs inter64_tile
    const Fs2Line wantTile = loadGate("inter64_tile ", 16);
    REQUIRE(wantTile.n == 1 + (int)w1.pos);
    for (int i = 0; i < (int)w1.pos; ++i) CHECK((int)tile1[i] == (int)wantTile.v[1 + i]);

    // the per-plane eobs vs inter64_eobs (luma, U, V)
    const Fs2Line wantE = loadGate("inter64_eobs");
    REQUIRE(wantE.n == 3);
    CHECK((int)e1Y[0] == (int)wantE.v[0]);
    CHECK((int)e1U[0] == (int)wantE.v[1]);
    CHECK((int)e1V[0] == (int)wantE.v[2]);

    // the recon planes vs inter64_recon_y/u/v
    const Fs2Line wantY = loadGate("inter64_recon_y");
    REQUIRE(wantY.n == 4096);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            CHECK((int)rY.at(x, y) == (int)wantY.v[y * 64 + x]);
    const Fs2Line wantU = loadGate("inter64_recon_u");
    const Fs2Line wantV = loadGate("inter64_recon_v");
    REQUIRE(wantU.n == 1024);
    REQUIRE(wantV.n == 1024);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            CHECK((int)rU.at(x, y) == (int)wantU.v[y * 32 + x]);
            CHECK((int)rV.at(x, y) == (int)wantV.v[y * 32 + x]);
        }

    // the forced-prediction contract handed to the callable (a4b scope: MV=0,
    // LAST, block origin (0,0), 4:2:0 chroma ROUND_UV origin, full mask)
    REQUIRE(g_interCap.calls == 1);
    CHECK(g_interCap.blk.block_mi.mode == l16_rdo::NEARESTMV);
    CHECK(g_interCap.blk.block_mi.ref_frame[0] == 1);   // LAST_FRAME (definitions.h:1360)
    CHECK(g_interCap.blk.block_mi.ref_frame[1] == -1);  // NONE_FRAME (definitions.h:1358)
    CHECK(g_interCap.blk.block_mi.mv[0][0] == 0);
    CHECK(g_interCap.blk.block_mi.mv[0][1] == 0);
    CHECK(g_interCap.blk.block_mi.skip == 0);
    CHECK(g_interCap.blk.block_mi.skip_mode == 0);
    CHECK(g_interCap.blk.block_mi.use_intrabc == 0);
    CHECK(g_interCap.blk.block_mi.interp_filters == 0);  // EIGHTTAP_REGULAR pack
    CHECK(g_interCap.ed.blk_org_x == 0);
    CHECK(g_interCap.ed.blk_org_y == 0);
    CHECK(g_interCap.ed.bwidth == 64);
    CHECK(g_interCap.ed.bheight == 64);
    CHECK(g_interCap.ed.bwidth_uv == 32);
    CHECK(g_interCap.ed.bheight_uv == 32);
    CHECK(g_interCap.a.blk_org_x == 0);
    CHECK(g_interCap.a.blk_org_y == 0);
    CHECK(g_interCap.a.component_mask == cl::kPictureBufferDescFullMask);  // 1|2 = 3 (Luma|Chroma)
    CHECK(g_interCap.a.subsampling_x == 1);
    CHECK(g_interCap.a.subsampling_y == 1);
    CHECK(g_interCap.a.frame_width == 64);
    CHECK(g_interCap.a.frame_height == 64);
    CHECK(g_interCap.a.super_block_size == 64);
    CHECK(g_interCap.a.mb_to_left_edge == 0);
    CHECK(g_interCap.a.mb_to_right_edge == 0);
    CHECK(g_interCap.a.mb_to_top_edge == 0);
    CHECK(g_interCap.a.mb_to_bottom_edge == 0);
    CHECK(g_interCap.a.ref_pic_l0 == &f0Y.at(0, 0));
    CHECK(g_interCap.a.ref_l0_stride == static_cast<std::uint32_t>(f0Y.stride()));
    CHECK(g_interCap.a.ref_pic_u == &f0U.at(0, 0));
    CHECK(g_interCap.a.ref_u_stride == static_cast<std::uint32_t>(f0U.stride()));
    CHECK(g_interCap.a.ref_pic_v == &f0V.at(0, 0));
    CHECK(g_interCap.a.ref_v_stride == static_cast<std::uint32_t>(f0V.stride()));
    // chroma ROUND_UV origin at block origin (0,0): roundUv(0)>>1 == 0; the
    // non-zero-origin ROUND_UV origins (a4c 2x2 32x32) are the a3c4/a4c gate.
    CHECK((((g_interCap.a.blk_org_x >> 3) << 3) >> 1) == 0);
    CHECK((((g_interCap.a.blk_org_y >> 3) << 3) >> 1) == 0);
}

// ---------------------------------------------------------------------------
// M1-a4c: the 2x2-of-32x32 forced inter emission walk. Frame 0 is the CS4 S=16
// (c16) keyframe walk (lumaB = 32; recon = ecs416_recon_y/u/v); frame 1 is
// pipeline::encodeFrameInterQ with lumaB = 32: root PARTITION_SPLIT + four
// 32x32 NONE leaves in Z-order, extent-filled neighbor grid (mode_ctx
// 0/51/51/85; single-ref ctx 1/2/2/2), luma TX_32X32 with the inter tx-type
// symbol on inter_ext_tx_cdf[3][TX_32X32], U/V TX_16X16 DCT_DCT at the
// ROUND_UV origins (16,0)/(0,16)/(16,16). The gate is the generator's
// independent walk: inter2x2_tile/eobs/recon_y/u/v. The l6 read-back helper
// (verifyForcedInter2x2Tile, in inter_emission.cpp because this TU cannot
// include inter_symbols.h) re-decodes the tile through l7 readers and checks
// the writer's EcFrameContext/InterFc CDF state.
// ---------------------------------------------------------------------------
TEST_CASE("inter2x2: the forced 2x2 32x32 inter emission walk matches the gate") {
    pixels::Plane srcY(64, 64, 8), srcU(32, 32, 8), srcV(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY.at(x, y) = static_cast<std::uint8_t>((y < 32) ? (x + y + 1) : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const std::uint8_t u = static_cast<std::uint8_t>((y < 16) ? 2 * (x + y + 2) : 0);
            srcU.at(x, y) = u;
            srcV.at(x, y) = static_cast<std::uint8_t>(255 - u);
        }

    // Frame 0: the CS4 S=16 (c16 / lumaB=32) keyframe walk; its recon is
    // frame 1's reference. Assert the ecs416 gate FIRST.
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    static std::int32_t c0Y[4096], c0U[1024], c0V[1024];
    static std::uint8_t m0Y[64], m0U[64], m0V[64];
    static std::uint16_t e0Y[64], e0U[64], e0V[64];
    memset(c0Y, 0, sizeof(c0Y)); memset(c0U, 0, sizeof(c0U)); memset(c0V, 0, sizeof(c0V));
    memset(m0Y, 0, sizeof(m0Y)); memset(m0U, 0, sizeof(m0U)); memset(m0V, 0, sizeof(m0V));
    memset(e0Y, 0, sizeof(e0Y)); memset(e0U, 0, sizeof(e0U)); memset(e0V, 0, sizeof(e0V));
    entropy::AomWriter w0{};
    static unsigned char tile0[32768];
    memset(tile0, 0, sizeof(tile0));
    w0.ec.buf = tile0;
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa naY0, naU0, naV0;
    memset(&naY0, 0xFF, sizeof(naY0)); memset(&naU0, 0xFF, sizeof(naU0)); memset(&naV0, 0xFF, sizeof(naV0));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y, c0U, c0V,
                                 m0Y, m0U, m0V, e0Y, e0U, e0V, 100, 32, &w0, &fc0, &naY0,
                                 &naU0, &naV0);
    {
        const Fs2Line wantT = loadGate("ecs416_bytes ", 16);
        REQUIRE(wantT.n == 1 + (int)w0.pos);
        for (int i = 0; i < (int)w0.pos; ++i) CHECK((int)tile0[i] == (int)wantT.v[1 + i]);
        const Fs2Line wantY = loadGate("ecs416_recon_y");
        const Fs2Line wantU = loadGate("ecs416_recon_u");
        const Fs2Line wantV = loadGate("ecs416_recon_v");
        REQUIRE(wantY.n == 4096);
        REQUIRE(wantU.n == 1024);
        REQUIRE(wantV.n == 1024);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                CHECK((int)f0Y.at(x, y) == (int)wantY.v[y * 64 + x]);
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                CHECK((int)f0U.at(x, y) == (int)wantU.v[y * 32 + x]);
                CHECK((int)f0V.at(x, y) == (int)wantV.v[y * 32 + x]);
            }
    }

    // Frame 1: forced inter 2x2 32x32; reference = frame-0 recon.
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    static std::int32_t c1Y[4096], c1U[1024], c1V[1024];
    static std::uint16_t e1Y[4], e1U[4], e1V[4];
    memset(c1Y, 0, sizeof(c1Y)); memset(c1U, 0, sizeof(c1U)); memset(c1V, 0, sizeof(c1V));
    memset(e1Y, 0, sizeof(e1Y)); memset(e1U, 0, sizeof(e1U)); memset(e1V, 0, sizeof(e1V));
    entropy::AomWriter w1{};
    static unsigned char tile1[32768];
    memset(tile1, 0, sizeof(tile1));
    w1.ec.buf = tile1;
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa naY1, naU1, naV1;
    memset(&naY1, 0xFF, sizeof(naY1)); memset(&naU1, 0xFF, sizeof(naU1)); memset(&naV1, 0xFF, sizeof(naV1));
    g_interCap = InterCapture();
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, f0Y, f0U, f0V, rY, rU, rV, c1Y, c1U, c1V,
                                e1Y, e1U, e1V, 100, &w1, &fc1, &naY1, &naU1, &naV1,
                                &interRefCopyCallable, 32);

    // the tile bytes vs inter2x2_tile
    const Fs2Line wantTile = loadGate("inter2x2_tile ", 16);
    REQUIRE(wantTile.n == 1 + (int)w1.pos);
    for (int i = 0; i < (int)w1.pos; ++i) CHECK((int)tile1[i] == (int)wantTile.v[1 + i]);

    // the per-leaf eobs vs inter2x2_eobs (12 values: luma,U,V per raster leaf)
    const Fs2Line wantE = loadGate("inter2x2_eobs");
    REQUIRE(wantE.n == 12);
    for (int b = 0; b < 4; ++b) {
        CHECK((int)e1Y[b] == (int)wantE.v[3 * b + 0]);
        CHECK((int)e1U[b] == (int)wantE.v[3 * b + 1]);
        CHECK((int)e1V[b] == (int)wantE.v[3 * b + 2]);
    }

    // the recon planes vs inter2x2_recon_y/u/v
    const Fs2Line wantY = loadGate("inter2x2_recon_y");
    const Fs2Line wantU = loadGate("inter2x2_recon_u");
    const Fs2Line wantV = loadGate("inter2x2_recon_v");
    REQUIRE(wantY.n == 4096);
    REQUIRE(wantU.n == 1024);
    REQUIRE(wantV.n == 1024);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            CHECK((int)rY.at(x, y) == (int)wantY.v[y * 64 + x]);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            CHECK((int)rU.at(x, y) == (int)wantU.v[y * 32 + x]);
            CHECK((int)rV.at(x, y) == (int)wantV.v[y * 32 + x]);
        }

    // the forced-prediction contract handed to the callable per leaf: four
    // calls in Z-order TL (0,0), TR (32,0), BL (0,32), BR (32,32); 32x32 luma,
    // 16x16 UV at the ROUND_UV origin, true mb edges (a3c1/a3c4 contract).
    REQUIRE(g_interCap.calls == 4);
    static const int wantOrgX[4] = {0, 32, 0, 32};
    static const int wantOrgY[4] = {0, 0, 32, 32};
    static const int wantLeft[4] = {0, -256, 0, -256};
    static const int wantRight[4] = {256, 0, 256, 0};
    static const int wantTop[4] = {0, 0, -256, -256};
    static const int wantBottom[4] = {256, 256, 0, 0};
    for (int i = 0; i < 4; ++i) {
        CHECK(g_interCap.orgX[i] == wantOrgX[i]);
        CHECK(g_interCap.orgY[i] == wantOrgY[i]);
        CHECK(g_interCap.mbLeft[i] == wantLeft[i]);
        CHECK(g_interCap.mbRight[i] == wantRight[i]);
        CHECK(g_interCap.mbTop[i] == wantTop[i]);
        CHECK(g_interCap.mbBottom[i] == wantBottom[i]);
    }
    CHECK(g_interCap.blk.block_mi.mode == l16_rdo::NEARESTMV);
    CHECK(g_interCap.blk.block_mi.ref_frame[0] == 1);   // LAST_FRAME
    CHECK(g_interCap.blk.block_mi.ref_frame[1] == -1);  // NONE_FRAME
    CHECK(g_interCap.blk.block_mi.mv[0][0] == 0);
    CHECK(g_interCap.blk.block_mi.mv[0][1] == 0);
    CHECK(g_interCap.blk.block_mi.skip == 0);
    CHECK(g_interCap.blk.block_mi.skip_mode == 0);
    CHECK(g_interCap.blk.block_mi.use_intrabc == 0);
    CHECK(g_interCap.blk.block_mi.interp_filters == 0);
    CHECK(g_interCap.ed.bsize == entropy::BLOCK_32X32);
    CHECK(g_interCap.ed.bwidth == 32);
    CHECK(g_interCap.ed.bheight == 32);
    CHECK(g_interCap.ed.bwidth_uv == 16);
    CHECK(g_interCap.ed.bheight_uv == 16);
    CHECK(g_interCap.ed.blk_org_x == 32);   // last call = BR
    CHECK(g_interCap.ed.blk_org_y == 32);
    CHECK(g_interCap.a.component_mask == cl::kPictureBufferDescFullMask);
    CHECK(g_interCap.a.subsampling_x == 1);
    CHECK(g_interCap.a.subsampling_y == 1);
    CHECK(g_interCap.a.frame_width == 64);
    CHECK(g_interCap.a.frame_height == 64);
    CHECK(g_interCap.a.super_block_size == 64);
    CHECK(g_interCap.a.mb_to_left_edge == -256);
    CHECK(g_interCap.a.mb_to_right_edge == 0);
    CHECK(g_interCap.a.mb_to_top_edge == -256);
    CHECK(g_interCap.a.mb_to_bottom_edge == 0);
    CHECK(g_interCap.a.ref_pic_l0 == &f0Y.at(0, 0));
    CHECK(g_interCap.a.ref_pic_u == &f0U.at(0, 0));
    CHECK(g_interCap.a.ref_pic_v == &f0V.at(0, 0));

    // the l6 read-back leg: re-decode the emitted tile through l7 readers on
    // fresh InterFc/EcFrameContext; contexts derived from the decoded neighbor
    // state, asserted equal to the design table, and the writer's CDF state
    // (partition/skip/coefficient/inter_ext_tx in fc, inter mode/ref in ifc)
    // must match the reader's.
    CHECK(pipeline::verifyForcedInter2x2Tile(tile1, static_cast<std::uint32_t>(w1.pos), &fc1) == 0);
}
