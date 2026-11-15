// G4 independent-oracle golden test for the A8 deblocking (8-bit) + CDEF
// kernels.
//
// The expected values in tools/golden_gen/expected_a8.txt come from the
// COMPILED SVT C (tools/golden_gen/main_a8.c driving svt_a8_gen.c, the
// verbatim extracts listed in that file's provenance comments - see
// tools/golden_gen/extract_a8.ps1). They are NOT the port's own outputs and
// NOT hand-typed literals, so a shared misreading between port and test
// cannot pass both sides.
//
// COMPARISON DISCIPLINE: this surface is all-integer (no float anywhere in
// the deblocking/CDEF kernels), so every output is compared EXACTLY.
//
// Replay notes (mirroring the generator's conventions, main_a8.c):
// - In-place filter lines carry the full INPUT READ WINDOW hex row-major
//   plus the OUTPUT WINDOW; the replay pastes the input window into a
//   constant-filled buffer (values outside the window are never read) and
//   compares the output window.
// - CDEF filter kernels run on a CDEF_BSTRIDE(144)-strided padded buffer
//   with the block at (16,16); the printed window is rows 14..25 x cols
//   14..25 (144 values; 16-bit kernels print 4-hex words, 8-bit kernels
//   2-hex bytes). The dst buffer is rows x cols with dstride = cols,
//   prefilled 0xA5 (8-bit dst) / 0x7FA5 (16-bit dst); sub-sampled rows keep
//   the prefill.
// - cfb lines: dstsel (0 = 8-bit dst, 1 = 16-bit dst), bsize, pri, sec,
//   dir, pri_damping, sec_damping, coeff, sub. cfb8 lines carry the same
//   shape with dstsel always 0 and sec_damping a constant-0 slot. cfbb
//   lines: bsize, pri, sec, dir, damping, coeff, sub, then the four edge
//   flags in the kernel's arg order (top, left, bottom, right).
// - cfdl/cfd8l lines print two 8x8 block images A/B and the dlist; block k
//   carries image A when k is even and B when k is odd (the generator's
//   fill convention).
//
// Parse failure, missing file, or an unknown function token is a HARD
// REQUIREMENT failure - a truncated golden must never read as green.

#include <doctest.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "cdef.h"
#include "filters.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using Tok = std::vector<std::string>;

std::vector<Tok> loadGoldenLines() {
    const std::string path =
        std::string(REPO_ROOT) + "/tools/golden_gen/expected_a8.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "golden file missing: " << path);
    std::vector<Tok> lines;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        Tok tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        REQUIRE_MESSAGE(tok.size() >= 2, "malformed golden line: " << line);
        lines.push_back(tok);
    }
    REQUIRE_MESSAGE(lines.size() > 6000,
                    "golden file suspiciously small: " << lines.size());
    return lines;
}

const std::vector<Tok>& goldenLines() {
    static const std::vector<Tok> lines = loadGoldenLines();
    return lines;
}

int tokInt(const Tok& t, int i) { return std::atoi(t[i].c_str()); }

std::int8_t tokI8(const Tok& t, int i) { return (std::int8_t)tokInt(t, i); }

std::uint8_t tokU8(const Tok& t, int i) { return (std::uint8_t)tokInt(t, i); }

std::vector<std::uint8_t> hexBytes(const std::string& s) {
    REQUIRE(s.size() % 2 == 0);
    std::vector<std::uint8_t> out;
    out.reserve(s.size() / 2);
    for (std::size_t i = 0; i < s.size(); i += 2) {
        char buf[3] = {s[i], s[i + 1], 0};
        out.push_back((std::uint8_t)std::strtoul(buf, nullptr, 16));
    }
    return out;
}

std::vector<std::uint16_t> hexWords(const std::string& s) {
    REQUIRE(s.size() % 4 == 0);
    std::vector<std::uint16_t> out;
    out.reserve(s.size() / 4);
    for (std::size_t i = 0; i < s.size(); i += 4) {
        char buf[5] = {s[i], s[i + 1], s[i + 2], s[i + 3], 0};
        out.push_back((std::uint16_t)std::strtoul(buf, nullptr, 16));
    }
    return out;
}

