// P5-2b: the SPS cdef_level / enable_restoration gates and the cdef /
// restoration frame-param plumbing. StreamConfig grows cdefLevel /
// enableRestoration (SPS bits, header_symbols.cpp:856-857 already consume
// them); FrameConfig grows the cdef params (encodeCdef, entropy_coding.c
// :2344-2363, written only when cdef_level=1) and the per-plane restoration
// mode (encodeRestorationMode, written only when enable_restoration=1).
// The all-zero defaults keep every pre-P5-2b stream byte-identical (the P4-1
// zero-invention oracle over the committed artifacts is that regression
// gate); this file pins the NEW cells.
//
// Frame-header span checks use the insertion-scan trick: H1 must equal H0
// with exactly L bits inserted at a UNIQUE position q, and the inserted bits
// must equal the expected literal sequence - so the span content AND its
// position are pinned without a full header parser.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "header_symbols.h"
#include "stream_writer.h"

namespace {

int bitAt(const std::vector<std::uint8_t>& b, int i) {
    return (b[static_cast<std::size_t>(i) >> 3] >> (7 - (i & 7))) & 1;
}

std::vector<std::uint8_t> writeSps(const bitstream::StreamConfig& sc) {
    std::vector<std::uint8_t> out(256, 0);
    const std::uint32_t n = bitstream::writeSequenceHeaderObu(out.data(), sc);
    REQUIRE(n > 0);
    out.resize(n);
    return out;
}

std::vector<std::uint8_t> writeHdr(const bitstream::StreamConfig& sc,
                                   const bitstream::FrameConfig& fc) {
    std::vector<std::uint8_t> out(512, 0);
    const std::uint32_t n = bitstream::writeFrameHeaderObu(out.data(), sc, fc);
    REQUIRE(n > 0);
    out.resize(n);
    return out;
}

// H1 == H0 with L bits inserted at a unique q, inserted bits == expected.
// Returns false on no-match or ambiguity; qOut receives the position.
bool findInsertion(const std::vector<std::uint8_t>& h0, const std::vector<std::uint8_t>& h1,
                   const int* expected, int L, int& qOut) {
    const int b0 = (int)h0.size() * 8;
    const int b1 = (int)h1.size() * 8;
    if (b1 != b0 + L) return false;
    int found = -1;
    for (int q = 0; q <= b0; ++q) {
        bool ok = true;
        for (int i = 0; i < q && ok; ++i)
            if (bitAt(h0, i) != bitAt(h1, i)) ok = false;
        for (int i = 0; i < L && ok; ++i)
            if (bitAt(h1, q + i) != expected[i]) ok = false;
        for (int i = q; i < b0 && ok; ++i)
            if (bitAt(h0, i) != bitAt(h1, i + L)) ok = false;
        if (ok) {
            if (found >= 0) return false;  // ambiguous position
            found = q;
        }
    }
    if (found < 0) return false;
    qOut = found;
    return true;
}

// encodeCdef span for cdef_damping=6, cdef_bits=3, nb=1, y=5, uv=7:
// (6-3)=3 -> '11', bits 3 -> '11', y 5 -> 000101 (6 bits), uv 7 -> 000111.
constexpr int kCdefSpan[16] = {1, 1, 1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 1, 1, 1};

// encodeRestorationMode span for [SGRPROJ, WIENER, NONE] with equal 64-unit
// sizes: 11 (SGRPROJ) 10 (WIENER) 00 (NONE), then the !all_none unit>64 bit
// (0) and the !chroma_none unit-differ bit (0).
constexpr int kRestSpan[8] = {1, 1, 1, 0, 0, 0, 0, 0};

}  // namespace

TEST_CASE("P5-2b: defaults preserve the zero surface (field level)") {
    entropy::HdrSeqHeader sh{};
    entropy::HdrAv1Common cm{};
    entropy::HdrPcs pcs{};
    bitstream::StreamConfig sc{};
    bitstream::FrameConfig fc{};
    REQUIRE(bitstream::buildSeqHeader(sc, &sh) == 1);
    CHECK(sh.cdef_level == 0);
    CHECK(sh.enable_restoration == 0);
    REQUIRE(bitstream::buildFramePcs(sc, fc, &sh, &cm, &pcs, nullptr, 0) == 1);
    CHECK(pcs.frm_hdr.cdef_params.cdef_damping == 3);
    CHECK(pcs.frm_hdr.cdef_params.cdef_bits == 0);
    CHECK(pcs.nb_cdef_strengths == 1);
    for (int p = 0; p < 3; ++p) {
        CHECK(pcs.rst_info[p].frame_restoration_type == entropy::HD_RESTORE_NONE);
        CHECK(pcs.rst_info[p].restoration_unit_size == 0);
    }
}

