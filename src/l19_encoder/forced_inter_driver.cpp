// l19_encoder - the M1-a4b forced-inter 2-frame driver (see the header).
#include "forced_inter_driver.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// P2-12d: l17 headers first. pipeline.h pulls rate_est.h's SWITCHABLE_FILTERS
// macro, which collides with convolve.h's enumerators if the l17 headers are
// parsed afterwards (the inter_rate_bridge.cpp include-order precedent).
// CDEF-4d R8: the restoration includes come FIRST - restoration_emission.h's
// own header comment requires restoration.h to be parsed BEFORE entropy.h
// (pulled by pipeline.h) or the entropy.h RESTORE_SWITCHABLE_TYPES macro
// corrupts restoration.h's RestorationType enumerator (the header_symbols.h
// include-order precedent).
#include <restoration_pick.h>
#include <restoration_emission.h>
#include <restoration.h>

#include "blend.h"              // inter::blendA64Mask (P2-12d fixture)
#include "inter_prediction.h"   // inter::buildCompoundDiffwtdMask (P2-12d)
#include <bitstream.h>
#include <stream_writer.h>
#include <pipeline.h>
#include <inter_decision.h>
#include <inter_emission.h>
#include <pd_driver.h>
#include <header_symbols.h>
#include <cdef_apply.h>
#include <deblock_apply.h>
#include <global_me.h>
#include <corner_detect.h>

#include "inter_prediction_adapter.h"

namespace l19_encoder {

// CDEF-4d R8: flat mi-size wall for the single 64x64 keyframe surface (16 mi
// steps per side, the same value av1_gpu_enc.cpp's miSizeKeyframeGrid uses).
static std::int32_t miSizeLowDelay(int bsize, std::int32_t isWide) {
    (void)bsize;
    (void)isWide;
    return 16;
}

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

// P2-13a: the OBMC artifact's BR leaf carries MV x = 62 (7.75 px); its
// 8-tap horizontal filter reaches 4+7.75 px right of the block edge, i.e.
// beyond an 8-px reference padding (the P2-10/P2-11 MVs reached at most
// 4 px). The decoder's reference plane has the full UMV border, so the
// driver's reference planes need a 16-px edge replication here.
static void extendBorders16(pixels::Plane& p) {
    const int w = p.width(), h = p.height();
    for (int y = 0; y < h; ++y)
        for (int k = 1; k <= 16; ++k) {
            p.at(-k, y) = p.at(0, y);
            p.at(w - 1 + k, y) = p.at(w - 1, y);
        }
    for (int x = -16; x < w + 16; ++x) {
        const int cx = x < 0 ? 0 : (x >= w ? w - 1 : x);
        for (int k = 1; k <= 16; ++k) {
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
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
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
    // P4-3b: carry the full-RD winner's TX state into the single-leaf emitter.
    std::vector<pipeline::InterCarriedState> gridCarried(1);
    const std::uint32_t chosen = pipeline::decideInterBlock64(in, &blk, &tr, gridCarried.data());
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
    // (v4 88-bit header, allow_high_precision_mv = 1, tx_mode_select = 1).
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv4(tu.data(), keyTile.data(), w0.pos, interTile.data(),
                                        w1.pos, 64, 1);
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
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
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
    // P4-3b: carry the full-RD winners' recon/quant state into the emitter
    // (one InterCarriedState per leaf, leaf Z-order).
    std::vector<pipeline::InterCarriedState> gridCarried(4);
    if (pipeline::decideInterGrid2x2(in, &gd, gridCarried.data()) != 0 || gd.numLeaves != 4)
        return 0;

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
    // 88-bit header, allow_high_precision_mv = 1, tx_mode_select = 1).
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv4(tu.data(), keyTile.data(), w0.pos, interTile.data(),
                                        w1.pos, 64, 1);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-13a: artifact D (OBMC) - the searched 2x2 motion-mode two-frame stream.
// See the header for the composition, fixture and decision oracle.
std::uint32_t encodeSearchedInterObmcFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                           const pixels::Plane& srcY, const pixels::Plane& srcU,
                                           const pixels::Plane& srcV, pixels::Plane* recon1Y,
                                           pixels::Plane* recon1U, pixels::Plane* recon1V,
                                           pipeline::InterGridDecision* gridOut) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    if (srcY.width() != 64 || srcY.height() != 64 || srcU.width() != 32 || srcU.height() != 32 ||
        srcV.width() != 32 || srcV.height() != 32) {
        return 0;
    }
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0, 0, 0, 0}, e1U[4] = {0, 0, 0, 0}, e1V[4] = {0, 0, 0, 0};

    pixels::Plane f0Y(64, 64, 16), f0U(32, 32, 16), f0V(32, 32, 16);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4 S=32 keyframe walk (lumaB 64, qindex 100) - the same
    // frame 0 as artifacts A and B.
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
    extendBorders16(f0Y);
    extendBorders16(f0U);
    extendBorders16(f0V);

    // Frame 1 source: the two-zone vertical shift profile. Rows 0..35 are
    // CS4 shifted down 4 rows; rows 36..63 down 8 rows (chroma rows 0..17 /
    // 18..31 down 2 / 4). The BL/BR leaves straddle the zone boundary: the
    // top rows match the TL leaf's (0,-4.5)-px MV while the rest follows a
    // diagonal (8,-8)-px match, so the OBMC candidate (which blends the TL
    // prediction into the top overlap) wins on BL and BR.
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y) {
        int sy = y - ((y < 36) ? 4 : 8);
        if (sy < 0) sy = 0;
        for (int x = 0; x < 64; ++x) s1Y.at(x, y) = srcY.at(x, sy);
    }
    for (int y = 0; y < 32; ++y) {
        int sy = y - ((y < 18) ? 2 : 4);
        if (sy < 0) sy = 0;
        for (int x = 0; x < 32; ++x) {
            s1U.at(x, y) = srcU.at(x, sy);
            s1V.at(x, y) = srcV.at(x, sy);
        }
    }

    // The P2-13a searched decision over frame 0's recon with OBMC on.
    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    in.enableObmc = 1;
    pipeline::InterGridDecision gd{};
    // P4-3b: carry the full-RD winners' recon/quant/dq state into the emitter
    // (one InterCarriedState per leaf, leaf Z-order).
    std::vector<pipeline::InterCarriedState> gridCarried(4);
    if (pipeline::decideInterGrid2x2(in, &gd, gridCarried.data()) != 0 || gd.numLeaves != 4)
        return 0;

    // Decision oracle: TL NEWMV (0,-36); TR NEARESTMV (0,-36) SIMPLE; BL NEWMV
    // (64,-64) OBMC_CAUSAL; BR NEWMV (72,-64) OBMC_CAUSAL drl 1.
    static const int kAimMode[4] = {16 /* NEWMV */, 13 /* NEARESTMV */, 16, 16};
    static const std::int16_t kAimMvx[4] = {0, 0, 64, 72};
    static const std::int16_t kAimMvy[4] = {-36, -36, -64, -64};
    static const int kAimMm[4] = {0 /* SIMPLE */, 0, 1 /* OBMC */, 1};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    pipeline::cl::ClBlk grid[4];
    for (int li = 0; li < 4; ++li) {
        const pipeline::cl::ClBlk& b = gd.leaves[li].blk;
        if ((int)b.block_mi.mode != kAimMode[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][0] != (int)kAimMvx[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][1] != (int)kAimMvy[li]) return 0;
        if ((int)b.block_mi.motion_mode != kAimMm[li]) return 0;
        if ((int)b.drl_index != kAimDrl[li]) return 0;
        if (b.block_mi.ref_frame[0] != 1 || b.block_mi.ref_frame[1] != -1) return 0;
        grid[li] = b;
    }

