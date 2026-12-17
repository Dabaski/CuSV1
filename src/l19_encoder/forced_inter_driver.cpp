// l19_encoder - the M1-a4b forced-inter 2-frame driver (see the header).
#include "forced_inter_driver.h"

#include <cstring>
#include <vector>

#include <bitstream.h>
#include <pipeline.h>

#include "inter_prediction_adapter.h"

namespace l19_encoder {

std::uint32_t encodeForcedInterFrame(std::uint8_t* dst, std::uint32_t dst_bytes,
                                     const pixels::Plane& srcY, const pixels::Plane& srcU,
                                     const pixels::Plane& srcV) {
    if (dst == nullptr || dst_bytes == 0) return 0;
    if (srcY.width() != 64 || srcY.height() != 64 || srcU.width() != 32 || srcU.height() != 32 ||
        srcV.width() != 32 || srcV.height() != 32) {
        return 0;
    }

    // Per-frame walk scratch (single leaf: one luma TU, one UV TU per plane).
    std::int32_t c0Y[4096] = {0}, c0U[1024] = {0}, c0V[1024] = {0};
    std::uint8_t m0Y[1] = {0}, m0U[1] = {0}, m0V[1] = {0};
    std::uint16_t e0Y[1] = {0}, e0U[1] = {0}, e0V[1] = {0};
    std::int32_t c1Y[4096] = {0}, c1U[1024] = {0}, c1V[1024] = {0};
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
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y, c0U, c0V, m0Y, m0U,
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
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, f0Y, f0U, f0V, rY, rU, rV, c1Y, c1U,
                                c1V, e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V,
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
    std::int32_t c0Y[4096] = {0}, c0U[1024] = {0}, c0V[1024] = {0};
    std::uint8_t m0Y[64] = {0}, m0U[64] = {0}, m0V[64] = {0};
    std::uint16_t e0Y[64] = {0}, e0U[64] = {0}, e0V[64] = {0};
    std::int32_t c1Y[4096] = {0}, c1U[1024] = {0}, c1V[1024] = {0};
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
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y, c0U, c0V, m0Y, m0U,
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
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, f0Y, f0U, f0V, rY, rU, rV, c1Y, c1U,
                                c1V, e1Y, e1U, e1V, 100, &w1, &fc1, &na1Y, &na1U, &na1V,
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

}  // namespace l19_encoder
