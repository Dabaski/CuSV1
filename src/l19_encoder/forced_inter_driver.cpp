// l19_encoder - the M1-a4b forced-inter 2-frame driver (see the header).
#include "forced_inter_driver.h"

#include <cstring>
#include <vector>

#include <bitstream.h>
#include <pipeline.h>
#include <inter_decision.h>

#include "inter_prediction_adapter.h"

namespace l19_encoder {

// P2-10b: edge-replicate a reconstructed reference plane into its padding
// (8 px) so inter prediction with non-zero MVs reads the frame edge, matching
// the decoder's border extension. The artifact-A cell's MV reaches 4 luma rows
// / 2 chroma rows above the frame; the P2 driver and the searched inter walk
// both require the reference planes extended this way (the l17 predictor
// clamps MVs only at the UMV-border limit, not at the frame edge).
static void extendBorders8(pixels::Plane& p) {
    const int w = p.width(), h = p.height();
    for (int y = 0; y < h; ++y)
        for (int k = 1; k <= 8; ++k) {
            p.at(-k, y) = p.at(0, y);
            p.at(w - 1 + k, y) = p.at(w - 1, y);
        }
    for (int x = -8; x < w + 8; ++x) {
        const int cx = x < 0 ? 0 : (x >= w ? w - 1 : x);
        for (int k = 1; k <= 8; ++k) {
            p.at(x, -k) = p.at(cx, 0);
            p.at(x, h - 1 + k) = p.at(cx, h - 1);
        }
    }
}
std::uint32_t encodeForcedInterFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                     const pixels::Plane& srcY, const pixels::Plane& srcU,
                                     const pixels::Plane& srcV) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    if (srcY.width() != 64 || srcY.height() != 64 || srcU.width() != 32 || srcU.height() != 32 ||
        srcV.width() != 32 || srcV.height() != 32) {
        return 0;
    }

    // Per-frame walk scratch (single leaf: one luma TU, one UV TU per plane).
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[1] = {0}, e1U[1] = {0}, e1V[1] = {0};

    // Frame-0 and frame-1 recon buffers. Frame 1's reference is the frame-0
    // recon produced by the keyframe walk (design section 3: no PicBufferDesc /
    // RefObject / l18 allocator for the first content-1:1 inter frame).
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);

    // The walk tile buffers (the l6 writer's worst-case extent).
    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    entropy::AomWriter w0{};
    w0.ec.buf = keyTile.data();
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa na0Y, na0U, na0V;
    std::memset(&na0Y, 0xFF, sizeof(na0Y));
    std::memset(&na0U, 0xFF, sizeof(na0U));
    std::memset(&na0V, 0xFF, sizeof(na0V));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y.data(), c0U.data(), c0V.data(), m0Y, m0U,
                                 m0V, e0Y, e0U, e0V, 100, 64, &w0, &fc0, &na0Y, &na0U,
                                 &na0V);
    if (w0.pos == 0 || w0.pos > keyTile.size()) return 0;

    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    // The real a1 adapter: the forced prediction wall path (MV=(0,0), LAST,
    // EIGHTTAP_REGULAR -> the reference copy at the frame origin; chroma at
    // the ROUND_UV origin).
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(),
                                c1V.data(), e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V,
                                &interPredictAdapter);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TD + SPS(multi) + OBU_FRAME(key, v3 header) + TD + OBU_FRAME(inter,
    // 88-bit header). The key tile is the CS4 c32 walk tile; the inter tile is
    // the forced inter64 walk tile.
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv3(tu.data(), keyTile.data(), w0.pos,
                                        interTile.data(), w1.pos, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

std::uint32_t encodeForcedInter2x2Frame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                        const pixels::Plane& srcY, const pixels::Plane& srcU,
                                        const pixels::Plane& srcV) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    if (srcY.width() != 64 || srcY.height() != 64 || srcU.width() != 32 || srcU.height() != 32 ||
        srcV.width() != 32 || srcV.height() != 32) {
        return 0;
    }

    // Per-frame walk scratch: 2x2 grid of 32x32 luma leaves (4 x 1024 coeffs)
    // and 16x16 UV leaves (4 x 256 coeffs); eobs per raster leaf.
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[64] = {0}, m0U[64] = {0}, m0V[64] = {0};
    std::uint16_t e0Y[64] = {0}, e0U[64] = {0}, e0V[64] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0}, e1U[4] = {0}, e1V[4] = {0};

    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);

    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4 S=16 (c16) keyframe walk, lumaB = 32 (the ecs416 walk).
    entropy::AomWriter w0{};
    w0.ec.buf = keyTile.data();
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa na0Y, na0U, na0V;
    std::memset(&na0Y, 0xFF, sizeof(na0Y));
    std::memset(&na0U, 0xFF, sizeof(na0U));
    std::memset(&na0V, 0xFF, sizeof(na0V));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y.data(), c0U.data(), c0V.data(), m0Y, m0U,
                                 m0V, e0Y, e0U, e0V, 100, 32, &w0, &fc0, &na0Y, &na0U,
                                 &na0V);
    if (w0.pos == 0 || w0.pos > keyTile.size()) return 0;

    // Frame 1: the 2x2 32x32 forced inter walk (lumaB = 32) with the real a1
    // adapter (MV=0 EIGHTTAP_REGULAR -> reference copy at each leaf origin;
    // chroma at the ROUND_UV origin) and frame 0's recon as the reference.
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(),
                                c1V.data(), e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V,
                                &interPredictAdapter, 32);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TD + SPS(multi) + OBU_FRAME(key ecs416, v3 header) + TD + OBU_FRAME(inter,
    // 88-bit header + the 2x2 walk tile).
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv3(tu.data(), keyTile.data(), w0.pos,
                                        interTile.data(), w1.pos, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-10b: artifact A - the searched-decision two-frame stream. See the header
// for the composition and the fixture.
std::uint32_t encodeSearchedInterFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                       const pixels::Plane& srcY, const pixels::Plane& srcU,
                                       const pixels::Plane& srcV) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    if (srcY.width() != 64 || srcY.height() != 64 || srcU.width() != 32 || srcU.height() != 32 ||
        srcV.width() != 32 || srcV.height() != 32) {
        return 0;
    }

    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[1] = {0}, e1U[1] = {0}, e1V[1] = {0};

    // Frame-0 recon + frame-1 recon; frame 1's reference is frame 0's recon.
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);

    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4 S=32 keyframe walk (lumaB 64, qindex 100).
    entropy::AomWriter w0{};
    w0.ec.buf = keyTile.data();
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa na0Y, na0U, na0V;
    std::memset(&na0Y, 0xFF, sizeof(na0Y));
    std::memset(&na0U, 0xFF, sizeof(na0U));
    std::memset(&na0V, 0xFF, sizeof(na0V));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y.data(), c0U.data(), c0V.data(), m0Y, m0U,
                                 m0V, e0Y, e0U, e0V, 100, 64, &w0, &fc0, &na0Y, &na0U,
                                 &na0V);
    if (w0.pos == 0 || w0.pos > keyTile.size()) return 0;

    // The reference planes are border-extended (the decoder's frame-edge
    // extension): the searched MV reaches 4 luma rows / 2 chroma rows above
    // the frame, and the l17 predictor reads those rows from the ref padding.
    extendBorders8(f0Y);
    extendBorders8(f0U);
    extendBorders8(f0V);

    // luma rows / 2 chroma rows, edge-clamped at row 0. The l6 decision test's
    // ArtifactFixture transcribes the same formula; dtrace case 0 is the
    // decision oracle for this exact cell.
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            s1Y.at(x, y) = srcY.at(x, y >= 4 ? y - 4 : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            s1U.at(x, y) = srcU.at(x, y >= 2 ? y - 2 : 0);
            s1V.at(x, y) = srcV.at(x, y >= 2 ? y - 2 : 0);
        }

    // The P2-10 decision driver over frame 0's recon.
    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;  // reference q100 full_lambda_md[0] (dtrace lambda)
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    pipeline::cl::ClBlk blk{};
    pipeline::InterDecisionTrace tr{};
    const std::uint32_t chosen = pipeline::decideInterBlock64(in, &blk, &tr);
    // The dtrace case-0 oracle: candidate 1 = NEWMV, mv (4,-32) (subpel
    // refined from the full-pel ME MV (0,-32)), predmv (0,0), drl 0, LAST.
    if (chosen != 1) return 0;
    if ((int)blk.block_mi.mode != 16 /* NEWMV */) return 0;
    if (blk.block_mi.mv[0][0] != 4 || blk.block_mi.mv[0][1] != -32) return 0;
    if (blk.block_mi.ref_frame[0] != 1 || blk.block_mi.ref_frame[1] != -1) return 0;
    if (blk.predmv[0].x != 0 || blk.predmv[0].y != 0) return 0;
    if (blk.drl_index != 0) return 0;

    // Frame 1: the searched inter walk (real a1 adapter at the decided MV).
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(), c1V.data(), e1Y,
                                e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V,
                                &interPredictAdapter, 64, &blk);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TD + SPS(multi) + key OBU (v3 42-bit header) + TD + searched inter OBU
    // (v4 88-bit header, allow_high_precision_mv = 1).
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv4(tu.data(), keyTile.data(), w0.pos, interTile.data(),
                                        w1.pos, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-11b: artifact B - the searched 2x2-of-32x32 two-frame stream. See the
// header for the composition and fixture. Frame 0 is the same ecs432 keyframe
// as artifact A; frame 1's four leaf decisions are the dtrace2 rows (chosen
// modes/MVs below); the searched 2x2 emission + luma TX_32X32 inter tx-type
// produce the inter tile; the v4 header carries allow_high_precision_mv = 1.
std::uint32_t encodeSearchedInterGrid2x2Frame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                              const pixels::Plane& srcY, const pixels::Plane& srcU,
                                              const pixels::Plane& srcV) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    if (srcY.width() != 64 || srcY.height() != 64 || srcU.width() != 32 || srcU.height() != 32 ||
        srcV.width() != 32 || srcV.height() != 32) {
        return 0;
    }

    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    // Per-leaf outputs: 4 luma 32x32 TUs (1024 coeff each), 4 U/V 16x16
    // (256 each). The walk's output arrays are indexed per raster leaf.
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0, 0, 0, 0}, e1U[4] = {0, 0, 0, 0}, e1V[4] = {0, 0, 0, 0};

    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);

    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4 S=32 keyframe walk (lumaB 64, qindex 100) - identical
    // to artifact A's frame 0.
    entropy::AomWriter w0{};
    w0.ec.buf = keyTile.data();
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa na0Y, na0U, na0V;
    std::memset(&na0Y, 0xFF, sizeof(na0Y));
    std::memset(&na0U, 0xFF, sizeof(na0U));
    std::memset(&na0V, 0xFF, sizeof(na0V));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y.data(), c0U.data(), c0V.data(), m0Y,
                                 m0U, m0V, e0Y, e0U, e0V, 100, 64, &w0, &fc0, &na0Y, &na0U, &na0V);
    if (w0.pos == 0 || w0.pos > keyTile.size()) return 0;

    extendBorders8(f0Y);
    extendBorders8(f0U);
    extendBorders8(f0V);

    // Frame 1 source: CS4 shifted DOWN 4 luma rows / 2 chroma rows (the same
    // fixture as artifact A / the dtrace2 rows).
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            s1Y.at(x, y) = srcY.at(x, y >= 4 ? y - 4 : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            s1U.at(x, y) = srcU.at(x, y >= 2 ? y - 2 : 0);
            s1V.at(x, y) = srcV.at(x, y >= 2 ? y - 2 : 0);
        }

    // The P2-11 per-leaf searched decision over frame 0's recon.
    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;  // reference q100 full_lambda_md[0] (dtrace lambda)
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    pipeline::InterGridDecision gd{};
    if (pipeline::decideInterGrid2x2(in, &gd) != 0 || gd.numLeaves != 4) return 0;

    // The dtrace2 decision oracle (rows 0..3): leaf modes/MVs/predmv/DRL.
    static const int kAimMode[4] = {16 /* NEWMV */, 13 /* NEARESTMV */, 16, 16};
    static const std::int16_t kAimMvx[4] = {0, 0, -18, -26};
    static const std::int16_t kAimMvy[4] = {-36, -36, -32, -32};
    static const std::int16_t kAimPredx[4] = {0, 0, 0, -18};
    static const std::int16_t kAimPredy[4] = {0, 0, -36, -32};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    pipeline::cl::ClBlk grid[4];
    for (int li = 0; li < 4; ++li) {
        const pipeline::cl::ClBlk& b = gd.leaves[li].blk;
        if ((int)b.block_mi.mode != kAimMode[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][0] != (int)kAimMvx[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][1] != (int)kAimMvy[li]) return 0;
        if ((int)b.predmv[0].x != (int)kAimPredx[li] || (int)b.predmv[0].y != (int)kAimPredy[li]) return 0;
        if ((int)b.drl_index != kAimDrl[li]) return 0;
        if (b.block_mi.ref_frame[0] != 1 || b.block_mi.ref_frame[1] != -1) return 0;
        grid[li] = b;
    }

    // Frame 1: the searched 2x2 inter walk over the four decided leaves (luma
    // TX_32X32 inter tx-type + U/V TX_16X16; v4 header allow_high_precision).
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(), c1V.data(),
                                e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V, &interPredictAdapter, 32,
                                nullptr, grid, 1);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TD + SPS(multi) + key OBU (v3 42-bit header) + TD + searched g32 OBU (v4
    // 88-bit header, allow_high_precision_mv = 1).
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv4(tu.data(), keyTile.data(), w0.pos, interTile.data(), w1.pos, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

}  // namespace l19_encoder