    // Frame 1: the searched 2x2 inter walk with the motion-mode symbol suffix
    // (motionModeLevel = 1 -> write_motion_mode per leaf, OBMC prediction via
    // the adapter's OBMC arm over the decided leaf grid).
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(), c1V.data(),
                                e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V, &interPredictAdapter, 32,
                                nullptr, grid, 1, nullptr, nullptr, nullptr, nullptr, 1 /* motionModeLevel=OBMC */);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TU: TD + SPS(multi, enable_warped_motion 0) + key OBU (v3 42-bit header)
    // + TD + inter OBU (v6 88-bit header: is_motion_mode_switchable 1, hp 1).
    bitstream::InterFrameHeaderParams hp{};
    hp.refreshFrameMask = 0x01;
    for (int i = 0; i < 7; ++i) hp.refDpbIndex[i] = 0;
    hp.referenceMode = 0;  // SINGLE_REFERENCE
    hp.allowHighPrecisionMv = 1;
    hp.isMotionModeSwitchable = 1;
    hp.allowWarpedMotion = 0;
    hp.enableWarpedMotion = 0;
    hp.txModeSelect = 1;  // P4-3b: TX_MODE_SELECT header (carried TX state)
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv6(tu.data(), keyTile.data(), w0.pos, interTile.data(), w1.pos, hp, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    if (recon1Y != nullptr) *recon1Y = rY;
    if (recon1U != nullptr) *recon1U = rU;
    if (recon1V != nullptr) *recon1V = rV;
    if (gridOut != nullptr) *gridOut = gd;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-13b: artifact D2 (warped motion) - bilinear rotation sampler + the
// two-frame driver. See the header for composition and oracle.
static std::uint8_t rotSample(const pixels::Plane& p, double rx, double ry) {
    const int w = p.width(), h = p.height();
    if (rx < 0) rx = 0;
    if (ry < 0) ry = 0;
    if (rx > w - 1) rx = w - 1;
    if (ry > h - 1) ry = h - 1;
    const int x0 = (int)rx, y0 = (int)ry;
    const int x1 = x0 + 1 < w ? x0 + 1 : x0;
    const int y1 = y0 + 1 < h ? y0 + 1 : y0;
    const double fx = rx - x0, fy = ry - y0;
    const double v = (1 - fx) * (1 - fy) * p.at(x0, y0) + fx * (1 - fy) * p.at(x1, y0) +
        (1 - fx) * fy * p.at(x0, y1) + fx * fy * p.at(x1, y1);
    return (std::uint8_t)(v + 0.5);
}

std::uint32_t encodeSearchedInterWarpedFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                             const pixels::Plane& srcY, const pixels::Plane& srcU,
                                             const pixels::Plane& srcV, pixels::Plane* recon1Y,
                                             pixels::Plane* recon1U, pixels::Plane* recon1V,
                                             pipeline::InterGridDecision* gridOut) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    if (srcY.width() != 64 || srcY.height() != 64 || srcU.width() != 32 || srcU.height() != 32 ||
        srcV.width() != 32 || srcV.height() != 32) {
        return 0;
    }
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0, 0, 0, 0}, e1U[4] = {0, 0, 0, 0}, e1V[4] = {0, 0, 0, 0};

    pixels::Plane f0Y(64, 64, 16), f0U(32, 32, 16), f0V(32, 32, 16);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4 S=32 keyframe walk (lumaB 64, qindex 100) - the same
    // frame 0 as artifacts A/B/D.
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
    extendBorders16(f0Y);
    extendBorders16(f0U);
    extendBorders16(f0V);

    // Frame 1 source: CS4 rotated 6 degrees about the frame centre and
    // bilinearly resampled (luma centre (32,32), chroma centre (16,16)).
    const double kDeg = 6.0;
    const double rad = kDeg * 3.14159265358979323846 / 180.0;
    const double cs = std::cos(rad), sn = std::sin(rad);
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const double dx = x - 32.0, dy = y - 32.0;
            s1Y.at(x, y) = rotSample(f0Y, cs * dx + sn * dy + 32.0, -sn * dx + cs * dy + 32.0);
        }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const double dx = x - 16.0, dy = y - 16.0;
            const double rx = cs * dx + sn * dy + 16.0;
            const double ry = -sn * dx + cs * dy + 16.0;
            s1U.at(x, y) = rotSample(f0U, rx, ry);
            s1V.at(x, y) = rotSample(f0V, rx, ry);
        }

    // The P2-13b searched decision over frame 0's recon with warped on.
    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    in.enableWarped = 1;
    pipeline::InterGridDecision gd{};
    // P4-3b: carry the full-RD winners' recon/quant/dq state into the emitter.
    std::vector<pipeline::InterCarriedState> gridCarried(4);
    if (pipeline::decideInterGrid2x2(in, &gd, gridCarried.data()) != 0 || gd.numLeaves != 4)
        return 0;

    // Decision oracle: TL NEWMV (-14,10) SIMPLE; TR NEWMV (-14,-12) WARPED
    // npr 1; BL NEARESTMV (-14,10) WARPED npr 2; BR NEWMV (-15,-21) OBMC drl 1
    // npr 3.
    static const int kAimMode[4] = {16 /* NEWMV */, 16, 13 /* NEARESTMV */, 16};
    static const std::int16_t kAimMvx[4] = {-14, -14, -14, -15};
    static const std::int16_t kAimMvy[4] = {10, -12, 10, -21};
    static const int kAimMm[4] = {0 /* SIMPLE */, 2 /* WARPED */, 2, 1 /* OBMC */};
    static const int kAimNpr[4] = {0, 1, 2, 3};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    pipeline::cl::ClBlk grid[4];
    for (int li = 0; li < 4; ++li) {
        const pipeline::cl::ClBlk& b = gd.leaves[li].blk;
        if ((int)b.block_mi.mode != kAimMode[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][0] != (int)kAimMvx[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][1] != (int)kAimMvy[li]) return 0;
        if ((int)b.block_mi.motion_mode != kAimMm[li]) return 0;
        if ((int)b.numProjRef != kAimNpr[li]) return 0;
        if ((int)b.drl_index != kAimDrl[li]) return 0;
        if (b.block_mi.ref_frame[0] != 1 || b.block_mi.ref_frame[1] != -1) return 0;
        grid[li] = b;
    }

    // Frame 1: the searched 2x2 inter walk with the 3-way motion-mode symbol
    // suffix (motionModeLevel = 2 -> allow_warped_motion 1, the SPS
    // enable_warped_motion bit, and warp prediction through the adapter's
    // WARPED arm over the carried wm params).
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(), c1V.data(),
                                e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V, &interPredictAdapter, 32,
                                nullptr, grid, 1, nullptr, nullptr, nullptr, nullptr, 2 /* motionModeLevel=WARPED */);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TU: TD + SPS(multi, enable_warped_motion 1) + key OBU (v3 42-bit header)
    // + TD + inter OBU (v6 89-bit header: is_motion_mode_switchable 1,
    // allow_warped_motion 1, hp 1).
    bitstream::InterFrameHeaderParams hp{};
    hp.refreshFrameMask = 0x01;
    for (int i = 0; i < 7; ++i) hp.refDpbIndex[i] = 0;
    hp.referenceMode = 0;  // SINGLE_REFERENCE
    hp.allowHighPrecisionMv = 1;
    hp.isMotionModeSwitchable = 1;
    hp.allowWarpedMotion = 1;
    hp.enableWarpedMotion = 1;
    hp.txModeSelect = 1;  // P4-3b: TX_MODE_SELECT header (carried TX state)
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv6(tu.data(), keyTile.data(), w0.pos, interTile.data(), w1.pos, hp, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    if (recon1Y != nullptr) *recon1Y = rY;
    if (recon1U != nullptr) *recon1U = rU;
    if (recon1V != nullptr) *recon1V = rV;
    if (gridOut != nullptr) *gridOut = gd;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-14a: artifact E - deterministic 8x8-block texture + the global-motion
// two-frame driver. See the header for composition and oracle.
static void fillHashBlocks(pixels::Plane& y, pixels::Plane& u, pixels::Plane& v) {
    for (int by = 0; by < 8; ++by)
        for (int bx = 0; bx < 8; ++bx)
            for (int yy = 0; yy < 8; ++yy)
                for (int xx = 0; xx < 8; ++xx) {
                    const int h = (bx * 37 + by * 91 + bx * by * 13 + 29 + 17) & 0x7FF;
                    y.at(bx * 8 + xx, by * 8 + yy) = (std::uint8_t)(40 + (h * 53) % 190);
                }
    for (int by = 0; by < 4; ++by)
        for (int bx = 0; bx < 4; ++bx)
            for (int yy = 0; yy < 8; ++yy)
                for (int xx = 0; xx < 8; ++xx) {
                    const int h = (bx * 41 + by * 83 + bx * by * 7 + 31 + 23) & 0x7FF;
                    const std::uint8_t val = (std::uint8_t)(30 + (h * 47) % 200);
                    u.at(bx * 8 + xx, by * 8 + yy) = val;
                    v.at(bx * 8 + xx, by * 8 + yy) = (std::uint8_t)(255 - val);
                }
}

std::uint32_t encodeSearchedInterGmFrame(std::uint8_t* dst, std::uint32_t dst_bytes, pixels::Plane* recon0Y,
                                         pixels::Plane* recon0U, pixels::Plane* recon0V, pixels::Plane* recon1Y,
                                         pixels::Plane* recon1U, pixels::Plane* recon1V,
                                         pipeline::InterGridDecision* gridOut) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    pixels::Plane srcY(64, 64, 8), srcU(32, 32, 8), srcV(32, 32, 8);
    fillHashBlocks(srcY, srcU, srcV);
    pixels::Plane f0Y(64, 64, 16), f0U(32, 32, 16), f0V(32, 32, 16);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0, 0, 0, 0}, e1U[4] = {0, 0, 0, 0}, e1V[4] = {0, 0, 0, 0};
    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4-style keyframe walk (lumaB 64, qindex 100) over the
    // hash-block source.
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
    extendBorders16(f0Y);
    extendBorders16(f0U);
    extendBorders16(f0V);

    // Frame 1 source: the hash-block source shifted right 4 / down 2 luma
    // pixels (2 / 1 chroma pixels), edge-clamped (the reference
    // input_padded_pic edge contract the decoder's UMV border mirrors).
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const int rx = x >= 4 ? x - 4 : 0;
            const int ry = y >= 2 ? y - 2 : 0;
            s1Y.at(x, y) = srcY.at(rx, ry);
        }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const int rx = x >= 2 ? x - 2 : 0;
            const int ry = y >= 1 ? y - 1 : 0;
            s1U.at(x, y) = srcU.at(rx, ry);
            s1V.at(x, y) = srcV.at(rx, ry);
        }

    // The P2-14a searched decision over frame 0's recon with GM on; the
    // estimation compares the current source against frame 0's SOURCE.
    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    in.enableGm = 1;
    in.gmRefY = &srcY.at(0, 0);
    in.gmRefStrideY = static_cast<std::uint32_t>(srcY.stride());
    pipeline::InterGridDecision gd{};
    // P4-3b: carry the full-RD winners' recon/quant/dq state into the emitter
    // (one InterCarriedState per leaf, leaf Z-order).
    std::vector<pipeline::InterCarriedState> gridCarried(4);
    if (pipeline::decideInterGrid2x2(in, &gd, gridCarried.data()) != 0 || gd.numLeaves != 4)
        return 0;

    // Decision oracle: GM estimate TRANSLATION (-4,-2) px -> field/header
    // wmmat (-131072,-262144) (the swapped spec order); GLOBALMV MV (-32,-16);
    // TL GLOBALMV chosen; TR/BL/BR NEARESTMV (-32,-16) chosen.
    if ((int)gd.gmApplied != 1 || gd.gmWmtype != 1 /* TRANSLATION */) return 0;
    static const std::int32_t kAimGmEst[6] = {-262144, -131072, 65536, 0, 0, 65536};
    static const std::int32_t kAimGm[6] = {-131072, -262144, 65536, 0, 0, 65536};
    for (int k = 0; k < 6; ++k)
        if (gd.gmEstWmmat[k] != kAimGmEst[k]) return 0;
    for (int k = 0; k < 6; ++k)
        if (gd.gmWmmat[k] != kAimGm[k]) return 0;
    static const int kAimMode[4] = {15 /* GLOBALMV */, 13 /* NEARESTMV */, 13, 13};
    static const std::int16_t kAimMvx[4] = {-32, -32, -32, -32};
    static const std::int16_t kAimMvy[4] = {-16, -16, -16, -16};
    static const int kAimChosen[4] = {2, 0, 0, 0};
    pipeline::cl::ClBlk grid[4];
    for (int li = 0; li < 4; ++li) {
        const pipeline::cl::ClBlk& b = gd.leaves[li].blk;
        if ((int)b.block_mi.mode != kAimMode[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][0] != (int)kAimMvx[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][1] != (int)kAimMvy[li]) return 0;
        if ((int)b.block_mi.motion_mode != 0) return 0;
        if ((int)gd.leaves[li].trace.chosenIndex != kAimChosen[li]) return 0;
        if (b.block_mi.ref_frame[0] != 1 || b.block_mi.ref_frame[1] != -1) return 0;
        grid[li] = b;
    }

    // Frame 1: the searched 2x2 inter walk (no motion-mode switch: flags 0);
    // GLOBALMV predicts by plain translation at the global MV, carried in
    // block_mi.mv[0] as the GLOBALMV candidate's injected MV.
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(), c1V.data(),
                                e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V, &interPredictAdapter, 32,
                                nullptr, grid, 1, nullptr, nullptr, nullptr, nullptr, 0 /* motionModeLevel=0 */);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TU: TD + SPS(multi, no warped) + key OBU + TD + inter OBU (v6 walk with
    // flags 0 and the write_global_motion LAST params).
    bitstream::InterFrameHeaderParams hp{};
    hp.refreshFrameMask = 0x01;
    for (int i = 0; i < 7; ++i) hp.refDpbIndex[i] = 0;
    hp.referenceMode = 0;  // SINGLE_REFERENCE
    hp.allowHighPrecisionMv = 1;
    hp.isMotionModeSwitchable = 0;
    hp.allowWarpedMotion = 0;
    hp.enableWarpedMotion = 0;
    hp.txModeSelect = 1;  // P4-3b: TX_MODE_SELECT header (carried TX state)
    hp.gmWmtype[1] = gd.gmWmtype;  // LAST_FRAME
    for (int k = 0; k < 6; ++k) hp.gmWmmat[1][k] = gd.gmWmmat[k];
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv6(tu.data(), keyTile.data(), w0.pos, interTile.data(), w1.pos, hp, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    if (recon0Y != nullptr) *recon0Y = f0Y;
    if (recon0U != nullptr) *recon0U = f0U;
    if (recon0V != nullptr) *recon0V = f0V;
    if (recon1Y != nullptr) *recon1Y = rY;
    if (recon1U != nullptr) *recon1U = rU;
    if (recon1V != nullptr) *recon1V = rV;
    if (gridOut != nullptr) *gridOut = gd;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-14b: artifact E2 - the ROTZOOM/AFFINE global-motion two-frame driver.
// Same composition as artifact E (hash-block keyframe + searched 2x2 inter
// walk + write_global_motion), except the frame 1 source is the hash-block
// source rotated 6 degrees about the frame centre (luma (32,32), chroma
// (16,16)) and bilinearly resampled, so the GM RANSAC (TRANSLATION..ROTZOOM)
// selects ROTZOOM and the GLOBALMV candidates predict through the shear quad
// (getShearParams at the decision probe, and the header GM model warped at
// emission through the adapter's nontranslational GLOBALMV arm). See the
// header for the composition and oracle.
std::uint32_t encodeSearchedInterGmRotFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                            pixels::Plane* recon0Y, pixels::Plane* recon0U,
                                            pixels::Plane* recon0V, pixels::Plane* recon1Y,
                                            pixels::Plane* recon1U, pixels::Plane* recon1V,
                                            pipeline::InterGridDecision* gridOut) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    pixels::Plane srcY(64, 64, 8), srcU(32, 32, 8), srcV(32, 32, 8);
    fillHashBlocks(srcY, srcU, srcV);
    pixels::Plane f0Y(64, 64, 16), f0U(32, 32, 16), f0V(32, 32, 16);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0, 0, 0, 0}, e1U[4] = {0, 0, 0, 0}, e1V[4] = {0, 0, 0, 0};
    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4-style keyframe walk (lumaB 64, qindex 100) over the
    // hash-block source.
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
    extendBorders16(f0Y);
    extendBorders16(f0U);
    extendBorders16(f0V);

    // Frame 1 source: the hash-block source rotated 6 degrees about the frame
    // centre (luma (32,32), chroma (16,16)) and bilinearly resampled.
    const double kDeg = 6.0;
    const double rad = kDeg * 3.14159265358979323846 / 180.0;
    const double cs = std::cos(rad), sn = std::sin(rad);
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const double dx = x - 32.0, dy = y - 32.0;
            s1Y.at(x, y) = rotSample(srcY, cs * dx + sn * dy + 32.0, -sn * dx + cs * dy + 32.0);
        }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const double dx = x - 16.0, dy = y - 16.0;
            const double rx = cs * dx + sn * dy + 16.0;
            const double ry = -sn * dx + cs * dy + 16.0;
            s1U.at(x, y) = rotSample(srcU, rx, ry);
            s1V.at(x, y) = rotSample(srcV, rx, ry);
        }

    // The P2-14b searched decision over frame 0's recon with GM on; the
    // estimation compares the current source against frame 0's SOURCE.
    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    in.enableGm = 1;
    in.gmRefY = &srcY.at(0, 0);
    in.gmRefStrideY = static_cast<std::uint32_t>(srcY.stride());
    pipeline::InterGridDecision gd{};
    // P4-3b: carry the full-RD winners' recon/quant/dq state into the emitter
    // (one InterCarriedState per leaf, leaf Z-order).
    std::vector<pipeline::InterCarriedState> gridCarried(4);
    if (pipeline::decideInterGrid2x2(in, &gd, gridCarried.data()) != 0 || gd.numLeaves != 4)
        return 0;

    // Decision oracle: GM ROTZOOM estimate = field model
    // (-221184, 228352, 65418, 6908, -6908, 65418) (wmmat[2]==wmmat[5],
    // wmmat[4]==-wmmat[3]; the rotation's wmmat[0]/[1] are NOT swapped - the
    // AV1 spec swap applies to TRANSLATION only); GLOBALMV MVs from the shear
    // quad at the leaf centres: TL (-15,15), TR (-15,-12), BL (12,15),
    // BR (12,-12); each leaf chooses its GLOBALMV candidate (index 2).
    if ((int)gd.gmApplied != 1 || gd.gmWmtype != 2 /* ROTZOOM */ || gd.gmEstWmtype != 2) return 0;
    static const std::int32_t kAimGm[6] = {-221184, 228352, 65418, 6908, -6908, 65418};
    for (int k = 0; k < 6; ++k) {
        if (gd.gmEstWmmat[k] != kAimGm[k]) return 0;
        if (gd.gmWmmat[k] != kAimGm[k]) return 0;
    }
    if (gd.gmCorrespondences != 64 || gd.gmRefSad != 91890) return 0;
    static const int kAimMode[4] = {15 /* GLOBALMV */, 15, 15, 15};
    static const std::int16_t kAimMvx[4] = {-15, -15, 12, 12};
    static const std::int16_t kAimMvy[4] = {15, -12, 15, -12};
    static const int kAimChosen[4] = {2, 2, 2, 2};
    static const int kAimNc[4] = {3, 3, 3, 3};
    pipeline::cl::ClBlk grid[4];
    for (int li = 0; li < 4; ++li) {
        const pipeline::cl::ClBlk& b = gd.leaves[li].blk;
        if ((int)b.block_mi.mode != kAimMode[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][0] != (int)kAimMvx[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][1] != (int)kAimMvy[li]) return 0;
        if ((int)b.block_mi.motion_mode != 0) return 0;
        if ((int)gd.leaves[li].trace.chosenIndex != kAimChosen[li]) return 0;
        if ((int)gd.leaves[li].trace.numCands != kAimNc[li]) return 0;
        if (b.block_mi.ref_frame[0] != 1 || b.block_mi.ref_frame[1] != -1) return 0;
        grid[li] = b;
    }

    // Frame 1: the searched 2x2 inter walk (no motion-mode switch: flags 0);
    // each GLOBALMV leaf predicts with its GLOBALMV MV (the warp prediction
    // inside the GLOBALMV candidate is the header ROTZOOM model through the
    // adapter's nontranslational GLOBALMV arm).
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(), c1V.data(),
                                e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V, &interPredictAdapter, 32,
                                nullptr, grid, 1, nullptr, nullptr, nullptr, nullptr, 0 /* motionModeLevel=0 */);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TU: TD + SPS(multi, no warped) + key OBU + TD + inter OBU (v6 walk with
    // flags 0 and the write_global_motion LAST ROTZOOM params).
    bitstream::InterFrameHeaderParams hp{};
    hp.refreshFrameMask = 0x01;
    for (int i = 0; i < 7; ++i) hp.refDpbIndex[i] = 0;
    hp.referenceMode = 0;  // SINGLE_REFERENCE
    hp.allowHighPrecisionMv = 1;
    hp.isMotionModeSwitchable = 0;
    hp.allowWarpedMotion = 0;
    hp.enableWarpedMotion = 0;
    hp.txModeSelect = 1;  // P4-3b: TX_MODE_SELECT header (carried TX state)
    hp.gmWmtype[1] = gd.gmWmtype;  // LAST_FRAME
    for (int k = 0; k < 6; ++k) hp.gmWmmat[1][k] = gd.gmWmmat[k];
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv6(tu.data(), keyTile.data(), w0.pos, interTile.data(), w1.pos, hp, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    if (recon0Y != nullptr) *recon0Y = f0Y;
    if (recon0U != nullptr) *recon0U = f0U;
    if (recon0V != nullptr) *recon0V = f0V;
    if (recon1Y != nullptr) *recon1Y = rY;
    if (recon1U != nullptr) *recon1U = rU;
    if (recon1V != nullptr) *recon1V = rV;
    if (gridOut != nullptr) *gridOut = gd;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-15a: artifact F1 - the interpolation-filter-search (IFS) two-frame
// stream. See forced_inter_driver.h for the composition. The CS4 source is
// built here (the artifact-B fixture), frame 1 = CS4 shifted down 4/2 rows,
// and the decision runs with enableIfs = 1.
std::uint32_t encodeSearchedInterIfsFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                          pixels::Plane* recon0Y, pixels::Plane* recon0U,
                                          pixels::Plane* recon0V, pixels::Plane* recon1Y,
                                          pixels::Plane* recon1U, pixels::Plane* recon1V,
                                          pipeline::InterGridDecision* gridOut) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    // CS4 source (the artifact-B cell): luma ramp top half, 0 bottom half;
    // chroma 2*(x+y+2) / 255-u top half, 0 bottom half.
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

    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0, 0, 0, 0}, e1U[4] = {0, 0, 0, 0}, e1V[4] = {0, 0, 0, 0};
    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4 S=32 keyframe walk (lumaB 64, qindex 100) - identical
    // to artifacts A/B's frame 0.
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

    // Frame 1 source: CS4 shifted DOWN 4 luma rows / 2 chroma rows.
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) s1Y.at(x, y) = srcY.at(x, y >= 4 ? y - 4 : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            s1U.at(x, y) = srcU.at(x, y >= 2 ? y - 2 : 0);
            s1V.at(x, y) = srcV.at(x, y >= 2 ? y - 2 : 0);
        }

    // The P2-15a searched decision over frame 0's recon with IFS on.
    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;  // reference q100 full_lambda_md[0] (dtrace7 lambda)
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    in.enableIfs = 1;
    pipeline::InterGridDecision gd{};
    // P4-3b: carry the full-RD winners' recon/quant/dq state into the emitter
    // (one InterCarriedState per leaf, leaf Z-order).
    std::vector<pipeline::InterCarriedState> gridCarried(4);
    if (pipeline::decideInterGrid2x2(in, &gd, gridCarried.data()) != 0 || gd.numLeaves != 4)
        return 0;

    // The dtrace7 decision oracle: modes/MVs/predmv/DRL and the IFS-selected
    // filter packs (TL NEWMV (0,-36), TR NEARESTMV (0,-36), BL NEWMV (-18,-32),
    // BR NEWMV (-26,-32) drl 1; chosen packs all SMOOTH/SMOOTH = 65537; the
    // candidate lists carry REGULAR 0 (TL NEARESTMV, BL NEARESTMV) and SHARP
    // 131074 (BR NEARESTMV) as well).
    static const int kAimMode[4] = {16 /* NEWMV */, 13 /* NEARESTMV */, 16, 16};
    static const std::int16_t kAimMvx[4] = {0, 0, -18, -26};
    static const std::int16_t kAimMvy[4] = {-36, -36, -32, -32};
    static const std::int16_t kAimPredx[4] = {0, 0, 0, -18};
    static const std::int16_t kAimPredy[4] = {0, 0, -36, -32};
    static const int kAimDrl[4] = {0, 0, 0, 1};
    static const int kAimChosen[4] = {1, 0, 1, 1};
    static const int kAimNc[4] = {2, 1, 2, 2};
    static const int kAimCandFilt[4][2] = {{0, 65537}, {65537, 0}, {0, 65537}, {131074, 65537}};
    pipeline::cl::ClBlk grid[4];
    for (int li = 0; li < 4; ++li) {
        const pipeline::cl::ClBlk& b = gd.leaves[li].blk;
        if ((int)b.block_mi.mode != kAimMode[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][0] != (int)kAimMvx[li]) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][1] != (int)kAimMvy[li]) return 0;
        if ((int)b.predmv[0].x != (int)kAimPredx[li] || (int)b.predmv[0].y != (int)kAimPredy[li]) return 0;
        if ((int)b.drl_index != kAimDrl[li]) return 0;
        if (b.block_mi.ref_frame[0] != 1 || b.block_mi.ref_frame[1] != -1) return 0;
        if ((int)b.block_mi.motion_mode != 0) return 0;
        if ((int)gd.leaves[li].trace.chosenIndex != kAimChosen[li]) return 0;
        if ((int)gd.leaves[li].trace.numCands != kAimNc[li]) return 0;
        if (b.block_mi.interp_filters != 65537u) return 0;
        for (int c = 0; c < kAimNc[li]; ++c)
            if (gd.leaves[li].trace.cands[c].interpFilters != kAimCandFilt[li][c]) return 0;
        grid[li] = b;
    }

    // Frame 1: the searched 2x2 inter walk with the IFS emission plan: the
    // frame-header interpolation_filter = SWITCHABLE (4), enable_dual_filter
    // 0, per-leaf write_mb_interp_filter symbols from the decided packs.
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(), c1V.data(),
                                e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V, &interPredictAdapter, 32,
                                nullptr, grid, 1, nullptr, nullptr, nullptr, nullptr, 0 /* motionModeLevel=0 */,
                                1 /* ifsLevel=1 */);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TU: TD + SPS(multi, no warped, no inter-intra, dual filter off) + key
    // OBU + TD + inter OBU (v6 88-bit base header + 7 identity GM bits; byte 5
    // 0x6d = switchable interpolation_filter, allow_high_precision 1).
    bitstream::InterFrameHeaderParams hp{};
    hp.refreshFrameMask = 0x01;
    for (int i = 0; i < 7; ++i) hp.refDpbIndex[i] = 0;
    hp.referenceMode = 0;  // SINGLE_REFERENCE
    hp.allowHighPrecisionMv = 1;
    hp.isMotionModeSwitchable = 0;
    hp.allowWarpedMotion = 0;
    hp.enableWarpedMotion = 0;
    hp.interpolationFilter = 4;  // SWITCHABLE
    hp.enableInterintraCompound = 0;
    hp.enableDualFilter = 0;
    hp.txModeSelect = 1;  // P4-3b: TX_MODE_SELECT header (carried TX state)
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv6(tu.data(), keyTile.data(), w0.pos, interTile.data(), w1.pos, hp, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    if (recon0Y != nullptr) *recon0Y = f0Y;
    if (recon0U != nullptr) *recon0U = f0U;
    if (recon0V != nullptr) *recon0V = f0V;
    if (recon1Y != nullptr) *recon1Y = rY;
    if (recon1U != nullptr) *recon1U = rU;
    if (recon1V != nullptr) *recon1V = rV;
    if (gridOut != nullptr) *gridOut = gd;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-15b: artifact F2 - the inter-intra two-frame stream. See
// forced_inter_driver.h for the composition. The CS4 source is built here
// (the artifact-B fixture), frame 1 = (CS4 shifted down 4/2 rows + 128 + 1) >>
// 1, and the decision runs with enableInterintra = 1.
std::uint32_t encodeSearchedInterIiFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                         pixels::Plane* recon0Y, pixels::Plane* recon0U,
                                         pixels::Plane* recon0V, pixels::Plane* recon1Y,
                                         pixels::Plane* recon1U, pixels::Plane* recon1V,
                                         pipeline::InterGridDecision* gridOut) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    // CS4 source (the artifact-B cell).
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

    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    std::vector<std::int32_t> c0Y(4096, 0), c0U(1024, 0), c0V(1024, 0);
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::vector<std::int32_t> c1Y(4096, 0), c1U(1024, 0), c1V(1024, 0);
    std::uint16_t e1Y[4] = {0, 0, 0, 0}, e1U[4] = {0, 0, 0, 0}, e1V[4] = {0, 0, 0, 0};
    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> interTile(32768, 0);

    // Frame 0: the CS4 S=32 keyframe walk (artifact A/B/F1 frame 0).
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

    // Frame 1 source: the CS4 shift blended 50/50 with 128:
    // s1'(x,y) = (shifted + 128 + 1) >> 1.
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const int shifted = srcY.at(x, y >= 4 ? y - 4 : 0);
            s1Y.at(x, y) = static_cast<std::uint8_t>((shifted + 128 + 1) >> 1);
        }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const int su = srcU.at(x, y >= 2 ? y - 2 : 0);
            const int sv = srcV.at(x, y >= 2 ? y - 2 : 0);
            s1U.at(x, y) = static_cast<std::uint8_t>((su + 128 + 1) >> 1);
            s1V.at(x, y) = static_cast<std::uint8_t>((sv + 128 + 1) >> 1);
        }

    pipeline::InterDecisionInput in{};
    in.srcY = &s1Y.at(0, 0);
    in.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in.srcU = &s1U.at(0, 0);
    in.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in.srcV = &s1V.at(0, 0);
    in.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in.refY = &f0Y.at(0, 0);
    in.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in.refU = &f0U.at(0, 0);
    in.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in.refV = &f0V.at(0, 0);
    in.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in.qindex = 100;
    in.fullLambda = 33847u;
    in.allowHighPrecisionMv = 1;
    in.distToCostTh = 0xFFFF;
    in.enableInterintra = 1;
    pipeline::InterGridDecision gd{};
    // P4-3b: carry the full-RD winners' recon/quant/dq state into the emitter
    // (one InterCarriedState per leaf, leaf Z-order).
    std::vector<pipeline::InterCarriedState> gridCarried(4);
    if (pipeline::decideInterGrid2x2(in, &gd, gridCarried.data()) != 0 || gd.numLeaves != 4)
        return 0;

    // The dtrace8/dtrace9 decision oracle. TL is the inter-intra leaf:
    //   TL: chosen 3 (NEWMV mv (26,-4), predmv (0,0), drl 0), is_interintra_used
    //       1, interintra_mode 0 (DC), use_wedge_interintra 0, refs LAST/INTRA;
    //   TR: chosen 1 (NEWMV mv (36,-6), predmv (26,-4), drl 0), non-II LAST;
    //   BL: chosen 1 (NEWMV mv (16,-28), predmv (26,-4), drl 0), non-II LAST;
    //   BR: chosen 1 (NEWMV mv (16,-28), predmv (16,-28), drl 1), non-II LAST.
    struct Aim {
        int chosen, mode, mvx, mvy, predx, predy, drl;
        int isIi, iiMode, ref1;
    };
    static const Aim kAim[4] = {
        {3, 16, 26, -4, 0, 0, 0, 1, 0, 0},
        {1, 16, 36, -6, 26, -4, 0, 0, 0, -1},
        {1, 16, 16, -28, 26, -4, 0, 0, 0, -1},
        {1, 16, 16, -28, 16, -28, 1, 0, 0, -1},
    };
    pipeline::cl::ClBlk grid[4];
    for (int li = 0; li < 4; ++li) {
        const pipeline::cl::ClBlk& b = gd.leaves[li].blk;
        const Aim& a = kAim[li];
        if ((int)gd.leaves[li].trace.chosenIndex != a.chosen) return 0;
        if ((int)b.block_mi.mode != a.mode) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][0] != a.mvx) return 0;
        if ((int)(std::int16_t)b.block_mi.mv[0][1] != a.mvy) return 0;
        if ((int)b.predmv[0].x != a.predx || (int)b.predmv[0].y != a.predy) return 0;
        if ((int)b.drl_index != a.drl) return 0;
        if (b.block_mi.ref_frame[0] != 1 || b.block_mi.ref_frame[1] != a.ref1) return 0;
        if ((int)b.block_mi.motion_mode != 0) return 0;
        if ((int)b.block_mi.is_interintra_used != a.isIi) return 0;
        if ((int)b.block_mi.interintra_mode != a.iiMode) return 0;
        if ((int)b.block_mi.use_wedge_interintra != 0) return 0;
        grid[li] = b;
    }

    // Frame 1: the searched 2x2 inter walk with the inter-intra emission plan
    // (SPS enable_interintra_compound = 1, regular interpolation filter).
    entropy::AomWriter w1{};
    w1.ec.buf = interTile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, rY, rU, rV, c1Y.data(), c1U.data(), c1V.data(),
                                e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V, &interPredictAdapter, 32,
                                nullptr, grid, 1, nullptr, nullptr, nullptr, nullptr, 0 /* motionModeLevel=0 */,
                                0 /* ifsLevel=0 */, 1 /* interintraLevel=1 */);
    if (w1.pos == 0 || w1.pos > interTile.size()) return 0;

    // TU: TD + SPS(multi, inter-intra on) + key OBU + TD + inter OBU (V6 header,
    // regular filter, allow_high_precision_mv 1, no motion-mode/warped bits).
    bitstream::InterFrameHeaderParams hp{};
    hp.refreshFrameMask = 0x01;
    for (int i = 0; i < 7; ++i) hp.refDpbIndex[i] = 0;
    hp.referenceMode = 0;  // SINGLE_REFERENCE
    hp.allowHighPrecisionMv = 1;
    hp.isMotionModeSwitchable = 0;
    hp.allowWarpedMotion = 0;
    hp.enableWarpedMotion = 0;
    hp.interpolationFilter = 0;  // EIGHTTAP_REGULAR
    hp.enableInterintraCompound = 1;
    hp.enableDualFilter = 0;
    hp.txModeSelect = 1;  // P4-3b: TX_MODE_SELECT header (carried TX state)
    std::vector<std::uint8_t> tu(2 + 64 + 32768 + 2 + 64 + 32768, 0);
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv6(tu.data(), keyTile.data(), w0.pos, interTile.data(), w1.pos, hp, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    if (recon0Y != nullptr) *recon0Y = f0Y;
    if (recon0U != nullptr) *recon0U = f0U;
    if (recon0V != nullptr) *recon0V = f0V;
    if (recon1Y != nullptr) *recon1Y = rY;
    if (recon1U != nullptr) *recon1U = rU;
    if (recon1V != nullptr) *recon1V = rV;
    if (gridOut != nullptr) *gridOut = gd;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

// P2-12b: the searched multi-reference / compound 64x64 leaf plan from the
// decided ClBlk carrier (refs, both MVs/pred-MVs, DRL, compound fields).
static pipeline::InterSearchedMultiRefPlan fillMultiRefPlan(const pipeline::cl::ClBlk& blk) {
    pipeline::InterSearchedMultiRefPlan p{};
    p.mode = (int)blk.block_mi.mode;
    p.refFrame[0] = blk.block_mi.ref_frame[0];
    p.refFrame[1] = blk.block_mi.ref_frame[1];
    for (int r = 0; r < 2; ++r) {
        p.mv[r][0] = (std::int16_t)blk.block_mi.mv[r][0];
        p.mv[r][1] = (std::int16_t)blk.block_mi.mv[r][1];
        p.predMv[r][0] = (std::int16_t)blk.predmv[r].x;
        p.predMv[r][1] = (std::int16_t)blk.predmv[r].y;
    }
    p.drlIndex = blk.drl_index;
    p.compGroupIdx = blk.block_mi.comp_group_idx;
    p.compoundIdx = blk.block_mi.compound_idx;
    p.interinterType = blk.block_mi.interinter_type;
    p.wedgeIndex = blk.block_mi.wedge_index;
    p.wedgeSign = blk.block_mi.wedge_sign;
    p.maskType = blk.block_mi.mask_type;
    p.allowHighPrecisionMv = 1;
    p.enableMaskedCompound = 1;
    p.referenceMode = 2;  // REFERENCE_MODE_SELECT (l7 entropy constant)
    // P4-3b: carry the full-RD winner's TX state into the single-leaf emitter.
    if (blk.coeff_tmp_y != nullptr && blk.dq_tmp_y != nullptr) {
        p.carriedQuantY = blk.coeff_tmp_y;
        p.carriedQuantU = blk.coeff_tmp_u;
        p.carriedQuantV = blk.coeff_tmp_v;
        p.carriedDqY = blk.dq_tmp_y;
        p.carriedDqU = blk.dq_tmp_u;
        p.carriedDqV = blk.dq_tmp_v;
        p.carriedEobY = (int)blk.eob.y[0];
        p.carriedEobU = (int)blk.eob.u[0];
        p.carriedEobV = (int)blk.eob.v[0];
        p.carriedSkip = blk.block_mi.skip ? 1 : 0;
        p.carriedTxDepth = (int)blk.block_mi.tx_depth;
    }
    return p;
}

// P2-12b/P2-12d shared body: artifact C (maskedFrame2 == false, frame-2
// source = 50/50 average of the recons) and artifact C2 (maskedFrame2 ==
// true, frame-2 source = the DIFFWTD_38 masked blend of the two recons).
static std::uint32_t encodeSearchedInter3Frame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                               const pixels::Plane& srcY, const pixels::Plane& srcU,
                                               const pixels::Plane& srcV, bool maskedFrame2,
                                               pixels::Plane* recon2Y, pixels::Plane* recon2U,
                                               pixels::Plane* recon2V,
                                               pipeline::InterDecisionTrace* trace2) {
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
    std::vector<std::int32_t> c2Y(4096, 0), c2U(1024, 0), c2V(1024, 0);
    std::uint16_t e2Y[1] = {0}, e2U[1] = {0}, e2V[1] = {0};

    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    pixels::Plane r1Y(64, 64, 8), r1U(32, 32, 8), r1V(32, 32, 8);
    pixels::Plane r2Y(64, 64, 8), r2U(32, 32, 8), r2V(32, 32, 8);

    std::vector<unsigned char> keyTile(32768, 0);
    std::vector<unsigned char> i1Tile(32768, 0);
    std::vector<unsigned char> i2Tile(32768, 0);

    // ---- frame 0: CS4 S=32 keyframe (lumaB 64), refreshed into slot 0 ----
    entropy::AomWriter w0{};
    w0.ec.buf = keyTile.data();
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa na0Y, na0U, na0V;
    std::memset(&na0Y, 0xFF, sizeof(na0Y));
    std::memset(&na0U, 0xFF, sizeof(na0U));
    std::memset(&na0V, 0xFF, sizeof(na0V));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y.data(), c0U.data(), c0V.data(),
                                 m0Y, m0U, m0V, e0Y, e0U, e0V, 100, 64, &w0, &fc0, &na0Y, &na0U, &na0V);
    if (w0.pos == 0 || w0.pos > keyTile.size()) return 0;
    extendBorders8(f0Y);
    extendBorders8(f0U);
    extendBorders8(f0V);

    // ---- frame 1: source shifted down 4 rows, single-ref LAST decision ----
    pixels::Plane s1Y(64, 64, 8), s1U(32, 32, 8), s1V(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) s1Y.at(x, y) = srcY.at(x, y >= 4 ? y - 4 : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            s1U.at(x, y) = srcU.at(x, y >= 2 ? y - 2 : 0);
            s1V.at(x, y) = srcV.at(x, y >= 2 ? y - 2 : 0);
        }
    pipeline::InterDecisionInput in1{};
    in1.srcY = &s1Y.at(0, 0);
    in1.srcStrideY = static_cast<std::uint32_t>(s1Y.stride());
    in1.srcU = &s1U.at(0, 0);
    in1.srcStrideU = static_cast<std::uint32_t>(s1U.stride());
    in1.srcV = &s1V.at(0, 0);
    in1.srcStrideV = static_cast<std::uint32_t>(s1V.stride());
    in1.refY = &f0Y.at(0, 0);
    in1.refStrideY = static_cast<std::uint32_t>(f0Y.stride());
    in1.refU = &f0U.at(0, 0);
    in1.refStrideU = static_cast<std::uint32_t>(f0U.stride());
    in1.refV = &f0V.at(0, 0);
    in1.refStrideV = static_cast<std::uint32_t>(f0V.stride());
    in1.qindex = 100;
    in1.fullLambda = 33847u;
    in1.allowHighPrecisionMv = 1;
    in1.distToCostTh = 0xFFFF;
    pipeline::cl::ClBlk blk1{};
    pipeline::InterDecisionTrace tr1{};
    // P4-3b: carried full-RD state for frame 1 and frame 2 (one per leaf).
    std::vector<pipeline::InterCarriedState> gridCarried(2);
    const std::uint32_t chosen1 =
        pipeline::decideInterBlock64(in1, &blk1, &tr1, gridCarried.data());
    // The artifact-A cell oracle: chosen candidate 1 = NEWMV, mv (4,-32),
    // predmv (0,0), drl 0, single ref LAST.
    if (chosen1 != 1) return 0;
    if ((int)blk1.block_mi.mode != 16 || blk1.block_mi.mv[0][0] != 4 ||
        blk1.block_mi.mv[0][1] != -32 || blk1.block_mi.ref_frame[0] != 1 ||
        blk1.block_mi.ref_frame[1] != -1)
        return 0;

    entropy::AomWriter w1{};
    w1.ec.buf = i1Tile.data();
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa na1Y, na1U, na1V;
    std::memset(&na1Y, 0xFF, sizeof(na1Y));
    std::memset(&na1U, 0xFF, sizeof(na1U));
    std::memset(&na1V, 0xFF, sizeof(na1V));
    const pipeline::InterSearchedMultiRefPlan plan1 = fillMultiRefPlan(blk1);
    pipeline::encodeFrameInterQ(s1Y, s1U, s1V, f0Y, f0U, f0V, r1Y, r1U, r1V, c1Y.data(), c1U.data(),
                                c1V.data(), e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V,
                                &interPredictAdapter, 64, nullptr, nullptr, 1, nullptr, nullptr,
                                nullptr, &plan1);
    if (w1.pos == 0 || w1.pos > i1Tile.size()) return 0;
    extendBorders8(r1Y);
    extendBorders8(r1U);
    extendBorders8(r1V);

    // ---- frame 2: multi-ref + compound decision over r1 (LAST) and f0 (BWDREF) ----
    // Artifact C (maskedFrame2 == false): source = 50/50 average of the two
    // recons; the average-compound candidate (NEAREST_NEARESTMV,
    // LAST(0,0)+BWDREF(0,0)) predicts it exactly, so the chosen block is the
    // group-0 compound-average path (the masked DIFFWTD candidates are
    // injected, searched and fast-costed in the same trace but do not win).
    // Artifact C2 (maskedFrame2 == true): source = the DIFFWTD_38 masked blend
    // of r1 and f0 (the l17 diffwtd mask builder + the reference blend
    // formula, full-pel at MV 0/0); the group-1 DIFFWTD candidate predicts it
    // exactly and wins, so the emitted tile signals comp_group_idx = 1 and the
    // mask literal.
    pixels::Plane s2Y(64, 64, 8), s2U(32, 32, 8), s2V(32, 32, 8);
    if (maskedFrame2) {
        alignas(16) std::uint8_t mask[64 * 64];
        inter::buildCompoundDiffwtdMask(mask, inter::Diffwtd38, &r1Y.at(0, 0), r1Y.stride(),
                                        &f0Y.at(0, 0), f0Y.stride(), 64, 64);
        inter::blendA64Mask(&s2Y.at(0, 0), (std::uint32_t)s2Y.stride(), &r1Y.at(0, 0),
                            (std::uint32_t)r1Y.stride(), &f0Y.at(0, 0),
                            (std::uint32_t)f0Y.stride(), mask, 64, 64, 64, 0, 0);
        // Chroma: the luma mask subsampled 2x2 (the reference's subw/subh = 1
        // blend arm at 4:2:0).
        inter::blendA64Mask(&s2U.at(0, 0), (std::uint32_t)s2U.stride(), &r1U.at(0, 0),
                            (std::uint32_t)r1U.stride(), &f0U.at(0, 0),
                            (std::uint32_t)f0U.stride(), mask, 64, 32, 32, 1, 1);
        inter::blendA64Mask(&s2V.at(0, 0), (std::uint32_t)s2V.stride(), &r1V.at(0, 0),
                            (std::uint32_t)r1V.stride(), &f0V.at(0, 0),
                            (std::uint32_t)f0V.stride(), mask, 64, 32, 32, 1, 1);
    } else {
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                s2Y.at(x, y) = (std::uint8_t)((f0Y.at(x, y) + r1Y.at(x, y) + 1) >> 1);
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                s2U.at(x, y) = (std::uint8_t)((f0U.at(x, y) + r1U.at(x, y) + 1) >> 1);
                s2V.at(x, y) = (std::uint8_t)((f0V.at(x, y) + r1V.at(x, y) + 1) >> 1);
            }
    }
    pipeline::InterDecisionInput in2{};
    in2.srcY = &s2Y.at(0, 0);
    in2.srcStrideY = static_cast<std::uint32_t>(s2Y.stride());
    in2.srcU = &s2U.at(0, 0);
    in2.srcStrideU = static_cast<std::uint32_t>(s2U.stride());
    in2.srcV = &s2V.at(0, 0);
    in2.srcStrideV = static_cast<std::uint32_t>(s2V.stride());
    in2.refY = &r1Y.at(0, 0);
    in2.refStrideY = static_cast<std::uint32_t>(r1Y.stride());
    in2.refU = &r1U.at(0, 0);
    in2.refStrideU = static_cast<std::uint32_t>(r1U.stride());
    in2.refV = &r1V.at(0, 0);
    in2.refStrideV = static_cast<std::uint32_t>(r1V.stride());
    in2.ref1Y = &f0Y.at(0, 0);
    in2.ref1StrideY = static_cast<std::uint32_t>(f0Y.stride());
    in2.ref1U = &f0U.at(0, 0);
    in2.ref1StrideU = static_cast<std::uint32_t>(f0U.stride());
    in2.ref1V = &f0V.at(0, 0);
    in2.ref1StrideV = static_cast<std::uint32_t>(f0V.stride());
    in2.multiRef = 1;
    in2.enableMaskedCompound = 1;
    in2.qindex = 100;
    in2.fullLambda = 33847u;
    in2.allowHighPrecisionMv = 1;
    in2.distToCostTh = 0xFFFF;
    pipeline::cl::ClBlk blk2{};
    pipeline::InterDecisionTrace tr2{};
    const std::uint32_t chosen2 =
        pipeline::decideInterCompoundBlock64(in2, &blk2, &tr2, gridCarried.data() + 1);
    if (chosen2 >= pipeline::kInterDecisionMaxCands) return 0;
    if (maskedFrame2) {
        // The C2 cell's oracle: the chosen block must be the group-1 DIFFWTD
        // compound at MV 0/0 (mask_type 0) so the emitted stream exercises the
        // masked-compound symbols; refuse to emit an artifact that silently
        // fell back to a group-0 average.
        if (blk2.block_mi.comp_group_idx != 1 ||
            blk2.block_mi.interinter_type != (std::uint8_t)inter::CompoundDiffwtd ||
            blk2.block_mi.mask_type != (std::uint8_t)inter::Diffwtd38 ||
            blk2.block_mi.mode != 17 /* NEAREST_NEARESTMV */ ||
            blk2.block_mi.mv[0][0] != 0 || blk2.block_mi.mv[0][1] != 0 ||
            blk2.block_mi.mv[1][0] != 0 || blk2.block_mi.mv[1][1] != 0)
            return 0;
    }
    if (trace2 != nullptr) *trace2 = tr2;
    const pipeline::InterSearchedMultiRefPlan plan2 = fillMultiRefPlan(blk2);

    entropy::AomWriter w2{};
    w2.ec.buf = i2Tile.data();
    entropy::EcFrameContext fc2;
    entropy::DcSignLevelCoeffNa na2Y, na2U, na2V;
    std::memset(&na2Y, 0xFF, sizeof(na2Y));
    std::memset(&na2U, 0xFF, sizeof(na2U));
    std::memset(&na2V, 0xFF, sizeof(na2V));
    pipeline::encodeFrameInterQ(s2Y, s2U, s2V, r1Y, r1U, r1V, r2Y, r2U, r2V, c2Y.data(), c2U.data(),
                                c2V.data(), e2Y, e2U, e2V, 100, &w2, &fc2, &na2Y, &na2U, &na2V,
                                &interPredictAdapter, 64, nullptr, nullptr, 1, &f0Y, &f0U, &f0V,
                                &plan2);
    if (w2.pos == 0 || w2.pos > i2Tile.size()) return 0;

    // TD + SPS(multi, masked=1) + key OBU + TD + inter1 v5 + TD + inter2 v5.
    bitstream::InterFrameHeaderParams h1{};
    h1.refreshFrameMask = 0x02;  // refresh slot 1 (frame 1 recon)
    for (int i = 0; i < 7; ++i) h1.refDpbIndex[i] = 0;  // all refs -> slot 0 (key)
    h1.referenceMode = 2;  // REFERENCE_MODE_SELECT
    h1.allowHighPrecisionMv = 1;
    h1.txModeSelect = 1;  // P4-3b: TX_MODE_SELECT header (carried TX state)
    bitstream::InterFrameHeaderParams h2{};
    h2.refreshFrameMask = 0x04;  // refresh slot 2
    for (int i = 0; i < 7; ++i) h2.refDpbIndex[i] = 0;
    h2.refDpbIndex[0] = 1;  // LAST -> slot 1 (frame 1 recon)
    h2.refDpbIndex[4] = 0;  // BWDREF -> slot 0 (key)
    h2.referenceMode = 2;
    h2.allowHighPrecisionMv = 1;
    h2.txModeSelect = 1;  // P4-3b: TX_MODE_SELECT header (carried TX state)

    std::vector<std::uint8_t> tu(3 * (2 + 64) + 32768 * 3 + 64, 0);
    const std::uint32_t tuSize =
        bitstream::assembleThreeFrameTUv5(tu.data(), keyTile.data(), w0.pos, i1Tile.data(), w1.pos,
                                          h1, i2Tile.data(), w2.pos, h2, 64);
    if (tuSize == 0 || tuSize > dst_bytes) return 0;
    if (recon2Y != nullptr) *recon2Y = r2Y;
    if (recon2U != nullptr) *recon2U = r2U;
    if (recon2V != nullptr) *recon2V = r2V;
    std::memcpy(dst, tu.data(), tuSize);
    return tuSize;
}

std::uint32_t encodeSearchedInterCompoundFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                               const pixels::Plane& srcY, const pixels::Plane& srcU,
                                               const pixels::Plane& srcV, pixels::Plane* recon2Y,
                                               pixels::Plane* recon2U, pixels::Plane* recon2V) {
    return encodeSearchedInter3Frame(dst, dst_bytes, srcY, srcU, srcV, false, recon2Y, recon2U,
                                     recon2V, nullptr);
}

std::uint32_t encodeSearchedInterMaskedFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                             const pixels::Plane& srcY, const pixels::Plane& srcU,
                                             const pixels::Plane& srcV,
                                             pixels::Plane* recon2Y, pixels::Plane* recon2U,
                                             pixels::Plane* recon2V,
                                             pipeline::InterDecisionTrace* trace2) {
    return encodeSearchedInter3Frame(dst, dst_bytes, srcY, srcU, srcV, true, recon2Y, recon2U,
                                     recon2V, trace2);
}