std::string hexByte(std::uint8_t v) {
    static const char d[] = "0123456789abcdef";
    std::string s(2, '0');
    s[0] = d[(v >> 4) & 0xF];
    s[1] = d[v & 0xF];
    return s;
}

std::string hexWord(std::uint16_t v) {
    static const char d[] = "0123456789abcdef";
    std::string s(4, '0');
    s[0] = d[(v >> 12) & 0xF];
    s[1] = d[(v >> 8) & 0xF];
    s[2] = d[(v >> 4) & 0xF];
    s[3] = d[v & 0xF];
    return s;
}

// The 32x32 deblocking replay buffer: edge at row/col 16, pitch 32.
constexpr int kW = 32;
constexpr int kPitch = 32;

struct WinSpec {
    int isVert;
    int r0;    // h: window row start; v: window col start
    int span;  // rows (h) or cols (v)
};

WinSpec winSpec(const std::string& tok) {
    if (tok == "lpfh4") return {0, 14, 4};
    if (tok == "lpfv4") return {1, 14, 4};
    if (tok == "lpfh6") return {0, 13, 6};
    if (tok == "lpfv6") return {1, 13, 6};
    if (tok == "lpfh8") return {0, 12, 8};
    if (tok == "lpfv8") return {1, 12, 8};
    if (tok == "lpfh14") return {0, 9, 14};
    REQUIRE_MESSAGE(tok == "lpfv14", "unknown lpf token " << tok);
    return {1, 9, 14};
}

// Replays one lpf line: paste the input window into a 0x61-filled 32x32
// buffer, run the port entry, compare the output window.
void replayLpf(const Tok& t) {
    const WinSpec w = winSpec(t[0]);
    const std::uint8_t blim = tokU8(t, 1);
    const std::uint8_t lim = tokU8(t, 2);
    const std::uint8_t thresh = tokU8(t, 3);
    const std::vector<std::uint8_t> in = hexBytes(t[4]);
    const std::vector<std::uint8_t> want = hexBytes(t[5]);
    REQUIRE(in.size() == (std::size_t)(w.span * 4));
    REQUIRE(want.size() == in.size());

    std::uint8_t buf[kW * kW];
    std::memset(buf, 0x61, sizeof(buf));
    const int rStart = w.isVert ? 16 : w.r0;
    const int rEnd = w.isVert ? 20 : w.r0 + w.span;
    const int cStart = w.isVert ? w.r0 : 16;
    const int cEnd = w.isVert ? w.r0 + w.span : 20;
    int i = 0;
    for (int r = rStart; r < rEnd; ++r)
        for (int c = cStart; c < cEnd; ++c) buf[r * kPitch + c] = in[(std::size_t)i++];

    std::uint8_t* s = &buf[16 * kPitch + 16];
    if (t[0] == "lpfh4") l10_filters::lpfHorizontal4(s, kPitch, blim, lim, thresh);
    else if (t[0] == "lpfv4") l10_filters::lpfVertical4(s, kPitch, blim, lim, thresh);
    else if (t[0] == "lpfh6") l10_filters::lpfHorizontal6(s, kPitch, blim, lim, thresh);
    else if (t[0] == "lpfv6") l10_filters::lpfVertical6(s, kPitch, blim, lim, thresh);
    else if (t[0] == "lpfh8") l10_filters::lpfHorizontal8(s, kPitch, blim, lim, thresh);
    else if (t[0] == "lpfv8") l10_filters::lpfVertical8(s, kPitch, blim, lim, thresh);
    else if (t[0] == "lpfh14") l10_filters::lpfHorizontal14(s, kPitch, blim, lim, thresh);
    else l10_filters::lpfVertical14(s, kPitch, blim, lim, thresh);

    i = 0;
    for (int r = rStart; r < rEnd; ++r) {
        for (int c = cStart; c < cEnd; ++c) {
            CHECK_MESSAGE(buf[r * kPitch + c] == want[(std::size_t)i],
                          t[0] << " mismatch at (r=" << r << ", c=" << c << ") bl=" << t[1]
                               << " lim=" << t[2] << " thr=" << t[3] << " want=" << t[5]);
            ++i;
        }
    }
}

