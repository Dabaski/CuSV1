// P4-2: StreamConfig -> HdrSeqHeader level derivation (buildSeqHeader calls
// the l7 setBitstreamLevelTier port) and the generic-writer refusals for
// invalid level/fps inputs. The SPS bytes for the 1280x720 / level 4.0 cell are
// pinned by the independent svtd_p4 walk in expected_p4hdr.txt
// (test_p4_1_header_config.cpp, cell kf_sps720p_64x64_q100).
#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <cstring>

#include "header_symbols.h"
#include "stream_writer.h"

namespace {

struct DerivedLevel {
    int major = -1;
    int minor = -1;
    int tier = -1;
};

DerivedLevel derive(const bitstream::StreamConfig& sc, bool* ok = nullptr) {
    entropy::HdrSeqHeader sh{};
    const int rc = bitstream::buildSeqHeader(sc, &sh);
    if (ok != nullptr) *ok = (rc == 1);
    return DerivedLevel{sh.level_major, sh.level_minor, sh.seq_tier};
}

bitstream::StreamConfig cfg(int w, int h, double fps, int level = 0) {
    bitstream::StreamConfig sc{};
    sc.width = w;
    sc.height = h;
    sc.maxWidth = w;
    sc.maxHeight = h;
    sc.frameRate = fps;
    sc.level = level;
    return sc;
}

}  // namespace

TEST_CASE("P4-2: buildSeqHeader derives HdrSeqHeader.level_* from dims/fps/config level") {
    // Auto derivation (level = 0): the reference does_level_match chain.
    {
        const DerivedLevel d = derive(cfg(64, 64, 30.0));
        CHECK(d.major == 2);
        CHECK(d.minor == 0);
        CHECK(d.tier == 0);
    }
    {
        // 1280x720 @30 auto-derives 3.1 (AV1 level 3.1 covers 1280x720@30);
        // 4.0 is the result at 60 fps or with an explicit level 40.
        const DerivedLevel d = derive(cfg(1280, 720, 30.0));
        CHECK(d.major == 3);
        CHECK(d.minor == 1);
        CHECK(d.tier == 0);
    }
    {
        const DerivedLevel d = derive(cfg(1280, 720, 60.0));
        CHECK(d.major == 4);
        CHECK(d.minor == 0);
        CHECK(d.tier == 0);
    }
    {
        const DerivedLevel d = derive(cfg(1920, 1080, 30.0));
        CHECK(d.major == 4);
        CHECK(d.minor == 0);
        CHECK(d.tier == 0);
    }
    {
        const DerivedLevel d = derive(cfg(4096, 2176, 30.0));
        CHECK(d.major == 5);
        CHECK(d.minor == 0);
        CHECK(d.tier == 0);
    }
    {
        const DerivedLevel d = derive(cfg(4096, 2176, 60.0));
        CHECK(d.major == 5);
        CHECK(d.minor == 1);
        CHECK(d.tier == 0);
    }
    {
        const DerivedLevel d = derive(cfg(4096, 2176, 120.0));
        CHECK(d.major == 5);
        CHECK(d.minor == 2);
        CHECK(d.tier == 0);
    }
    // Explicit static_config.level overrides dims/fps (reference
    // `if (scs->static_config.level)` branch); tier stays main (0) even when
    // major > 3 (the seq_tier bit is emitted by the l7 writer).
    {
        const DerivedLevel d = derive(cfg(1280, 720, 60.0, 20));
        CHECK(d.major == 2);
        CHECK(d.minor == 0);
        CHECK(d.tier == 0);
    }
    {
        const DerivedLevel d = derive(cfg(64, 64, 30.0, 40));
        CHECK(d.major == 4);
        CHECK(d.minor == 0);
        CHECK(d.tier == 0);
    }
    {
        const DerivedLevel d = derive(cfg(64, 64, 30.0, 62));
        CHECK(d.major == 6);
        CHECK(d.minor == 2);
        CHECK(d.tier == 0);
    }
    {
        const DerivedLevel d = derive(cfg(64, 64, 30.0, 63));
        CHECK(d.major == 6);
        CHECK(d.minor == 3);
        CHECK(d.tier == 0);
    }
    // 1280x720 @60 with an explicit 4.0 == the auto-derived 4.0 (same SPS
    // bits); the 30 fps auto 3.1 row differs in the level bits.
    {
        std::uint8_t a[64] = {0};
        std::uint8_t b[64] = {0};
        bitstream::StreamConfig autoSc = cfg(1280, 720, 60.0);
        bitstream::StreamConfig explicitSc = cfg(1280, 720, 60.0, 40);
        const std::uint32_t na = bitstream::writeSequenceHeaderObu(a, autoSc);
        const std::uint32_t nb = bitstream::writeSequenceHeaderObu(b, explicitSc);
        REQUIRE(na > 0);
        REQUIRE(na == nb);
        CHECK(std::memcmp(a, b, na) == 0);
        std::uint8_t c[64] = {0};
        bitstream::StreamConfig slowSc = cfg(1280, 720, 30.0);
        const std::uint32_t nc = bitstream::writeSequenceHeaderObu(c, slowSc);
        REQUIRE(nc == na);
        CHECK(std::memcmp(a, c, na) != 0);
    }
}

TEST_CASE("P4-2: invalid level/fps configs are refused loudly") {
    bool ok = true;
    {
        bitstream::StreamConfig sc = cfg(64, 64, 30.0, 10);  // major 1
        (void)derive(sc, &ok);
        CHECK_FALSE(ok);
    }
    {
        bitstream::StreamConfig sc = cfg(64, 64, 30.0, 24);  // minor 4
        (void)derive(sc, &ok);
        CHECK_FALSE(ok);
    }
    {
        bitstream::StreamConfig sc = cfg(64, 64, 30.0, 70);  // major 7
        (void)derive(sc, &ok);
        CHECK_FALSE(ok);
    }
    {
        bitstream::StreamConfig sc = cfg(64, 64, 0.0);
        (void)derive(sc, &ok);
        CHECK_FALSE(ok);
    }
    {
        bitstream::StreamConfig sc = cfg(64, 64, -30.0);
        (void)derive(sc, &ok);
        CHECK_FALSE(ok);
    }
    {
        bitstream::StreamConfig sc = cfg(64, 64, std::nan(""));
        (void)derive(sc, &ok);
        CHECK_FALSE(ok);
    }
    {
        // Still accepted: the P4-1 default StreamConfig is 30 fps auto -> 2.0.
        bitstream::StreamConfig sc{};
        const DerivedLevel d = derive(sc, &ok);
        CHECK(ok);
        CHECK(d.major == 2);
        CHECK(d.minor == 0);
    }
}