// P4-6 F0: the 4-frame all-intra fixture. All four frames derive from the CS4
// c32 pattern (the color keyframe artifacts' source): frame 0 is the base;
// frames 1..3 are shifted copies so every frame has distinct content and a
// distinct decode-side recon.
void f0FourFrameSources(std::uint8_t y[4][4096], std::uint8_t u[4][1024],
                        std::uint8_t v[4][1024]) {
    std::uint8_t baseY[64][64];
    std::uint8_t baseU[32][32];
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c)
            baseY[r][c] = static_cast<std::uint8_t>((r < 32) ? (c + r + 1) : 0);
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c)
            baseU[r][c] = static_cast<std::uint8_t>((r < 16) ? 2 * (c + r + 2) : 0);
    const int shiftX[4] = {0, 0, 4, 4};
    const int shiftY[4] = {0, 4, 0, 4};
    for (int f = 0; f < 4; ++f) {
        const int sx = shiftX[f] >> 1;  // chroma shift (4:2:0)
        const int sy = shiftY[f] >> 1;
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) {
                const int srcR = r >= shiftY[f] ? r - shiftY[f] : 0;
                const int srcC = c >= shiftX[f] ? c - shiftX[f] : 0;
                y[f][r * 64 + c] = baseY[srcR][srcC];
            }
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) {
                const int srcR = r >= sy ? r - sy : 0;
                const int srcC = c >= sx ? c - sx : 0;
                u[f][r * 32 + c] = baseU[srcR][srcC];
                v[f][r * 32 + c] = static_cast<std::uint8_t>(255 - baseU[srcR][srcC]);
            }
    }
}

std::uint32_t encodeF0FourFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                std::uint8_t* reconOut, std::uint32_t reconBytes) {
    if (dst == nullptr) return 0;
    if (reconOut != nullptr && reconBytes < 4u * 6144u) return 0;
    std::uint8_t srcY[4][4096], srcU[4][1024], srcV[4][1024];
    f0FourFrameSources(srcY, srcU, srcV);
    bitstream::StreamConfig sc{};
    sc.width = 64;
    sc.height = 64;
    sc.maxWidth = 64;
    sc.maxHeight = 64;
    sc.stillPicture = 0;  // multi-frame: N frames, SPS still_picture = 0
    sc.monochrome = 0;
    sc.frameRate = 30.0;
    // The session's RPS/slot-table state for the all-intra sequence: one
    // allintra KEY_FRAME RPS per frame (refresh_frame_mask 0xFF, primary_ref
    // PRIMARY_REF_NONE); every frame resets the ref-mgmt slots and its CDFs.
    pipeline::pd::PdCtx pdCtx{};
    pipeline::pd::initPdContextDefaults(&pdCtx);
    std::uint32_t offset = 0;
    for (int f = 0; f < 4; ++f) {
        pixels::Plane sy(64, 64, 8), su(32, 32, 8), sv(32, 32, 8);
        pixels::Plane ry(64, 64, 8), ru(32, 32, 8), rv(32, 32, 8);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) sy.at(c, r) = srcY[f][r * 64 + c];
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) {
                su.at(c, r) = srcU[f][r * 32 + c];
                sv.at(c, r) = srcV[f][r * 32 + c];
            }
        std::vector<std::int32_t> coeffsY(4096, 0), coeffsU(1024, 0), coeffsV(1024, 0);
        std::uint8_t modesY[1] = {0}, modesU[1] = {0}, modesV[1] = {0};
        std::uint16_t eobsY[1] = {0}, eobsU[1] = {0}, eobsV[1] = {0};
        std::vector<std::uint8_t> tile(1 << 16, 0);
        entropy::AomWriter w{};
        entropy::EcFrameContext fc{};  // fresh default CDFs: KEY_FRAME resets them
        entropy::DcSignLevelCoeffNa naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        w.ec.buf = tile.data();
        pipeline::encodeFrameChromaQ(sy, su, sv, ry, ru, rv, coeffsY.data(), coeffsU.data(),
                                     coeffsV.data(), modesY, modesU, modesV, eobsY, eobsU,
                                     eobsV, 100, 64, &w, &fc, &naY, &naU, &naV);
        if (w.pos == 0 || w.pos > tile.size()) return 0;

        pipeline::pd::RpsPcs pcs{};
        pcs.allintra = 1;
        pcs.slice_type = pipeline::pd::kISlice;
        pcs.frame_type = pipeline::pd::kKeyFrame;
        pcs.picture_number = static_cast<std::uint64_t>(f);
        pcs.temporal_layer_index = 2;
        pcs.hierarchical_levels = 3;
        pcs.pred_structure = pipeline::pd::kPredAllIntra;
        pipeline::pd::SframeEnc enc{};
        pipeline::pd::generateRpsInfo(pcs, pdCtx, enc, 0, 0);
        pipeline::pd::RpsHeaderState hs{};
        pipeline::pd::rpsHeaderState(pcs, &hs);
        bitstream::FrameConfig frame{};
        frame.frameType = 0;  // KEY_FRAME
        frame.baseQIdx = 100;
        frame.refreshFrameMask = hs.refresh_frame_mask;

        if (offset > dst_bytes) return 0;
        const std::uint32_t tuSize =
            bitstream::assembleFrameTu(dst + offset, sc, frame, tile.data(),
                                       static_cast<std::uint32_t>(w.pos));
        if (tuSize == 0 || tuSize > dst_bytes - offset) return 0;
        offset += tuSize;
        if (reconOut != nullptr) {
            std::uint8_t* rf = reconOut + static_cast<std::size_t>(f) * 6144u;
            for (int r = 0; r < 64; ++r)
                for (int c = 0; c < 64; ++c) rf[r * 64 + c] = ry.at(c, r);
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) {
                    rf[4096 + r * 32 + c] = ru.at(c, r);
                    rf[5120 + r * 32 + c] = rv.at(c, r);
                }
        }
    }
    return offset;
}

// P4-6 F1: the low-delay P session state. The 128-px plane padding covers the
// l17 predictor's UMV-border reach for every searched MV; the border is
// replicated to the full padding so the predictor reads frame-edge values
// exactly like the decoder's UMV border (the P2-10b contract).
static constexpr int kF1Border = 128;
static constexpr int kF1Extend = kF1Border - 1;

struct LowDelayPEncoder {
    LowDelayPEncoder(int g, bool restoration, int w, int h, bool mono, bool hbd, bool db,
                      bool cd, bool c444, bool c422, int bd)
        : gopSize(g),
          restoration(restoration),
          deblock(db),
          cdef(cd),
          width(w),
          height(h),
          monochrome(mono),
          hbd10(hbd),
          chroma444(c444),
          chroma422(c422),
          bitDepth(bd),
          frameIndex(0),
          prevY(w, h, kF1Border),
          prevSrcY(w, h, kF1Border),
          prevGmWmtype(0),
          prevGmWmmat{0, 0, 0, 0, 0, 0},
          prevU(c444 ? w : w / 2, (c444 || c422) ? h : h / 2, kF1Border),
          prevV(c444 ? w : w / 2, (c444 || c422) ? h : h / 2, kF1Border),
          tileBuf(1 << 16, 0) {
        pipeline::pd::initPdContextDefaults(&pdCtx);
        for (int s = 0; s < 8; ++s) dpbPictureNumber[s] = 0;
        if (hbd10) {
            const int strideY = w + 2 * kF1Border;
            const int strideC = (c444 ? w : w / 2) + 2 * kF1Border;
            prevY16.assign((std::size_t)strideY * (h + 2 * kF1Border), 0);
            prevU16.assign((std::size_t)strideC * (((c444 || c422) ? h : h / 2) + 2 * kF1Border), 0);
            prevV16.assign((std::size_t)strideC * (((c444 || c422) ? h : h / 2) + 2 * kF1Border), 0);
        }
    }
    int gopSize;
    bool restoration;
    bool deblock;
    bool cdef;
    int width;
    int height;
    bool monochrome;
    bool hbd10;
    bool chroma444;
    bool chroma422;
    int bitDepth;
    std::uint32_t frameIndex;
    pixels::Plane prevY;
    // P4-12j: the previous input source frame (the reference source the
    // frame-level CORNERS global-motion estimation compares against).
    pixels::Plane prevSrcY;
    // P4-12j: the previous frame's applied GM model (the reference picture's
    // global_motion[LAST] the next frame's header delta is written against).
    int prevGmWmtype;
    int prevGmWmmat[6];
    pixels::Plane prevU;
    pixels::Plane prevV;
    std::vector<std::uint16_t> prevY16;
    std::vector<std::uint16_t> prevU16;
    std::vector<std::uint16_t> prevV16;
    entropy::EcFrameContext cdf;
    pipeline::pd::PdCtx pdCtx;
    std::uint64_t dpbPictureNumber[8];
    std::vector<std::uint8_t> tileBuf;
};

static void extendBordersFull(pixels::Plane& p) {
    const int w = p.width(), h = p.height();
    for (int y = 0; y < h; ++y)
        for (int k = 1; k <= kF1Extend; ++k) {
            p.at(-k, y) = p.at(0, y);
            p.at(w - 1 + k, y) = p.at(w - 1, y);
        }
    for (int x = -kF1Extend; x < w + kF1Extend; ++x) {
        const int cx = x < 0 ? 0 : (x >= w ? w - 1 : x);
        for (int k = 1; k <= kF1Extend; ++k) {
            p.at(x, -k) = p.at(cx, 0);
            p.at(x, h - 1 + k) = p.at(cx, h - 1);
        }
    }
}

static void copyReconToPrev(const pixels::Plane& rY, const pixels::Plane& rU,
                            const pixels::Plane& rV, pixels::Plane* pY, pixels::Plane* pU,
                            pixels::Plane* pV) {
    for (int y = 0; y < rY.height(); ++y)
        for (int x = 0; x < rY.width(); ++x) pY->at(x, y) = rY.at(x, y);
    for (int y = 0; y < rU.height(); ++y)
        for (int x = 0; x < rU.width(); ++x) {
            pU->at(x, y) = rU.at(x, y);
            pV->at(x, y) = rV.at(x, y);
        }
    extendBordersFull(*pY);
    extendBordersFull(*pU);
    extendBordersFull(*pV);
}

static void extendBorders16(std::vector<std::uint16_t>& buf, int w, int h) {
    const int stride = w + 2 * kF1Border;
    auto at = [&](int x, int y) -> std::uint16_t& {
        return buf[(std::size_t)(y + kF1Border) * stride + (x + kF1Border)];
    };
    for (int y = 0; y < h; ++y)
        for (int k = 1; k <= kF1Extend; ++k) {
            at(-k, y) = at(0, y);
            at(w - 1 + k, y) = at(w - 1, y);
        }
    for (int x = -kF1Extend; x < w + kF1Extend; ++x) {
        int cx = x;
        if (cx < 0) cx = 0;
        if (cx >= w) cx = w - 1;
        for (int k = 1; k <= kF1Extend; ++k) {
            at(x, -k) = at(cx, 0);
            at(x, h - 1 + k) = at(cx, h - 1);
        }
    }
}

static void copyReconToPrev16(const std::uint16_t* rY, const std::uint16_t* rU,
                               const std::uint16_t* rV, LowDelayPEncoder* enc) {
    const int strideY = enc->width + 2 * kF1Border;
    const int cw = enc->chroma444 ? enc->width : enc->width / 2;
    const int ch = (enc->chroma444 || enc->chroma422) ? enc->height : enc->height / 2;
    const int strideC = cw + 2 * kF1Border;
    for (int y = 0; y < enc->height; ++y)
        for (int x = 0; x < enc->width; ++x)
            enc->prevY16[(std::size_t)(y + kF1Border) * strideY + x + kF1Border] =
                rY[y * enc->width + x];
    extendBorders16(enc->prevY16, enc->width, enc->height);
    if (rU != nullptr && rV != nullptr) {
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                enc->prevU16[(std::size_t)(y + kF1Border) * strideC + x + kF1Border] =
                    rU[y * cw + x];
                enc->prevV16[(std::size_t)(y + kF1Border) * strideC + x + kF1Border] =
                    rV[y * cw + x];
            }
        extendBorders16(enc->prevU16, cw, ch);
        extendBorders16(enc->prevV16, cw, ch);
    }
}

LowDelayPEncoder* lowDelayPCreate(int gopSize, bool restoration, int width, int height,
                                   bool monochrome, bool hbd10, bool deblock, bool cdef,
                                   bool chroma444, bool chroma422, int bitDepth) {
    if (gopSize < 1 || width < 64 || height < 64 || width > 4096 || height > 4096) return nullptr;
    if ((width % 64) != 0 || (height % 64) != 0) return nullptr;
    const int tileCols = width / 64;
    const int tileRows = height / 64;
    if (tileCols * tileRows > 128) return nullptr;
    return new LowDelayPEncoder(gopSize, restoration, width, height, monochrome, hbd10,
                                 deblock, cdef, chroma444, chroma422, bitDepth);
}

void lowDelayPDestroy(LowDelayPEncoder* enc) { delete enc; }

// P4-12p: 8-bit 4:2:0/mono ROTZOOM helpers.
// ROUND_POWER_OF_TWO_SIGNED (the l16 gm helper twin).
static std::int32_t ldpRoundPowerOfTwoSigned(std::int32_t value, int n) {
    return value < 0 ? -(((-value) + (1 << (n - 1))) >> n)
                     : ((value + (1 << (n - 1))) >> n);
}

// The GLOBALMV MV the decoder derives for a 64x64 block whose frame origin is
// (px, py): gm_get_motion_vector_enc evaluated at the block centre
// (miCol*4 + 32 - 1, miRow*4 + 32 - 1) of the 16.16 affine model, converted
// to the 3-fractional-bit translation precision (1/8 pel, high precision on).
static void ldpGmRotzoomTileMv(const int wmmat[6], int px, int py, int* mvx, int* mvy) {
    const int x = px + 31;
    const int y = py + 31;
    const int xc = (wmmat[2] - 65536) * x + wmmat[3] * y + wmmat[0];
    const int yc = wmmat[4] * x + (wmmat[5] - 65536) * y + wmmat[1];
    *mvx = ldpRoundPowerOfTwoSigned(xc, 13);
    *mvy = ldpRoundPowerOfTwoSigned(yc, 13);
}

// The tile decision's translation preset: the tile-centre MV in the encoder's
// TRANSLATION packing (wmmat[0] = y, wmmat[1] = x, >> 13 in
// gm_get_motion_vector_enc). GLOBALMV/NEARESTMV/new-mv predictors then carry
// the same MV the decoder derives from the frame ROTZOOM model for this tile,
// while the decision predicts and costs them translationally at that MV.
static void ldpGmRotzoomPreset(const int wmmat[6], int px, int py, int out[6]) {
    int mvx = 0, mvy = 0;
    ldpGmRotzoomTileMv(wmmat, px, py, &mvx, &mvy);
    out[0] = mvy << 13;
    out[1] = mvx << 13;
    out[2] = 65536;
    out[3] = 0;
    out[4] = 0;
    out[5] = 65536;
}

// The frame ROTZOOM model expressed in the tile window's coordinates: the
// window origin is (px - border, py - border) in frame luma pixels and the
// linear terms follow the ROTZOOM convention warpPlane enforces
// (wmmat[4] = -wmmat[3], wmmat[5] = wmmat[2]). The translation terms are
// wmmat[0] + a*ox + b*oy - ox (16.16 fixed point; -ox in pixels is -(ox<<16)).
static void ldpGmRotzoomWindowModel(const int wmmat[6], int px, int py, int border, int out[6]) {
    const int a = wmmat[2];
    const int b = wmmat[3];
    const int c = -wmmat[3];
    const int d = wmmat[2];
    const int ox = px - border;
    const int oy = py - border;
    out[0] = wmmat[0] + a * ox + b * oy - (ox << 16);
    out[1] = wmmat[1] + c * ox + d * oy - (oy << 16);
    out[2] = a;
    out[3] = b;
    out[4] = c;
    out[5] = d;
}

// Does the ROTZOOM footprint stay inside every tile's padded reference
// window? The tile window is [px - B, px + 64 + B) x [py - B, py + 64 + B)
// with B = kF1Border (the driver fills it from prevY/prevU/prevV, clamping at
// the frame edges). The affine warp evaluates the model over the luma
// rectangle [px - 8, px + 78] x [py - 8, py + 78] (the 8x8 warp centres, the
// luma and chroma tap reach); an affine map's extrema over a rectangle are at
// its corners. Inside a direction that is not a frame edge the mapped window
// position must stay 16 px inside the window (8 chroma px cover the chroma
// taps); at a frame edge the padding replicates the frame edge, so the window
// clamp equals the decoder's frame clamp and no margin is needed there.
static bool ldpGmRotzoomFits(const int wmmat[6], int W, int H) {
    const int B = kF1Border;
    const int a = wmmat[2], b = wmmat[3];
    const int c = -wmmat[3], d = wmmat[2];
    const int winW = 64 + 2 * B;
    constexpr int kLo = 16 << 16;
    const int kHi = (winW - 1 - 16) << 16;
    const int rect[2] = {-8, 78};
    for (int py = 0; py < H; py += 64) {
        for (int px = 0; px < W; px += 64) {
            const int ox = px - B, oy = py - B;
            int minX = 0, maxX = 0, minY = 0, maxY = 0;
            bool first = true;
            for (int yi = 0; yi < 2; ++yi)
                for (int xi = 0; xi < 2; ++xi) {
                    const int x = px + rect[xi];
                    const int y = py + rect[yi];
                    const int fx = (a * x + b * y + wmmat[0]) - (ox << 16);
                    const int fy = (c * x + d * y + wmmat[1]) - (oy << 16);
                    if (first) {
                        minX = maxX = fx;
                        minY = maxY = fy;
                        first = false;
                    } else {
                        minX = std::min(minX, fx);
                        maxX = std::max(maxX, fx);
                        minY = std::min(minY, fy);
                        maxY = std::max(maxY, fy);
                    }
                }
            if (px > 0 && minX < kLo) return false;
            if (px + 64 < W && maxX > kHi) return false;
            if (py > 0 && minY < kLo) return false;
            if (py + 64 < H && maxY > kHi) return false;
        }
    }
    return true;
}