TEST_CASE("P5-2b: cdefLevel / enableRestoration flip the adjacent SPS bits") {
    const std::vector<std::uint8_t> h0 = writeSps(bitstream::StreamConfig{});

    bitstream::StreamConfig sc1{};
    sc1.cdefLevel = 1;
    const std::vector<std::uint8_t> h1 = writeSps(sc1);
    REQUIRE(h1.size() == h0.size());
    int diffs = 0, first = -1, last = -1;
    for (std::size_t i = 0; i < h0.size() * 8; ++i) {
        if (bitAt(h0, (int)i) != bitAt(h1, (int)i)) {
            if (first < 0) first = (int)i;
            last = (int)i;
            ++diffs;
        }
    }
    CHECK(diffs == 1);
    CHECK(bitAt(h1, first) == 1);  // cdef_level = 1

    bitstream::StreamConfig sc2{};
    sc2.cdefLevel = 1;
    sc2.enableRestoration = 1;
    const std::vector<std::uint8_t> h2 = writeSps(sc2);
    REQUIRE(h2.size() == h0.size());
    diffs = 0;
    first = last = -1;
    for (std::size_t i = 0; i < h0.size() * 8; ++i) {
        if (bitAt(h0, (int)i) != bitAt(h2, (int)i)) {
            if (first < 0) first = (int)i;
            last = (int)i;
            ++diffs;
        }
    }
    CHECK(diffs == 2);
    CHECK(last == first + 1);      // the two gates are adjacent
    CHECK(bitAt(h2, first) == 1);  // cdef_level
    CHECK(bitAt(h2, last) == 1);   // enable_restoration
}

TEST_CASE("P5-2b: cdef frame params ride the encodeCdef span (insertion)") {
    bitstream::StreamConfig sc{};
    sc.cdefLevel = 1;
    bitstream::FrameConfig fc{};
    fc.cdefDamping = 6;
    fc.cdefBits = 3;
    fc.nbCdefStrengths = 1;
    fc.cdefYStrength[0] = 5;
    fc.cdefUVStrength[0] = 7;

    const std::vector<std::uint8_t> h0 = writeHdr(bitstream::StreamConfig{}, bitstream::FrameConfig{});
    const std::vector<std::uint8_t> h1 = writeHdr(sc, fc);
    int q = -1;
    REQUIRE(findInsertion(h0, h1, kCdefSpan, 16, q));
}

TEST_CASE("P5-2b: restoration types ride the encodeRestorationMode span (insertion)") {
    bitstream::StreamConfig sc{};
    sc.enableRestoration = 1;
    bitstream::FrameConfig fc{};
    fc.restorationType[0] = entropy::HD_RESTORE_SGRPROJ;
    fc.restorationType[1] = entropy::HD_RESTORE_WIENER;
    fc.restorationType[2] = entropy::HD_RESTORE_NONE;
    fc.restorationUnitSize[0] = 64;
    fc.restorationUnitSize[1] = 64;
    fc.restorationUnitSize[2] = 64;

    const std::vector<std::uint8_t> h0 = writeHdr(bitstream::StreamConfig{}, bitstream::FrameConfig{});
    const std::vector<std::uint8_t> h1 = writeHdr(sc, fc);
    int q = -1;
    REQUIRE(findInsertion(h0, h1, kRestSpan, 8, q));
}

TEST_CASE("P5-2b: out-of-range restoration type / gates are refused at build") {
    entropy::HdrSeqHeader sh{};
    entropy::HdrAv1Common cm{};
    entropy::HdrPcs pcs{};

    bitstream::StreamConfig sc{};
    sc.cdefLevel = 2;
    CHECK(bitstream::buildSeqHeader(sc, &sh) == 0);
    sc.cdefLevel = 0;
    sc.enableRestoration = -1;
    CHECK(bitstream::buildSeqHeader(sc, &sh) == 0);

    bitstream::FrameConfig fc{};
    fc.restorationType[0] = 4;  // beyond HD_RESTORE_SWITCHABLE
    CHECK(bitstream::buildFramePcs(bitstream::StreamConfig{}, fc, &sh, &cm, &pcs, nullptr, 0) == 0);

    bitstream::FrameConfig fc2{};
    fc2.restorationType[1] = entropy::HD_RESTORE_WIENER;
    fc2.restorationUnitSize[1] = 32;  // below the 64 SB floor (:reference assert)
    CHECK(bitstream::buildFramePcs(bitstream::StreamConfig{}, fc2, &sh, &cm, &pcs, nullptr, 0) == 0);
}