// Replays one CDEF filter-kernel line (cfb / cfb8 / cfbb).
void replayCdefFilter(const Tok& t) {
    const std::string tok = t[0];
    const bool bounded = (tok == "cfbb");
    const bool hasDstsel = !bounded;  // cfb and cfb8 both carry the dstsel slot
    const bool spec16 = (tok == "cfb");  // only cfb can select the 16-bit dst
    int idx = 1;
    int dstsel = 0;
    if (hasDstsel) dstsel = tokInt(t, idx++);
    const int bsize = tokInt(t, idx++);
    const int pri = tokInt(t, idx++);
    const int sec = tokInt(t, idx++);
    const int dir = tokInt(t, idx++);
    const int damp = tokInt(t, idx++);
    int sd = damp;
    if (hasDstsel) sd = tokInt(t, idx++);  // cfb8 carries a constant-0 sd slot
    const int coeff = tokInt(t, idx++);
    const int sub = tokInt(t, idx++);
    int et = 0, el = 0, eb = 0, er = 0;
    if (bounded) {
        et = tokInt(t, idx++);
        el = tokInt(t, idx++);
        eb = tokInt(t, idx++);
        er = tokInt(t, idx++);
    }
    const int rows = (bsize == 3 || bsize == 1) ? 8 : 4;  // BLOCK_8X8 || BLOCK_4X8
    const int cols = (bsize == 3 || bsize == 2) ? 8 : 4;  // BLOCK_8X8 || BLOCK_8X4
    const bool dst16 = (spec16 && dstsel == 1);
    const int cellChars = dst16 ? 4 : 2;

    // The generator prints the INPUT window first, then the OUTPUT window.
    const std::string inHex = t[idx++];
    const std::string outHex = t[idx++];
    REQUIRE(inHex.size() == (std::size_t)(144 * (spec16 ? 4 : 2)));
    REQUIRE(outHex.size() == (std::size_t)(rows * cols * cellChars));

    constexpr int kStride = l10_filters::kCdefBstride;
    static std::uint16_t cin[64 * kStride];
    static std::uint8_t cin8[64 * kStride];
    static std::uint8_t dst8[64];
    static std::uint16_t dst16b[64];
    std::memset(dst8, 0xA5, sizeof(dst8));
    for (int i = 0; i < 64; ++i) dst16b[i] = 0x7FA5;

    const auto bsizeEnum = static_cast<l10_filters::CdefBlockSize>(bsize);
    std::string got;
    if (spec16) {
        const std::vector<std::uint16_t> in16 = hexWords(inHex);
        for (int i = 0; i < 64 * kStride; ++i) cin[i] = 200;
        for (int r = 0; r < 12; ++r)
            for (int c = 0; c < 12; ++c)
                cin[(14 + r) * kStride + 14 + c] = in16[(std::size_t)(r * 12 + c)];
        if (dst16)
            l10_filters::cdefFilterBlock(nullptr, dst16b, cols, &cin[16 * kStride + 16], pri, sec,
                                         dir, damp, sd, bsizeEnum, coeff, (std::uint8_t)sub);
        else
            l10_filters::cdefFilterBlock(dst8, nullptr, cols, &cin[16 * kStride + 16], pri, sec, dir,
                                         damp, sd, bsizeEnum, coeff, (std::uint8_t)sub);
        got.reserve(outHex.size());
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) {
                if (dst16) got += hexWord(dst16b[r * cols + c]);
                else got += hexByte(dst8[r * cols + c]);
            }
    } else {
        const std::vector<std::uint8_t> in8 = hexBytes(inHex);
        for (int i = 0; i < 64 * kStride; ++i) cin8[i] = 128;
        for (int r = 0; r < 12; ++r)
            for (int c = 0; c < 12; ++c)
                cin8[(14 + r) * kStride + 14 + c] = in8[(std::size_t)(r * 12 + c)];
        if (bounded)
            l10_filters::cdefFilterBlock8bitBounded(dst8, cols, &cin8[16 * kStride + 16], pri, sec,
                                                    dir, damp, bsizeEnum, coeff, (std::uint8_t)sub,
                                                    et, el, eb, er);
        else
            l10_filters::cdefFilterBlock8bit(dst8, cols, &cin8[16 * kStride + 16], pri, sec, dir,
                                             damp, bsizeEnum, coeff, (std::uint8_t)sub);
        got.reserve(outHex.size());
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) got += hexByte(dst8[r * cols + c]);
    }
    CHECK(idx == (int)t.size());
    CHECK_MESSAGE(got == outHex,
                  tok << " mismatch bsize=" << bsize << " dir=" << dir << " pri=" << pri
                      << " sec=" << sec << " damp=" << damp << " sd=" << sd << " coeff=" << coeff
                      << " sub=" << sub << " dstsel=" << dstsel << " edges=" << et << "," << el
                      << "," << eb << "," << er << " want=" << outHex << " got=" << got);
}