static std::uint32_t lowDelayPEncodeMultiTile(
    LowDelayPEncoder* enc, const pixels::Plane& srcY, const pixels::Plane& srcU,
    const pixels::Plane& srcV, std::uint8_t* dst, std::uint32_t dstBytes,
    pixels::Plane* reconY, pixels::Plane* reconU, pixels::Plane* reconV,
    F1FrameDecision* result, std::uint8_t baseQIdx, std::uint32_t fullLambda,
    double frameRate, int maxWidth, int maxHeight, int level) {
    const int W = enc->width, H = enc->height;
    const int cw = enc->chroma444 ? W : W / 2;
    const int ch = (enc->chroma444 || enc->chroma422) ? H : H / 2;
    const int sbCols = W / 64, sbRows = H / 64;
    int tileColsLog2 = 0;
    while ((1 << tileColsLog2) < sbCols) ++tileColsLog2;
    int tileRowsLog2 = 0;
    while ((1 << tileRowsLog2) < sbRows) ++tileRowsLog2;
    const int tileCount = sbCols * sbRows;
    if (tileCount < 1 || tileCount > 128) return 0;
    const bool keyframe = (enc->frameIndex % static_cast<std::uint32_t>(enc->gopSize)) == 0;

    pipeline::pd::RpsPcs pcs{};
    pcs.allintra = 0;
    pcs.rtc = 0;
    pcs.mrp.referencing_scheme = 0;
    pcs.mrp.base_ref_list0_count = 1;
    pcs.mrp.base_ref_list1_count = 0;
    pcs.mrp.non_base_ref_list0_count = 1;
    pcs.mrp.non_base_ref_list1_count = 0;
    pcs.mrp.ld_reduce_ref_buffs = 0;
    pcs.mrp.flat_max_refs = 8;
    pcs.hierarchical_levels = 0;
    pcs.scs_hierarchical_levels = 0;
    pcs.temporal_layer_index = 0;
    pcs.pred_type = pipeline::pd::kPredLowDelay;
    pcs.pred_structure = pipeline::pd::kPredLowDelay;
    pcs.rate_control_mode = 0;
    pcs.picture_number = static_cast<std::uint64_t>(enc->frameIndex);
    pcs.pred_struct_entry_count = static_cast<std::uint32_t>(enc->gopSize);
    if (keyframe) {
        pcs.slice_type = pipeline::pd::kISlice;
        pcs.frame_type = pipeline::pd::kKeyFrame;
        pcs.update_type = pipeline::pd::kKfUpdate;
    } else {
        pcs.slice_type = pipeline::pd::kPSlice;
        pcs.frame_type = pipeline::pd::kInterFrame;
        pcs.update_type = pipeline::pd::kLfUpdate;
    }
    for (int s = 0; s < 8; ++s) enc->pdCtx.dpb_picture_number[s] = enc->dpbPictureNumber[s];
    pipeline::pd::SframeEnc sframeEnc{};
    pipeline::pd::generateRpsInfo(pcs, enc->pdCtx, sframeEnc, 0, 0);
    pipeline::pd::RpsHeaderState hs{};
    pipeline::pd::rpsHeaderState(pcs, &hs, 1);

    // P4-12q: the frame-start CDF snapshot and the per-tile working context
    // are large (EcFrameContext holds every CDF family). Keep both on the heap
    // so the Release 1 MB stack keeps room for the windowed ROTZOOM emission
    // chain; the decoded/emitted behaviour is unchanged.
    std::vector<entropy::EcFrameContext> frameBaseStore(1);
    frameBaseStore[0] = enc->cdf;
    entropy::EcFrameContext& frameBase = frameBaseStore[0];
    const std::vector<std::uint8_t> baseInter = pipeline::interCdfSnapshot();
    std::vector<std::uint8_t> lastTileInter;
    std::vector<pipeline::cl::ClBlk> tileDecisions((std::size_t)tileCount);
    int frameDeblockLevels[4] = {0, 0, 0, 0};
    int frameCdefStrength[2] = {0, 0};
    std::vector<std::uint8_t> preFilteredY, preFilteredU, preFilteredV;
    l10_filters::restoration::RestorationInfo frameRsi[3]{};
    int frameRestType[3] = {0, 0, 0};
    int frameRestUnitSize[3] = {0, 0, 0};
    l10_filters::restoration::SaverCm frameCm{};
    std::vector<entropy::RestorationUnitInfo> entUnits[3];
    const entropy::RestorationUnitInfo* entUnitPtrs[3] = {nullptr, nullptr, nullptr};
    std::vector<std::vector<std::uint8_t>> tileData;
    tileData.reserve(static_cast<std::size_t>(tileCount));
    std::vector<std::int32_t> coeffsY(4096, 0), coeffsU(4096, 0), coeffsV(4096, 0);
    std::uint16_t eobsY[64] = {0}, eobsU[64] = {0}, eobsV[64] = {0};
    // P4-12j: frame-level global motion for the 8-bit 4:2:0/mono P frames
    // (reference gm_level 2: CORNERS correspondence over the full current
    // source vs the previous source frame, search TRANSLATION..ROTZOOM).
    // Runs once per P frame before the tile decisions; each tile decision gets
    // the fixed model as a preset (gmPresetWmtype/Wmmat) and the frame header
    // carries the same set_global_motion_field model for LAST_FRAME.
    // Named deviation: the ME-SAD level gate uses the zero-motion frame SAD as
    // the total_me_sad proxy (the per-tile ME distortion is not exposed), so
    // GM runs whenever the frame pair has motion signal; the 4:4:4/4:2:2 and
    // HBD paths and the 64x64 no-filter single-tile path keep identity GM.
    int gmWmtype = 0;
    int gmWmmat[6] = {0, 0, 0, 0, 0, 0};
    // P4-12k (fix-forward of P4-12j): TRANSLATION models are accepted on the
    // 8-bit 4:2:0/mono multi-tile grids. A TRANSLATION GLOBALMV MV is constant
    // over the frame (gm_get_motion_vector, aom mv.h:245-272: row = wmmat[0] >>
    // 13, col = wmmat[1] >> 13), so the tile-local decision at origin (0,0) and
    // the decoder's frame-position derivation agree. P4-12k rejected
    // ROTZOOM/AFFINE then (their GLOBALMV MV and warp prediction depend on the
    // block's frame position, mv.h:275-296; measured then: rotated 128x128
    // content mismatched the decoders on 34,259 bytes).
    // P4-12o: with the P4-12m ref-MV stack fill (empty nearest/near slots take
    // the global MV, matching the decoder) the earlier out-of-scope grid
    // mismatches (192x128 3x2, 128x256 2x4, 64x128 1x2, 320x192 5x3, 384x256
    // 6x4) are gone: every 64x64 tile grid is eligible for the TRANSLATION
    // model.
    // P4-12p: ROTZOOM is accepted on the 8-bit 4:2:0/mono multi-tile path when
    // the warped footprint fits every tile's padded reference window;
    // AFFINE is not produced by the gm_level 2 estimator and, like 4:4:4/4:2:2
    // and HBD, keeps the identity model for nontranslational estimates.
    // P4-12m: the 8-bit 4:4:4/4:2:2 searched leaf carries the same frame-level
    // TRANSLATION model on the verified grids. Its per-tile proxy decision and
    // real-plane re-rank use the preset, and the ref-MV stack fills empty
    // slots with the global MV (gridAmvp), so NEARESTMV/GLOBALMV decisions
    // match the decoder's MV derivation.
    // P4-12p: on the 8-bit 4:2:0/mono multi-tile path a ROTZOOM model (the
    // estimator's search end) is accepted when the whole warped footprint of
    // every tile stays inside the tile's padded reference window
    // (ldpGmRotzoomFits). The decisions keep their translation preset at the
    // tile-centre global MV (the decoder's frame-position derivation for this
    // 64x64 tile); the emission predicts GLOBALMV through the warp with the
    // window model and the 128-px padded window around the tile (gmBorder).
    // 4:4:4/4:2:2 and HBD keep the TRANSLATION-only rule.
    int gmBorder = 0;
    if (!keyframe) {
        std::int64_t totalSad = 0;
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) {
                const int d = (int)srcY.at(c, r) - (int)enc->prevSrcY.at(c, r);
                totalSad += (d < 0 ? -d : d);
            }
        pipeline::GmControls gmc{};
        pipeline::setGmControlsLevel2(&gmc, /*allowHighPrecisionMv*/ 1);
        // Heap corners buffer: the Release CLI/test executables keep the
        // default 1 MB stack (the 32 MB /STACK option is ASan-only), and a
        // 32 KB stack array here pushed the restoration low-delay P path into
        // a stack overflow in the Release CLI tests.
        std::vector<int> corners(2 * 4096);
        // The reference pre-processor's GM_FULL detection image is the input
        // picture: frm_corners = svt_av1_fast_corner_detect(input_pic)
        // (global_me.c:84-90).
        const int numCorners = l10_filters::corner_detect::fastCornerDetect(
            &srcY.at(0, 0), W, H, (int)srcY.stride(), corners.data(), 4096);
        if (numCorners > 0) {
            pipeline::GmMeView mev{};
            mev.maxCand = 1;
            mev.maxRefs = 1;
            mev.maxL0 = 1;
            mev.b64Size = 64;
            mev.alignedWidth = W;
            mev.alignedHeight = H;
            mev.b64TotalCount = (std::uint32_t)(sbCols * sbRows);
            pipeline::GmResult gr{};
            pipeline::estimateGlobalMotion(&srcY.at(0, 0), (int)srcY.stride(),
                                           &enc->prevSrcY.at(0, 0),
                                           (int)enc->prevSrcY.stride(), W, H, totalSad,
                                           mev.b64TotalCount, mev, gmc, &gr, corners.data(),
                                           numCorners);
            if (gr.applied && gr.field.wmtype == 1 /* TRANSLATION */) {
                gmWmtype = 1;
                for (int k = 0; k < 6; ++k) gmWmmat[k] = gr.field.wmmat[k];
            } else if (gr.applied && gr.field.wmtype == 2 /* ROTZOOM */ &&
                       ldpGmRotzoomFits(gr.field.wmmat, W, H)) {
                gmWmtype = 2;
                for (int k = 0; k < 6; ++k) gmWmmat[k] = gr.field.wmmat[k];
                // The ROTZOOM convention warpPlane enforces; the estimator
                // already returns it, pin it here so the window translation
                // and the header agree.
                gmWmmat[4] = -gmWmmat[3];
                gmWmmat[5] = gmWmmat[2];
                // The header transmits ROTZOOM translation terms with 6
                // fractional bits (>> 10) and the alpha terms with 15
                // fractional bits (>> 1): quantize the model to that precision
                // so the encoder's warp is exactly the decoder's reconstructed
                // model, and keep the transmitted values inside the signed
                // subexp bounds (n = 1 << HD_GM_ABS_TRANS_BITS).
                gmWmmat[0] = (gmWmmat[0] >> 10) << 10;
                gmWmmat[1] = (gmWmmat[1] >> 10) << 10;
                gmWmmat[2] = (gmWmmat[2] >> 1) << 1;
                gmWmmat[3] = (gmWmmat[3] >> 1) << 1;
                const int t0 = gmWmmat[0] >> 10, t1 = gmWmmat[1] >> 10;
                const int a2 = (gmWmmat[2] >> 1) - 32768, a3 = gmWmmat[3] >> 1;
                if (t0 < -4096 || t0 > 4096 || t1 < -4096 || t1 > 4096 ||
                    a2 < -4096 || a2 > 4096 || a3 < -4096 || a3 > 4096) {
                    gmWmtype = 0;
                    for (int k = 0; k < 6; ++k) gmWmmat[k] = 0;
                } else {
                    gmBorder = kF1Border;
                }
            }
        }
    }
    int tileIndex = 0;
    for (int ty = 0; ty < sbRows; ++ty) {
        for (int tx = 0; tx < sbCols; ++tx, ++tileIndex) {
            const int px = tx * 64, py = ty * 64;
            const int tcw = enc->chroma444 ? 64 : 32;
            const int tch = (enc->chroma444 || enc->chroma422) ? 64 : 32;
            const int cx0 = enc->chroma444 ? px : px / 2;
            const int cy0 = (enc->chroma444 || enc->chroma422) ? py : py / 2;
            pixels::Plane srcYT(64, 64, 8), srcUT(tcw, tch, 8), srcVT(tcw, tch, 8);
            pixels::Plane recYT(64, 64, 8), recUT(tcw, tch, 8), recVT(tcw, tch, 8);
            for (int r = 0; r < 64; ++r)
                for (int c = 0; c < 64; ++c) srcYT.at(c, r) = srcY.at(px + c, py + r);
            for (int r = 0; r < tch; ++r)
                for (int c = 0; c < tcw; ++c) {
                    srcUT.at(c, r) = srcU.at(cx0 + c, cy0 + r);
                    srcVT.at(c, r) = srcV.at(cx0 + c, cy0 + r);
                }
            entropy::AomWriter wTile{};
            wTile.ec.buf = enc->tileBuf.data();
            std::vector<entropy::EcFrameContext> fcTileStore(1);
            entropy::EcFrameContext& fcTile = fcTileStore[0];
            if (!keyframe) fcTile = frameBase;
            if (keyframe) {
                if (enc->monochrome) {
                    entropy::DcSignLevelCoeffNaWide naWY, naWU, naWV;
                    std::memset(&naWY, 0xFF, sizeof(naWY));
                    std::memset(&naWU, 0xFF, sizeof(naWU));
                    std::memset(&naWV, 0xFF, sizeof(naWV));
                    pipeline::encodeFrameKeyframeGridQ(
                        srcYT, srcUT, srcVT, recYT, recUT, recVT, coeffsY.data(), coeffsU.data(),
                        coeffsV.data(), eobsY, eobsU, eobsV, baseQIdx, &wTile, &fcTile, &naWY,
                        &naWU, &naWV, 1, baseQIdx == 0 ?
1
                                                                    : 0);
                } else if (baseQIdx == 0 || enc->chroma444 || enc->chroma422) {
                    entropy::DcSignLevelCoeffNaWide naWY, naWU, naWV;
                    std::memset(&naWY, 0xFF, sizeof(naWY));
                    std::memset(&naWU, 0xFF, sizeof(naWU));
                    std::memset(&naWV, 0xFF, sizeof(naWV));
                    pipeline::encodeFrameKeyframeGridQ(
                        srcYT, srcUT, srcVT, recYT, recUT, recVT, coeffsY.data(), coeffsU.data(),
                        coeffsV.data(), eobsY, eobsU, eobsV, baseQIdx, &wTile, &fcTile, &naWY,
                        &naWU, &naWV, 0, baseQIdx == 0 ? 1 : 0, nullptr,
                        enc->chroma444 ? 1 : 0,
                        enc->chroma422 ? 1 : 0);
                } else {
                    entropy::DcSignLevelCoeffNa naY, naU, naV;
                    std::memset(&naY, 0xFF, sizeof(naY));
                    std::memset(&naU, 0xFF, sizeof(naU));
                    std::memset(&naV, 0xFF, sizeof(naV));
                    std::uint8_t modesY[1] = {0}, modesU[1] = {0}, modesV[1] = {0};
                    pipeline::encodeFrameChromaQ(
                        srcYT, srcUT, srcVT, recYT, recUT, recVT, coeffsY.data(), coeffsU.data(),
                        coeffsV.data(), modesY, modesU, modesV, eobsY, eobsU, eobsV, baseQIdx, 64,
                        &wTile, &fcTile, &naY, &naU, &naV);
                }
                if (tileIndex == tileCount - 1) enc->cdf = fcTile;
            } else {
                pixels::Plane refYT(64, 64, kF1Border), refUT(tcw, tch, kF1Border),
                    refVT(tcw, tch, kF1Border);
                for (int yy = -kF1Border; yy < 64 + kF1Border; ++yy) {
                    int fy = py + yy;
                    if (fy < 0) fy = 0;
                    if (fy >= H) fy = H - 1;
                    for (int xx = -kF1Border; xx < 64 + kF1Border; ++xx) {
                        int fx = px + xx;
                        if (fx < 0) fx = 0;
                        if (fx >= W) fx = W - 1;
                        refYT.at(xx, yy) = enc->prevY.at(fx, fy);
                    }
                }
                for (int yy = -kF1Border; yy < tch + kF1Border; ++yy) {
                    int fy = cy0 + yy;
                    if (fy < 0) fy = 0;
                    if (fy >= ch) fy = ch - 1;
                    for (int xx = -kF1Border; xx < tcw + kF1Border; ++xx) {
                        int fx = cx0 + xx;
                        if (fx < 0) fx = 0;
                        if (fx >= cw) fx = cw - 1;
                        refUT.at(xx, yy) = enc->prevU.at(fx, fy);
                        refVT.at(xx, yy) = enc->prevV.at(fx, fy);
                    }
                }
                pipeline::interCdfRestore(baseInter);
                entropy::DcSignLevelCoeffNa naY, naU, naV;
                std::memset(&naY, 0xFF, sizeof(naY));
                std::memset(&naU, 0xFF, sizeof(naU));
                std::memset(&naV, 0xFF, sizeof(naV));
                if (enc->chroma444 || enc->chroma422) {
                    // Steering item 3: real searched P path for 8-bit 4:4:4 /
                    // 4:2:2 low-delay P. The 64x64 inter decision runs on the
                    // real luma tile and a 4:2:0 chroma proxy downsampled from
                    // the real 4:4:4/4:2:2 chroma (named deviation: the
                    // decision chroma geometry is the 4:2:0 proxy). Prediction
                    // and residual coding use the real 4:4:4/4:2:2 planes at
                    // the searched mode/MV.
                    constexpr int kProxyBorder = 16;
                    pixels::Plane srcProxyU(32, 32, kProxyBorder), srcProxyV(32, 32, kProxyBorder);
                    pixels::Plane refProxyU(32, 32, kProxyBorder), refProxyV(32, 32, kProxyBorder);
                    auto proxyFill = [&](const pixels::Plane& real, int realW, int realH,
                                         pixels::Plane& dst) {
                        for (int py8 = -kProxyBorder; py8 < 32 + kProxyBorder; ++py8) {
                            for (int px8 = -kProxyBorder; px8 < 32 + kProxyBorder; ++px8) {
                                const int rx = enc->chroma444 ? px8 * 2 : px8;
                                const int ry = py8 * 2;
                                auto sample = [&](int x, int y) {
                                    const int cx = std::max(0, std::min(realW - 1, x));
                                    const int cy = std::max(0, std::min(realH - 1, y));
                                    return static_cast<int>(real.at(cx, cy));
                                };
                                if (enc->chroma444) {
                                    const int sum = sample(rx, ry) + sample(rx + 1, ry) +
                                                    sample(rx, ry + 1) + sample(rx + 1, ry + 1);
                                    dst.at(px8, py8) = static_cast<std::uint8_t>((sum + 2) >> 2);
                                } else {
                                    const int sum = sample(rx, ry) + sample(rx, ry + 1);
                                    dst.at(px8, py8) = static_cast<std::uint8_t>((sum + 1) >> 1);
                                }
                            }
                        }
                    };
                    proxyFill(srcUT, tcw, tch, srcProxyU);
                    proxyFill(srcVT, tcw, tch, srcProxyV);
                    proxyFill(refUT, tcw, tch, refProxyU);
                    proxyFill(refVT, tcw, tch, refProxyV);
                    pipeline::InterDecisionInput in{};
                    in.srcY = &srcYT.at(0, 0);
                    in.srcStrideY = static_cast<std::uint32_t>(srcYT.stride());
                    in.srcU = &srcProxyU.at(0, 0);
                    in.srcStrideU = static_cast<std::uint32_t>(srcProxyU.stride());
                    in.srcV = &srcProxyV.at(0, 0);
                    in.srcStrideV = static_cast<std::uint32_t>(srcProxyV.stride());
                    in.refY = &refYT.at(0, 0);
                    in.refStrideY = static_cast<std::uint32_t>(refYT.stride());
                    in.refU = &refProxyU.at(0, 0);
                    in.refStrideU = static_cast<std::uint32_t>(refProxyU.stride());
                    in.refV = &refProxyV.at(0, 0);
                    in.refStrideV = static_cast<std::uint32_t>(refProxyV.stride());
                    in.qindex = baseQIdx;
                    in.fullLambda = fullLambda;
                    in.allowHighPrecisionMv = 1;
                    in.distToCostTh = 0xFFFF;
                    // P4-12v: switchable interpolation filter search on the 8-bit
                    // 4:4:4/4:2:2 low-delay P multi-tile leaf. The proxy decision's
                    // IFS search runs on the real 64x64 luma and the 4:2:0 chroma
                    // proxy; the real-plane re-rank below scores each candidate
                    // with its decided pack through the real-format adapter.
                    // ROTZOOM frames keep the regular header (the windowed warp
                    // ignores the filter). The pinned legacy 64x64 plain path is
                    // untouched.
                    in.enableIfs = (gmBorder == 0) ? 1 : 0;
                    // P4-12m: the frame-level TRANSLATION model preset for the
                    // 4:4:4/4:2:2 proxy decision (and its real-plane re-rank).
                    if (gmWmtype != 0) {
                        if (gmBorder > 0) {
                            // P4-12q: ROTZOOM - the proxy decision's translation
                            // preset at the tile-centre global MV.
                            in.gmPresetWmtype = 1;
                            ldpGmRotzoomPreset(gmWmmat, px, py, in.gmPresetWmmat);
                        } else {
                            in.gmPresetWmtype = gmWmtype;
                            for (int k = 0; k < 6; ++k) in.gmPresetWmmat[k] = gmWmmat[k];
                        }
                    }
                    pipeline::cl::ClBlk blk{};
                    pipeline::InterDecisionTrace tr{};
                    std::vector<pipeline::InterCarriedState> carried(1);
                    (void)pipeline::decideInterBlock64(in, &blk, &tr, carried.data());
                    // Normalize the proxy's skip/tx_depth; the 8-bit skip and
                    // TX-depth decision below sets blk.block_mi.skip/tx_depth.
                    blk.block_mi.skip = 0;
                    blk.block_mi.tx_depth = 0;
                    if (gmBorder > 0) {
                        // P4-12q: ROTZOOM frame - every leaf is coded GLOBALMV
                        // and emitted through the windowed warp on the real
                        // 4:4:4/4:2:2 planes; the proxy decision's candidate
                        // trace is not re-ranked (the warp cost is not modelled
                        // in the 4:2:0 proxy; skip=0 / tx_depth=0 are emitted).
                        int winWm[6];
                        int mvx = 0, mvy = 0;
                        ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, winWm);
                        ldpGmRotzoomTileMv(gmWmmat, px, py, &mvx, &mvy);
                        blk.wm[0] = motion::amvp::WarpedMotionParams{};
                        blk.wm[0].wmtype = motion::amvp::ROTZOOM;
                        for (int k = 0; k < 6; ++k) blk.wm[0].wmmat[k] = winWm[k];
                        blk.block_mi.mode = (l16_rdo::PredictionMode)15;  // GLOBALMV
                        blk.block_mi.mv[0][0] = mvx;
                        blk.block_mi.mv[0][1] = mvy;
                        blk.block_mi.mv[1][0] = 0;
                        blk.block_mi.mv[1][1] = 0;
                    }
                    // Real 8-bit re-rank (steering item 3): the proxy decision
                    // supplies the candidate trace; every simple single-reference
                    // candidate is re-evaluated on the real 4:4:4/4:2:2 planes
                    // with 8-bit prediction at the real subsampling, real-plane
                    // prediction SSE (lossless; trace totalRate) or the 8-bit
                    // reconstruction/coefficient-bit scoring (lossy) and
                    // full_lambda_md[0]. The winner replaces the proxy
                    // decision's mode/MV/ref/predmv/DRL on the emitted ClBlk.
                    std::uint32_t rerankChosenIndex = tr.chosenIndex;
                    std::uint64_t rerankChosenCost = tr.chosenCost;
                    std::uint64_t rerankChosenDist = tr.fullDist;
                    if (tr.numCands > 0) {
                        pipeline::InterRerankInput rrIn{};
                        rrIn.srcY = &srcYT.at(0, 0);
                        rrIn.srcStrideY = static_cast<std::uint32_t>(srcYT.stride());
                        rrIn.srcU = &srcUT.at(0, 0);
                        rrIn.srcStrideU = static_cast<std::uint32_t>(srcUT.stride());
                        rrIn.srcV = &srcVT.at(0, 0);
                        rrIn.srcStrideV = static_cast<std::uint32_t>(srcVT.stride());
                        rrIn.refY = &refYT.at(0, 0);
                        rrIn.refStrideY = static_cast<std::uint32_t>(refYT.stride());
                        rrIn.refU = &refUT.at(0, 0);
                        rrIn.refStrideU = static_cast<std::uint32_t>(refUT.stride());
                        rrIn.refV = &refVT.at(0, 0);
                        rrIn.refStrideV = static_cast<std::uint32_t>(refVT.stride());
                        rrIn.fullLambda = fullLambda;
                        rrIn.chroma444 = enc->chroma444 ? 1 : 0;
                        rrIn.chroma422 = enc->chroma422 ? 1 : 0;
                        rrIn.qindex = baseQIdx;
                        rrIn.allowHighPrecisionMv = 1;
                        rrIn.interPredictionFn = &interPredictAdapter;
                        rrIn.skipSearch = 1;
                        rrIn.txSearch = 1;
                        // P3-6e: multi-type TXT in the real-plane re-rank: the
                        // lossy depth-1 luma TUs evaluate DCT_DCT vs IDTX and
                        // the emitter carries the chosen types (chroma follows
                        // the luma TU at its origin).
                        rrIn.txtSearch = 1;
                        if (gmBorder > 0) {
                            // P4-12s: ROTZOOM frame - score only the GLOBALMV
                            // candidate, predicted through the windowed warp
                            // on the real 4:4:4/4:2:2 planes, so skip/TX depth
                            // are decided on the real planes.
                            rrIn.gmBorder = gmBorder;
                            rrIn.gmWmtype = (int)motion::amvp::ROTZOOM;
                            ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, rrIn.gmWmmat);
                        }
                        pipeline::InterRerankResult rr{};
                        const std::uint32_t chosen8 =
                            pipeline::chooseInterCandidate(tr, rrIn, &rr);
                        if (chosen8 < tr.numCands && rr.evaluated > 0) {
                            const pipeline::InterDecisionCand& wc = tr.cands[chosen8];
                            blk.block_mi.mode = static_cast<l16_rdo::PredictionMode>(wc.mode);
                            blk.block_mi.mv[0][0] = static_cast<std::int32_t>(
                                static_cast<std::int16_t>(wc.mv[0] & 0xFFFF));
                            blk.block_mi.mv[0][1] = static_cast<std::int32_t>(
                                static_cast<std::int16_t>((wc.mv[0] >> 16) & 0xFFFF));
                            blk.block_mi.mv[1][0] = static_cast<std::int32_t>(
                                static_cast<std::int16_t>(wc.mv[1] & 0xFFFF));
                            blk.block_mi.mv[1][1] = static_cast<std::int32_t>(
                                static_cast<std::int16_t>((wc.mv[1] >> 16) & 0xFFFF));
                            blk.block_mi.ref_frame[0] = static_cast<std::uint8_t>(wc.refFrame[0]);
                            blk.block_mi.ref_frame[1] = static_cast<std::uint8_t>(wc.refFrame[1]);
                            blk.block_mi.interp_filters =
                                static_cast<std::uint32_t>(wc.interpFilters);
                            blk.block_mi.motion_mode = static_cast<std::uint8_t>(wc.motionMode);
                            blk.predmv[0].as_int = static_cast<std::uint32_t>(wc.predMv[0]);
                            blk.predmv[1].as_int = static_cast<std::uint32_t>(wc.predMv[1]);
                            blk.drl_index = wc.drlIndex;
                            blk.block_mi.skip = rr.candSkip[chosen8];
                            blk.block_mi.tx_depth = rr.candTxDepth[chosen8];
                            // P3-6e: carry the re-rank's per-TU luma types and
                            // the chroma TU0 type (luma TU0 at the chroma
                            // origin) into the emitter.
                            for (int ti = 0; ti < 4; ++ti)
                                blk.tx_type[ti] = static_cast<entropy::TxType>(
                                    rr.candTxType[chosen8][ti]);
                            blk.tx_type_uv = static_cast<entropy::TxType>(
                                rr.candTxType[chosen8][0]);
                            if (gmBorder > 0) {
                                // P4-12s: keep the ROTZOOM leaf GLOBALMV at the
                                // tile-centre MV with the window model; only
                                // skip/tx_depth come from the real-plane scan.
                                int winWm[6];
                                int mvx = 0, mvy = 0;
                                ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, winWm);
                                ldpGmRotzoomTileMv(gmWmmat, px, py, &mvx, &mvy);
                                blk.wm[0] = motion::amvp::WarpedMotionParams{};
                                blk.wm[0].wmtype = motion::amvp::ROTZOOM;
                                for (int k = 0; k < 6; ++k) blk.wm[0].wmmat[k] = winWm[k];
                                blk.block_mi.mode = (l16_rdo::PredictionMode)15;  // GLOBALMV
                                blk.block_mi.mv[0][0] = mvx;
                                blk.block_mi.mv[0][1] = mvy;
                                blk.block_mi.mv[1][0] = 0;
                                blk.block_mi.mv[1][1] = 0;
                            }
                            rerankChosenIndex = chosen8;
                            rerankChosenCost = rr.chosenCost;
                            rerankChosenDist = rr.candSse[chosen8];
                        }
                    }
                    pipeline::encodeFrameInterZeroMvChromaQ(
                        srcYT, srcUT, srcVT, refYT, refUT, refVT, recYT, recUT, recVT,
                        coeffsY.data(), coeffsU.data(), coeffsV.data(), eobsY, eobsU, eobsV,
                        baseQIdx, &wTile, &fcTile, &naY, &naU, &naV,
                        enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0, nullptr, &blk,
                        &interPredictAdapter, gmBorder, (gmBorder == 0) ? 1 : 0, gmWmtype);
                    tileDecisions[(std::size_t)tileIndex] = blk;
                    if (tileIndex == 0 && result != nullptr) {
                        result->chosenIndex = rerankChosenIndex;
                        result->chosenCost = rerankChosenCost;
                        result->fullDist = rerankChosenDist;
                        result->totalRate = tr.totalRate;
                        result->mode = blk.block_mi.mode;
                        result->mvX = blk.block_mi.mv[0][0];
                        result->mvY = blk.block_mi.mv[0][1];
                        result->skip = blk.block_mi.skip;
                        result->txDepth = blk.block_mi.tx_depth;
                        // P4-12m: report the applied frame-level model for the
                        // 8-bit 4:4:4/4:2:2 leaf too (was 4:2:0/mono only).
                        result->gmApplied = (gmWmtype != 0) ? 1u : 0u;
                        result->gmWmtype = gmWmtype;
                        for (int k = 0; k < 6; ++k) result->gmWmmat[k] = gmWmmat[k];
                        result->interpFilters =
                            static_cast<std::uint32_t>(blk.block_mi.interp_filters);
                        result->ifs = (gmBorder == 0) ? 1u : 0u;
                        result->txTypeY = static_cast<std::uint32_t>(blk.tx_type[0]);
                        result->txTypeUv = static_cast<std::uint32_t>(blk.tx_type_uv);
                        for (int ti = 0; ti < 4; ++ti) {
                            result->txTypeYTu[ti] = static_cast<std::uint32_t>(blk.tx_type[ti]);
                            result->txTypeUvTu[ti] = 0;
                        }
                        if (enc->chroma444) {
                            // Chroma TUs (0,0),(32,0),(0,32),(32,32) map 1:1 to
                            // luma TU0..TU3.
                            for (int ti = 0; ti < 4; ++ti)
                                result->txTypeUvTu[ti] =
                                    static_cast<std::uint32_t>(blk.tx_type[ti]);
                        } else {
                            // 4:2:2: chroma TU0 (0,0) maps to luma TU0; chroma
                            // TU1 (0,32) maps to luma TU2 at (0,32).
                            result->txTypeUvTu[0] = static_cast<std::uint32_t>(blk.tx_type[0]);
                            result->txTypeUvTu[1] = static_cast<std::uint32_t>(blk.tx_type[2]);
                        }
                    }
                } else {
                pipeline::InterDecisionInput in{};
                in.srcY = &srcYT.at(0, 0);
                in.srcStrideY = static_cast<std::uint32_t>(srcYT.stride());
                in.srcU = &srcUT.at(0, 0);
                in.srcStrideU = static_cast<std::uint32_t>(srcUT.stride());
                in.srcV = &srcVT.at(0, 0);
                in.srcStrideV = static_cast<std::uint32_t>(srcVT.stride());
                in.refY = &refYT.at(0, 0);
                in.refStrideY = static_cast<std::uint32_t>(refYT.stride());
                in.refU = &refUT.at(0, 0);
                in.refStrideU = static_cast<std::uint32_t>(refUT.stride());
                in.refV = &refVT.at(0, 0);
                in.refStrideV = static_cast<std::uint32_t>(refVT.stride());
                in.qindex = baseQIdx;
                in.fullLambda = fullLambda;
                in.allowHighPrecisionMv = 1;
                in.distToCostTh = 0xFFFF;
                // P4-12u: switchable interpolation filter search on the 8-bit
                // 4:2:0/mono low-delay P multi-tile leaf (the reference ENC_MR
                // IFS arm; the landed P2-15 IFS_MDS0 decision support). ROTZOOM
                // frames keep the regular header: their warp prediction does not
                // read the interpolation filter and isInterpNeeded drops the
                // symbol for nontranslation GLOBALMV leaves. The pinned legacy
                // 64x64 path is untouched.
                in.enableIfs = (gmBorder == 0) ? 1 : 0;
                // P3-6d: multi-type TXT search in the full-RD chain for this
                // leaf (the reference ENC_MR txtLevel-3 arm: reduced-set
                // DCT_DCT/IDTX candidates, satd early exit, txt_rate_cost_th).
                // The 4:4:4/4:2:2 and HBD leaves (proxy decision + real-plane
                // re-rank) and the pinned legacy 64x64 path keep the DCT-only
                // fold in this slice.
                in.enableTxt = 1;
                // P4-12j: the frame-level GM preset (zero = no GM).
                if (gmWmtype != 0) {
                    if (gmBorder > 0) {
                        // P4-12p: ROTZOOM - the decision's translation preset
                        // at the tile-centre global MV.
                        in.gmPresetWmtype = 1;
                        ldpGmRotzoomPreset(gmWmmat, px, py, in.gmPresetWmmat);
                    } else {
                        in.gmPresetWmtype = gmWmtype;
                        for (int k = 0; k < 6; ++k) in.gmPresetWmmat[k] = gmWmmat[k];
                    }
                }
                pipeline::cl::ClBlk blk{};
                pipeline::InterDecisionTrace tr{};
                std::vector<pipeline::InterCarriedState> carried(1);
                (void)pipeline::decideInterBlock64(in, &blk, &tr, carried.data());
                if (gmBorder > 0) {
                    // P4-12p: the emission predicts a ROTZOOM GLOBALMV block
                    // through the warp with the frame model in the tile
                    // window's coordinates; the carrier's wm[0] drives the
                    // prediction adapter.
                    int winWm[6];
                    int mvx = 0, mvy = 0;
                    ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, winWm);
                    ldpGmRotzoomTileMv(gmWmmat, px, py, &mvx, &mvy);
                    blk.wm[0] = motion::amvp::WarpedMotionParams{};
                    blk.wm[0].wmtype = motion::amvp::ROTZOOM;
                    for (int k = 0; k < 6; ++k) blk.wm[0].wmmat[k] = winWm[k];
                    // Every leaf of a ROTZOOM frame is coded GLOBALMV: the
                    // decoder derives the tile-centre MV from the frame model
                    // and predicts through the warp, and no AMVP-stack MV is
                    // coded. (The decision's translational costs only rank
                    // skip/TX depth and the candidate list.)
                    blk.block_mi.mode = (l16_rdo::PredictionMode)15;  // GLOBALMV
                    blk.block_mi.mv[0][0] = mvx;
                    blk.block_mi.mv[0][1] = mvy;
                    blk.block_mi.mv[1][0] = 0;
                    blk.block_mi.mv[1][1] = 0;
                }
                tileDecisions[(std::size_t)tileIndex] = blk;
                if (tileIndex == 0 && result != nullptr) {
                    result->chosenIndex = tr.chosenIndex;
                    result->chosenCost = tr.chosenCost;
                    result->fullDist = tr.fullDist;
                    result->totalRate = tr.totalRate;
                    result->mode = blk.block_mi.mode;
                    result->mvX = blk.block_mi.mv[0][0];
                    result->mvY = blk.block_mi.mv[0][1];
                    result->skip = static_cast<std::uint32_t>(blk.block_mi.skip);
                    result->txDepth = static_cast<std::uint32_t>(blk.block_mi.tx_depth);
                    result->gmApplied = (gmWmtype != 0) ? 1u : 0u;
                    result->gmWmtype = gmWmtype;
                    for (int k = 0; k < 6; ++k) result->gmWmmat[k] = gmWmmat[k];
                    result->interpFilters =
                        static_cast<std::uint32_t>(blk.block_mi.interp_filters);
                    result->ifs = (!enc->chroma444 && !enc->chroma422 && gmBorder == 0) ? 1u : 0u;
                    result->txTypeY = static_cast<std::uint32_t>(blk.tx_type[0]);
                    result->txTypeUv = static_cast<std::uint32_t>(blk.tx_type_uv);
                    for (int ti = 0; ti < 4; ++ti)
                        result->txTypeYTu[ti] = static_cast<std::uint32_t>(blk.tx_type[ti]);
                    result->txTypeUvTu[0] = static_cast<std::uint32_t>(blk.tx_type_uv);
                }
                pipeline::encodeFrameInterQ(
                    srcYT, srcUT, srcVT, refYT, refUT, refVT, recYT, recUT, recVT,
                    coeffsY.data(), coeffsU.data(), coeffsV.data(), eobsY, eobsU, eobsV,
                    baseQIdx, &wTile, &fcTile, &naY, &naU, &naV, &interPredictAdapter, 64, &blk,
                    nullptr, 0, nullptr, nullptr, nullptr, nullptr, 0, 0, 0, true, nullptr,
                    enc->monochrome, gmBorder, (gmBorder == 0) ? 1 : 0, gmWmtype);
                }
                if (tileIndex == tileCount - 1) {
                    lastTileInter = pipeline::interCdfSnapshot();
                    enc->cdf = fcTile;
                }
            }
            if (wTile.pos == 0 || wTile.pos > enc->tileBuf.size()) return 0;
            for (int r = 0; r < 64; ++r)
                for (int c = 0; c < 64; ++c) reconY->at(px + c, py + r) = recYT.at(c, r);
            for (int r = 0; r < tch; ++r)
                for (int c = 0; c < tcw; ++c) {
                    reconU->at(cx0 + c, cy0 + r) = recUT.at(c, r);
                    reconV->at(cx0 + c, cy0 + r) = recVT.at(c, r);
                }
            tileData.emplace_back(enc->tileBuf.begin(), enc->tileBuf.begin() + wTile.pos);
        }
    }
    if ((enc->deblock || enc->cdef) && baseQIdx != 0) {
        std::vector<std::uint8_t> fltY((std::size_t)W * H);
        std::vector<std::uint8_t> fltU((std::size_t)cw * ch);
        std::vector<std::uint8_t> fltV((std::size_t)cw * ch);
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c)
                fltY[(std::size_t)r * W + c] = reconY->at(c, r);
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                fltU[(std::size_t)r * cw + c] = reconU->at(c, r);
                fltV[(std::size_t)r * cw + c] = reconV->at(c, r);
            }
        if (enc->deblock) {
            std::vector<pipeline::DeblockBlockInfo> deblockBlocks;
            const pipeline::DeblockBlockInfo* deblockBlocksPtr = nullptr;
            if (!keyframe) {
                deblockBlocks.resize((std::size_t)tileCount);
                for (int t = 0; t < tileCount; ++t) {
                    const auto& mi = tileDecisions[(std::size_t)t].block_mi;
                    deblockBlocks[(std::size_t)t].mode = static_cast<int>(mi.mode);
                    deblockBlocks[(std::size_t)t].refFrame0 = mi.ref_frame[0];
                    deblockBlocks[(std::size_t)t].txDepth = static_cast<int>(mi.tx_depth);
                    deblockBlocks[(std::size_t)t].skip = mi.skip != 0;
                }
                deblockBlocksPtr = deblockBlocks.data();
            }
            if (!pipeline::applyDeblockToRecon8(fltY.data(), fltU.data(), fltV.data(), W, H, W,
                                                 cw, baseQIdx, frameDeblockLevels, nullptr,
                                                 deblockBlocksPtr, sbCols, sbRows,
                                                 enc->chroma444 ? 1 : 0,
                                                 enc->chroma422 ? 1 : 0))
                return 0;
        }
        if (enc->cdef) {
            preFilteredY = fltY;
            preFilteredU = fltU;
            preFilteredV = fltV;
            std::vector<std::uint8_t> cdefBlockSkip(static_cast<std::size_t>(tileCount), 0);
            for (int t = 0; t < tileCount; ++t)
                if (tileDecisions[static_cast<std::size_t>(t)].block_mi.skip)
                    cdefBlockSkip[static_cast<std::size_t>(t)] = 1;
            if (!pipeline::applyCdefToRecon8(fltY.data(), fltU.data(), fltV.data(), W, H, W, cw,
                                              baseQIdx, frameCdefStrength, false,
                                              enc->chroma444, enc->chroma422, keyframe,
                                              cdefBlockSkip.data()))
                return 0;
        }
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) reconY->at(c, r) = fltY[(std::size_t)r * W + c];
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                reconU->at(c, r) = fltU[(std::size_t)r * cw + c];
                reconV->at(c, r) = fltV[(std::size_t)r * cw + c];
            }
    }
    if (enc->restoration && baseQIdx != 0) {
        const int units = tileCount;
        std::vector<std::uint8_t> recF((std::size_t)W * H), recUF((std::size_t)cw * ch),
            recVF((std::size_t)cw * ch);
        std::vector<std::uint8_t> srcF((std::size_t)W * H), srcUF((std::size_t)cw * ch),
            srcVF((std::size_t)cw * ch);
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) {
                recF[(std::size_t)r * W + c] = reconY->at(c, r);
                srcF[(std::size_t)r * W + c] = srcY.at(c, r);
            }
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                recUF[(std::size_t)r * cw + c] = reconU->at(c, r);
                recVF[(std::size_t)r * cw + c] = reconV->at(c, r);
                srcUF[(std::size_t)r * cw + c] = srcU.at(c, r);
                srcVF[(std::size_t)r * cw + c] = srcV.at(c, r);
            }
        l10_filters::restoration_pick::RestSegPcs restPc{};
        std::int32_t restype[3] = {0, 0, 0};
        std::vector<l10_filters::restoration::RestorationUnitInfo> unitInfos(
            (std::size_t)3 * units);
        const std::uint8_t* restPreY = nullptr;
        const std::uint8_t* restPreU = nullptr;
        const std::uint8_t* restPreV = nullptr;
        if (!preFilteredY.empty()) {
            restPreY = preFilteredY.data();
            restPreU = preFilteredU.data();
            restPreV = preFilteredV.data();
        }
        if (!l10_filters::restoration_pick::restorationDriveFrame(
                recF.data(), recUF.data(), recVF.data(), srcF.data(), srcUF.data(),
                srcVF.data(), W, cw, cw, W, H, &restPc, restype, frameRsi, unitInfos.data(),
                restPreY, restPreU, restPreV, enc->monochrome,
                enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0)) {
            return 0;
        }
        for (int p = 0; p < 3; ++p) {
            frameRestType[p] = restype[p];
            frameRestUnitSize[p] =
                frameRsi[p].restorationUnitSize > 0 ?
frameRsi[p].restorationUnitSize
                : 64;
        entropy::RestorationUnitInfo* dummy
                = nullptr;
            (void)dummy;
            entUnits[p].resize((std::size_t)units);
            for (int u = 0; u < units; ++u) {
                entUnits[p][(std::size_t)u] =
                    pipeline::convertRestorationUnitInfo(unitInfos[p * units + u]);
            }
            entUnitPtrs[p] = frameRsi[p].frameRestorationType !=
                    l10_filters::restoration::RESTORE_NONE
                ?
entUnits[p].data()
                : nullptr;
        }
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c)
                reconY->at(c, r) = recF[(std::size_t)r * W + c];
        for (int r = 0; r < ch; ++r)
            for (int c = 0; c < cw; ++c) {
                reconU->at(c, r) = recUF[(std::size_t)r * cw + c];
                reconV->at(c, r) = recVF[(std::size_t)r * cw + c];
            }
        frameCm.frameWidth = static_cast<std::uint16_t>(W);
        frameCm.frameHeight = static_cast<std::uint16_t>(H);
        frameCm.superresUpscaledWidth = static_cast<std::uint16_t>(W);
        frameCm.superresDenominator = 0;
        frameCm.subsamplingX = enc->chroma444 ? 0 : 1;
        frameCm.subsamplingY = (enc->chroma444 || enc->chroma422) ? 0 : 1;
        frameCm.bitDepth = 8;
        frameCm.useHighbd = 0;

        for (int ty = 0; ty < sbRows; ++ty) {
            for (int tx = 0; tx < sbCols; ++tx) {
                const int t = ty * sbCols + tx;
                const int px = tx * 64, py = ty * 64;
                const int tcw = enc->chroma444 ? 64 : 32;
                const int tch = (enc->chroma444 || enc->chroma422) ? 64 : 32;
                const int cx0 = enc->chroma444 ? px : px / 2;
                const int cy0 = (enc->chroma444 || enc->chroma422) ? py : py / 2;
                pixels::Plane srcYT(64, 64, 8), srcUT(tcw, tch, 8), srcVT(tcw, tch, 8);
                pixels::Plane recYT(64, 64, 8), recUT(tcw, tch, 8), recVT(tcw, tch, 8);
                for (int r = 0; r < 64; ++r)
                    for (int c = 0; c < 64; ++c)
                        srcYT.at(c, r) = srcY.at(px + c, py + r);
                for (int r = 0; r < tch; ++r)
                    for (int c = 0; c < tcw; ++c) {
                        srcUT.at(c, r) = srcU.at(cx0 + c, cy0 + r);
                        srcVT.at(c, r) = srcV.at(cx0 + c, cy0 + r);
                    }
                entropy::AomWriter wTile{};
                wTile.ec.buf = enc->tileBuf.data();
                std::vector<entropy::EcFrameContext> fcTileStore(1);
                entropy::EcFrameContext& fcTile = fcTileStore[0];
                if (!keyframe) fcTile = frameBase;
                entropy::RestorationRunningRefs tileRefs{};
                entropy::resetLoopRestoration(&tileRefs);
                pipeline::KeyframeRestorationState rstTile{};
                rstTile.cm = &frameCm;
                rstTile.rsi = frameRsi;
                rstTile.unit_info = entUnitPtrs;
                rstTile.refs = &tileRefs;
                rstTile.mi_size = &miSizeLowDelay;
                rstTile.miRow = py / 4;
                rstTile.miCol = px / 4;
                if (keyframe) {
                    if (enc->monochrome) {
                        entropy::DcSignLevelCoeffNaWide naWY, naWU, naWV;
                        std::memset(&naWY, 0xFF, sizeof(naWY));
                        std::memset(&naWU, 0xFF, sizeof(naWU));
                        std::memset(&naWV, 0xFF, sizeof(naWV));
                        const int kfLossless = static_cast<int>(baseQIdx == 0);
                        pipeline::encodeFrameKeyframeGridQ(
                            srcYT, srcUT, srcVT, recYT, recUT, recVT, coeffsY.data(),
                            coeffsU.data(), coeffsV.data(), eobsY, eobsU, eobsV, baseQIdx,
                            &wTile, &fcTile, &naWY, &naWU, &naWV, 1, kfLossless, &rstTile);
                    } else if (enc->chroma444 || enc->chroma422) {
                        entropy::DcSignLevelCoeffNaWide naWY, naWU, naWV;
                        std::memset(&naWY, 0xFF, sizeof(naWY));
                        std::memset(&naWU, 0xFF, sizeof(naWU));
                        std::memset(&naWV, 0xFF, sizeof(naWV));
                        pipeline::encodeFrameKeyframeGridQ(
                            srcYT, srcUT, srcVT, recYT, recUT, recVT, coeffsY.data(),
                            coeffsU.data(), coeffsV.data(), eobsY, eobsU, eobsV, baseQIdx,
                            &wTile, &fcTile, &naWY, &naWU, &naWV, 0,
                            baseQIdx == 0 ? 1 : 0, &rstTile, enc->chroma444 ? 1 : 0,
                            enc->chroma422 ? 1 : 0);
                    } else {
                        entropy::DcSignLevelCoeffNa naY, naU, naV;
                        std::memset(&naY, 0xFF, sizeof(naY));
                        std::memset(&naU, 0xFF, sizeof(naU));
                        std::memset(&naV, 0xFF, sizeof(naV));
                        std::uint8_t modesY[1] = {0}, modesU[1] = {0}, modesV[1] = {0};
                        pipeline::encodeFrameChromaQ(
                            srcYT, srcUT, srcVT, recYT, recUT, recVT, coeffsY.data(),
                            coeffsU.data(), coeffsV.data(), modesY, modesU, modesV, eobsY,
                            eobsU, eobsV, baseQIdx, 64, &wTile, &fcTile, &naY, &naU, &naV,
                            &rstTile);
                    }
                } else {
                    pixels::Plane refYT(64, 64, kF1Border), refUT(tcw, tch, kF1Border),
                        refVT(tcw, tch, kF1Border);
                    for (int yy = -kF1Border; yy < 64 + kF1Border; ++yy) {
                        int fy = py + yy;
                        if (fy < 0) fy = 0;
                        if (fy >= H) fy = H - 1;
                        for (int xx = -kF1Border; xx < 64 + kF1Border; ++xx) {
                            int fx = px + xx;
                            if (fx < 0) fx = 0;
                            if (fx >= W) fx = W - 1;
                            refYT.at(xx, yy) = enc->prevY.at(fx, fy);
                        }
                    }
                    for (int yy = -kF1Border; yy < tch + kF1Border; ++yy) {
                        int fy = cy0 + yy;
                        if (fy < 0) fy = 0;
                        if (fy >= ch) fy = ch - 1;
                        for (int xx = -kF1Border; xx < tcw + kF1Border; ++xx) {
                            int fx = cx0 + xx;
                            if (fx < 0) fx = 0;
                            if (fx >= cw) fx = cw - 1;
                            refUT.at(xx, yy) = enc->prevU.at(fx, fy);
                            refVT.at(xx, yy) = enc->prevV.at(fx, fy);
                        }
                    }
                    pipeline::interCdfRestore(baseInter);
                    entropy::DcSignLevelCoeffNa naY, naU, naV;
                    std::memset(&naY, 0xFF, sizeof(naY));
                    std::memset(&naU, 0xFF, sizeof(naU));
                    std::memset(&naV, 0xFF, sizeof(naV));
                    if (enc->chroma444 || enc->chroma422) {
                        const pipeline::cl::ClBlk& blk = tileDecisions[(std::size_t)t];
                        pipeline::encodeFrameInterZeroMvChromaQ(
                            srcYT, srcUT, srcVT, refYT, refUT, refVT, recYT, recUT, recVT,
                            coeffsY.data(), coeffsU.data(), coeffsV.data(), eobsY, eobsU,
                            eobsV, baseQIdx, &wTile, &fcTile, &naY, &naU, &naV,
                            enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0, &rstTile, &blk,
                            &interPredictAdapter, gmBorder, (gmBorder == 0) ? 1 : 0,
                            gmWmtype);
                    } else {
                    pipeline::InterDecisionInput in{};
                    in.srcY = &srcYT.at(0, 0);
                    in.srcStrideY = static_cast<std::uint32_t>(srcYT.stride());
                    in.srcU = &srcUT.at(0, 0);
                    in.srcStrideU = static_cast<std::uint32_t>(srcUT.stride());
                    in.srcV = &srcVT.at(0, 0);
                    in.srcStrideV = static_cast<std::uint32_t>(srcVT.stride());
                    in.refY = &refYT.at(0, 0);
                    in.refStrideY = static_cast<std::uint32_t>(refYT.stride());
                    in.refU = &refUT.at(0, 0);
                    in.refStrideU = static_cast<std::uint32_t>(refUT.stride());
                    in.refV = &refVT.at(0, 0);
                    in.refStrideV = static_cast<std::uint32_t>(refVT.stride());
                    in.qindex = baseQIdx;
                    in.fullLambda = fullLambda;
                    in.allowHighPrecisionMv = 1;
                    in.distToCostTh = 0xFFFF;
                    // P4-12u: the restoration pass-2 re-decision runs the same
                    // switchable-filter search as pass 1.
                    in.enableIfs = (gmBorder == 0) ? 1 : 0;
                    // P3-6d: pass 2 must also run the same multi-type TXT
                    // search as pass 1. The restoration drive built its
                    // parameters (and the emitted recon) from the pass-1
                    // stream; a DCT-only pass-2 re-decision would carry
                    // different transform types/coefficients than the recon
                    // the drive filtered.
                    in.enableTxt = 1;
                    // P4-12l: the restoration pass-2 re-decision uses the same
                    // frame-level GM preset as pass 1 (the header carries it).
                    if (gmWmtype != 0) {
                        if (gmBorder > 0) {
                            in.gmPresetWmtype = 1;
                            ldpGmRotzoomPreset(gmWmmat, px, py, in.gmPresetWmmat);
                        } else {
                            in.gmPresetWmtype = gmWmtype;
                            for (int k = 0; k < 6; ++k) in.gmPresetWmmat[k] = gmWmmat[k];
                        }
                    }
                    pipeline::cl::ClBlk blk2{};
                    pipeline::InterDecisionTrace tr2{};
                    std::vector<pipeline::InterCarriedState> carried2(1);
                    (void)pipeline::decideInterBlock64(in, &blk2, &tr2, carried2.data());
                    if (gmBorder > 0) {
                        int winWm[6];
                        int mvx = 0, mvy = 0;
                        ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, winWm);
                        ldpGmRotzoomTileMv(gmWmmat, px, py, &mvx, &mvy);
                        blk2.wm[0] = motion::amvp::WarpedMotionParams{};
                        blk2.wm[0].wmtype = motion::amvp::ROTZOOM;
                        for (int k = 0; k < 6; ++k) blk2.wm[0].wmmat[k] = winWm[k];
                        blk2.block_mi.mode = (l16_rdo::PredictionMode)15;  // GLOBALMV
                        blk2.block_mi.mv[0][0] = mvx;
                        blk2.block_mi.mv[0][1] = mvy;
                        blk2.block_mi.mv[1][0] = 0;
                        blk2.block_mi.mv[1][1] = 0;
                    }
                    if (t == 0 && result != nullptr) {
                        result->pass2GmApplied = (gmWmtype != 0) ? 1u : 0u;
                        result->pass2Mode = blk2.block_mi.mode;
                        result->pass2TxTypeY =
                            static_cast<std::uint32_t>(blk2.tx_type[0]);
                        result->pass2TxTypeUv =
                            static_cast<std::uint32_t>(blk2.tx_type_uv);
                    }
                    pipeline::encodeFrameInterQ(
                        srcYT, srcUT, srcVT, refYT, refUT, refVT, recYT, recUT, recVT,
                        coeffsY.data(), coeffsU.data(), coeffsV.data(), eobsY, eobsU, eobsV,
                        baseQIdx, &wTile, &fcTile, &naY, &naU, &naV, &interPredictAdapter, 64,
                        &blk2, nullptr, 0, nullptr, nullptr, nullptr, nullptr, 0, 0, 0, true,
                        &rstTile, enc->monochrome, gmBorder, (gmBorder == 0) ? 1 : 0,
                        gmWmtype);
                    }
                }
                if (wTile.pos == 0 || wTile.pos > enc->tileBuf.size()) return 0;
                tileData[(std::size_t)t].assign(enc->tileBuf.begin(),
                                                  enc->tileBuf.begin() + wTile.pos);
                if (t == tileCount - 1) {
                    enc->cdf = fcTile;
                    if (!keyframe) lastTileInter = pipeline::interCdfSnapshot();
                }
            }
        }
    }
    if (!keyframe) pipeline::interCdfRestore(lastTileInter);

    bitstream::StreamConfig sc{};
    sc.width = W;
    sc.height = H;
    sc.maxWidth = maxWidth;
    sc.maxHeight = maxHeight;
    sc.level = level;
    sc.stillPicture = 0;
    sc.monochrome = enc->monochrome ?
                        1
                                    : 0;
    sc.chroma444 = enc->chroma444 ? 1 : 0;
    sc.chroma422 = enc->chroma422 ? 1 : 0;
    sc.profile = enc->chroma444 ? 1 : (enc->chroma422 ? 2 : 0);
    sc.frameRate = frameRate;
    sc.enableRestoration = enc->restoration ? 1 : 0;
    if (enc->cdef) sc.cdefLevel = 1;
    sc.tileColsLog2 = tileColsLog2;
    sc.tileRowsLog2 = tileRowsLog2;
    bitstream::FrameConfig frame{};
    frame.frameType = keyframe ? 0 : 1;
    frame.baseQIdx = baseQIdx;
    frame.refreshFrameMask = hs.refresh_frame_mask;
    frame.refreshFrameContextBackward = hs.refresh_frame_context;
    if (enc->deblock) {
        frame.loopFilterLevel[0] = frameDeblockLevels[0];
        frame.loopFilterLevel[1] = frameDeblockLevels[1];
        frame.loopFilterLevelU = frameDeblockLevels[2];
        frame.loopFilterLevelV = frameDeblockLevels[3];
    }
    if (enc->cdef) {
        frame.cdefDamping = pipeline::cdefDampingForQp(baseQIdx);
        frame.cdefBits = 0;
        frame.nbCdefStrengths = 1;
        frame.cdefYStrength[0] = frameCdefStrength[0];
        frame.cdefUVStrength[0] = frameCdefStrength[1];
    }
    if (enc->restoration) {
        for (int p = 0; p < 3; ++p) {
            frame.restorationType[p] = frameRestType[p];
            frame.restorationUnitSize[p] = frameRestUnitSize[p] > 0 ? frameRestUnitSize[p] : 64;
        }
    }
    if (!keyframe) {
        for (int i = 0; i < 7; ++i) frame.refDpbIndex[i] = hs.ref_dpb_index[i];
        frame.referenceMode = 0;
        frame.allowHighPrecisionMv = 1;
        frame.txModeSelect = 1;
        frame.primaryRefFrame = hs.primary_ref_frame;
        // P4-12u/P4-12v: switchable interpolation filters on the 8-bit low-delay
        // P multi-tile leaf for 4:2:0/mono (P4-12u) and 4:4:4/4:2:2 (P4-12v)
        // (header value 4 = SWITCHABLE; the per-leaf write_mb_interp_filter
        // symbols ride the searched leaf writers). ROTZOOM frames keep
        // EIGHTTAP_REGULAR (their warp leaves signal no filter). The HBD
        // low-delay P header keeps its EIGHTTAP_REGULAR value (IFS not wired
        // there yet).
        frame.interpolationFilter = (gmBorder == 0) ? 4 : 0;
        frame.isMotionModeSwitchable = 0;
        frame.allowWarpedMotion = 0;
        // P4-12j: the frame-level GM model for LAST_FRAME (index 1). Zero
        // keeps the pre-GM identity header (and every non-8-bit-420 path).
        if (gmWmtype != 0) {
            frame.gmWmtype[1] = gmWmtype;
            for (int k = 0; k < 6; ++k) frame.gmWmmat[1][k] = gmWmmat[k];
        }
        // P4-12j: the reference picture's GM model the header delta is written
        // against (child_pcs->ref_global_motion[LAST]): the previous frame's
        // applied model, or identity when the reference is a keyframe.
        if (enc->prevGmWmtype != 0) {
            frame.refGmWmtype[1] = enc->prevGmWmtype;
            for (int k = 0; k < 6; ++k) frame.refGmWmmat[1][k] = enc->prevGmWmmat[k];
        } else {
            // P4-12p: the reference is a keyframe: the decoder's
            // ref_global_motion[LAST] is the identity model. The ROTZOOM
            // header delta is written against its wmmat[2]/[3]/[5], so the
            // identity matrix is spelled out (zeros desynced the ROTZOOM
            // header).
            frame.refGmWmmat[1][0] = 0;
            frame.refGmWmmat[1][1] = 0;
            frame.refGmWmmat[1][2] = 65536;
            frame.refGmWmmat[1][3] = 0;
            frame.refGmWmmat[1][4] = 0;
            frame.refGmWmmat[1][5] = 65536;
        }
    }
    std::vector<const std::uint8_t*> tilePtrs;
    std::vector<std::uint32_t> tileSizes;
    for (const auto& td : tileData) {
        tilePtrs.push_back(td.data());
        tileSizes.push_back(static_cast<std::uint32_t>(td.size()));
    }
    const std::uint32_t tuSize = bitstream::assembleFrameTilesTu(
        dst, sc, frame, tilePtrs.data(), tileSizes.data(), tileCount);
    if (tuSize == 0 || tuSize > dstBytes) return 0;

    entropy::resetEcFrameContextCounters(&enc->cdf);
    if (keyframe) pipeline::interCdfResetForKeyFrame();

    for (int s = 0; s < 8; ++s)
        if (hs.refresh_frame_mask & (1 << s))
            enc->dpbPictureNumber[s] = static_cast<std::uint64_t>(enc->frameIndex);
    copyReconToPrev(*reconY, *reconU, *reconV, &enc->prevY, &enc->prevU, &enc->prevV);
    // P4-12j: the current source becomes the next frame's GM reference source,
    // and this frame's applied model becomes the next frame's ref_global_motion.
    enc->prevSrcY = srcY;
    enc->prevGmWmtype = gmWmtype;
    if (gmWmtype != 0) {
        for (int k = 0; k < 6; ++k) enc->prevGmWmmat[k] = gmWmmat[k];
    } else {
        enc->prevGmWmmat[0] = 0;
        enc->prevGmWmmat[1] = 0;
        enc->prevGmWmmat[2] = 65536;
        enc->prevGmWmmat[3] = 0;
        enc->prevGmWmmat[4] = 0;
        enc->prevGmWmmat[5] = 65536;
    }
    enc->frameIndex++;
    return tuSize;
}

