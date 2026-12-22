// CDEF-4d R7: the low-delay P path plumbs enable_restoration through the
// inline StreamConfig so the keyframe SPS carries the gate bit when the
// session is restoration-enabled. The create-time gate (l20_api) still
// refuses multi-frame restoration, so no accepted session reaches this today;
// the plumbing is the anchor for the later inter-frame restoration slices.
// The keyframe walk is byte-identical with the flag on or off (same sources,
// same CDFs) - the ONLY diff is the SPS gate bit plus the (all-NONE)
// restoration span the frame header now writes, both above the tile region.
#include <doctest.h>

#include <cstring>
#include <vector>

#include <pixels.h>
#include <forced_inter_driver.h>

namespace {

std::vector<std::uint8_t> encodeKeyframe(bool restoration) {
    std::uint8_t src4[4][4096], srcU4[4][1024], srcV4[4][1024];
    l19_encoder::f0FourFrameSources(src4, srcU4, srcV4);
    pixels::Plane src(64, 64, 8), srcUp(32, 32, 8), srcVp(32, 32, 8);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) src.at(c, r) = src4[0][r * 64 + c];
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) {
            srcUp.at(c, r) = srcU4[0][r * 32 + c];
            srcVp.at(c, r) = srcV4[0][r * 32 + c];
        }
    pixels::Plane recY(64, 64, 8), recU(32, 32, 8), recV(32, 32, 8);
    l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(2, restoration);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> out(1u << 20, 0);
    std::uint32_t n = 0;
    n = l19_encoder::lowDelayPEncodeFrame(
        enc, src, srcUp, srcVp, out.data(), static_cast<std::uint32_t>(out.size()),
        &recY, &recU, &recV, nullptr);
    REQUIRE(n > 0);
    out.resize(n);
    l19_encoder::lowDelayPDestroy(enc);
    return out;
}

}  // namespace

namespace {

std::vector<std::uint8_t> encodeTwoFrames(bool restoration) {
    std::uint8_t src4[4][4096], srcU4[4][1024], srcV4[4][1024];
    l19_encoder::f0FourFrameSources(src4, srcU4, srcV4);
    l19_encoder::LowDelayPEncoder* enc = l19_encoder::lowDelayPCreate(2, restoration);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> out;
    for (int f = 0; f < 2; ++f) {
        pixels::Plane src(64, 64, 8), srcUp(32, 32, 8), srcVp(32, 32, 8);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) src.at(c, r) = src4[f][r * 64 + c];
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) {
                srcUp.at(c, r) = srcU4[f][r * 32 + c];
                srcVp.at(c, r) = srcV4[f][r * 32 + c];
            }
        pixels::Plane recY(64, 64, 8), recU(32, 32, 8), recV(32, 32, 8);
        std::vector<std::uint8_t> frame(1u << 20, 0);
        std::uint32_t n = 0;
        n = l19_encoder::lowDelayPEncodeFrame(
            enc, src, srcUp, srcVp, frame.data(), static_cast<std::uint32_t>(frame.size()),
            &recY, &recU, &recV, nullptr);
        REQUIRE(n > 0);
        out.insert(out.end(), frame.begin(), frame.begin() + n);
    }
    l19_encoder::lowDelayPDestroy(enc);
    return out;
}

}  // namespace

TEST_CASE("low-delay P: the inline SPS carries enable_restoration when the session has it") {
    const std::vector<std::uint8_t> off = encodeKeyframe(false);
    const std::vector<std::uint8_t> on = encodeKeyframe(true);
    // The two streams differ: the session that has restoration plumbed carries
    // the enable_restoration gate bit in the SPS. The restored stream is LONGER
    // (the restoration coefficients land in the tile); the ONLY invariant the
    // SPS plumbing pins is the gate bit's byte position - the first frame-header
    // diff is the SPS gate bit.
    CHECK(on != off);
    std::size_t firstDiff = off.size();
    for (std::size_t i = 0; i < off.size() && i < on.size(); ++i)
        if (off[i] != on[i]) { firstDiff = i; break; }
    CHECK(firstDiff == 11);  // the SPS gate bit is the first diff
}

TEST_CASE("low-delay P: the P-frame tile carries restoration coefficients when restoration is on") {
    // The two-frame stream: frame 0 (keyframe) + frame 1 (P). Slice the
    // P-frame TU out of each, by the keyframe TU's byte count.
    const std::vector<std::uint8_t> off = encodeTwoFrames(false);
    const std::vector<std::uint8_t> on = encodeTwoFrames(true);
    const std::vector<std::uint8_t> kfOff = encodeKeyframe(false);
    const std::vector<std::uint8_t> kfOn = encodeKeyframe(true);
    REQUIRE(off.size() > kfOff.size());
    REQUIRE(on.size() > kfOn.size());
    const std::vector<std::uint8_t> offP1(off.begin() + kfOff.size(), off.end());
    const std::vector<std::uint8_t> onP1(on.begin() + kfOn.size(), on.end());
    // The P-frame restoration emission writes the per-SB restoration
    // coefficients in the tile (the inter walk's R9 hook). Measured on this
    // fixture: 29 B baseline TU -> 42 B with the emission. Pin the exact restored
    // size - a dropped emission lands at 32 B (the header-span growth alone,
    // mutation-checked), so the exact pin catches it.
    CHECK(offP1.size() == 29);
    CHECK(onP1.size() == 42);
    CHECK(onP1.size() > offP1.size());
}

TEST_CASE("low-delay P: the keyframe tile carries restoration coefficients when restoration is on") {
    const std::vector<std::uint8_t> off = encodeKeyframe(false);
    const std::vector<std::uint8_t> on = encodeKeyframe(true);
    // The restoration walk writes the per-SB restoration coefficients in the
    // tile (before the partition symbol), so the restored tile is longer than
    // the baseline tile by the coefficient bytes. The header alone grows by 1
    // byte (the restoration span); the coefficients add more.
    // The 10-byte growth observed on this fixture: 165 -> 175 (baseline ->
    // restored). Assert the restored stream is substantially longer than the
    // baseline (>= 8 bytes), which fails when the restoration emission is
    // dropped (1 byte from the header span alone).
    CHECK(on.size() >= off.size() + 8);
}