// Replays cfdl / cfd8l: count, coeff, imgA, imgB, dlist pairs, dir/var pairs.
// Block k carries image A (even k) or B (odd k) - the generator's fill
// convention.
void replayCdefList(const Tok& t) {
    const bool sixteenBit = (t[0] == "cfdl");
    const int count = tokInt(t, 1);
    const int coeff = tokInt(t, 2);
    const std::vector<std::uint16_t> imgA16 = sixteenBit ? hexWords(t[3]) : std::vector<std::uint16_t>();
    const std::vector<std::uint16_t> imgB16 = sixteenBit ? hexWords(t[4]) : std::vector<std::uint16_t>();
    const std::vector<std::uint8_t> imgA8 = sixteenBit ? std::vector<std::uint8_t>() : hexBytes(t[3]);
    const std::vector<std::uint8_t> imgB8 = sixteenBit ? std::vector<std::uint8_t>() : hexBytes(t[4]);
    if (sixteenBit) {
        REQUIRE(imgA16.size() == 64);
        REQUIRE(imgB16.size() == 64);
    } else {
        REQUIRE(imgA8.size() == 64);
        REQUIRE(imgB8.size() == 64);
    }

    constexpr int kStride = l10_filters::kCdefBstride;
    static std::uint16_t cin[64 * kStride];
    static std::uint8_t cin8[64 * kStride];
    if (sixteenBit) {
        for (int i = 0; i < 64 * kStride; ++i) cin[i] = 0;
    } else {
        for (int i = 0; i < 64 * kStride; ++i) cin8[i] = 0;
    }

    std::vector<l10_filters::CdefList> dlist((std::size_t)count);
    int idx = 5;
    for (int k = 0; k < count; ++k) {
        dlist[(std::size_t)k].by = tokU8(t, idx++);
        dlist[(std::size_t)k].bx = tokU8(t, idx++);
        const bool odd = (k % 2) != 0;
        for (int r = 0; r < 8; ++r) {
            for (int c = 0; c < 8; ++c) {
                const int v = odd ? (sixteenBit ? (int)imgB16[(std::size_t)(r * 8 + c)]
                                                : (int)imgB8[(std::size_t)(r * 8 + c)])
                                  : (sixteenBit ? (int)imgA16[(std::size_t)(r * 8 + c)]
                                                : (int)imgA8[(std::size_t)(r * 8 + c)]);
                if (sixteenBit)
                    cin[(8 * dlist[(std::size_t)k].by + r) * kStride + 8 * dlist[(std::size_t)k].bx + c] =
                        (std::uint16_t)v;
                else
                    cin8[(8 * dlist[(std::size_t)k].by + r) * kStride + 8 * dlist[(std::size_t)k].bx + c] =
                        (std::uint8_t)v;
            }
        }
    }

    std::int32_t var[l10_filters::kCdefNblocks][l10_filters::kCdefNblocks] = {};
    std::uint8_t dir[l10_filters::kCdefNblocks][l10_filters::kCdefNblocks] = {};
    if (sixteenBit)
        l10_filters::cdefFindDirList(cin, dlist.data(), var, count, coeff, dir);
    else
        l10_filters::cdefFindDir8bitList(cin8, dlist.data(), var, count, coeff, dir);

    for (int k = 0; k < count; ++k) {
        const int wantDir = tokInt(t, idx++);
        const int wantVar = tokInt(t, idx++);
        CHECK_MESSAGE((int)dir[dlist[(std::size_t)k].by][dlist[(std::size_t)k].bx] == wantDir,
                      t[0] << " dir mismatch at dlist[" << k << "] want=" << wantDir);
        CHECK_MESSAGE(var[dlist[(std::size_t)k].by][dlist[(std::size_t)k].bx] == wantVar,
                      t[0] << " var mismatch at dlist[" << k << "] want=" << wantVar);
    }
    CHECK(idx == (int)t.size());
}