std::uint32_t lowDelayPEncodeFrame(LowDelayPEncoder* enc, const pixels::Plane& srcY,
                                   const pixels::Plane& srcU, const pixels::Plane& srcV,
                                   std::uint8_t* dst, std::uint32_t dstBytes,
                                   pixels::Plane* reconY, pixels::Plane* reconU,
                                   pixels::Plane* reconV, F1FrameDecision* result,
                                   std::uint8_t baseQIdx, std::uint32_t fullLambda,
                                   double frameRate, int maxWidth, int maxHeight, int level) {
    if (enc == nullptr || dst == nullptr || reconY == nullptr || reconU == nullptr ||
        reconV == nullptr)
        return 0;
    const int cw = enc->chroma444 ? enc->width : enc->width / 2;
    const int ch = (enc->chroma444 || enc->chroma422) ? enc->height : enc->height / 2;
    if (srcY.width() != enc->width || srcY.height() != enc->height ||
        srcU.width() != cw || srcU.height() != ch || srcV.width() != cw ||
        srcV.height() != ch)
        return 0;
    if (reconY->width() != enc->width || reconY->height() != enc->height ||
        reconU->width() != cw || reconU->height() != ch || reconV->width() != cw ||
        reconV->height() != ch)
        return 0;
    if (result != nullptr) std::memset(result, 0, sizeof(*result));
    if (enc->width != 64 || enc->height != 64 || (enc->monochrome && enc->restoration) ||
        enc->deblock || enc->cdef || enc->chroma444 || enc->chroma422) {
        return lowDelayPEncodeMultiTile(enc, srcY, srcU, srcV, dst, dstBytes, reconY,
                                         reconU, reconV, result, baseQIdx, fullLambda,
                                         frameRate, maxWidth, maxHeight, level);
    }

    const bool keyframe = (enc->frameIndex % static_cast<std::uint32_t>(enc->gopSize)) == 0;

    // ---- RPS: the reference LD-CQP model (allintra 0; frame 0 KEY_FRAME,
    // later frames INTER_FRAME P_SLICE; mrp level-0 defaults; CDF mode 1) ----
    pipeline::pd::RpsPcs pcs{};
    pcs.allintra = 0;
    pcs.rtc = 0;
    pcs.mrp.referencing_scheme = 0;
    pcs.mrp.base_ref_list0_count = 1;
    pcs.mrp.base_ref_list1_count = 0;
    pcs.mrp.non_base_ref_list0_count = 1;
    pcs.mrp.non_base_ref_list1_count = 0;
    pcs.mrp.ld_reduce_ref_buffs = 0;
    pcs.mrp.flat_max_refs = 8;
    pcs.hierarchical_levels = 0;
    pcs.scs_hierarchical_levels = 0;
    pcs.temporal_layer_index = 0;
    pcs.pred_type = pipeline::pd::kPredLowDelay;
    pcs.pred_structure = pipeline::pd::kPredLowDelay;
    pcs.rate_control_mode = 0;  // CQP_OR_CRF
    pcs.picture_number = static_cast<std::uint64_t>(enc->frameIndex);
    pcs.pred_struct_entry_count = static_cast<std::uint32_t>(enc->gopSize);
    if (keyframe) {
        pcs.slice_type = pipeline::pd::kISlice;
        pcs.frame_type = pipeline::pd::kKeyFrame;
        pcs.update_type = pipeline::pd::kKfUpdate;
    } else {
        pcs.slice_type = pipeline::pd::kPSlice;
        pcs.frame_type = pipeline::pd::kInterFrame;
        pcs.update_type = pipeline::pd::kLfUpdate;
    }
    for (int s = 0; s < 8; ++s) enc->pdCtx.dpb_picture_number[s] = enc->dpbPictureNumber[s];
    pipeline::pd::SframeEnc sframeEnc{};
    pipeline::pd::generateRpsInfo(pcs, enc->pdCtx, sframeEnc, 0, 0);
    pipeline::pd::RpsHeaderState hs{};
    pipeline::pd::rpsHeaderState(pcs, &hs, 1);

    // ---- encode the tile ----
    entropy::AomWriter w{};
    w.ec.buf = enc->tileBuf.data();
    entropy::DcSignLevelCoeffNa naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    std::vector<std::int32_t> coeffsY(4096, 0), coeffsU(1024, 0), coeffsV(1024, 0);
    std::uint16_t eobsY[64] = {0}, eobsU[64] = {0}, eobsV[64] = {0};

    // CDEF-4d R8: the per-plane restoration params the frame header carries.
    // Declared outside the keyframe arm so both arms agree on the shape.
    std::int32_t frameRestType[3] = {0, 0, 0};
    std::int32_t frameRestUnitSize[3] = {0, 0, 0};
    bool frameRestApplied = false;
    if (keyframe) {
        std::uint8_t modesY[1] = {0}, modesU[1] = {0}, modesV[1] = {0};
        if (enc->monochrome) {
            entropy::DcSignLevelCoeffNaWide naWY, naWU, naWV;
            std::memset(&naWY, 0xFF, sizeof(naWY));
            std::memset(&naWU, 0xFF, sizeof(naWU));
            std::memset(&naWV, 0xFF, sizeof(naWV));
            pipeline::encodeFrameKeyframeGridQ(
                srcY, srcU, srcV, *reconY, *reconU, *reconV, coeffsY.data(), coeffsU.data(),
                coeffsV.data(), eobsY, eobsU, eobsV, baseQIdx, &w, &enc->cdf, &naWY, &naWU,
                &naWV, 1, baseQIdx == 0 ?
1
                                                                   : 0);
        } else if (baseQIdx != 0 && enc->restoration) {
            // CDEF-4d R8: two-pass restoration (mirrors the single-frame path's
            // orchestration): pass 1 builds the unfiltered recon via the pinned
            // walk (emission scratch, discarded), the restoration drive filters
            // it, pass 2 re-emits with the restoration state threaded in.
            std::vector<std::uint8_t> scratch((std::size_t)64 * 64 * 8 + 65536, 0);
            entropy::AomWriter w1{};
            w1.ec.buf = scratch.data();
            entropy::EcFrameContext fc1{};
            pipeline::encodeFrameChromaQ(srcY, srcU, srcV, *reconY, *reconU, *reconV,
                                         coeffsY.data(), coeffsU.data(), coeffsV.data(),
                                         modesY, modesU, modesV, eobsY, eobsU, eobsV,
                                         baseQIdx, 64, &w1, &fc1, &naY, &naU, &naV);
            // Tight-stride copies of the unfiltered recon + the source.
            std::vector<std::uint8_t> recBuf((std::size_t)64 * 64);
            std::vector<std::uint8_t> recUBuf((std::size_t)32 * 32);
            std::vector<std::uint8_t> recVBuf((std::size_t)32 * 32);
            std::vector<std::uint8_t> srcBuf((std::size_t)64 * 64);
            std::vector<std::uint8_t> srcUBuf((std::size_t)32 * 32);
            std::vector<std::uint8_t> srcVBuf((std::size_t)32 * 32);
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) {
                    recBuf[y * 64 + x] = reconY->at(x, y);
                    srcBuf[y * 64 + x] = srcY.at(x, y);
                }
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) {
                    recUBuf[y * 32 + x] = reconU->at(x, y);
                    recVBuf[y * 32 + x] = reconV->at(x, y);
                    srcUBuf[y * 32 + x] = srcU.at(x, y);
                    srcVBuf[y * 32 + x] = srcV.at(x, y);
                }
            l10_filters::restoration_pick::RestSegPcs restPc{};
            l10_filters::restoration::RestorationInfo rsi[3]{};
            l10_filters::restoration::RestorationUnitInfo srcUnitInfo[3]{};
            std::int32_t restype[3] = {0, 0, 0};
            if (!l10_filters::restoration_pick::restorationDriveFrame(
                    recBuf.data(), recUBuf.data(), recVBuf.data(),
                    srcBuf.data(), srcUBuf.data(), srcVBuf.data(),
                    64, 32, 32, 64, 64, &restPc, restype, rsi, srcUnitInfo))
                return 0;
            for (int p = 0; p < 3; ++p) {
                frameRestType[p] = restype[p];
                frameRestUnitSize[p] = rsi[p].restorationUnitSize;
            }
            frameRestApplied = true;
            // The emission state (SaverCm matching the drive's 8-bit 4:2:0 flags).
            l10_filters::restoration::SaverCm cm{};
            cm.frameWidth = 64;
            cm.frameHeight = 64;
            cm.superresUpscaledWidth = 64;
            cm.superresDenominator = 0;
            cm.subsamplingX = 1;
            cm.subsamplingY = 1;
            cm.bitDepth = 8;
            cm.useHighbd = 0;
            entropy::RestorationUnitInfo dstUnitInfo[3]{};
            const entropy::RestorationUnitInfo* unitInfoPtrs[3] = {nullptr, nullptr, nullptr};
            entropy::RestorationRunningRefs refs{};
            entropy::resetLoopRestoration(&refs);
            pipeline::KeyframeRestorationState rst{};
            pipeline::buildKeyframeRestorationState(rsi, srcUnitInfo, dstUnitInfo, unitInfoPtrs,
                                                    &cm, &refs, &miSizeLowDelay, &rst);
            // Pass 2 - re-emit with the restoration state threaded in.
            entropy::AomWriter w2{};
            entropy::EcFrameContext fc2{};
            entropy::DcSignLevelCoeffNa naY2, naU2, naV2;
            std::memset(&naY2, 0xFF, sizeof(naY2));
            std::memset(&naU2, 0xFF, sizeof(naU2));
            std::memset(&naV2, 0xFF, sizeof(naV2));
            w2.ec.buf = enc->tileBuf.data();
            pipeline::encodeFrameChromaQ(srcY, srcU, srcV, *reconY, *reconU, *reconV,
                                         coeffsY.data(), coeffsU.data(), coeffsV.data(),
                                         modesY, modesU, modesV, eobsY, eobsU, eobsV,
                                         baseQIdx, 64, &w2, &fc2, &naY2, &naU2, &naV2, &rst);
            w = w2;
            // Carry the pass-2 (restoration-bearing) CDF state to the next P
            // frame. The inter arm keeps this carried context
            // (keepCdfState = true), so without the copy it would read an
            // uninitialized enc->cdf.
            enc->cdf = fc2;
            // The final recon is the restoration-FILTERED recon.
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) reconY->at(x, y) = recBuf[y * 64 + x];
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) {
                    reconU->at(x, y) = recUBuf[y * 32 + x];
                    reconV->at(x, y) = recVBuf[y * 32 + x];
                }
        } else if (baseQIdx == 0) {
            entropy::DcSignLevelCoeffNaWide naWY, naWU, naWV;
            std::memset(&naWY, 0xFF, sizeof(naWY));
            std::memset(&naWU, 0xFF, sizeof(naWU));
            std::memset(&naWV, 0xFF, sizeof(naWV));
            pipeline::encodeFrameKeyframeGridQ(srcY, srcU, srcV, *reconY, *reconU, *reconV,
                                                coeffsY.data(), coeffsU.data(), coeffsV.data(),
                                                eobsY, eobsU, eobsV, baseQIdx, &w, &enc->cdf,
                                                &naWY, &naWU, &naWV, 0, 1);
        } else {
            pipeline::encodeFrameChromaQ(srcY, srcU, srcV, *reconY, *reconU, *reconV,
                                        coeffsY.data(), coeffsU.data(), coeffsV.data(),
                                        modesY, modesU, modesV, eobsY, eobsU, eobsV,
                                         baseQIdx, 64, &w, &enc->cdf, &naY, &naU, &naV);
        }
    } else {
        pipeline::InterDecisionInput in{};
        in.srcY = &srcY.at(0, 0);
        in.srcStrideY = static_cast<std::uint32_t>(srcY.stride());
        in.srcU = &srcU.at(0, 0);
        in.srcStrideU = static_cast<std::uint32_t>(srcU.stride());
        in.srcV = &srcV.at(0, 0);
        in.srcStrideV = static_cast<std::uint32_t>(srcV.stride());
        in.refY = &enc->prevY.at(0, 0);
        in.refStrideY = static_cast<std::uint32_t>(enc->prevY.stride());
        in.refU = &enc->prevU.at(0, 0);
        in.refStrideU = static_cast<std::uint32_t>(enc->prevU.stride());
        in.refV = &enc->prevV.at(0, 0);
        in.refStrideV = static_cast<std::uint32_t>(enc->prevV.stride());
        in.qindex = baseQIdx;
        in.fullLambda = fullLambda;  // reference full_lambda_md for this qindex
        in.allowHighPrecisionMv = 1;
        in.distToCostTh = 0xFFFF;
        pipeline::cl::ClBlk blk{};
        pipeline::InterDecisionTrace tr{};
        std::vector<pipeline::InterCarriedState> carried(1);
        const std::uint32_t chosen =
            pipeline::decideInterBlock64(in, &blk, &tr, carried.data());
        (void)chosen;
        if (result != nullptr) {
            result->chosenIndex = tr.chosenIndex;
            result->chosenCost = tr.chosenCost;
            result->fullDist = tr.fullDist;
            result->totalRate = tr.totalRate;
            result->mode = blk.block_mi.mode;
            result->mvX = blk.block_mi.mv[0][0];
            result->mvY = blk.block_mi.mv[0][1];
            result->skip = static_cast<std::uint32_t>(blk.block_mi.skip);
            result->txDepth = static_cast<std::uint32_t>(blk.block_mi.tx_depth);
        }
        if (baseQIdx != 0 && enc->restoration) {
            // CDEF-4d R9b: two-pass restoration for the P frame (mirrors the
            // keyframe arm). Pass 1 emits the unfiltered recon into scratch and
            // resets inter CDFs to default; only its reconstructed pixels feed
            // the restoration drive. Pass 2 re-emits with the carried CDFs
            // (loaded by keepCdfState=true) and the restoration state threaded
            // in. The decision (blk) is shared by both passes.
            std::vector<std::uint8_t> scratch((std::size_t)64 * 64 * 8 + 65536, 0);
            entropy::AomWriter w1{};
            w1.ec.buf = scratch.data();
            entropy::EcFrameContext fc1{};
            entropy::DcSignLevelCoeffNa naY1, naU1, naV1;
            std::memset(&naY1, 0xFF, sizeof(naY1));
            std::memset(&naU1, 0xFF, sizeof(naU1));
            std::memset(&naV1, 0xFF, sizeof(naV1));
            pipeline::encodeFrameInterQ(
                srcY, srcU, srcV, enc->prevY, enc->prevU, enc->prevV, *reconY, *reconU, *reconV,
                coeffsY.data(), coeffsU.data(), coeffsV.data(), eobsY, eobsU, eobsV, baseQIdx, &w1,
                &fc1, &naY1, &naU1, &naV1, &interPredictAdapter, 64, &blk, nullptr, 0,
                nullptr, nullptr, nullptr, nullptr, 0, 0, 0, false, nullptr);
            // Tight-stride copies of the unfiltered recon + the source.
            std::vector<std::uint8_t> recBuf((std::size_t)64 * 64);
            std::vector<std::uint8_t> recUBuf((std::size_t)32 * 32);
            std::vector<std::uint8_t> recVBuf((std::size_t)32 * 32);
            std::vector<std::uint8_t> srcBuf((std::size_t)64 * 64);
            std::vector<std::uint8_t> srcUBuf((std::size_t)32 * 32);
            std::vector<std::uint8_t> srcVBuf((std::size_t)32 * 32);
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) {
                    recBuf[y * 64 + x] = reconY->at(x, y);
                    srcBuf[y * 64 + x] = srcY.at(x, y);
                }
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) {
                    recUBuf[y * 32 + x] = reconU->at(x, y);
                    recVBuf[y * 32 + x] = reconV->at(x, y);
                    srcUBuf[y * 32 + x] = srcU.at(x, y);
                    srcVBuf[y * 32 + x] = srcV.at(x, y);
                }
            l10_filters::restoration_pick::RestSegPcs restPc{};
            l10_filters::restoration::RestorationInfo rsi[3]{};
            l10_filters::restoration::RestorationUnitInfo srcUnitInfo[3]{};
            std::int32_t restype[3] = {0, 0, 0};
            if (!l10_filters::restoration_pick::restorationDriveFrame(
                    recBuf.data(), recUBuf.data(), recVBuf.data(),
                    srcBuf.data(), srcUBuf.data(), srcVBuf.data(),
                    64, 32, 32, 64, 64, &restPc, restype, rsi, srcUnitInfo))
                return 0;
            for (int p = 0; p < 3; ++p) {
                frameRestType[p] = restype[p];
                frameRestUnitSize[p] = rsi[p].restorationUnitSize;
            }
            frameRestApplied = true;
            // The emission state (SaverCm matching the drive's 8-bit 4:2:0 flags).
            l10_filters::restoration::SaverCm cm{};
            cm.frameWidth = 64;
            cm.frameHeight = 64;
            cm.superresUpscaledWidth = 64;
            cm.superresDenominator = 0;
            cm.subsamplingX = 1;
            cm.subsamplingY = 1;
            cm.bitDepth = 8;
            cm.useHighbd = 0;
            entropy::RestorationUnitInfo dstUnitInfo[3]{};
            const entropy::RestorationUnitInfo* unitInfoPtrs[3] = {nullptr, nullptr, nullptr};
            entropy::RestorationRunningRefs refs{};
            entropy::resetLoopRestoration(&refs);
            pipeline::KeyframeRestorationState rst{};
            pipeline::buildKeyframeRestorationState(rsi, srcUnitInfo, dstUnitInfo, unitInfoPtrs,
                                                    &cm, &refs, &miSizeLowDelay, &rst);
            // Pass 2: re-emit with the carried EcFrameContext and the
            // restoration state threaded in. keepCdfState=true loads the saved
            // inter CDFs and saves the adapted state for the next frame.
            entropy::AomWriter w2{};
            entropy::EcFrameContext fc2 = enc->cdf;
            entropy::DcSignLevelCoeffNa naY2, naU2, naV2;
            std::memset(&naY2, 0xFF, sizeof(naY2));
            std::memset(&naU2, 0xFF, sizeof(naU2));
            std::memset(&naV2, 0xFF, sizeof(naV2));
            w2.ec.buf = enc->tileBuf.data();
            pipeline::encodeFrameInterQ(
                srcY, srcU, srcV, enc->prevY, enc->prevU, enc->prevV, *reconY, *reconU, *reconV,
                coeffsY.data(), coeffsU.data(), coeffsV.data(), eobsY, eobsU, eobsV, baseQIdx, &w2,
                &fc2, &naY2, &naU2, &naV2, &interPredictAdapter, 64, &blk, nullptr, 0,
                nullptr, nullptr, nullptr, nullptr, 0, 0, 0, /*keepCdfState*/ true, &rst);
            w = w2;
            enc->cdf = fc2;
            // The final recon is the restoration-FILTERED recon.
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) reconY->at(x, y) = recBuf[y * 64 + x];
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) {
                    reconU->at(x, y) = recUBuf[y * 32 + x];
                    reconV->at(x, y) = recVBuf[y * 32 + x];
                }
        } else {
            pipeline::encodeFrameInterQ(
                srcY, srcU, srcV, enc->prevY, enc->prevU, enc->prevV, *reconY, *reconU, *reconV,
                coeffsY.data(), coeffsU.data(), coeffsV.data(), eobsY, eobsU, eobsV, baseQIdx, &w,
                &enc->cdf, &naY, &naU, &naV, &interPredictAdapter, 64, &blk, nullptr, 0,
                nullptr, nullptr, nullptr, nullptr, 0, 0, 0, /*keepCdfState*/ true, nullptr,
                enc->monochrome);
        }
    }
    if (w.pos == 0 || w.pos > enc->tileBuf.size()) return 0;

    // ---- frame header + OBU: TD + [SPS on KEY_FRAME] + OBU_FRAME ----
    bitstream::StreamConfig sc{};
    sc.width = 64;
    sc.height = 64;
    sc.maxWidth = maxWidth;
    sc.maxHeight = maxHeight;
    sc.level = level;
    sc.stillPicture = 0;
    sc.monochrome = enc->monochrome ?
