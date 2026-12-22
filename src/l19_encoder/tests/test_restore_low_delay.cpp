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

TEST_CASE("low-delay P: the inline SPS carries enable_restoration when the session has it") {
    const std::vector<std::uint8_t> off = encodeKeyframe(false);
    const std::vector<std::uint8_t> on = encodeKeyframe(true);
    REQUIRE(off.size() == on.size());
    // The two streams differ: the session that has restoration plumbed carries
    // the enable_restoration gate bit in the SPS.
    CHECK(on != off);
    // The only diffs are above the tile region: every diff is in the
    // TD/SPS/frame-header span (bytes 0..21); the walk (tile bytes, starting
    // at byte 22) is byte-identical. This pins that the plumbing does NOT
    // change the walk itself.
    std::size_t firstDiff = off.size();
    std::size_t lastDiff = 0;
    for (std::size_t i = 0; i < off.size(); ++i)
        if (off[i] != on[i]) {
            if (firstDiff == off.size()) firstDiff = i;
            lastDiff = i;
        }
    CHECK(firstDiff < 22);
    CHECK(lastDiff < 22);  // the tile region (byte >= 22) is byte-identical
    CHECK(firstDiff == 11);  // the SPS gate bit is the first diff
}