// Replays cfd / cfd8 (single-image find_dir; stride 144 builds the padded
// buffer at the origin, stride 8 packs it).
void replayCdefFindDir(const Tok& t) {
    const bool sixteenBit = (t[0] == "cfd");
    const int stride = tokInt(t, 1);
    const int coeff = tokInt(t, 2);
    const std::vector<std::uint16_t> img16 = sixteenBit ? hexWords(t[3]) : std::vector<std::uint16_t>();
    const std::vector<std::uint8_t> img8 = sixteenBit ? std::vector<std::uint8_t>() : hexBytes(t[3]);
    if (sixteenBit) REQUIRE(img16.size() == 64);
    else REQUIRE(img8.size() == 64);

    static std::uint16_t buf16[64 * l10_filters::kCdefBstride];
    static std::uint8_t buf8[64 * l10_filters::kCdefBstride];
    for (int i = 0; i < 64 * stride; ++i) {
        if (sixteenBit) buf16[i] = 0;
        else buf8[i] = 0;
    }
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            if (sixteenBit) buf16[r * stride + c] = img16[(std::size_t)(r * 8 + c)];
            else buf8[r * stride + c] = img8[(std::size_t)(r * 8 + c)];
        }
    }

    std::int32_t var = 0;
    std::uint8_t dir = 0;
    if (sixteenBit) dir = l10_filters::cdefFindDir(buf16, stride, &var, coeff);
    else dir = l10_filters::cdefFindDir8bit(buf8, stride, &var, coeff);

    const int wantDir = tokInt(t, 4);
    const int wantVar = tokInt(t, 5);
    CHECK_MESSAGE((int)dir == wantDir,
                  t[0] << " dir mismatch stride=" << stride << " coeff=" << coeff
                       << " want=" << wantDir << " got=" << (int)dir);
    CHECK_MESSAGE(var == wantVar,
                  t[0] << " var mismatch stride=" << stride << " coeff=" << coeff
                       << " want=" << wantVar << " got=" << var);
}

}  // namespace

// ---------------------------------------------------------------------------
// Deblocking masks + cores
// ---------------------------------------------------------------------------

TEST_CASE("golden scc: signed_char_clamp matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "scc") continue;
        REQUIRE(t.size() == 3);
        CHECK_MESSAGE((int)l10_filters::signedCharClamp(tokInt(t, 1)) == tokInt(t, 2),
                      "scc mismatch t=" << t[1] << " want=" << t[2]);
        ++checked;
    }
    CHECK(checked == 25);
}

TEST_CASE("golden m2: filter_mask2 matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "m2") continue;
        REQUIRE(t.size() == 8);
        CHECK_MESSAGE((int)l10_filters::filterMask2(tokU8(t, 1), tokU8(t, 2), tokU8(t, 3), tokU8(t, 4),
                                                    tokU8(t, 5), tokU8(t, 6)) == tokI8(t, 7),
                      "m2 mismatch line: " << t[1] << " " << t[2] << " " << t[3] << " " << t[4] << " "
                                           << t[5] << " " << t[6] << " want=" << t[7]);
        ++checked;
    }
    CHECK(checked == 288);
}

TEST_CASE("golden m3: filter_mask matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "m3") continue;
        REQUIRE(t.size() == 12);
        CHECK_MESSAGE((int)l10_filters::filterMask(tokU8(t, 1), tokU8(t, 2), tokU8(t, 3), tokU8(t, 4),
                                                   tokU8(t, 5), tokU8(t, 6), tokU8(t, 7), tokU8(t, 8),
                                                   tokU8(t, 9), tokU8(t, 10)) == tokI8(t, 11),
                      "m3 mismatch line: " << t[1] << " " << t[2]);
        ++checked;
    }
    CHECK(checked == 288);
}

TEST_CASE("golden m3c: filter_mask3_chroma matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "m3c") continue;
        REQUIRE(t.size() == 10);
        CHECK_MESSAGE((int)l10_filters::filterMask3Chroma(tokU8(t, 1), tokU8(t, 2), tokU8(t, 3),
                                                          tokU8(t, 4), tokU8(t, 5), tokU8(t, 6),
                                                          tokU8(t, 7), tokU8(t, 8)) == tokI8(t, 9),
                      "m3c mismatch line: " << t[1] << " " << t[2]);
        ++checked;
    }
    CHECK(checked == 288);
}