1
                                    : 0;
    sc.frameRate = frameRate;
    // CDEF-4d R7: the enable_restoration SPS gate, plumbed for the
    // inter-frame restoration slice (anchored now; the search/emission/
    // frame-header plumbing follows in later slices).
    sc.enableRestoration = enc->restoration ? 1 : 0;
    bitstream::FrameConfig frame{};
    frame.frameType = keyframe ? 0 : 1;
    frame.baseQIdx = baseQIdx;
    frame.refreshFrameMask = hs.refresh_frame_mask;
    frame.refreshFrameContextBackward = hs.refresh_frame_context;
    // CDEF-4d R8: declare the applied loop restoration in the frame header
    // (the per-plane type + unit size the search produced), mirroring the
    // single-frame path (the SPS gate is the sc.enableRestoration above).
    if (frameRestApplied) {
        for (int p = 0; p < 3; ++p) {
            frame.restorationType[p] = frameRestType[p];
            frame.restorationUnitSize[p] = frameRestUnitSize[p];
        }
    }
    if (!keyframe) {
        for (int i = 0; i < 7; ++i) frame.refDpbIndex[i] = hs.ref_dpb_index[i];
        frame.referenceMode = 0;  // SINGLE_REFERENCE
        frame.allowHighPrecisionMv = 1;
        frame.txModeSelect = 1;
        frame.primaryRefFrame = hs.primary_ref_frame;
        frame.interpolationFilter = 0;  // EIGHTTAP_REGULAR
        frame.isMotionModeSwitchable = 0;
        frame.allowWarpedMotion = 0;
    }
    const std::uint32_t tuSize =
        bitstream::assembleFrameTu(dst, sc, frame, enc->tileBuf.data(),
                                   static_cast<std::uint32_t>(w.pos));
    if (tuSize == 0 || tuSize > dstBytes) return 0;

    // ---- CDF carry: the reference resets every CDF row's adaptation counter
    // before saving a reference frame's FRAME_CONTEXT (packetization_process.c:
    // 764); the next frame's primary_ref reload starts from that state
    // (ec_process.c:104-111). Keyframe: save default inter CDFs; P: the inter
    // state was already saved+reset by encodeFrameInterQ (interCdfEndCarryFrame
    // with keepCdfState = true). ----
    entropy::resetEcFrameContextCounters(&enc->cdf);
    if (keyframe) pipeline::interCdfResetForKeyFrame();

    // ---- slot table update: refreshed slots take this picture number; the
    // LAST slot's recon (extended) + adapted CDF state become the next P
    // frame's reference/primary context ----
    for (int s = 0; s < 8; ++s)
        if (hs.refresh_frame_mask & (1 << s))
            enc->dpbPictureNumber[s] = static_cast<std::uint64_t>(enc->frameIndex);
    copyReconToPrev(*reconY, *reconU, *reconV, &enc->prevY, &enc->prevU, &enc->prevV);
    enc->frameIndex++;
    return tuSize;
}

