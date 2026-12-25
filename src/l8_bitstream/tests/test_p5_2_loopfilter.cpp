// P5-2a: the loop-filter frame-header surface. The FrameConfig loop-filter
// fields must reach encodeLoopfilter (entropy_coding.c:2284-2342): level0 /
// level1 (6 bits each), then - when either Y level is nonzero - the U/V
// level pair (6 bits each), sharpness (3 bits), mode_ref_delta_enabled
// (1 bit). The all-zero default keeps every pre-P5-2a stream byte-identical
// (the P4-1 zero-invention oracle over the committed artifacts is that
// regression gate; this file pins the NEW cells).
//
// Span-locality trick: level0 = 63 (111111) vs the default 0 (000000) makes
// the FIRST differing bit exactly the loop-filter span start, so the span
// and the following common suffix can be verified without a full header
// parser: the expected literal sequence is asserted from that bit, and the
// bits after the span must align with the default header's post-span bits.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "stream_writer.h"

namespace {

int bitAt(const std::vector<std::uint8_t>& b, int i) {
    return (b[static_cast<std::size_t>(i) >> 3] >> (7 - (i & 7))) & 1;
}

std::vector<std::uint8_t> writeHdr(const bitstream::StreamConfig& sc,
                                   const bitstream::FrameConfig& fc) {
    std::vector<std::uint8_t> out(512, 0);
    const std::uint32_t n = bitstream::writeFrameHeaderObu(out.data(), sc, fc);
    REQUIRE(n > 0);
    out.resize(n);
    return out;
}

// The 28-bit span for level0=63, level1=63, u=42, v=7, sharpness=5,
// mode_ref_delta_enabled=0, MSB-first: 111111 111111 101010 000111 101 0.
constexpr int kSpanBits[28] = {
    1, 1, 1, 1, 1, 1,  // level0 = 63
    1, 1, 1, 1, 1, 1,  // level1 = 63
    1, 0, 1, 0, 1, 0,  // u = 42
    0, 0, 0, 1, 1, 1,  // v = 7
    1, 0, 1,           // sharpness = 5
    0                  // mode_ref_delta_enabled = 0
};

}  // namespace

TEST_CASE("P5-2a: loop-filter literals land at the encodeLoopfilter span; common suffix aligns") {
    bitstream::StreamConfig sc;  // default 64x64 single tile
    bitstream::FrameConfig fc0;  // default keyframe, all-zero loop filter
    bitstream::FrameConfig fc1 = fc0;
    fc1.loopFilterLevel[0] = 63;
    fc1.loopFilterLevel[1] = 63;
    fc1.loopFilterLevelU = 42;
    fc1.loopFilterLevelV = 7;
    fc1.loopFilterSharpness = 5;

    const std::vector<std::uint8_t> h0 = writeHdr(sc, fc0);
    const std::vector<std::uint8_t> h1 = writeHdr(sc, fc1);

    // The U/V pair is conditional on a nonzero Y level: 12 extra bits.
    REQUIRE(h1.size() > h0.size());
    REQUIRE(h1.size() <= h0.size() + 2);

    int p = -1;
    const int commonBits = (int)std::min(h0.size(), h1.size()) * 8;
    for (int i = 0; i < commonBits; ++i) {
        if (bitAt(h0, i) != bitAt(h1, i)) {
            p = i;
            break;
        }
    }
    REQUIRE(p >= 0);

    // h1's span from p is exactly the 28-bit literal sequence.
    for (int k = 0; k < 28; ++k)
        CHECK(bitAt(h1, p + k) == kSpanBits[k]);

    // h0's span is the 16-bit zero form (6+6+3+1, NO U/V pair) and the
    // common suffix aligns: h0[p+16..] == h1[p+28..] over the overlap.
    const int h0Tail = (int)h0.size() * 8 - (p + 16);
    const int h1Tail = (int)h1.size() * 8 - (p + 28);
    const int overlap = std::min(h0Tail, h1Tail);
    REQUIRE(overlap > 0);
    for (int k = 0; k < overlap; ++k)
        CHECK(bitAt(h0, p + 16 + k) == bitAt(h1, p + 28 + k));

    // Both headers' trailing padding beyond the overlap is zero.
    for (int k = overlap; k < h0Tail; ++k)
        CHECK(bitAt(h0, p + 16 + k) == 0);
    for (int k = overlap; k < h1Tail; ++k)
        CHECK(bitAt(h1, p + 28 + k) == 0);
}

TEST_CASE("P5-2a: a zero Y level with nonzero U/V still writes NO U/V pair (reference :2293-2297)") {
    bitstream::StreamConfig sc;
    bitstream::FrameConfig fc0;
    bitstream::FrameConfig fc1 = fc0;
    fc1.loopFilterLevel[0] = 0;
    fc1.loopFilterLevel[1] = 0;
    fc1.loopFilterLevelU = 63;  // must NOT appear: the conditional keys on
    fc1.loopFilterLevelV = 63;  // filter_level[0] || filter_level[1] only
    fc1.loopFilterSharpness = 7;

    const std::vector<std::uint8_t> h0 = writeHdr(sc, fc0);
    const std::vector<std::uint8_t> h1 = writeHdr(sc, fc1);

    // Same byte count as the default (the 12 U/V bits are not written; the
    // sharpness literal changes value but not width).
    CHECK(h1.size() == h0.size());

    int p = -1;
    const int commonBits = (int)std::min(h0.size(), h1.size()) * 8;
    for (int i = 0; i < commonBits; ++i) {
        if (bitAt(h0, i) != bitAt(h1, i)) {
            p = i;
            break;
        }
    }
    // The only divergence is the sharpness literal's last two bits inside
    // the 16-bit span (level0=level1=0 both sides, then 111 vs 000).
    REQUIRE(p >= 0);
    CHECK(bitAt(h1, p) == 1);     // sharpness 7 = 111, first bit
    CHECK(bitAt(h0, p) == 0);     // default sharpness 0
    // After the span both align again (span widths equal).
    // The suffix this loop walks starts at p+4 (the 3-bit sharpness plus
    // the mode_ref_delta_enabled bit are p, p+1, p+2, p+3). The old tail
    // base was p+1, so the loop walked three bits past the vector end
    // (MSVC vector subscript assertion, 2026-12-25).
    const int h0Tail = (int)h0.size() * 8 - (p + 4);
    const int h1Tail = (int)h1.size() * 8 - (p + 4);
    // sharpness occupies 3 bits total; h1 differs in its last two bits.
    CHECK(bitAt(h1, p + 1) == 1);
    CHECK(bitAt(h0, p + 1) == 0);
    // mode_ref_delta_enabled (the bit after sharpness) is 0 in both.
    CHECK(bitAt(h1, p + 3) == 0);
    // Suffix alignment from just after the span.
    const int overlap = std::min(h0Tail, h1Tail);
    for (int k = 0; k < overlap; ++k)
        CHECK(bitAt(h0, p + 4 + k) == bitAt(h1, p + 4 + k));
}