TEST_CASE("golden f3c: flat_mask3_chroma matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "f3c") continue;
        REQUIRE(t.size() == 9);
        CHECK_MESSAGE((int)l10_filters::flatMask3Chroma(tokU8(t, 1), tokU8(t, 2), tokU8(t, 3),
                                                        tokU8(t, 4), tokU8(t, 5), tokU8(t, 6),
                                                        tokU8(t, 7)) == tokI8(t, 8),
                      "f3c mismatch line: " << t[1]);
        ++checked;
    }
    CHECK(checked == 256);
}

TEST_CASE("golden f4m: flat_mask4 matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "f4m") continue;
        REQUIRE(t.size() == 11);
        CHECK_MESSAGE((int)l10_filters::flatMask4(tokU8(t, 1), tokU8(t, 2), tokU8(t, 3), tokU8(t, 4),
                                                  tokU8(t, 5), tokU8(t, 6), tokU8(t, 7), tokU8(t, 8),
                                                  tokU8(t, 9)) == tokI8(t, 10),
                      "f4m mismatch line: " << t[1]);
        ++checked;
    }
    CHECK(checked == 256);
}

TEST_CASE("golden hev: hev_mask matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "hev") continue;
        REQUIRE(t.size() == 7);
        CHECK_MESSAGE((int)l10_filters::hevMask(tokU8(t, 1), tokU8(t, 2), tokU8(t, 3), tokU8(t, 4),
                                                tokU8(t, 5)) == tokI8(t, 6),
                      "hev mismatch line: " << t[1]);
        ++checked;
    }
    CHECK(checked == 192);
}

TEST_CASE("golden f4: the 4-tap core filter matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "f4") continue;
        REQUIRE(t.size() == 8);
        std::uint8_t px[4] = {tokU8(t, 3), tokU8(t, 4), tokU8(t, 5), tokU8(t, 6)};
        l10_filters::filter4(tokI8(t, 1), tokU8(t, 2), &px[0], &px[1], &px[2], &px[3]);
        std::string got;
        for (int i = 0; i < 4; ++i) got += hexByte(px[i]);
        CHECK_MESSAGE(got == t[7],
                      "f4 mismatch mask=" << t[1] << " thr=" << t[2] << " in=" << t[3] << " "
                                          << t[4] << " " << t[5] << " " << t[6] << " want=" << t[7]
                                          << " got=" << got);
        ++checked;
    }
    CHECK(checked == 504);
}

TEST_CASE("golden f6: the 5-tap flat core matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "f6") continue;
        REQUIRE(t.size() == 11);
        std::uint8_t px[6];
        for (int i = 0; i < 6; ++i) px[i] = tokU8(t, 4 + i);
        l10_filters::filter6(tokI8(t, 1), tokU8(t, 2), tokI8(t, 3), &px[0], &px[1], &px[2], &px[3],
                             &px[4], &px[5]);
        std::string got;
        for (int i = 0; i < 6; ++i) got += hexByte(px[i]);
        CHECK_MESSAGE(got == t[10], "f6 mismatch line: " << t[1] << " " << t[2] << " " << t[3]
                                                         << " want=" << t[10] << " got=" << got);
        ++checked;
    }
    CHECK(checked == 360);
}

TEST_CASE("golden f8: the 7-tap flat core matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "f8") continue;
        REQUIRE(t.size() == 13);
        std::uint8_t px[8];
        for (int i = 0; i < 8; ++i) px[i] = tokU8(t, 4 + i);
        l10_filters::filter8(tokI8(t, 1), tokU8(t, 2), tokI8(t, 3), &px[0], &px[1], &px[2], &px[3],
                             &px[4], &px[5], &px[6], &px[7]);
        std::string got;
        for (int i = 0; i < 8; ++i) got += hexByte(px[i]);
        CHECK_MESSAGE(got == t[12], "f8 mismatch line: " << t[1] << " " << t[2] << " " << t[3]
                                                         << " want=" << t[12] << " got=" << got);
        ++checked;
    }
    CHECK(checked == 360);
}