// 10-bit low-delay P session frame over a grid of 64x64 tiles.
// Uses the HBD keyframe encoder on keyframes, an 8-bit downshifted decision
// for P frames, and encodeFrameInterHbd10Q for HBD inter residual coding.
std::uint32_t lowDelayPEncodeFrame10(
    LowDelayPEncoder* enc, const std::uint16_t* srcY, const std::uint16_t* srcU,
    const std::uint16_t* srcV, std::uint8_t* dst, std::uint32_t dstBytes,
    std::uint16_t* reconY, std::uint16_t* reconU, std::uint16_t* reconV,
    F1FrameDecision* result, std::uint8_t baseQIdx, std::uint32_t fullLambda,
    double frameRate, int maxWidth, int maxHeight, int level) {
    if (enc == nullptr || !enc->hbd10 || dst == nullptr || reconY == nullptr) return 0;
    const int W = enc->width, H = enc->height;
    const int cw = enc->chroma444 ? W : W / 2;
    const int ch = (enc->chroma444 || enc->chroma422) ? H : H / 2;
    if (W < 64 || H < 64 || (W % 64) != 0 || (H % 64) != 0) return 0;
    const bool mono = enc->monochrome;
    if (!mono && (srcU == nullptr || srcV == nullptr || reconU == nullptr ||
                   reconV == nullptr))
        return 0;
    if (result != nullptr) std::memset(result, 0, sizeof(*result));
    const int sbCols = W / 64, sbRows = H / 64;
    const int tileCount = sbCols * sbRows;
    if (tileCount < 1 || tileCount > 128) return 0;
    int tileColsLog2 = 0;
    while ((1 << tileColsLog2) < sbCols) ++tileColsLog2;
    int tileRowsLog2 = 0;
    while ((1 << tileRowsLog2) < sbRows) ++tileRowsLog2;
    const bool keyframe = (enc->frameIndex % static_cast<std::uint32_t>(enc->gopSize)) == 0;
    // P4-12n: frame-level GM for HBD low-delay P on the verified tile grids.
    // Same reference controls as the 8-bit path (P4-12j/P4-12k): CORNERS
    // correspondence on the downshifted 8-bit luma of the current source vs
    // the previous source, TRANSLATION models only. The per-tile proxy
    // decisions get the fixed model as a preset and the frame header carries
    // the same model for LAST_FRAME. Named deviation: the ME-SAD level gate
    // uses the zero-motion frame SAD proxy like the 8-bit path. P4-12o: every
    // tile grid is eligible for the TRANSLATION model. P4-12r: ROTZOOM is
    // accepted under the same ldpGmRotzoomFits footprint check and emitted
    // through the native 16-bit windowed warp; AFFINE stays identity.
    int gmWmtype = 0;
    int gmWmmat[6] = {0, 0, 0, 0, 0, 0};
    int gmBorder = 0;
    pixels::Plane src8Full(W, H, kF1Border);
    {
        const int sh8 = enc->bitDepth - 8;
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c)
                src8Full.at(c, r) = static_cast<std::uint8_t>(srcY[(std::size_t)r * W + c] >> sh8);
        if (!keyframe) {
            std::int64_t totalSad = 0;
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c) {
                    const int d = (int)src8Full.at(c, r) - (int)enc->prevSrcY.at(c, r);
                    totalSad += (d < 0 ? -d : d);
                }
            pipeline::GmControls gmc{};
            pipeline::setGmControlsLevel2(&gmc, /*allowHighPrecisionMv*/ 1);
            std::vector<int> corners(2 * 4096);
            const int numCorners = l10_filters::corner_detect::fastCornerDetect(
                &src8Full.at(0, 0), W, H, (int)src8Full.stride(), corners.data(), 4096);
            if (numCorners > 0) {
                pipeline::GmMeView mev{};
                mev.maxCand = 1;
                mev.maxRefs = 1;
                mev.maxL0 = 1;
                mev.b64Size = 64;
                mev.alignedWidth = W;
                mev.alignedHeight = H;
                mev.b64TotalCount = (std::uint32_t)(sbCols * sbRows);
                pipeline::GmResult gr{};
                pipeline::estimateGlobalMotion(&src8Full.at(0, 0), (int)src8Full.stride(),
                                               &enc->prevSrcY.at(0, 0), (int)enc->prevSrcY.stride(),
                                               W, H, totalSad, mev.b64TotalCount, mev, gmc, &gr,
                                               corners.data(), numCorners);
                if (gr.applied && gr.field.wmtype == 1 /* TRANSLATION */) {
                    gmWmtype = 1;
                    for (int k = 0; k < 6; ++k) gmWmmat[k] = gr.field.wmmat[k];
                } else if (gr.applied && gr.field.wmtype == 2 /* ROTZOOM */ &&
                           ldpGmRotzoomFits(gr.field.wmmat, W, H)) {
                    // P4-12r: same acceptance and header-precision quantization
                    // as the 8-bit path (translation >> 10, alpha >> 1, signed
                    // subexp bounds); the HBD tile reference windows are padded
                    // by kF1Border = 128 px, so gmBorder = kF1Border.
                    gmWmtype = 2;
                    for (int k = 0; k < 6; ++k) gmWmmat[k] = gr.field.wmmat[k];
                    gmWmmat[4] = -gmWmmat[3];
                    gmWmmat[5] = gmWmmat[2];
                    gmWmmat[0] = (gmWmmat[0] >> 10) << 10;
                    gmWmmat[1] = (gmWmmat[1] >> 10) << 10;
                    gmWmmat[2] = (gmWmmat[2] >> 1) << 1;
                    gmWmmat[3] = (gmWmmat[3] >> 1) << 1;
                    const int t0 = gmWmmat[0] >> 10, t1 = gmWmmat[1] >> 10;
                    const int a2 = (gmWmmat[2] >> 1) - 32768, a3 = gmWmmat[3] >> 1;
                    if (t0 < -4096 || t0 > 4096 || t1 < -4096 || t1 > 4096 ||
                        a2 < -4096 || a2 > 4096 || a3 < -4096 || a3 > 4096) {
                        gmWmtype = 0;
                        for (int k = 0; k < 6; ++k) gmWmmat[k] = 0;
                    } else {
                        gmBorder = kF1Border;
                    }
                }
            }
        }
    }

    pipeline::pd::RpsPcs pcs{};
    pcs.allintra = 0;
    pcs.rtc = 0;
    pcs.mrp.referencing_scheme = 0;
    pcs.mrp.base_ref_list0_count = 1;
    pcs.mrp.base_ref_list1_count = 0;
    pcs.mrp.non_base_ref_list0_count = 1;
    pcs.mrp.non_base_ref_list1_count = 0;
    pcs.mrp.ld_reduce_ref_buffs = 0;
    pcs.mrp.flat_max_refs = 8;
    pcs.hierarchical_levels = 0;
    pcs.scs_hierarchical_levels = 0;
    pcs.temporal_layer_index = 0;
    pcs.pred_type = pipeline::pd::kPredLowDelay;
    pcs.pred_structure = pipeline::pd::kPredLowDelay;
    pcs.rate_control_mode = 0;
    pcs.picture_number = static_cast<std::uint64_t>(enc->frameIndex);
    pcs.pred_struct_entry_count = static_cast<std::uint32_t>(enc->gopSize);
    if (keyframe) {
        pcs.slice_type = pipeline::pd::kISlice;
        pcs.frame_type = pipeline::pd::kKeyFrame;
        pcs.update_type = pipeline::pd::kKfUpdate;
    } else {
        pcs.slice_type = pipeline::pd::kPSlice;
        pcs.frame_type = pipeline::pd::kInterFrame;
        pcs.update_type = pipeline::pd::kLfUpdate;
    }
    for (int s = 0; s < 8; ++s) enc->pdCtx.dpb_picture_number[s] = enc->dpbPictureNumber[s];
    pipeline::pd::SframeEnc sframeEnc{};
    pipeline::pd::generateRpsInfo(pcs, enc->pdCtx, sframeEnc, 0, 0);
    pipeline::pd::RpsHeaderState hs{};
    pipeline::pd::rpsHeaderState(pcs, &hs, 1);

    // P4-12q: heap frame-start CDF snapshot and per-tile working contexts
    // (same Release-stack reason as lowDelayPEncodeMultiTile).
    std::vector<entropy::EcFrameContext> frameBaseStore(1);
    frameBaseStore[0] = enc->cdf;
    const entropy::EcFrameContext& frameBase = frameBaseStore[0];
    const std::vector<std::uint8_t> baseInter = pipeline::interCdfSnapshot();
    std::vector<std::uint8_t> lastTileInter;
    l10_filters::restoration::RestorationInfo frameRsi[3]{};
    int frameRestType[3] = {0, 0, 0};
    int frameRestUnitSize[3] = {0, 0, 0};
    l10_filters::restoration::SaverCm frameCm{};
    std::vector<entropy::RestorationUnitInfo> entUnits[3];
    const entropy::RestorationUnitInfo* entUnitPtrs[3] = {nullptr, nullptr, nullptr};
    int frameDeblockLevels[4] = {0, 0, 0, 0};
    int frameCdefStrength[2] = {0, 0};
    std::vector<std::uint16_t> preFilteredY, preFilteredU, preFilteredV;
    std::vector<pipeline::cl::ClBlk> tileDecisions((std::size_t)tileCount);
    std::vector<std::vector<std::uint8_t>> tileData;
    tileData.reserve((std::size_t)tileCount);
    int tileIndex = 0;
    for (int ty = 0; ty < sbRows; ++ty) {
        for (int tx = 0; tx < sbCols; ++tx, ++tileIndex) {
            const int px = tx * 64, py = ty * 64;
            const int tcw = enc->chroma444 ? 64 : 32;
            const int tch = (enc->chroma444 || enc->chroma422) ? 64 : 32;
            const int cx0 = enc->chroma444 ? px : px / 2;
            const int cy0 = (enc->chroma444 || enc->chroma422) ? py : py / 2;
            std::uint16_t srcYT[64 * 64], srcUT[64 * 64], srcVT[64 * 64];
            std::uint16_t recYT[64 * 64] = {0}, recUT[64 * 64] = {0},
                         recVT[64 * 64] = {0};
            for (int r = 0; r < 64; ++r)
                for (int c = 0; c < 64; ++c)
                    srcYT[r * 64 + c] = srcY[(py + r) * W + px + c];
            if (!mono) {
                for (int r = 0; r < tch; ++r)
                    for (int c = 0; c < tcw; ++c) {
                        srcUT[r * tcw + c] = srcU[(cy0 + r) * cw + cx0 + c];
                        srcVT[r * tcw + c] = srcV[(cy0 + r) * cw + cx0 + c];
                    }
            }
            entropy::AomWriter wTile{};
            wTile.ec.buf = enc->tileBuf.data();
            std::vector<entropy::EcFrameContext> fcTileStore(1);
            entropy::EcFrameContext& fcTile = fcTileStore[0];
            if (!keyframe) fcTile = frameBase;
            if (keyframe) {
                entropy::DcSignLevelCoeffNaWide naWY, naWU, naWV;
                std::memset(&naWY, 0xFF, sizeof(naWY));
                std::memset(&naWU, 0xFF, sizeof(naWU));
                std::memset(&naWV, 0xFF, sizeof(naWV));
                pipeline::encodeFrameKeyframeGridHbd10Q(
                    srcYT, recYT, mono ?
nullptr : srcUT, mono ?
nullptr : srcVT,
                    mono ?
nullptr : recUT, mono ?
nullptr : recVT, 64, 64, baseQIdx, &wTile,
                    &fcTile, &naWY, &naWU, &naWV, mono ?
1 : 0,
                    nullptr, enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0, enc->bitDepth);
            } else {
                if (enc->chroma444 || enc->chroma422) {
                    // Steering item 3: real searched P path for 10/12-bit
                    // 4:4:4 / 4:2:2 low-delay P (8-bit downshifted 4:2:0-proxy
                    // decision for the mode/MV; real HBD 4:4:4/4:2:2 prediction
                    // and residual coding at the searched MV).
                    const int strideYFull = W + 2 * kF1Border;
                    const int strideCFull = cw + 2 * kF1Border;
                    const int sh = enc->bitDepth - 8;
                    constexpr int kProxyBorder = 16;
                    pixels::Plane src8Y(64, 64, 8), src8U(32, 32, kProxyBorder),
                        src8V(32, 32, kProxyBorder);
                    pixels::Plane ref8Y(64, 64, kProxyBorder), ref8U(32, 32, kProxyBorder),
                        ref8V(32, 32, kProxyBorder);
                    for (int y = -8; y < 64 + 8; ++y) {
                        const int sy = std::max(0, std::min(63, y));
                        for (int x = -8; x < 64 + 8; ++x) {
                            const int sx = std::max(0, std::min(63, x));
                            src8Y.at(x, y) =
                                static_cast<std::uint8_t>(srcYT[sy * 64 + sx] >> sh);
                        }
                    }
                    for (int y = -kProxyBorder; y < 64 + kProxyBorder; ++y) {
                        const int fy = std::max(0, std::min(H - 1, py + y));
                        for (int x = -kProxyBorder; x < 64 + kProxyBorder; ++x) {
                            const int fx = std::max(0, std::min(W - 1, px + x));
                            ref8Y.at(x, y) = static_cast<std::uint8_t>(
                                enc->prevY16[(std::size_t)(fy + kF1Border) * strideYFull +
                                             fx + kF1Border] >> sh);
                        }
                    }
                    auto fillSrcProxy = [&](const std::uint16_t* real, int realW, int realH,
                                            pixels::Plane& dst) {
                        for (int py8 = -kProxyBorder; py8 < 32 + kProxyBorder; ++py8) {
                            for (int px8 = -kProxyBorder; px8 < 32 + kProxyBorder; ++px8) {
                                const int rx = enc->chroma444 ? px8 * 2 : px8;
                                const int ry = py8 * 2;
                                auto sample = [&](int x, int y) -> int {
                                    const int cx = std::max(0, std::min(realW - 1, x));
                                    const int cy = std::max(0, std::min(realH - 1, y));
                                    return static_cast<int>(real[cy * realW + cx]);
                                };
                                if (enc->chroma444) {
                                    const int sum = sample(rx, ry) + sample(rx + 1, ry) +
                                                    sample(rx, ry + 1) + sample(rx + 1, ry + 1);
                                    dst.at(px8, py8) =
                                        static_cast<std::uint8_t>((sum + 2) >> (2 + sh));
                                } else {
                                    const int sum = sample(rx, ry) + sample(rx, ry + 1);
                                    dst.at(px8, py8) =
                                        static_cast<std::uint8_t>((sum + 1) >> (1 + sh));
                                }
                            }
                        }
                    };
                    fillSrcProxy(srcUT, tcw, tch, src8U);
                    fillSrcProxy(srcVT, tcw, tch, src8V);
                    auto fillRefProxy = [&](const std::uint16_t* prev, pixels::Plane& dst) {
                        for (int py8 = -kProxyBorder; py8 < 32 + kProxyBorder; ++py8) {
                            for (int px8 = -kProxyBorder; px8 < 32 + kProxyBorder; ++px8) {
                                const int rx = enc->chroma444 ? px8 * 2 : px8;
                                const int ry = py8 * 2;
                                auto sample = [&](int x, int y) -> int {
                                    const int fx = std::max(0, std::min(cw - 1, cx0 + x));
                                    const int fy = std::max(0, std::min(ch - 1, cy0 + y));
                                    return static_cast<int>(
                                        prev[(std::size_t)(fy + kF1Border) * strideCFull +
                                             fx + kF1Border]);
                                };
                                if (enc->chroma444) {
                                    const int sum = sample(rx, ry) + sample(rx + 1, ry) +
                                                    sample(rx, ry + 1) + sample(rx + 1, ry + 1);
                                    dst.at(px8, py8) =
                                        static_cast<std::uint8_t>((sum + 2) >> (2 + sh));
                                } else {
                                    const int sum = sample(rx, ry) + sample(rx, ry + 1);
                                    dst.at(px8, py8) =
                                        static_cast<std::uint8_t>((sum + 1) >> (1 + sh));
                                }
                            }
                        }
                    };
                    fillRefProxy(enc->prevU16.data(), ref8U);
                    fillRefProxy(enc->prevV16.data(), ref8V);
                    pipeline::InterDecisionInput in{};
                    in.srcY = &src8Y.at(0, 0);
                    in.srcStrideY = static_cast<std::uint32_t>(src8Y.stride());
                    in.srcU = &src8U.at(0, 0);
                    in.srcStrideU = static_cast<std::uint32_t>(src8U.stride());
                    in.srcV = &src8V.at(0, 0);
                    in.srcStrideV = static_cast<std::uint32_t>(src8V.stride());
                    in.refY = &ref8Y.at(0, 0);
                    in.refStrideY = static_cast<std::uint32_t>(ref8Y.stride());
                    in.refU = &ref8U.at(0, 0);
                    in.refStrideU = static_cast<std::uint32_t>(ref8U.stride());
                    in.refV = &ref8V.at(0, 0);
                    in.refStrideV = static_cast<std::uint32_t>(ref8V.stride());
                    in.qindex = baseQIdx;
                    in.fullLambda = fullLambda;
                    in.allowHighPrecisionMv = 1;
                    in.distToCostTh = 0xFFFF;
                    // P4-12w: switchable interpolation filter search on the
                    // 10/12-bit 4:4:4/4:2:2 low-delay P leaf (real 64x64 luma +
                    // 4:2:0 chroma proxy decision; the HBD re-rank scores each
                    // candidate with its decided pack on the real planes).
                    // ROTZOOM frames keep the regular header.
                    in.enableIfs = (gmBorder == 0) ? 1 : 0;
                    // P4-12n: the frame-level TRANSLATION model preset.
                    // P4-12r: on ROTZOOM frames the proxy decision gets a
                    // TRANSLATION preset at the tile-centre global MV.
                    if (gmWmtype != 0) {
                        if (gmBorder > 0) {
                            in.gmPresetWmtype = 1;
                            ldpGmRotzoomPreset(gmWmmat, px, py, in.gmPresetWmmat);
                        } else {
                            in.gmPresetWmtype = gmWmtype;
                            for (int k = 0; k < 6; ++k) in.gmPresetWmmat[k] = gmWmmat[k];
                        }
                    }
                    pipeline::cl::ClBlk blk{};
                    pipeline::InterDecisionTrace tr{};
                    std::vector<pipeline::InterCarriedState> carried(1);
                    (void)pipeline::decideInterBlock64(in, &blk, &tr, carried.data());
                    blk.block_mi.skip = 0;
                    blk.block_mi.tx_depth = 0;
                    if (gmBorder > 0) {
                        // P4-12r: ROTZOOM frame - every leaf is coded GLOBALMV
                        // and emitted through the native 16-bit windowed warp
                        // with the frame model in tile-window coordinates.
                        int winWm[6];
                        int mvx = 0, mvy = 0;
                        ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, winWm);
                        ldpGmRotzoomTileMv(gmWmmat, px, py, &mvx, &mvy);
                        blk.wm[0] = motion::amvp::WarpedMotionParams{};
                        blk.wm[0].wmtype = motion::amvp::ROTZOOM;
                        for (int k = 0; k < 6; ++k) blk.wm[0].wmmat[k] = winWm[k];
                        blk.block_mi.mode = (l16_rdo::PredictionMode)15;  // GLOBALMV
                        blk.block_mi.mv[0][0] = mvx;
                        blk.block_mi.mv[0][1] = mvy;
                        blk.block_mi.mv[1][0] = 0;
                        blk.block_mi.mv[1][1] = 0;
                    }
                    const int strideYPad = 64 + 2 * kF1Border;
                    const int strideCPad = tcw + 2 * kF1Border;
                    std::vector<std::uint16_t> refYTp(
                        (std::size_t)strideYPad * (64 + 2 * kF1Border), 0);
                    std::vector<std::uint16_t> refUTp(
                        (std::size_t)strideCPad * (tch + 2 * kF1Border), 0);
                    std::vector<std::uint16_t> refVTp(
                        (std::size_t)strideCPad * (tch + 2 * kF1Border), 0);
                    for (int yy = -kF1Border; yy < 64 + kF1Border; ++yy) {
                        const int fy = std::max(0, std::min(H - 1, py + yy));
                        for (int xx = -kF1Border; xx < 64 + kF1Border; ++xx) {
                            const int fx = std::max(0, std::min(W - 1, px + xx));
                            refYTp[(std::size_t)(yy + kF1Border) * strideYPad + xx + kF1Border] =
                                enc->prevY16[(std::size_t)(fy + kF1Border) * strideYFull +
                                             fx + kF1Border];
                        }
                    }
                    for (int yy = -kF1Border; yy < tch + kF1Border; ++yy) {
                        const int fy = std::max(0, std::min(ch - 1, cy0 + yy));
                        for (int xx = -kF1Border; xx < tcw + kF1Border; ++xx) {
                            const int fx = std::max(0, std::min(cw - 1, cx0 + xx));
                            refUTp[(std::size_t)(yy + kF1Border) * strideCPad + xx + kF1Border] =
                                enc->prevU16[(std::size_t)(fy + kF1Border) * strideCFull +
                                             fx + kF1Border];
                            refVTp[(std::size_t)(yy + kF1Border) * strideCPad + xx + kF1Border] =
                                enc->prevV16[(std::size_t)(fy + kF1Border) * strideCFull +
                                             fx + kF1Border];
                        }
                    }
                    const std::uint16_t* refYc =
                        refYTp.data() + (std::size_t)kF1Border * strideYPad + kF1Border;
                    const std::uint16_t* refUc =
                        refUTp.data() + (std::size_t)kF1Border * strideCPad + kF1Border;
                    const std::uint16_t* refVc =
                        refVTp.data() + (std::size_t)kF1Border * strideCPad + kF1Border;
                    // Real high-bit-depth re-rank (steering item 3 + item 1):
                    // the proxy decision supplies the candidate trace; every
                    // simple single-reference candidate is re-evaluated on the
                    // real 4:4:4/4:2:2 planes with HBD prediction, HBD
                    // reconstruction/coefficient-bit scoring (lossy qindex > 0)
                    // and full_lambda_md[1]. The winner replaces the proxy
                    // decision's mode/MV fields on the emitted ClBlk.
                    std::uint32_t hbdChosenIndex = tr.chosenIndex;
                    std::uint64_t hbdChosenCost = tr.chosenCost;
                    std::uint64_t hbdChosenDist = tr.fullDist;
                    if (tr.numCands > 0) {
                        std::uint32_t hbdLambda0 = 0, hbdLambda1 = 0;
                        pipeline::interDecisionLambdas(baseQIdx, &hbdLambda0, &hbdLambda1);
                        (void)hbdLambda0;
                        pipeline::InterHbdRerankInput hrIn{};
                        hrIn.srcY = srcYT;
                        hrIn.srcStrideY = 64;
                        hrIn.srcU = srcUT;
                        hrIn.srcStrideU = static_cast<std::uint32_t>(tcw);
                        hrIn.srcV = srcVT;
                        hrIn.srcStrideV = static_cast<std::uint32_t>(tcw);
                        hrIn.refY = refYc;
                        hrIn.refStrideY = static_cast<std::uint32_t>(strideYPad);
                        hrIn.refU = refUc;
                        hrIn.refStrideU = static_cast<std::uint32_t>(strideCPad);
                        hrIn.refV = refVc;
                        hrIn.refStrideV = static_cast<std::uint32_t>(strideCPad);
                        hrIn.fullLambdaHbd = hbdLambda1;
                        hrIn.bitDepth = enc->bitDepth;
                        hrIn.monochrome = false;
                        hrIn.chroma444 = enc->chroma444 ? 1 : 0;
                        hrIn.chroma422 = enc->chroma422 ? 1 : 0;
                        hrIn.qindex = baseQIdx;
                        hrIn.allowHighPrecisionMv = 1;
                        hrIn.interPredictionFn = &interPredictAdapter;
                        hrIn.skipSearch = 1;
                        hrIn.txSearch = 1;
                        // P3-6g: multi-type TXT in the HBD 4:4:4/4:2:2
                        // re-rank: the lossy depth-1 luma TUs evaluate
                        // DCT_DCT vs IDTX and the emitter carries the chosen
                        // types (chroma follows the luma TU at its origin).
                        hrIn.txtSearch = 1;
                        if (gmBorder > 0) {
                            // P4-12s: ROTZOOM frame - score only the GLOBALMV
                            // candidate, predicted through the native 16-bit
                            // windowed warp on the real HBD planes, so skip/TX
                            // depth are decided on the real planes.
                            hrIn.gmBorder = gmBorder;
                            hrIn.gmWmtype = (int)motion::amvp::ROTZOOM;
                            ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, hrIn.gmWmmat);
                        }
                        pipeline::InterHbdRerankResult hr{};
                        const std::uint32_t hbdChosen =
                            pipeline::chooseInterHbdCandidate(tr, hrIn, &hr);
                        if (hbdChosen < tr.numCands && hr.evaluated > 0) {
                            const pipeline::InterDecisionCand& wc = tr.cands[hbdChosen];
                            blk.block_mi.mode = static_cast<l16_rdo::PredictionMode>(wc.mode);
                            blk.block_mi.mv[0][0] = static_cast<std::int32_t>(
                                static_cast<std::int16_t>(wc.mv[0] & 0xFFFF));
                            blk.block_mi.mv[0][1] = static_cast<std::int32_t>(
                                static_cast<std::int16_t>((wc.mv[0] >> 16) & 0xFFFF));
                            blk.block_mi.mv[1][0] = static_cast<std::int32_t>(
                                static_cast<std::int16_t>(wc.mv[1] & 0xFFFF));
                            blk.block_mi.mv[1][1] = static_cast<std::int32_t>(
                                static_cast<std::int16_t>((wc.mv[1] >> 16) & 0xFFFF));
                            blk.block_mi.ref_frame[0] = static_cast<std::uint8_t>(wc.refFrame[0]);
                            blk.block_mi.ref_frame[1] = static_cast<std::uint8_t>(wc.refFrame[1]);
                            blk.block_mi.interp_filters =
                                static_cast<std::uint32_t>(wc.interpFilters);
                            blk.block_mi.motion_mode = static_cast<std::uint8_t>(wc.motionMode);
                            blk.predmv[0].as_int = static_cast<std::uint32_t>(wc.predMv[0]);
                            blk.predmv[1].as_int = static_cast<std::uint32_t>(wc.predMv[1]);
                            blk.drl_index = wc.drlIndex;
                            blk.block_mi.skip = hr.candHbdSkip[hbdChosen];
                            blk.block_mi.tx_depth = hr.candHbdTxDepth[hbdChosen];
                            // P3-6g: carry the HBD re-rank's per-TU luma types
                            // and the chroma TU0 type (luma TU0) into the
                            // emitter.
                            for (int ti = 0; ti < 4; ++ti)
                                blk.tx_type[ti] = static_cast<entropy::TxType>(
                                    hr.candHbdTxType[hbdChosen][ti]);
                            blk.tx_type_uv = static_cast<entropy::TxType>(
                                hr.candHbdTxType[hbdChosen][0]);
                            if (gmBorder > 0) {
                                // P4-12s: keep the ROTZOOM leaf GLOBALMV at the
                                // tile-centre MV with the window model; only
                                // skip/tx_depth come from the real-plane scan.
                                int winWm[6];
                                int mvx = 0, mvy = 0;
                                ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, winWm);
                                ldpGmRotzoomTileMv(gmWmmat, px, py, &mvx, &mvy);
                                blk.wm[0] = motion::amvp::WarpedMotionParams{};
                                blk.wm[0].wmtype = motion::amvp::ROTZOOM;
                                for (int k = 0; k < 6; ++k) blk.wm[0].wmmat[k] = winWm[k];
                                blk.block_mi.mode = (l16_rdo::PredictionMode)15;  // GLOBALMV
                                blk.block_mi.mv[0][0] = mvx;
                                blk.block_mi.mv[0][1] = mvy;
                                blk.block_mi.mv[1][0] = 0;
                                blk.block_mi.mv[1][1] = 0;
                            }
                            hbdChosenIndex = hbdChosen;
                            hbdChosenCost = hr.chosenCost;
                            hbdChosenDist = hr.candHbdSse[hbdChosen];
                        }
                    }
                    entropy::DcSignLevelCoeffNa naY, naU, naV;
                    std::memset(&naY, 0xFF, sizeof(naY));
                    std::memset(&naU, 0xFF, sizeof(naU));
                    std::memset(&naV, 0xFF, sizeof(naV));
                    pipeline::interCdfRestore(baseInter);
                    pipeline::encodeFrameInterZeroMvChromaHbd10Q(
                        srcYT, srcUT, srcVT, refYc, refUc, refVc, recYT, recUT, recVT,
                        baseQIdx, &wTile, &fcTile, &naY, &naU, &naV,
                        enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0, nullptr, enc->bitDepth,
                        &blk, &interPredictAdapter, static_cast<std::uint32_t>(strideYPad),
                        static_cast<std::uint32_t>(strideCPad),
                        static_cast<std::uint32_t>(strideCPad), gmBorder,
                        (gmBorder == 0) ? 1 : 0, gmWmtype);
                    tileDecisions[(std::size_t)tileIndex] = blk;
                    if (tileIndex == 0 && result != nullptr) {
                        result->chosenIndex = hbdChosenIndex;
                        result->chosenCost = hbdChosenCost;
                        result->fullDist = hbdChosenDist;
                        result->totalRate = tr.totalRate;
                        result->mode = blk.block_mi.mode;
                        result->mvX = blk.block_mi.mv[0][0];
                        result->mvY = blk.block_mi.mv[0][1];
                        result->skip = blk.block_mi.skip;
                        result->txDepth = blk.block_mi.tx_depth;
                        // P4-12n: the applied frame-level GM model for this frame.
                        result->gmApplied = (gmWmtype != 0) ? 1u : 0u;
                        result->gmWmtype = gmWmtype;
                        for (int k = 0; k < 6; ++k) result->gmWmmat[k] = gmWmmat[k];
                        result->interpFilters =
                            static_cast<std::uint32_t>(blk.block_mi.interp_filters);
                        result->ifs = (gmBorder == 0) ? 1u : 0u;
                        result->txTypeY = static_cast<std::uint32_t>(blk.tx_type[0]);
                        result->txTypeUv = static_cast<std::uint32_t>(blk.tx_type_uv);
                        for (int ti = 0; ti < 4; ++ti) {
                            result->txTypeYTu[ti] =
                                static_cast<std::uint32_t>(blk.tx_type[ti]);
                            result->txTypeUvTu[ti] = 0;
                        }
                        if (enc->chroma444) {
                            // Chroma TUs (0,0),(32,0),(0,32),(32,32) map 1:1 to
                            // luma TU0..TU3.
                            for (int ti = 0; ti < 4; ++ti)
                                result->txTypeUvTu[ti] =
                                    static_cast<std::uint32_t>(blk.tx_type[ti]);
                        } else {
                            // 4:2:2: chroma TU0 (0,0) maps to luma TU0; chroma
                            // TU1 (0,32) maps to luma TU2 at (0,32).
                            result->txTypeUvTu[0] = static_cast<std::uint32_t>(blk.tx_type[0]);
                            result->txTypeUvTu[1] = static_cast<std::uint32_t>(blk.tx_type[2]);
                        }
                    }
                } else {
                pixels::Plane src8Y(64, 64, 8), src8U(32, 32, 8), src8V(32, 32, 8);
                pixels::Plane ref8Y(64, 64, 8), ref8U(32, 32, 8), ref8V(32, 32, 8);
                auto fill8 = [enc](const std::uint16_t* src, int srcStride, int w, int h,
                                   pixels::Plane* dst) {
                    for (int y = -8; y < h + 8; ++y) {
                        int sy = y;
                        if (sy < 0) sy = 0;
                        if (sy >= h) sy = h - 1;
                        for (int x = -8; x < w + 8; ++x) {
                            int sx = x;
                            if (sx < 0) sx = 0;
                            if (sx >= w) sx = w - 1;
                            dst->at(x, y) = src == nullptr
                                ?
0
                                : static_cast<std::uint8_t>(src[sy * srcStride + sx] >> (enc->bitDepth - 8));
                        }
                    }
                };
                const int strideYFull = W + 2 * kF1Border;
                const int strideCFull = W / 2 + 2 * kF1Border;
                const std::uint16_t* pY16 =
                    enc->prevY16.data() + (std::size_t)(py + kF1Border) * strideYFull +
                    (px + kF1Border);
                const std::uint16_t* pU16 =
                    enc->prevU16.data() + (std::size_t)(py / 2 + kF1Border) * strideCFull +
                    (px / 2 + kF1Border);
                const std::uint16_t* pV16 =
                    enc->prevV16.data() + (std::size_t)(py / 2 + kF1Border) * strideCFull +
                    (px / 2 + kF1Border);
                fill8(srcYT, 64, 64, 64, &src8Y);
                fill8(pY16, strideYFull, 64, 64, &ref8Y);
                fill8(srcUT, 32, 32, 32, &src8U);
                fill8(srcVT, 32, 32, 32, &src8V);
                fill8(pU16, strideCFull, 32, 32, &ref8U);
                fill8(pV16, strideCFull, 32, 32, &ref8V);
                pipeline::InterDecisionInput in{};
                in.srcY = &src8Y.at(0, 0);
                in.srcStrideY = static_cast<std::uint32_t>(src8Y.stride());
                in.srcU = &src8U.at(0, 0);
                in.srcStrideU = static_cast<std::uint32_t>(src8U.stride());
                in.srcV = &src8V.at(0, 0);
                in.srcStrideV = static_cast<std::uint32_t>(src8V.stride());
                in.refY = &ref8Y.at(0, 0);
                in.refStrideY = static_cast<std::uint32_t>(ref8Y.stride());
                in.refU = &ref8U.at(0, 0);
                in.refStrideU = static_cast<std::uint32_t>(ref8U.stride());
                in.refV = &ref8V.at(0, 0);
                in.refStrideV = static_cast<std::uint32_t>(ref8V.stride());
                in.qindex = baseQIdx;
                in.fullLambda = fullLambda;
                in.allowHighPrecisionMv = 1;
                in.distToCostTh = 0xFFFF;
                // P4-12w: switchable interpolation filter search on the
                // 10/12-bit 4:2:0/mono low-delay P leaf (8-bit downshifted
                // proxy decision; the HBD re-rank scores each candidate with
                // its decided pack on the real planes). ROTZOOM frames keep
                // the regular header.
                in.enableIfs = (gmBorder == 0) ? 1 : 0;
                // P4-12n: the frame-level TRANSLATION model preset.
                // P4-12r: on ROTZOOM frames the proxy decision gets a
                // TRANSLATION preset at the tile-centre global MV.
                if (gmWmtype != 0) {
                    if (gmBorder > 0) {
                        in.gmPresetWmtype = 1;
                        ldpGmRotzoomPreset(gmWmmat, px, py, in.gmPresetWmmat);
                    } else {
                        in.gmPresetWmtype = gmWmtype;
                        for (int k = 0; k < 6; ++k) in.gmPresetWmmat[k] = gmWmmat[k];
                    }
                }
                pipeline::cl::ClBlk blk{};
                pipeline::InterDecisionTrace tr{};
                std::vector<pipeline::InterCarriedState> carried(1);
                (void)pipeline::decideInterBlock64(in, &blk, &tr, carried.data());
                // Steering item 1: the HBD 4:2:0/mono leaf codes tx_depth 0 and
                // decides skip on the HBD planes below (chooseInterHbdCandidate
                // skipSearch); normalize the proxy's state so tileDecisions and
                // result match what is actually signalled.
                blk.block_mi.tx_depth = 0;
                blk.block_mi.skip = 0;
                if (gmBorder > 0) {
                    // P4-12r: ROTZOOM frame - every leaf is coded GLOBALMV and
                    // emitted through the native 16-bit windowed warp with the
                    // frame model in tile-window coordinates.
                    int winWm[6];
                    int mvx = 0, mvy = 0;
                    ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, winWm);
                    ldpGmRotzoomTileMv(gmWmmat, px, py, &mvx, &mvy);
                    blk.wm[0] = motion::amvp::WarpedMotionParams{};
                    blk.wm[0].wmtype = motion::amvp::ROTZOOM;
                    for (int k = 0; k < 6; ++k) blk.wm[0].wmmat[k] = winWm[k];
                    blk.block_mi.mode = (l16_rdo::PredictionMode)15;  // GLOBALMV
                    blk.block_mi.mv[0][0] = mvx;
                    blk.block_mi.mv[0][1] = mvy;
                    blk.block_mi.mv[1][0] = 0;
                    blk.block_mi.mv[1][1] = 0;
                }
                tileDecisions[(std::size_t)tileIndex] = blk;
                if (tileIndex == 0 && result != nullptr) {
                    result->chosenIndex = tr.chosenIndex;
                    result->chosenCost = tr.chosenCost;
                    result->fullDist = tr.fullDist;
                    result->totalRate = tr.totalRate;
                    result->mode = blk.block_mi.mode;
                    result->mvX = blk.block_mi.mv[0][0];
                    result->mvY = blk.block_mi.mv[0][1];
                    result->skip = static_cast<std::uint32_t>(blk.block_mi.skip);
                    result->txDepth = static_cast<std::uint32_t>(blk.block_mi.tx_depth);
                    // P4-12n: the applied frame-level GM model for this frame.
                    result->gmApplied = (gmWmtype != 0) ? 1u : 0u;
                    result->gmWmtype = gmWmtype;
                    for (int k = 0; k < 6; ++k) result->gmWmmat[k] = gmWmmat[k];
                    result->interpFilters =
                        static_cast<std::uint32_t>(blk.block_mi.interp_filters);
                    result->ifs = (gmBorder == 0) ? 1u : 0u;
                }
                const int strideYPad = 64 + 2 * kF1Border;
                const int strideCPad = 32 + 2 * kF1Border;
                std::vector<std::uint16_t> refYT((std::size_t)strideYPad * (64 + 2 * kF1Border), 0);
                std::vector<std::uint16_t> refUT((std::size_t)strideCPad * (32 + 2 * kF1Border), 0);
                std::vector<std::uint16_t> refVT((std::size_t)strideCPad * (32 + 2 * kF1Border), 0);
                for (int yy = -kF1Border; yy < 64 + kF1Border; ++yy) {
                    int fy = py + yy;
                    if (fy < 0) fy = 0;
                    if (fy >= H) fy = H - 1;
                    for (int xx = -kF1Border; xx < 64 + kF1Border; ++xx) {
                        int fx = px + xx;
                        if (fx < 0) fx = 0;
                        if (fx >= W) fx = W - 1;
                        refYT[(std::size_t)(yy + kF1Border) * strideYPad + xx + kF1Border] =
                            enc->prevY16[(std::size_t)(fy + kF1Border) * strideYFull + fx + kF1Border];
                    }
                }
                for (int yy = -kF1Border; yy < 32 + kF1Border; ++yy) {
                    int fy = py / 2 + yy;
                    if (fy < 0) fy = 0;
                    if (fy >= H / 2) fy = H / 2 - 1;
                    for (int xx = -kF1Border; xx < 32 + kF1Border; ++xx) {
                        int fx = px / 2 + xx;
                        if (fx < 0) fx = 0;
                        if (fx >= W / 2) fx = W / 2 - 1;
                        refUT[(std::size_t)(yy + kF1Border) * strideCPad + xx + kF1Border] =
                            enc->prevU16[(std::size_t)(fy + kF1Border) * strideCFull + fx + kF1Border];
                        refVT[(std::size_t)(yy + kF1Border) * strideCPad + xx + kF1Border] =
                            enc->prevV16[(std::size_t)(fy + kF1Border) * strideCFull + fx + kF1Border];
                    }
                }
                const std::uint16_t* refYc =
                    refYT.data() + (std::size_t)kF1Border * strideYPad + kF1Border;
                const std::uint16_t* refUc =
                    refUT.data() + (std::size_t)kF1Border * strideCPad + kF1Border;
                const std::uint16_t* refVc =
                    refVT.data() + (std::size_t)kF1Border * strideCPad + kF1Border;
                // Steering item 1: high-bit-depth re-rank of the 8-bit
                // decision's injected candidate set on the real high-bit-depth
                // planes. The 8-bit decision above is the mechanical front-end
                // (ME / candidate generation, mirroring the reference's 8-bit
                // ME); chooseInterHbdCandidate re-predicts every injected
                // candidate on srcYT/refYc (and the chroma planes) through
                // interPredictAdapter, measures real uint16 distortion and
                // selects with full_lambda_md[1]. The winner replaces the
                // mode/MV/predmv fields the HBD emitter encodes.
                if (tr.numCands > 0) {
                    std::uint32_t hbdLambda0 = 0, hbdLambda1 = 0;
                    pipeline::interDecisionLambdas(baseQIdx, &hbdLambda0, &hbdLambda1);
                    (void)hbdLambda0;
                    pipeline::InterHbdRerankInput hrIn{};
                    hrIn.srcY = srcYT;
                    hrIn.srcStrideY = 64;
                    hrIn.srcU = mono ? nullptr : srcUT;
                    hrIn.srcStrideU = 32;
                    hrIn.srcV = mono ? nullptr : srcVT;
                    hrIn.srcStrideV = 32;
                    hrIn.refY = refYc;
                    hrIn.refStrideY = static_cast<std::uint32_t>(strideYPad);
                    hrIn.refU = mono ? nullptr : refUc;
                    hrIn.refStrideU = static_cast<std::uint32_t>(strideCPad);
                    hrIn.refV = mono ? nullptr : refVc;
                    hrIn.refStrideV = static_cast<std::uint32_t>(strideCPad);
                    hrIn.fullLambdaHbd = hbdLambda1;
                    hrIn.bitDepth = enc->bitDepth;
                    hrIn.monochrome = mono;
                    hrIn.qindex = baseQIdx;
                    hrIn.allowHighPrecisionMv = 1;
                    hrIn.interPredictionFn = &interPredictAdapter;
                    hrIn.skipSearch = 1;
                    hrIn.txSearch = 1;
                    // P3-6f: multi-type TXT in the HBD 4:2:0/mono re-rank: the
                    // lossy depth-1 luma TUs evaluate DCT_DCT vs IDTX and the
                    // emitter carries the chosen types (the single chroma TU
                    // follows luma TU0). The HBD 4:4:4/4:2:2 re-rank keeps the
                    // DCT-only fold (txtSearch 0).
                    hrIn.txtSearch = 1;
                    if (gmBorder > 0) {
                        // P4-12s: ROTZOOM frame - score only the GLOBALMV
                        // candidate, predicted through the native 16-bit
                        // windowed warp on the real HBD planes, so skip/TX
                        // depth are decided on the real planes.
                        hrIn.gmBorder = gmBorder;
                        hrIn.gmWmtype = (int)motion::amvp::ROTZOOM;
                        ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, hrIn.gmWmmat);
                    }
                    pipeline::InterHbdRerankResult hr{};
                    const std::uint32_t hbdChosen =
                        pipeline::chooseInterHbdCandidate(tr, hrIn, &hr);
                    if (hbdChosen < tr.numCands && hr.evaluated > 0) {
                        const pipeline::InterDecisionCand& wc = tr.cands[hbdChosen];
                        blk.block_mi.mode = static_cast<l16_rdo::PredictionMode>(wc.mode);
                        blk.block_mi.mv[0][0] = static_cast<std::int32_t>(
                            static_cast<std::int16_t>(wc.mv[0] & 0xFFFF));
                        blk.block_mi.mv[0][1] = static_cast<std::int32_t>(
                            static_cast<std::int16_t>((wc.mv[0] >> 16) & 0xFFFF));
                        blk.block_mi.mv[1][0] = static_cast<std::int32_t>(
                            static_cast<std::int16_t>(wc.mv[1] & 0xFFFF));
                        blk.block_mi.mv[1][1] = static_cast<std::int32_t>(
                            static_cast<std::int16_t>((wc.mv[1] >> 16) & 0xFFFF));
                        blk.block_mi.ref_frame[0] = static_cast<std::uint8_t>(wc.refFrame[0]);
                        blk.block_mi.ref_frame[1] = static_cast<std::uint8_t>(wc.refFrame[1]);
                        blk.block_mi.interp_filters = static_cast<std::uint32_t>(wc.interpFilters);
                        blk.block_mi.motion_mode = static_cast<std::uint8_t>(wc.motionMode);
                        blk.predmv[0].as_int = static_cast<std::uint32_t>(wc.predMv[0]);
                        blk.predmv[1].as_int = static_cast<std::uint32_t>(wc.predMv[1]);
                        blk.drl_index = wc.drlIndex;
                        blk.block_mi.skip = hr.candHbdSkip[hbdChosen];
                        blk.block_mi.tx_depth = hr.candHbdTxDepth[hbdChosen];
                        // P3-6f: carry the HBD re-rank's per-TU luma types and
                        // the chroma TU0 type (luma TU0) into the emitter.
                        for (int ti = 0; ti < 4; ++ti)
                            blk.tx_type[ti] = static_cast<entropy::TxType>(
                                hr.candHbdTxType[hbdChosen][ti]);
                        blk.tx_type_uv = static_cast<entropy::TxType>(
                            mono ? 0 : hr.candHbdTxType[hbdChosen][0]);
                        if (gmBorder > 0) {
                            // P4-12s: keep the ROTZOOM leaf GLOBALMV at the
                            // tile-centre MV with the window model; only
                            // skip/tx_depth come from the real-plane scan.
                            int winWm[6];
                            int mvx = 0, mvy = 0;
                            ldpGmRotzoomWindowModel(gmWmmat, px, py, gmBorder, winWm);
                            ldpGmRotzoomTileMv(gmWmmat, px, py, &mvx, &mvy);
                            blk.wm[0] = motion::amvp::WarpedMotionParams{};
                            blk.wm[0].wmtype = motion::amvp::ROTZOOM;
                            for (int k = 0; k < 6; ++k) blk.wm[0].wmmat[k] = winWm[k];
                            blk.block_mi.mode = (l16_rdo::PredictionMode)15;  // GLOBALMV
                            blk.block_mi.mv[0][0] = mvx;
                            blk.block_mi.mv[0][1] = mvy;
                            blk.block_mi.mv[1][0] = 0;
                            blk.block_mi.mv[1][1] = 0;
                        }
                        tileDecisions[(std::size_t)tileIndex] = blk;
                        if (tileIndex == 0 && result != nullptr) {
                            result->chosenIndex = hbdChosen;
                            result->chosenCost = hr.chosenCost;
                            result->fullDist = hr.candHbdSse[hbdChosen];
                            result->mode = blk.block_mi.mode;
                            result->mvX = blk.block_mi.mv[0][0];
                            result->mvY = blk.block_mi.mv[0][1];
                            result->skip = blk.block_mi.skip;
                            result->txDepth = blk.block_mi.tx_depth;
                            // P4-12n: the applied frame-level GM model for this frame.
                            result->gmApplied = (gmWmtype != 0) ? 1u : 0u;
                            result->gmWmtype = gmWmtype;
                            for (int k = 0; k < 6; ++k) result->gmWmmat[k] = gmWmmat[k];
                            result->interpFilters =
                                static_cast<std::uint32_t>(blk.block_mi.interp_filters);
                            result->ifs = (gmBorder == 0) ? 1u : 0u;
                            result->txTypeY = static_cast<std::uint32_t>(blk.tx_type[0]);
                            result->txTypeUv = static_cast<std::uint32_t>(blk.tx_type_uv);
                            for (int ti = 0; ti < 4; ++ti) {
                                result->txTypeYTu[ti] =
                                    static_cast<std::uint32_t>(blk.tx_type[ti]);
                                result->txTypeUvTu[ti] = 0;
                            }
                            if (!mono)
                                result->txTypeUvTu[0] =
                                    static_cast<std::uint32_t>(blk.tx_type_uv);
                        }
                    }
                }
                entropy::DcSignLevelCoeffNa naY, naU, naV;
                std::memset(&naY, 0xFF, sizeof(naY));
                std::memset(&naU, 0xFF, sizeof(naU));
                std::memset(&naV, 0xFF, sizeof(naV));
                pipeline::interCdfRestore(baseInter);
                pipeline::encodeFrameInterHbd10Q(
                    srcYT, mono ?
nullptr : srcUT, mono ?
nullptr : srcVT, refYc,
                    static_cast<std::uint32_t>(strideYPad), refUc,
                    static_cast<std::uint32_t>(strideCPad), refVc,
                    static_cast<std::uint32_t>(strideCPad), recYT, mono ?
nullptr : recUT,
                    mono ?
                    nullptr : recVT, baseQIdx, &wTile, &fcTile, &naY, &naU, &naV,
                    &interPredictAdapter, &blk, true, mono, nullptr, enc->bitDepth,
                    gmBorder, (gmBorder == 0) ? 1 : 0, gmWmtype);
                }
            }
            if (wTile.pos == 0 || wTile.pos > enc->tileBuf.size()) return 0;
            for (int r = 0; r < 64; ++r)
                for (int c = 0; c < 64; ++c)
                    reconY[(std::size_t)(py + r) * W + px + c] = recYT[r * 64 + c];
            if (!mono) {
                for (int r = 0; r < tch; ++r)
                    for (int c = 0; c < tcw; ++c) {
                        reconU[(std::size_t)(cy0 + r) * cw + cx0 + c] = recUT[r * tcw + c];
                        reconV[(std::size_t)(cy0 + r) * cw + cx0 + c] = recVT[r * tcw + c];
                    }
            }
            tileData.emplace_back(enc->tileBuf.begin(), enc->tileBuf.begin() + wTile.pos);
            if (tileIndex == tileCount - 1) {
                enc->cdf = fcTile;
                if (!keyframe) lastTileInter = pipeline::interCdfSnapshot();
            }
        }
    }
    if ((enc->deblock || enc->cdef) && baseQIdx != 0) {
        // CDEF-4d R4b-10: the 10-bit low-delay P in-loop filter chain. Deblock
        // runs before CDEF; the pre-CDEF (deblocked) recon is snapshotted for
        // restoration's internal stripe boundaries, matching the 8-bit
        // low-delay and 10-bit keyframe paths.
        std::vector<pipeline::DeblockBlockInfo> deblockBlocks;
        const pipeline::DeblockBlockInfo* deblockBlocksPtr = nullptr;
        if (enc->deblock && !keyframe) {
            deblockBlocks.resize((std::size_t)tileCount);
            for (int t = 0; t < tileCount; ++t) {
                const auto& mi = tileDecisions[(std::size_t)t].block_mi;
                deblockBlocks[(std::size_t)t].mode = static_cast<int>(mi.mode);
                // encodeHbd10InterLeaf emits every 64x64 leaf as single-ref
                // LAST; skip and tx_depth follow the HBD decisions (steering
                // items 1/3: the 4:2:0/mono and HBD 4:4:4/4:2:2 re-ranks honor
                // skip and TX depth 0/1), so the deblock mi-grid carries the
                // signalled state, not the downshifted search's txDepth/skip.
                deblockBlocks[(std::size_t)t].refFrame0 = 1;  // LAST_FRAME
                deblockBlocks[(std::size_t)t].txDepth =
                    tileDecisions[(std::size_t)t].block_mi.tx_depth;
                deblockBlocks[(std::size_t)t].skip =
                    tileDecisions[(std::size_t)t].block_mi.skip != 0;
            }
            deblockBlocksPtr = deblockBlocks.data();
        }
        if (enc->deblock) {
            constexpr int kBorder = 16;
            const int yStrideS = W + 2 * kBorder;
            const int cStrideS = cw + 2 * kBorder;
            std::vector<std::uint16_t> sY((std::size_t)(H + 2 * kBorder) * yStrideS, 0);
            std::vector<std::uint16_t> sU((std::size_t)(ch + 2 * kBorder) * cStrideS, 0);
            std::vector<std::uint16_t> sV((std::size_t)(ch + 2 * kBorder) * cStrideS, 0);
            for (int row = 0; row < H; ++row)
                for (int col = 0; col < W; ++col)
                    sY[(std::size_t)(row + kBorder) * yStrideS + col + kBorder] =
                        reconY[(std::size_t)row * W + col];
            if (!mono) {
                for (int row = 0; row < ch; ++row)
                    for (int col = 0; col < cw; ++col) {
                        sU[(std::size_t)(row + kBorder) * cStrideS + col + kBorder] =
                            reconU[(std::size_t)row * cw + col];
                        sV[(std::size_t)(row + kBorder) * cStrideS + col + kBorder] =
                            reconV[(std::size_t)row * cw + col];
                    }
            }
            std::int32_t levels[4] = {0, 0, 0, 0};
            if (!pipeline::applyDeblockToRecon10(
                    sY.data() + (std::size_t)kBorder * yStrideS + kBorder,
                    sU.data() + (std::size_t)kBorder * cStrideS + kBorder,
                    sV.data() + (std::size_t)kBorder * cStrideS + kBorder, W, H, yStrideS,
                    cStrideS, baseQIdx, levels, deblockBlocksPtr, sbCols, sbRows,
                    enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0, enc->bitDepth))
                return 0;
            for (int row = 0; row < H; ++row)
                for (int col = 0; col < W; ++col)
                    reconY[(std::size_t)row * W + col] =
                        sY[(std::size_t)(row + kBorder) * yStrideS + col + kBorder];
            if (!mono) {
                for (int row = 0; row < ch; ++row)
                    for (int col = 0; col < cw; ++col) {
                        reconU[(std::size_t)row * cw + col] =
                            sU[(std::size_t)(row + kBorder) * cStrideS + col + kBorder];
                        reconV[(std::size_t)row * cw + col] =
                            sV[(std::size_t)(row + kBorder) * cStrideS + col + kBorder];
                    }
            }
            for (int i = 0; i < 4; ++i) frameDeblockLevels[i] = levels[i];
        }
        if (enc->cdef) {
            if (enc->restoration) {
                preFilteredY.assign(reconY, reconY + (std::size_t)W * H);
                if (!mono) {
                    preFilteredU.assign(reconU, reconU + (std::size_t)cw * ch);
                    preFilteredV.assign(reconV, reconV + (std::size_t)cw * ch);
                }
            }
            std::vector<std::uint8_t> cdefBlockSkip(static_cast<std::size_t>(tileCount), 0);
            for (int t = 0; t < tileCount; ++t)
                if (tileDecisions[static_cast<std::size_t>(t)].block_mi.skip)
                    cdefBlockSkip[static_cast<std::size_t>(t)] = 1;
            std::int32_t strength[2] = {0, 0};
            if (!pipeline::applyCdefToRecon10(reconY, mono ? nullptr : reconU,
                                              mono ? nullptr : reconV, W, H, W, cw, baseQIdx,
                                              strength, mono, enc->chroma444,
                                              enc->chroma422, enc->bitDepth, keyframe,
                                              cdefBlockSkip.data()))
                return 0;
            frameCdefStrength[0] = strength[0];
            frameCdefStrength[1] = strength[1];
        }
    }
    if (enc->restoration && baseQIdx != 0) {
        const int units = tileCount;
        std::vector<std::uint16_t> recF((std::size_t)W * H);
        std::vector<std::uint16_t> recUF((std::size_t)cw * ch);
        std::vector<std::uint16_t> recVF((std::size_t)cw * ch);
        std::vector<std::uint16_t> srcF((std::size_t)W * H);
        std::vector<std::uint16_t> srcUF((std::size_t)cw * ch);
        std::vector<std::uint16_t> srcVF((std::size_t)cw * ch);
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) {
                recF[(std::size_t)r * W + c] = reconY[(std::size_t)r * W + c];
                srcF[(std::size_t)r * W + c] = srcY[(std::size_t)r * W + c];
            }
        if (!mono) {
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    recUF[(std::size_t)r * cw + c] = reconU[(std::size_t)r * cw + c];
                    recVF[(std::size_t)r * cw + c] = reconV[(std::size_t)r * cw + c];
                    srcUF[(std::size_t)r * cw + c] = srcU[(std::size_t)r * cw + c];
                    srcVF[(std::size_t)r * cw + c] = srcV[(std::size_t)r * cw + c];
                }
        }
        l10_filters::restoration_pick::RestSegPcs restPc{};
        std::int32_t restype[3] = {0, 0, 0};
        std::vector<l10_filters::restoration::RestorationUnitInfo> srcUnitInfo(
            (std::size_t)3 * units);
        if (!l10_filters::restoration_pick::restorationDriveFrameHighbd(
                recF.data(), mono ?
nullptr : recUF.data(), mono ?
nullptr : recVF.data(),
                srcF.data(), mono ?
nullptr : srcUF.data(), mono ?
nullptr : srcVF.data(),
                W, cw, cw, W, H, &restPc, restype, frameRsi, srcUnitInfo.data(),
                mono ?
1 : 0,
                preFilteredY.empty() ? nullptr : preFilteredY.data(),
                preFilteredU.empty() ? nullptr : preFilteredU.data(),
                preFilteredV.empty() ? nullptr : preFilteredV.data(),
                enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0, enc->bitDepth)) {
            return 0;
        }
        for (int p = 0; p < 3; ++p) {
            frameRestType[p] = restype[p];
            frameRestUnitSize[p] =
                frameRsi[p].restorationUnitSize > 0 ?
frameRsi[p].restorationUnitSize : 64;
            entUnits[p].resize((std::size_t)units);
            for (int u = 0; u < units; ++u)
                entUnits[p][(std::size_t)u] =
                    pipeline::convertRestorationUnitInfo(srcUnitInfo[p * units + u]);
            if (frameRsi[p].frameRestorationType != l10_filters::restoration::RESTORE_NONE)
                entUnitPtrs[p] = entUnits[p].data();
            else
                entUnitPtrs[p] = nullptr;
        }
        frameCm.frameWidth = static_cast<std::uint16_t>(W);
        frameCm.frameHeight = static_cast<std::uint16_t>(H);
        frameCm.superresUpscaledWidth = static_cast<std::uint16_t>(W);
        frameCm.superresDenominator = 0;
        frameCm.subsamplingX = enc->chroma444 ? 0 : 1;
        frameCm.subsamplingY = (enc->chroma444 || enc->chroma422) ? 0 : 1;
        frameCm.bitDepth = 10;
        frameCm.useHighbd = 1;
        tileIndex = 0;
        for (int ty = 0; ty < sbRows; ++ty) {
            for (int tx = 0; tx < sbCols; ++tx, ++tileIndex) {
                const int px = tx * 64, py = ty * 64;
                const int tcw = enc->chroma444 ? 64 : 32;
                const int tch = (enc->chroma444 || enc->chroma422) ? 64 : 32;
                const int cx0 = enc->chroma444 ? px : px / 2;
                const int cy0 = (enc->chroma444 || enc->chroma422) ? py : py / 2;
                std::uint16_t srcYT[64 * 64], srcUT[64 * 64], srcVT[64 * 64];
                for (int r = 0; r < 64; ++r)
                    for (int c = 0; c < 64; ++c)
                        srcYT[r * 64 + c] = srcY[(py + r) * W + px + c];
                if (!mono) {
                    for (int r = 0; r < tch; ++r)
                        for (int c = 0; c < tcw; ++c) {
                            srcUT[r * tcw + c] = srcU[(cy0 + r) * cw + cx0 + c];
                            srcVT[r * tcw + c] = srcV[(cy0 + r) * cw + cx0 + c];
                        }
                }
                entropy::AomWriter wTile{};
                wTile.ec.buf = enc->tileBuf.data();
                std::vector<entropy::EcFrameContext> fcTileStore(1);
                entropy::EcFrameContext& fcTile = fcTileStore[0];
                if (!keyframe) fcTile = frameBase;
                entropy::RestorationRunningRefs tileRefs{};
                entropy::resetLoopRestoration(&tileRefs);
                pipeline::KeyframeRestorationState rstTile{};
                rstTile.cm = &frameCm;
                rstTile.rsi = frameRsi;
                rstTile.unit_info = entUnitPtrs;
                rstTile.refs = &tileRefs;
                rstTile.mi_size = &miSizeLowDelay;
                rstTile.miRow = py / 4;
                rstTile.miCol = px / 4;
                if (keyframe) {
                    entropy::DcSignLevelCoeffNaWide naWY, naWU, naWV;
                    std::memset(&naWY, 0xFF, sizeof(naWY));
                    std::memset(&naWU, 0xFF, sizeof(naWU));
                    std::memset(&naWV, 0xFF, sizeof(naWV));
                    std::uint16_t recYT[64 * 64] = {0}, recUT[64 * 64] = {0},
                                 recVT[64 * 64] = {0};
                    pipeline::encodeFrameKeyframeGridHbd10Q(
                        srcYT, recYT, mono ?
nullptr : srcUT, mono ?
nullptr : srcVT,
                        mono ?
nullptr : recUT, mono ?
nullptr : recVT, 64, 64, baseQIdx, &wTile,
                        &fcTile, &naWY, &naWU, &naWV, mono ?
1 : 0, &rstTile,
                        enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0, enc->bitDepth);
                } else {
                    if (enc->chroma444 || enc->chroma422) {
                        const int strideYFull = W + 2 * kF1Border;
                        const int strideCFull = cw + 2 * kF1Border;
                        const int strideYPad = 64 + 2 * kF1Border;
                        const int strideCPad = tcw + 2 * kF1Border;
                        std::vector<std::uint16_t> refYTp(
                            (std::size_t)strideYPad * (64 + 2 * kF1Border), 0);
                        std::vector<std::uint16_t> refUTp(
                            (std::size_t)strideCPad * (tch + 2 * kF1Border), 0);
                        std::vector<std::uint16_t> refVTp(
                            (std::size_t)strideCPad * (tch + 2 * kF1Border), 0);
                        for (int yy = -kF1Border; yy < 64 + kF1Border; ++yy) {
                            const int fy = std::max(0, std::min(H - 1, py + yy));
                            for (int xx = -kF1Border; xx < 64 + kF1Border; ++xx) {
                                const int fx = std::max(0, std::min(W - 1, px + xx));
                                refYTp[(std::size_t)(yy + kF1Border) * strideYPad + xx +
                                       kF1Border] =
                                    enc->prevY16[(std::size_t)(fy + kF1Border) * strideYFull +
                                                 fx + kF1Border];
                            }
                        }
                        for (int yy = -kF1Border; yy < tch + kF1Border; ++yy) {
                            const int fy = std::max(0, std::min(ch - 1, cy0 + yy));
                            for (int xx = -kF1Border; xx < tcw + kF1Border; ++xx) {
                                const int fx = std::max(0, std::min(cw - 1, cx0 + xx));
                                refUTp[(std::size_t)(yy + kF1Border) * strideCPad + xx +
                                       kF1Border] =
                                    enc->prevU16[(std::size_t)(fy + kF1Border) * strideCFull +
                                                 fx + kF1Border];
                                refVTp[(std::size_t)(yy + kF1Border) * strideCPad + xx +
                                       kF1Border] =
                                    enc->prevV16[(std::size_t)(fy + kF1Border) * strideCFull +
                                                 fx + kF1Border];
                            }
                        }
                        const std::uint16_t* refYc =
                            refYTp.data() + (std::size_t)kF1Border * strideYPad + kF1Border;
                        const std::uint16_t* refUc =
                            refUTp.data() + (std::size_t)kF1Border * strideCPad + kF1Border;
                        const std::uint16_t* refVc =
                            refVTp.data() + (std::size_t)kF1Border * strideCPad + kF1Border;
                        entropy::DcSignLevelCoeffNa naY, naU, naV;
                        std::memset(&naY, 0xFF, sizeof(naY));
                        std::memset(&naU, 0xFF, sizeof(naU));
                        std::memset(&naV, 0xFF, sizeof(naV));
                        std::uint16_t recYT[64 * 64] = {0}, recUT[64 * 64] = {0},
                                     recVT[64 * 64] = {0};
                        pipeline::interCdfRestore(baseInter);
                        const pipeline::cl::ClBlk& blk =
                            tileDecisions[(std::size_t)tileIndex];
                        pipeline::encodeFrameInterZeroMvChromaHbd10Q(
                            srcYT, srcUT, srcVT, refYc, refUc, refVc, recYT, recUT,
                            recVT, baseQIdx, &wTile, &fcTile, &naY, &naU, &naV,
                            enc->chroma444 ? 1 : 0, enc->chroma422 ? 1 : 0, &rstTile,
                            enc->bitDepth, &blk, &interPredictAdapter,
                            static_cast<std::uint32_t>(strideYPad),
                            static_cast<std::uint32_t>(strideCPad),
                            static_cast<std::uint32_t>(strideCPad), gmBorder,
                            (gmBorder == 0) ? 1 : 0, gmWmtype);
                    } else {
                    const int strideYPad = 64 + 2 * kF1Border;
                    const int strideCPad = 32 + 2 * kF1Border;
                    std::vector<std::uint16_t> refYT((std::size_t)strideYPad * (64 + 2 * kF1Border), 0);
                    std::vector<std::uint16_t> refUT((std::size_t)strideCPad * (32 + 2 * kF1Border), 0);
                    std::vector<std::uint16_t> refVT((std::size_t)strideCPad * (32 + 2 * kF1Border), 0);
                    for (int yy = -kF1Border; yy < 64 + kF1Border; ++yy) {
                        int fy = py + yy;
                        if (fy < 0) fy = 0;
                        if (fy >= H) fy = H - 1;
                        for (int xx = -kF1Border; xx < 64 + kF1Border; ++xx) {
                            int fx = px + xx;
                            if (fx < 0) fx = 0;
                            if (fx >= W) fx = W - 1;
                            refYT[(std::size_t)(yy + kF1Border) * strideYPad + xx + kF1Border] =
                                enc->prevY16[(std::size_t)(fy + kF1Border) * (W + 2 * kF1Border) +
                                              fx + kF1Border];
                        }
                    }
                    for (int yy = -kF1Border; yy < 32 + kF1Border; ++yy) {
                        int fy = py / 2 + yy;
                        if (fy < 0) fy = 0;
                        if (fy >= H / 2) fy = H / 2 - 1;
                        for (int xx = -kF1Border; xx < 32 + kF1Border; ++xx) {
                            int fx = px / 2 + xx;
                            if (fx < 0) fx = 0;
                            if (fx >= W / 2) fx = W / 2 - 1;
                            refUT[(std::size_t)(yy + kF1Border) * strideCPad + xx + kF1Border] =
                                enc->prevU16[(std::size_t)(fy + kF1Border) * (W / 2 + 2 * kF1Border) +
                                              fx + kF1Border];
                            refVT[(std::size_t)(yy + kF1Border) * strideCPad + xx + kF1Border] =
                                enc->prevV16[(std::size_t)(fy + kF1Border) * (W / 2 + 2 * kF1Border) +
                                              fx + kF1Border];
                        }
                    }
                    const std::uint16_t* refYc =
                        refYT.data() + (std::size_t)kF1Border * strideYPad + kF1Border;
                    const std::uint16_t* refUc =
                        refUT.data() + (std::size_t)kF1Border * strideCPad + kF1Border;
                    const std::uint16_t* refVc =
                        refVT.data() + (std::size_t)kF1Border * strideCPad + kF1Border;
                    entropy::DcSignLevelCoeffNa naY, naU, naV;
                    std::memset(&naY, 0xFF, sizeof(naY));
                    std::memset(&naU, 0xFF, sizeof(naU));
                    std::memset(&naV, 0xFF, sizeof(naV));
                    std::uint16_t recYT[64 * 64] = {0}, recUT[32 * 32] = {0}, recVT[32 * 32] = {0};
                    pipeline::interCdfRestore(baseInter);
                    pipeline::encodeFrameInterHbd10Q(
                        srcYT, mono ?
nullptr : srcUT, mono ?
nullptr : srcVT, refYc,
                        static_cast<std::uint32_t>(strideYPad), refUc,
                        static_cast<std::uint32_t>(strideCPad), refVc,
                        static_cast<std::uint32_t>(strideCPad), recYT,
                        mono ?
nullptr : recUT, mono ?
nullptr : recVT, baseQIdx, &wTile, &fcTile,
                        &naY, &naU, &naV, &interPredictAdapter,
                        &tileDecisions[(std::size_t)tileIndex], true, mono, &rstTile,
                        enc->bitDepth, gmBorder, (gmBorder == 0) ? 1 : 0, gmWmtype);
                    }
                }
                if (wTile.pos == 0 || wTile.pos > enc->tileBuf.size()) return 0;
                tileData[(std::size_t)tileIndex].assign(enc->tileBuf.begin(),
                                                         enc->tileBuf.begin() + wTile.pos);
                if (tileIndex == tileCount - 1) {
                    enc->cdf = fcTile;
                    if (!keyframe) lastTileInter = pipeline::interCdfSnapshot();
                }
            }
        }
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c)
                reconY[(std::size_t)r * W + c] = recF[(std::size_t)r * W + c];
        if (!mono) {
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    reconU[(std::size_t)r * cw + c] = recUF[(std::size_t)r * cw + c];
                    reconV[(std::size_t)r * cw + c] = recVF[(std::size_t)r * cw + c];
                }
        }
    }
    if (!keyframe) pipeline::interCdfRestore(lastTileInter);

    bitstream::StreamConfig sc{};
    sc.width = W;
    sc.height = H;
    sc.maxWidth = maxWidth;
    sc.maxHeight = maxHeight;
    sc.level = level;
    sc.stillPicture = 0;
    sc.monochrome = mono ?