TEST_CASE("golden f14: the 13-tap flat core matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "f14") continue;
        REQUIRE(t.size() == 20);
        std::uint8_t px[14];
        for (int i = 0; i < 14; ++i) px[i] = tokU8(t, 5 + i);
        l10_filters::filter14(tokI8(t, 1), tokU8(t, 2), tokI8(t, 3), tokI8(t, 4), &px[0], &px[1],
                              &px[2], &px[3], &px[4], &px[5], &px[6], &px[7], &px[8], &px[9],
                              &px[10], &px[11], &px[12], &px[13]);
        std::string got;
        for (int i = 0; i < 14; ++i) got += hexByte(px[i]);
        CHECK_MESSAGE(got == t[19], "f14 mismatch line: " << t[1] << " " << t[2] << " " << t[3]
                                                          << " " << t[4] << " want=" << t[19]
                                                          << " got=" << got);
        ++checked;
    }
    CHECK(checked == 216);
}

TEST_CASE("golden lpf entries: all eight families match compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0].rfind("lpf", 0) != 0) continue;
        REQUIRE(t.size() == 6);
        replayLpf(t);
        ++checked;
    }
    CHECK(checked == 192);
}

TEST_CASE("golden usharp: update_sharpness matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "usharp") continue;
        REQUIRE(t.size() == 3);
        const int sharp = tokInt(t, 1);
        const std::vector<std::uint8_t> want = hexBytes(t[2]);
        REQUIRE(want.size() == (std::size_t)(64 * 2 * l10_filters::kSimdWidth));
        l10_filters::LoopFilterInfoN lfi;
        std::memset(&lfi, 0xA5, sizeof(lfi));
        l10_filters::updateSharpness(&lfi, sharp);
        std::size_t i = 0;
        for (int lvl = 0; lvl <= l10_filters::kMaxLoopFilter; ++lvl) {
            for (int b = 0; b < l10_filters::kSimdWidth; ++b)
                CHECK_MESSAGE(lfi.lfthr[lvl].mblim[b] == want[i++],
                              "usharp mblim mismatch lvl=" << lvl << " b=" << b);
            for (int b = 0; b < l10_filters::kSimdWidth; ++b)
                CHECK_MESSAGE(lfi.lfthr[lvl].lim[b] == want[i++],
                              "usharp lim mismatch lvl=" << lvl << " b=" << b);
        }
        ++checked;
    }
    CHECK(checked == 12);
}

// ---------------------------------------------------------------------------
// CDEF
// ---------------------------------------------------------------------------

TEST_CASE("golden csign: cdef sign matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "csign") continue;
        REQUIRE(t.size() == 3);
        CHECK_MESSAGE(l10_filters::cdefSign(tokInt(t, 1)) == tokInt(t, 2),
                      "csign mismatch i=" << t[1] << " want=" << t[2]);
        ++checked;
    }
    CHECK(checked == 20);
}

TEST_CASE("golden ccon: cdef constrain matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "ccon") continue;
        REQUIRE(t.size() == 5);
        CHECK_MESSAGE(l10_filters::cdefConstrain(tokInt(t, 1), tokInt(t, 2), tokInt(t, 3)) ==
                          tokInt(t, 4),
                      "ccon mismatch diff=" << t[1] << " thr=" << t[2] << " damp=" << t[3]
                                            << " want=" << t[4]);
        ++checked;
    }
    CHECK(checked == 1288);
}

TEST_CASE("golden cadjs: cdef adjust_strength matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "cadjs") continue;
        REQUIRE(t.size() == 4);
        CHECK_MESSAGE(l10_filters::cdefAdjustStrength(tokInt(t, 1), tokInt(t, 2)) == tokInt(t, 3),
                      "cadjs mismatch strength=" << t[1] << " var=" << t[2] << " want=" << t[3]);
        ++checked;
    }
    CHECK(checked == 240);
}

TEST_CASE("golden cfd/cfd8: find_dir matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "cfd" && t[0] != "cfd8") continue;
        REQUIRE(t.size() == 6);
        replayCdefFindDir(t);
        ++checked;
    }
    CHECK(checked == 72);
}