1 : 0;
    sc.chroma444 = enc->chroma444 ? 1 : 0;
    sc.chroma422 = enc->chroma422 ? 1 : 0;
    // 8/10-bit 4:4:4 uses HIGH profile; every 12-bit format and every 4:2:2
    // use PROFESSIONAL profile (the only profile admitting 12-bit).
    sc.profile = (enc->bitDepth == 12)
                     ? 2
                     : (enc->chroma444 ? 1 : (enc->chroma422 ? 2 : 0));
    sc.frameRate = frameRate;
    sc.enableRestoration = 0;
    if (enc->restoration) sc.enableRestoration = 1;
    if (enc->cdef) sc.cdefLevel = 1;
    sc.encoderBitDepth = enc->bitDepth;
    sc.tileColsLog2 = tileColsLog2;
    sc.tileRowsLog2 = tileRowsLog2;
    bitstream::FrameConfig frame{};
    frame.frameType = keyframe ?
0 : 1;
    frame.baseQIdx = baseQIdx;
    frame.refreshFrameMask = hs.refresh_frame_mask;
    frame.refreshFrameContextBackward = hs.refresh_frame_context;
    if (enc->deblock) {
        frame.loopFilterLevel[0] = frameDeblockLevels[0];
        frame.loopFilterLevel[1] = frameDeblockLevels[1];
        frame.loopFilterLevelU = frameDeblockLevels[2];
        frame.loopFilterLevelV = frameDeblockLevels[3];
    }
    if (enc->cdef) {
        frame.cdefDamping = pipeline::cdefDampingForQp(baseQIdx);
        frame.cdefBits = 0;
        frame.nbCdefStrengths = 1;
        frame.cdefYStrength[0] = frameCdefStrength[0];
        frame.cdefUVStrength[0] = frameCdefStrength[1];
    }
    if (enc->restoration) {
        for (int p = 0; p < 3; ++p) {
            frame.restorationType[p] = frameRestType[p];
            frame.restorationUnitSize[p] = frameRestUnitSize[p];
        }
    }
    if (!keyframe) {
        for (int i = 0; i < 7; ++i) frame.refDpbIndex[i] = hs.ref_dpb_index[i];
        frame.referenceMode = 0;
        frame.allowHighPrecisionMv = 1;
        frame.txModeSelect = 1;
        frame.primaryRefFrame = hs.primary_ref_frame;
        // P4-12w: switchable interpolation filters on the HBD (10/12-bit)
        // low-delay P multi-tile leaf for 4:2:0/mono and 4:4:4/4:2:2 (header
        // value 4 = SWITCHABLE; the per-leaf write_mb_interp_filter symbols
        // ride the searched HBD leaf writers). ROTZOOM frames keep
        // EIGHTTAP_REGULAR (their warp leaves signal no filter).
        frame.interpolationFilter = (gmBorder == 0) ? 4 : 0;
        frame.isMotionModeSwitchable = 0;
        frame.allowWarpedMotion = 0;
        // P4-12n: the HBD frame-level GM model for LAST_FRAME (index 1) and the
        // reference picture's model the header delta is written against.
        if (gmWmtype != 0) {
            frame.gmWmtype[1] = gmWmtype;
            for (int k = 0; k < 6; ++k) frame.gmWmmat[1][k] = gmWmmat[k];
        }
        if (enc->prevGmWmtype != 0) {
            frame.refGmWmtype[1] = enc->prevGmWmtype;
            for (int k = 0; k < 6; ++k) frame.refGmWmmat[1][k] = enc->prevGmWmmat[k];
        } else {
            // P4-12p: identity reference model with the identity matrix spelled
            // out (the frame-header GM delta reference).
            frame.refGmWmmat[1][0] = 0;
            frame.refGmWmmat[1][1] = 0;
            frame.refGmWmmat[1][2] = 65536;
            frame.refGmWmmat[1][3] = 0;
            frame.refGmWmmat[1][4] = 0;
            frame.refGmWmmat[1][5] = 65536;
        }
    }
    std::vector<const std::uint8_t*> tilePtrs;
    std::vector<std::uint32_t> tileSizes;
    for (const auto& td : tileData) {
        tilePtrs.push_back(td.data());
        tileSizes.push_back(static_cast<std::uint32_t>(td.size()));
    }
    const std::uint32_t tuSize = bitstream::assembleFrameTilesTu(
        dst, sc, frame, tilePtrs.data(), tileSizes.data(), tileCount);
    if (tuSize == 0 || tuSize > dstBytes) return 0;

    entropy::resetEcFrameContextCounters(&enc->cdf);
    if (keyframe) pipeline::interCdfResetForKeyFrame();
    for (int s = 0; s < 8; ++s)
        if (hs.refresh_frame_mask & (1 << s))
            enc->dpbPictureNumber[s] = static_cast<std::uint64_t>(enc->frameIndex);
    copyReconToPrev16(reconY, mono ?
nullptr : reconU, mono ?
nullptr : reconV, enc);
    // P4-12n: keep the downshifted source for the next frame's GM estimation
    // and this frame's applied model as the next frame's reference-picture GM.
    enc->prevSrcY = src8Full;
    enc->prevGmWmtype = gmWmtype;
    if (gmWmtype != 0) {
        for (int k = 0; k < 6; ++k) enc->prevGmWmmat[k] = gmWmmat[k];
    } else {
        enc->prevGmWmmat[0] = 0;
        enc->prevGmWmmat[1] = 0;
        enc->prevGmWmmat[2] = 65536;
        enc->prevGmWmmat[3] = 0;
        enc->prevGmWmmat[4] = 0;
        enc->prevGmWmmat[5] = 65536;
    }
    enc->frameIndex++;
    return tuSize;
}

std::uint32_t encodeF1FourFrame(std::uint8_t* dst, std::uint32_t dstBytes,
                                std::uint8_t* reconOut, std::uint32_t reconBytes,
                                F1FrameDecision* decisions) {
    if (dst == nullptr) return 0;
    if (reconOut != nullptr && reconBytes < 4u * 6144u) return 0;
    std::uint8_t srcY[4][4096], srcU[4][1024], srcV[4][1024];
    f0FourFrameSources(srcY, srcU, srcV);
    LowDelayPEncoder* enc = lowDelayPCreate(4);
    if (enc == nullptr) return 0;
    pixels::Plane srcYp(64, 64, 8), srcUp(32, 32, 8), srcVp(32, 32, 8);
    pixels::Plane recY(64, 64, 8), recU(32, 32, 8), recV(32, 32, 8);
    std::uint32_t offset = 0;
    for (int f = 0; f < 4; ++f) {
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) srcYp.at(c, r) = srcY[f][r * 64 + c];
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) {
                srcUp.at(c, r) = srcU[f][r * 32 + c];
                srcVp.at(c, r) = srcV[f][r * 32 + c];
            }
        F1FrameDecision d{};
        const std::uint32_t n =
            lowDelayPEncodeFrame(enc, srcYp, srcUp, srcVp, dst + offset, dstBytes - offset,
                                 &recY, &recU, &recV, &d);
        if (n == 0 || offset + n > dstBytes) {
            lowDelayPDestroy(enc);
            return 0;
        }
        offset += n;
        if (decisions != nullptr) decisions[f] = d;
        if (reconOut != nullptr) {
            std::uint8_t* rf = reconOut + static_cast<std::size_t>(f) * 6144u;
            for (int r = 0; r < 64; ++r)
                for (int c = 0; c < 64; ++c) rf[r * 64 + c] = recY.at(c, r);
            for (int r = 0; r < 32; ++r)
                for (int c = 0; c < 32; ++c) {
                    rf[4096 + r * 32 + c] = recU.at(c, r);
                    rf[5120 + r * 32 + c] = recV.at(c, r);
                }
        }
    }
    lowDelayPDestroy(enc);
    return offset;
}

}  // namespace l19_encoder