TEST_CASE("golden cfdd/cfdd8: find_dir_dual matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "cfdd" && t[0] != "cfdd8") continue;
        REQUIRE(t.size() == 9);
        const bool sixteenBit = (t[0] == "cfdd");
        const int stride = tokInt(t, 1);
        const int coeff = tokInt(t, 2);
        const std::vector<std::uint16_t> a16 = sixteenBit ? hexWords(t[3]) : std::vector<std::uint16_t>();
        const std::vector<std::uint16_t> b16 = sixteenBit ? hexWords(t[4]) : std::vector<std::uint16_t>();
        const std::vector<std::uint8_t> a8 = sixteenBit ? std::vector<std::uint8_t>() : hexBytes(t[3]);
        const std::vector<std::uint8_t> b8 = sixteenBit ? std::vector<std::uint8_t>() : hexBytes(t[4]);
        static std::uint16_t ba[64 * l10_filters::kCdefBstride];
        static std::uint16_t bb[64 * l10_filters::kCdefBstride];
        static std::uint8_t ba8[64 * l10_filters::kCdefBstride];
        static std::uint8_t bb8[64 * l10_filters::kCdefBstride];
        for (int i = 0; i < 64 * l10_filters::kCdefBstride; ++i) {
            ba[i] = 0;
            bb[i] = 0;
            ba8[i] = 0;
            bb8[i] = 0;
        }
        for (int r = 0; r < 8; ++r) {
            for (int c = 0; c < 8; ++c) {
                if (sixteenBit) {
                    ba[r * stride + c] = a16[(std::size_t)(r * 8 + c)];
                    bb[r * stride + c] = b16[(std::size_t)(r * 8 + c)];
                } else {
                    ba8[r * stride + c] = a8[(std::size_t)(r * 8 + c)];
                    bb8[r * stride + c] = b8[(std::size_t)(r * 8 + c)];
                }
            }
        }
        std::int32_t var1 = 0, var2 = 0;
        std::uint8_t o1 = 0, o2 = 0;
        if (sixteenBit)
            l10_filters::cdefFindDirDual(ba, bb, stride, &var1, &var2, coeff, &o1, &o2);
        else
            l10_filters::cdefFindDirDual8bit(ba8, bb8, stride, &var1, &var2, coeff, &o1, &o2);
        CHECK_MESSAGE((int)o1 == tokInt(t, 5), t[0] << " out1 mismatch want=" << t[5]);
        CHECK_MESSAGE(var1 == tokInt(t, 6), t[0] << " var1 mismatch want=" << t[6]);
        CHECK_MESSAGE((int)o2 == tokInt(t, 7), t[0] << " out2 mismatch want=" << t[7]);
        CHECK_MESSAGE(var2 == tokInt(t, 8), t[0] << " var2 mismatch want=" << t[8]);
        ++checked;
    }
    CHECK(checked == 16);
}

TEST_CASE("golden cfdl/cfd8l: the list walkers match compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "cfdl" && t[0] != "cfd8l") continue;
        replayCdefList(t);
        ++checked;
    }
    CHECK(checked == 14);
}

TEST_CASE("golden cfb: the 16-bit SPEC filter kernel matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "cfb") continue;
        replayCdefFilter(t);
        ++checked;
    }
    CHECK(checked == 144);
}

TEST_CASE("golden cfb8: the interior 8-bit kernel matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "cfb8") continue;
        replayCdefFilter(t);
        ++checked;
    }
    CHECK(checked == 96);
}

TEST_CASE("golden cfbb: the bounded frame-edge kernel matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "cfbb") continue;
        replayCdefFilter(t);
        ++checked;
    }
    CHECK(checked == 60);
}

TEST_CASE("golden ctof: cdef_tap_off_frame matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : goldenLines()) {
        if (t[0] != "ctof") continue;
        REQUIRE(t.size() == 10);
        const int want = tokInt(t, 9);
        // Line flag order = the function's arg order: top, bottom, left, right.
        CHECK_MESSAGE((int)l10_filters::cdefTapOffFrame(tokInt(t, 1), tokInt(t, 2), tokInt(t, 3),
                                                        tokInt(t, 4), tokInt(t, 5), tokInt(t, 6),
                                                        tokInt(t, 7), tokInt(t, 8)) == want,
                      "ctof mismatch r=" << t[1] << " c=" << t[2] << " rows=" << t[3]
                                         << " cols=" << t[4] << " want=" << want);
        ++checked;
    }
    CHECK(checked == 1080);
}
