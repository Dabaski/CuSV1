// tools/bench_matrix/bench_matrix_core.cpp
// Pure-logic implementation of the av1_bench_matrix tool. See the header.

#include "bench_matrix_core.h"

#include <cctype>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace bm {
namespace {

std::string trim(const std::string& s) {
    std::size_t b = 0;
    std::size_t e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

// All-ASCII-digits -> value, rejecting empties and values past INT_MAX.
bool parseAllDigits(const std::string& s, long long* out) {
    if (s.empty()) return false;
    long long v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
        if (v > 2147483647LL) return false;
    }
    *out = v;
    return true;
}

// log2 of a power-of-two tile count (the axis parser guarantees the shape).
int log2OfCount(int count) {
    int k = 0;
    while ((1 << k) < count) ++k;
    return k;
}

// One plane sample: 8-bit writes 1 byte; 10-bit writes 2 bytes LE of
// value8 * 4 (the 0..1020 range of a 10-bit sample).
void setSample(std::vector<std::uint8_t>* plane, int x, int y, int stride, int bitDepth,
               std::uint8_t value8) {
    if (bitDepth == 10) {
        const int v = static_cast<int>(value8) * 4;
        const std::size_t idx = (static_cast<std::size_t>(y) * stride + x) * 2;
        (*plane)[idx] = static_cast<std::uint8_t>(v & 0xFF);
        (*plane)[idx + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    } else {
        (*plane)[static_cast<std::size_t>(y) * stride + x] = value8;
    }
}

// The 8-bit luma value of a pattern at (x, y) for frame frameIndex.
std::uint8_t patternLuma8(Pattern pattern, int x, int y, int frameIndex) {
    switch (pattern) {
        case Pattern::Flat:
            return 128;
        case Pattern::Gradient:
            return static_cast<std::uint8_t>((x * 3 + y * 5 + frameIndex * 11) & 0xFF);
        case Pattern::Noise: {
            std::uint32_t s = static_cast<std::uint32_t>(frameIndex + 1) * 0x9E3779B9u;
            s ^= static_cast<std::uint32_t>(x + 1) * 0x85EBCA6Bu;
            s ^= static_cast<std::uint32_t>(y + 1) * 0xC2B2AE35u;
            s ^= s >> 16;
            s *= 0x7FEB352Du;
            s ^= s >> 15;
            s *= 0x846CA68Bu;
            s ^= s >> 16;
            return static_cast<std::uint8_t>(s & 0xFF);
        }
        case Pattern::Edges:
            return (((x / 32) + (y / 32)) % 2 == 0) ? 40 : 216;
    }
    return 128;
}

// The 8-bit chroma value at (cx, cy) for frame frameIndex.
std::uint8_t patternChroma8(Pattern pattern, int cx, int cy, int frameIndex) {
    switch (pattern) {
        case Pattern::Flat:
            return 128;
        case Pattern::Gradient:
            return static_cast<std::uint8_t>((cx * 3 + cy * 5 + frameIndex * 11) & 0xFF);
        case Pattern::Noise: {
            std::uint32_t s = static_cast<std::uint32_t>(frameIndex + 1) * 0x9E3779B9u;
            s ^= static_cast<std::uint32_t>(cx + 1) * 0x85EBCA6Bu;
            s ^= static_cast<std::uint32_t>(cy + 1) * 0xC2B2AE35u;
            s ^= s >> 16;
            s *= 0x7FEB352Du;
            s ^= s >> 15;
            s *= 0x846CA68Bu;
            s ^= s >> 16;
            return static_cast<std::uint8_t>(s & 0xFF);
        }
        case Pattern::Edges:
            return (((cx / 16) + (cy / 16)) % 2 == 0) ? 110 : 146;
    }
    return 128;
}

// ---- selftest harness --------------------------------------------------------

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* name) {
    ++g_checks;
    if (ok) {
        std::printf("[ ok ] %s\n", name);
    } else {
        ++g_failures;
        std::printf("[FAIL] %s\n", name);
    }
}

using TestFn = void (*)();

struct Test {
    const char* name;
    TestFn fn;
};

// ---- S2: axis-spec parsing ----------------------------------------------------

void TestParseList() {
    std::vector<std::string> out;
    Check(ParseList("64x64, 128x128 ,256x256", &out) && out.size() == 3 && out[0] == "64x64" &&
              out[1] == "128x128" && out[2] == "256x256",
          "ParseList trims tokens and keeps order");
    Check(!ParseList("", &out), "ParseList refuses an empty spec");
    Check(!ParseList("64x64,,128x128", &out), "ParseList refuses an empty token");
    Check(!ParseList("   ", &out), "ParseList refuses a whitespace-only spec");
}

void TestParseFps() {
    int num = 0, den = 0;
    Check(ParseFps("30", &num, &den) && num == 30 && den == 1, "ParseFps bare rate -> /1");
    Check(ParseFps("30000/1001", &num, &den) && num == 30000 && den == 1001,
          "ParseFps num/den form");
    Check(!ParseFps("0/30", &num, &den), "ParseFps refuses num 0");
    Check(!ParseFps("30/", &num, &den), "ParseFps refuses an empty denominator");
    Check(!ParseFps("abc", &num, &den), "ParseFps refuses non-numerics");
}

void TestParseDims() {
    int w = 0, h = 0;
    Check(ParseDims("1280x720", &w, &h) && w == 1280 && h == 720, "ParseDims WxH form");
    Check(!ParseDims("64", &w, &h), "ParseDims refuses a bare number");
    Check(!ParseDims("0x64", &w, &h), "ParseDims refuses a zero dimension");
}

void TestParseEnums() {
    Pattern p = Pattern::Flat;
    Check(ParsePattern("gradient", &p) && p == Pattern::Gradient, "ParsePattern gradient");
    Check(!ParsePattern("Gradient!", &p), "ParsePattern refuses unknown names");
    int f = -1;
    Check(ParseFilter("both", &f) && f == 3, "ParseFilter both -> 3");
    Check(!ParseFilter("maybe", &f), "ParseFilter refuses unknown names");
    int c = -1;
    Check(ParseChroma("mono", &c) && c == 1, "ParseChroma mono -> 1");
    Check(ParseChroma("420", &c) && c == 0, "ParseChroma 420 -> 0");
    Check(!ParseChroma("444", &c), "ParseChroma refuses 444");
}

// Full one-axis-set expansion input helper: every axis has one value except
// the ones a test varies.
ExpandInput oneAxisInput() {
    ExpandInput in;
    in.resolutions = {{64, 64}};
    in.fps = {{30, 1}};
    in.qp = {100};
    in.gop = {1};
    in.tiles = {{1, 1}};
    in.filters = {0};
    in.chroma = {0};
    in.bitDepth = {8};
    in.pattern = {Pattern::Gradient};
    in.frames = 5;
    return in;
}

void TestExpandBasics() {
    ExpandInput in = oneAxisInput();
    in.resolutions = {{64, 64}, {128, 128}};
    in.fps = {{30, 1}, {24, 1}};
    in.qp = {100, 32};
    const std::vector<ConfigSpec> rows = ExpandMatrix(in);
    Check(rows.size() == 8, "ExpandMatrix product count 2 res x 2 fps x 2 qp");
    // Order: resolutions outermost, then fps, then quality.
    Check(rows.size() == 8 && rows[0].width == 64 && rows[0].height == 64 && rows[0].fpsNum == 30 &&
              rows[0].qp == 100,
          "row 0 = res0/fps0/qp0");
    Check(rows.size() == 8 && rows[1].width == 64 && rows[1].fpsNum == 30 && rows[1].qp == 32,
          "row 1 varies quality inside res0/fps0");
    Check(rows.size() == 8 && rows[2].width == 64 && rows[2].fpsNum == 24 && rows[2].qp == 100,
          "row 2 varies fps inside res0");
    Check(rows.size() == 8 && rows[4].width == 128 && rows[4].height == 128 && rows[4].fpsNum == 30,
          "row 4 varies resolution (outermost)");
}

void TestExpandSemantics() {
    // still (gop 1) forces frames = 1 even when more are requested.
    ExpandInput in = oneAxisInput();
    in.gop = {1};
    in.frames = 7;
    std::vector<ConfigSpec> rows = ExpandMatrix(in);
    Check(rows.size() == 1 && rows[0].frames == 1, "still row forces frames = 1");
    // multi-frame sessions keep the requested frame count.
    in.gop = {0, 4};
    rows = ExpandMatrix(in);
    Check(rows.size() == 2 && rows[0].gop == 0 && rows[0].frames == 7 && rows[1].gop == 4 &&
              rows[1].frames == 7,
          "multi-frame rows keep requested frames");
    // CBR rows: qp rows first, then bitrate rows with qp = 100 + flag.
    in = oneAxisInput();
    in.qp = {32};
    in.bitrate = {1000000, 4000000};
    rows = ExpandMatrix(in);
    Check(rows.size() == 3 && !rows[0].bitrateRow && rows[0].qp == 32 && rows[0].bitrate == 0,
          "qp row first, fixed quality");
    Check(rows.size() == 3 && rows[1].bitrateRow && rows[1].bitrate == 1000000 && rows[1].qp == 100,
          "bitrate row 1: qp = 100 + flag");
    Check(rows.size() == 3 && rows[2].bitrateRow && rows[2].bitrate == 4000000,
          "bitrate row 2 follows row 1");
    // axis propagation: tiles/filters/chroma/bitDepth/pattern land on the row.
    in = oneAxisInput();
    in.tiles = {{2, 1}};
    in.filters = {3};
    in.chroma = {1};
    in.bitDepth = {10};
    in.pattern = {Pattern::Noise};
    rows = ExpandMatrix(in);
    Check(rows.size() == 1 && rows[0].tileCols == 2 && rows[0].tileRows == 1 && rows[0].filters == 3 &&
              rows[0].chroma == 1 && rows[0].bitDepth == 10 && rows[0].pattern == Pattern::Noise,
          "axis values propagate to the row");
}

void TestParseTiles() {
    int c = 0, r = 0;
    Check(ParseTiles("2x1", &c, &r) && c == 2 && r == 1, "ParseTiles 2x1 counts");
    Check(ParseTiles("1x1", &c, &r) && c == 1 && r == 1, "ParseTiles 1x1 counts");
    Check(!ParseTiles("3x1", &c, &r), "ParseTiles refuses a non-power-of-two count");
    Check(!ParseTiles("0x1", &c, &r), "ParseTiles refuses a zero count");
    Check(!ParseTiles("256x1", &c, &r), "ParseTiles refuses a count past 128");
}

void TestToCfgView() {
    ConfigSpec spec;
    spec.width = 128;
    spec.height = 64;
    spec.fpsNum = 30000;
    spec.fpsDen = 1001;
    spec.qp = 32;
    spec.bitrate = 0;
    spec.gop = 0;
    spec.tileCols = 2;
    spec.tileRows = 1;
    spec.filters = 3;
    spec.chroma = 1;
    spec.bitDepth = 10;
    const CfgView v = ToCfgView(spec);
    Check(v.width == 128 && v.height == 64 && v.fps_num == 30000 && v.fps_den == 1001,
          "ToCfgView maps dims + fps");
    Check(v.qp == 32 && v.bitrate == 0 && v.gop_size == 0, "ToCfgView maps quality + gop");
    Check(v.tile_cols_log2 == 1 && v.tile_rows_log2 == 0, "ToCfgView maps tile counts to log2");
    Check(v.deblock == 1 && v.cdef == 1, "ToCfgView filters both -> deblock + cdef");
    Check(v.chroma == 1 && v.bit_depth == 10, "ToCfgView maps chroma + bit depth");
    Check(v.level == 0 && v.max_width == 0 && v.min_qp_allowed == 0,
          "ToCfgView keeps derive/unset defaults");
    spec.filters = 1;
    Check(ToCfgView(spec).deblock == 1 && ToCfgView(spec).cdef == 0, "ToCfgView deblock only");
    spec.filters = 2;
    Check(ToCfgView(spec).deblock == 0 && ToCfgView(spec).cdef == 1, "ToCfgView cdef only");
    spec.filters = 0;
    Check(ToCfgView(spec).deblock == 0 && ToCfgView(spec).cdef == 0, "ToCfgView filters off");
    spec.bitrate = 1000000;
    spec.qp = 100;
    Check(ToCfgView(spec).bitrate == 1000000, "ToCfgView passes the CBR target through");
}

void TestSynthesizeFrame8() {
    std::vector<std::uint8_t> y, u, v;
    // 4:2:0 plane sizes at 64x32.
    SynthesizeFrame(Pattern::Gradient, 64, 32, 8, 0, &y, &u, &v);
    Check(y.size() == 64 * 32 && u.size() == 32 * 16 && v.size() == 32 * 16,
          "SynthesizeFrame plane sizes 4:2:0");
    // flat is constant 128.
    SynthesizeFrame(Pattern::Flat, 64, 64, 8, 3, &y, &u, &v);
    bool flatAll = true;
    for (std::uint8_t b : y) {
        if (b != 128) flatAll = false;
    }
    Check(flatAll, "flat pattern is constant 128");
    // gradient follows the documented formula.
    SynthesizeFrame(Pattern::Gradient, 64, 64, 8, 2, &y, &u, &v);
    Check(y.size() == 64 * 64 && y[0] == static_cast<std::uint8_t>((0 * 3 + 0 * 5 + 2 * 11) & 0xFF) &&
              y[5] == static_cast<std::uint8_t>((5 * 3 + 0 * 5 + 2 * 11) & 0xFF) &&
              y[64] == static_cast<std::uint8_t>((0 * 3 + 1 * 5 + 2 * 11) & 0xFF),
          "gradient formula at (0,0), (5,0), (0,1)");
    // noise is deterministic across calls and not constant.
    std::vector<std::uint8_t> y2, u2, v2, y3, u3, v3;
    SynthesizeFrame(Pattern::Noise, 64, 64, 8, 1, &y2, &u2, &v2);
    SynthesizeFrame(Pattern::Noise, 64, 64, 8, 1, &y3, &u3, &v3);
    Check(y2 == y3 && u2 == u3 && v2 == v3, "noise is deterministic across calls");
    bool noiseVaries = false;
    for (std::size_t i = 1; i < y2.size(); ++i) {
        if (y2[i] != y2[0]) noiseVaries = true;
    }
    Check(noiseVaries, "noise is not constant");
    // edges checkerboard cells: (0,0)=40, (1,0)=216, (0,1)=216, (1,1)=40.
    SynthesizeFrame(Pattern::Edges, 64, 64, 8, 0, &y, &u, &v);
    Check(y.size() == 64 * 64 && y[0] == 40 && y[32] == 216 && y[32 * 64] == 216 &&
              y[32 * 64 + 32] == 40,
          "edges checkerboard cell values");
    // mono: luma only, chroma planes untouched.
    std::vector<std::uint8_t> ym, um, vm;
    SynthesizeFrame(Pattern::Gradient, 64, 64, 8, 0, &ym, nullptr, nullptr);
    Check(ym.size() == 64 * 64 && um.empty() && vm.empty(), "mono: luma only, chroma untouched");
}

void TestSynthesizeFrame10() {
    std::vector<std::uint8_t> y, u, v;
    SynthesizeFrame(Pattern::Gradient, 64, 32, 10, 2, &y, &u, &v);
    // 10-bit: 2 bytes per sample, little-endian, value = 8-bit formula * 4.
    Check(y.size() == 64 * 32 * 2 && u.size() == 32 * 16 * 2 && v.size() == 32 * 16 * 2,
          "10-bit plane sizes are 2 bytes/sample");
    // (0,0): value8 = (0 + 0 + 2*11) & 0xFF = 22 -> 88 -> LE 88, 0.
    Check(y.size() == 64 * 32 * 2 && y[0] == 88 && y[1] == 0, "10-bit sample (0,0) is LE(88)");
    // (20,0): value8 = (60 + 0 + 22) & 0xFF = 82 -> 328 -> LE 72, 1 (high byte).
    Check(y.size() == 64 * 32 * 2 && y[40] == 72 && y[41] == 1,
          "10-bit sample (20,0) exercises the LE high byte");
    // noise 10-bit deterministic.
    std::vector<std::uint8_t> y2, u2, v2, y3, u3, v3;
    SynthesizeFrame(Pattern::Noise, 64, 64, 10, 1, &y2, &u2, &v2);
    SynthesizeFrame(Pattern::Noise, 64, 64, 10, 1, &y3, &u3, &v3);
    Check(y2 == y3 && u2 == u3 && v2 == v3, "10-bit noise is deterministic");
}

void TestMath() {
    Check(MedianOf({3.0, 1.0, 2.0}) == 2.0, "MedianOf odd count");
    Check(MedianOf({1.0, 2.0, 3.0, 4.0}) == 2.5, "MedianOf even count averages middles");
    Check(KbpsFromBytes(1250, 1, 30, 1) == 300.0, "KbpsFromBytes 1250 B / 1 frame / 30 fps = 300");
    Check(std::abs(KbpsFromBytes(100000, 10, 30000, 1001) -
                   (100000.0 * 8 * 30000 / 10 / 1001 / 1000.0)) < 1e-9,
          "KbpsFromBytes num/den frame rate form");
}

void TestFormatTag() {
    ConfigSpec spec;
    spec.width = 64;
    spec.height = 64;
    spec.fpsNum = 30;
    spec.fpsDen = 1;
    spec.qp = 100;
    spec.gop = 1;
    spec.tileCols = 1;
    spec.tileRows = 1;
    spec.filters = 0;
    spec.chroma = 0;
    spec.bitDepth = 8;
    spec.pattern = Pattern::Gradient;
    spec.frames = 1;
    Check(FormatTag(spec) == "64x64@30/1 q100 g1 t1x1 f-off c420 bd8 gradient n1",
          "FormatTag fixed-quality row");
    spec.bitrateRow = true;
    spec.bitrate = 1000000;
    spec.gop = 0;
    spec.tileCols = 2;
    spec.filters = 3;
    spec.chroma = 1;
    spec.bitDepth = 10;
    spec.pattern = Pattern::Noise;
    spec.frames = 5;
    Check(FormatTag(spec) == "64x64@30/1 br1000k g0 t2x1 f-both cmono bd10 noise n5",
          "FormatTag CBR row");
}

// The fixed test row every CSV/JSON check uses: a 64x64@30 q100 still,
// encoded in 10 ms (100 fps), decoded in 25 ms (40 fps), 1250 B out
// (300 kbps), 0.4096 MPix/s, enc/dec 0.4.
ResultRow MakeTestOkRow() {
    ResultRow row;
    row.spec.width = 64;
    row.spec.height = 64;
    row.spec.fpsNum = 30;
    row.spec.fpsDen = 1;
    row.spec.qp = 100;
    row.spec.gop = 1;
    row.spec.tileCols = 1;
    row.spec.tileRows = 1;
    row.spec.filters = 0;
    row.spec.chroma = 0;
    row.spec.bitDepth = 8;
    row.spec.pattern = Pattern::Gradient;
    row.spec.frames = 1;
    row.status = "OK";
    row.encodeMs = 10.0;
    row.encodeMsPerFrame = 10.0;
    row.encodeFps = 100.0;
    row.decodeMs = 25.0;
    row.decodeFps = 40.0;
    row.mpixPerSec = 0.4096;
    row.bytes = 1250;
    row.outKbps = 300.0;
    row.encDecRatio = 0.4;
    return row;
}

void TestCsvJson() {
    Check(FormatCsvHeader() ==
              "status,tag,width,height,fps_num,fps_den,quality_kind,quality_value,gop,"
              "tile_cols,tile_rows,filters,chroma,bit_depth,pattern,frames,encode_ms,"
              "encode_ms_per_frame,encode_fps,decode_ms,decode_fps,mpix_per_sec,keyframe_ms,"
              "p_frame_ms,bytes,out_kbps,target_kbps,kbps_ratio,enc_dec_ratio,detail",
          "FormatCsvHeader exact column order");
    Check(FormatCsvRow(MakeTestOkRow()) ==
              "OK,64x64@30/1 q100 g1 t1x1 f-off c420 bd8 gradient n1,64,64,30,1,qp,100,1,1,1,"
              "off,420,8,gradient,1,10.000,10.0000,100.000,25.000,40.000,0.4096,0.000,0.000,"
              "1250,300.0,0.0,0.0000,0.4000,",
          "FormatCsvRow exact fields");
    ResultRow rejected = MakeTestOkRow();
    rejected.status = "REJECTED";
    rejected.detail = "refused, tiles need multiples of 64";
    rejected.encodeMs = 0;
    rejected.encodeMsPerFrame = 0;
    rejected.encodeFps = 0;
    rejected.decodeMs = 0;
    rejected.decodeFps = 0;
    rejected.mpixPerSec = 0;
    rejected.bytes = 0;
    rejected.outKbps = 0;
    rejected.encDecRatio = 0;
    Check(FormatCsvRow(rejected) ==
              "REJECTED,64x64@30/1 q100 g1 t1x1 f-off c420 bd8 gradient n1,64,64,30,1,qp,100,1,"
              "1,1,off,420,8,gradient,1,0.000,0.0000,0.000,0.000,0.000,0.0000,0.000,0.000,0,0.0,"
              "0.0,0.0000,0.0000,\"refused, tiles need multiples of 64\"",
          "FormatCsvRow escapes a comma in the detail");
    Check(FormatJson({MakeTestOkRow()}) ==
              "[\n"
              "  {\n"
              "    \"status\": \"OK\",\n"
              "    \"tag\": \"64x64@30/1 q100 g1 t1x1 f-off c420 bd8 gradient n1\",\n"
              "    \"width\": 64,\n"
              "    \"height\": 64,\n"
              "    \"fps_num\": 30,\n"
              "    \"fps_den\": 1,\n"
              "    \"quality_kind\": \"qp\",\n"
              "    \"quality_value\": 100,\n"
              "    \"gop\": 1,\n"
              "    \"tile_cols\": 1,\n"
              "    \"tile_rows\": 1,\n"
              "    \"filters\": \"off\",\n"
              "    \"chroma\": \"420\",\n"
              "    \"bit_depth\": 8,\n"
              "    \"pattern\": \"gradient\",\n"
              "    \"frames\": 1,\n"
              "    \"encode_ms\": 10.000,\n"
              "    \"encode_ms_per_frame\": 10.0000,\n"
              "    \"encode_fps\": 100.000,\n"
              "    \"decode_ms\": 25.000,\n"
              "    \"decode_fps\": 40.000,\n"
              "    \"mpix_per_sec\": 0.4096,\n"
              "    \"keyframe_ms\": 0.000,\n"
              "    \"p_frame_ms\": 0.000,\n"
              "    \"bytes\": 1250,\n"
              "    \"out_kbps\": 300.0,\n"
              "    \"target_kbps\": 0.0,\n"
              "    \"kbps_ratio\": 0.0000,\n"
              "    \"enc_dec_ratio\": 0.4000,\n"
              "    \"detail\": \"\"\n"
              "  }\n"
              "]\n",
          "FormatJson exact object");
    Check(FormatJson({}) == "[]\n", "FormatJson empty input");
}

void TestRankAndLine() {
    // Rank: OK rows by encode fps ascending, then non-OK rows in input order.
    ResultRow a = MakeTestOkRow();
    a.encodeFps = 10.0;
    ResultRow b = MakeTestOkRow();
    b.encodeFps = 5.0;
    ResultRow c = MakeTestOkRow();
    c.encodeFps = 20.0;
    ResultRow d = MakeTestOkRow();
    d.status = "REJECTED";
    d.detail = "x";
    std::vector<ResultRow> in = {a, d, b, c};
    const std::vector<ResultRow> ranked = RankForOptimization(in);
    Check(ranked.size() == 4 && ranked[0].encodeFps == 5.0 && ranked[1].encodeFps == 10.0 &&
              ranked[2].encodeFps == 20.0 && ranked[3].status == "REJECTED",
          "RankForOptimization: slowest OK first, non-OK last");
    Check(in.size() == 4 && in[0].encodeFps == 10.0 && in[1].status == "REJECTED",
          "RankForOptimization does not mutate the input");
    Check(FormatResultLine(MakeTestOkRow()) ==
              "[OK] 64x64@30/1 q100 g1 t1x1 f-off c420 bd8 gradient n1 | enc 10.000 ms/frame | "
              "100.00 fps | dec 40.00 fps | 0.4096 MPix/s | out 300.0 kbps | tgt 0.0 kbps | "
              "enc/dec x0.400",
          "FormatResultLine OK row");
    ResultRow gopRow = MakeTestOkRow();
    gopRow.spec.gop = 4;
    gopRow.keyframeMs = 12.0;
    gopRow.pFrameMs = 3.0;
    Check(FormatResultLine(gopRow) ==
              "[OK] 64x64@30/1 q100 g4 t1x1 f-off c420 bd8 gradient n1 | enc 10.000 ms/frame | "
              "100.00 fps | dec 40.00 fps | 0.4096 MPix/s | out 300.0 kbps | tgt 0.0 kbps | "
              "enc/dec x0.400 | kf 12.000 ms / p 3.000 ms",
          "FormatResultLine gop>1 adds the kf/p split");
    ResultRow rejected = MakeTestOkRow();
    rejected.status = "REJECTED";
    rejected.detail = "refused at create";
    Check(FormatResultLine(rejected) ==
              "[REJECTED] 64x64@30/1 q100 g1 t1x1 f-off c420 bd8 gradient n1 | refused at create",
          "FormatResultLine REJECTED row");
}

const Test kTests[] = {
    {"ParseList", TestParseList},
    {"ParseFps", TestParseFps},
    {"ParseDims", TestParseDims},
    {"ParseEnums", TestParseEnums},
    {"ExpandBasics", TestExpandBasics},
    {"ExpandSemantics", TestExpandSemantics},
    {"ParseTiles", TestParseTiles},
    {"ToCfgView", TestToCfgView},
    {"SynthesizeFrame8", TestSynthesizeFrame8},
    {"SynthesizeFrame10", TestSynthesizeFrame10},
    {"Math", TestMath},
    {"FormatTag", TestFormatTag},
    {"CsvJson", TestCsvJson},
    {"RankAndLine", TestRankAndLine},
};

}  // namespace

bool ParseList(const std::string& spec, std::vector<std::string>* out) {
    out->clear();
    if (trim(spec).empty()) return false;
    std::vector<std::string> tokens;
    std::size_t start = 0;
    while (true) {
        const std::size_t comma = spec.find(',', start);
        const std::string token =
            trim(comma == std::string::npos ? spec.substr(start)
                                            : spec.substr(start, comma - start));
        if (token.empty()) return false;
        tokens.push_back(token);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    out->swap(tokens);
    return true;
}

bool ParseFps(const std::string& token, int* num, int* den) {
    long long n = 0;
    long long d = 1;
    const std::size_t slash = token.find('/');
    if (slash == std::string::npos) {
        if (!parseAllDigits(token, &n)) return false;
    } else {
        if (!parseAllDigits(token.substr(0, slash), &n)) return false;
        if (!parseAllDigits(token.substr(slash + 1), &d)) return false;
    }
    if (n < 1 || d < 1) return false;
    *num = static_cast<int>(n);
    *den = static_cast<int>(d);
    return true;
}

bool ParseDims(const std::string& token, int* w, int* h) {
    const std::size_t x = token.find('x');
    if (x == std::string::npos || x == 0 || x + 1 >= token.size()) return false;
    long long mw = 0;
    long long mh = 0;
    if (!parseAllDigits(token.substr(0, x), &mw)) return false;
    if (!parseAllDigits(token.substr(x + 1), &mh)) return false;
    if (mw < 1 || mh < 1) return false;
    *w = static_cast<int>(mw);
    *h = static_cast<int>(mh);
    return true;
}

bool ParsePattern(const std::string& token, Pattern* out) {
    if (token == "flat") {
        *out = Pattern::Flat;
    } else if (token == "gradient") {
        *out = Pattern::Gradient;
    } else if (token == "noise") {
        *out = Pattern::Noise;
    } else if (token == "edges") {
        *out = Pattern::Edges;
    } else {
        return false;
    }
    return true;
}

bool ParseFilter(const std::string& token, int* out) {
    if (token == "off") {
        *out = 0;
    } else if (token == "deblock") {
        *out = 1;
    } else if (token == "cdef") {
        *out = 2;
    } else if (token == "both") {
        *out = 3;
    } else {
        return false;
    }
    return true;
}

bool ParseChroma(const std::string& token, int* out) {
    if (token == "420") {
        *out = 0;
    } else if (token == "mono") {
        *out = 1;
    } else {
        return false;
    }
    return true;
}

bool ParseTiles(const std::string& token, int* cols, int* rows) {
    int c = 0;
    int r = 0;
    if (!ParseDims(token, &c, &r)) return false;
    auto okCount = [](int n) { return n >= 1 && n <= 128 && (n & (n - 1)) == 0; };
    if (!okCount(c) || !okCount(r)) return false;
    *cols = c;
    *rows = r;
    return true;
}

CfgView ToCfgView(const ConfigSpec& spec) {
    CfgView v;
    v.width = spec.width;
    v.height = spec.height;
    v.fps_num = spec.fpsNum;
    v.fps_den = spec.fpsDen;
    v.bitrate = spec.bitrate;
    v.qp = spec.qp;
    v.gop_size = spec.gop;
    v.chroma = spec.chroma;
    v.bit_depth = spec.bitDepth;
    v.level = 0;
    v.max_width = 0;
    v.max_height = 0;
    v.tile_cols_log2 = log2OfCount(spec.tileCols);
    v.tile_rows_log2 = log2OfCount(spec.tileRows);
    v.deblock = (spec.filters == 1 || spec.filters == 3) ? 1 : 0;
    v.cdef = (spec.filters == 2 || spec.filters == 3) ? 1 : 0;
    v.min_qp_allowed = 0;
    v.max_qp_allowed = 0;
    return v;
}

namespace {

// Appends the inner-axis product (gop, tiles, filters, chroma, bitDepth,
// pattern) for one fixed (resolution, fps, quality) base. base is copied per
// row, so mutating it here is safe.
void appendInnerRows(std::vector<ConfigSpec>* rows, const ExpandInput& in, ConfigSpec base) {
    for (int gop : in.gop) {
        base.gop = gop;
        base.frames = (gop == 1) ? 1 : in.frames;
        for (const auto& tile : in.tiles) {
            base.tileCols = tile.first;
            base.tileRows = tile.second;
            for (int filters : in.filters) {
                base.filters = filters;
                for (int chroma : in.chroma) {
                    base.chroma = chroma;
                    for (int bitDepth : in.bitDepth) {
                        base.bitDepth = bitDepth;
                        for (Pattern pattern : in.pattern) {
                            base.pattern = pattern;
                            rows->push_back(base);
                        }
                    }
                }
            }
        }
    }
}

}  // namespace

std::vector<ConfigSpec> ExpandMatrix(const ExpandInput& in) {
    std::vector<ConfigSpec> rows;
    for (const auto& res : in.resolutions) {
        for (const auto& fps : in.fps) {
            ConfigSpec base;
            base.width = res.first;
            base.height = res.second;
            base.fpsNum = fps.first;
            base.fpsDen = fps.second;
            // Quality: all fixed-qp rows, then all CBR rows.
            for (int qp : in.qp) {
                base.qp = qp;
                base.bitrate = 0;
                base.bitrateRow = false;
                appendInnerRows(&rows, in, base);
            }
            for (long long bitrate : in.bitrate) {
                base.qp = 100;
                base.bitrate = static_cast<int>(bitrate);
                base.bitrateRow = true;
                appendInnerRows(&rows, in, base);
            }
        }
    }
    return rows;
}

void SynthesizeFrame(Pattern pattern, int width, int height, int bitDepth, int frameIndex,
                     std::vector<std::uint8_t>* y, std::vector<std::uint8_t>* u,
                     std::vector<std::uint8_t>* v) {
    const std::size_t bytesPer = (bitDepth == 10) ? 2 : 1;
    y->assign(static_cast<std::size_t>(width) * height * bytesPer, 0);
    for (int yy = 0; yy < height; ++yy) {
        for (int xx = 0; xx < width; ++xx) {
            setSample(y, xx, yy, width, bitDepth, patternLuma8(pattern, xx, yy, frameIndex));
        }
    }
    if (u != nullptr && v != nullptr) {
        const int cw = width / 2;
        const int ch = height / 2;
        u->assign(static_cast<std::size_t>(cw) * ch * bytesPer, 0);
        v->assign(static_cast<std::size_t>(cw) * ch * bytesPer, 0);
        for (int cy = 0; cy < ch; ++cy) {
            for (int cx = 0; cx < cw; ++cx) {
                const std::uint8_t val = patternChroma8(pattern, cx, cy, frameIndex);
                setSample(u, cx, cy, cw, bitDepth, val);
                setSample(v, cx, cy, cw, bitDepth, val);
            }
        }
    }
}

double MedianOf(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    const std::size_t n = samples.size();
    if (n % 2 == 1) return samples[n / 2];
    return 0.5 * (samples[n / 2 - 1] + samples[n / 2]);
}

double KbpsFromBytes(long long bytes, int frames, int fpsNum, int fpsDen) {
    const double durationSec = static_cast<double>(frames) * fpsDen / fpsNum;
    return static_cast<double>(bytes) * 8.0 / durationSec / 1000.0;
}

namespace {

const char* patternName(Pattern p) {
    switch (p) {
        case Pattern::Flat:
            return "flat";
        case Pattern::Gradient:
            return "gradient";
        case Pattern::Noise:
            return "noise";
        case Pattern::Edges:
            return "edges";
    }
    return "gradient";
}

const char* filterName(int f) {
    switch (f) {
        case 0:
            return "off";
        case 1:
            return "deblock";
        case 2:
            return "cdef";
        case 3:
            return "both";
    }
    return "off";
}

const char* chromaName(int c) { return c == 1 ? "mono" : "420"; }

// Appends one fixed-precision double to a string.
void appendFixed(std::string* s, double v, const char* fmt) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), fmt, v);
    *s += buf;
}

// CSV field escaping: quote + double the quotes when the field holds a
// comma, quote, CR or LF.
std::string csvField(const std::string& v) {
    if (v.find_first_of(",\"\r\n") == std::string::npos) return v;
    std::string out = "\"";
    for (char c : v) {
        if (c == '"') {
            out += "\"\"";
        } else {
            out += c;
        }
    }
    out += "\"";
    return out;
}

// JSON string-body escaping (quotes, backslash, control characters).
std::string jsonEscaped(const std::string& v) {
    std::string out;
    for (char c : v) {
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

}  // namespace

std::string FormatTag(const ConfigSpec& spec) {
    std::string tag =
        std::to_string(spec.width) + "x" + std::to_string(spec.height) + "@" +
        std::to_string(spec.fpsNum) + "/" + std::to_string(spec.fpsDen) + " ";
    if (spec.bitrateRow) {
        tag += "br" + std::to_string(spec.bitrate / 1000) + "k ";
    } else {
        tag += "q" + std::to_string(spec.qp) + " ";
    }
    tag += "g" + std::to_string(spec.gop) + " ";
    tag += "t" + std::to_string(spec.tileCols) + "x" + std::to_string(spec.tileRows) + " ";
    tag += std::string("f-") + filterName(spec.filters) + " ";
    tag += std::string("c") + chromaName(spec.chroma) + " ";
    tag += "bd" + std::to_string(spec.bitDepth) + " ";
    tag += std::string(patternName(spec.pattern)) + " ";
    tag += "n" + std::to_string(spec.frames);
    return tag;
}

std::string FormatCsvHeader() {
    return "status,tag,width,height,fps_num,fps_den,quality_kind,quality_value,gop,"
           "tile_cols,tile_rows,filters,chroma,bit_depth,pattern,frames,encode_ms,"
           "encode_ms_per_frame,encode_fps,decode_ms,decode_fps,mpix_per_sec,keyframe_ms,"
           "p_frame_ms,bytes,out_kbps,target_kbps,kbps_ratio,enc_dec_ratio,detail";
}

std::string FormatCsvRow(const ResultRow& row) {
    const ConfigSpec& spec = row.spec;
    std::string s;
    s += row.status;
    s += ",";
    s += csvField(FormatTag(spec));
    s += "," + std::to_string(spec.width);
    s += "," + std::to_string(spec.height);
    s += "," + std::to_string(spec.fpsNum);
    s += "," + std::to_string(spec.fpsDen);
    s += ",";
    s += spec.bitrateRow ? "cbr" : "qp";
    s += "," + std::to_string(spec.bitrateRow ? spec.bitrate : spec.qp);
    s += "," + std::to_string(spec.gop);
    s += "," + std::to_string(spec.tileCols);
    s += "," + std::to_string(spec.tileRows);
    s += "," + std::string(filterName(spec.filters));
    s += "," + std::string(chromaName(spec.chroma));
    s += "," + std::to_string(spec.bitDepth);
    s += "," + std::string(patternName(spec.pattern));
    s += "," + std::to_string(spec.frames);
    s += ",";
    appendFixed(&s, row.encodeMs, "%.3f");
    s += ",";
    appendFixed(&s, row.encodeMsPerFrame, "%.4f");
    s += ",";
    appendFixed(&s, row.encodeFps, "%.3f");
    s += ",";
    appendFixed(&s, row.decodeMs, "%.3f");
    s += ",";
    appendFixed(&s, row.decodeFps, "%.3f");
    s += ",";
    appendFixed(&s, row.mpixPerSec, "%.4f");
    s += ",";
    appendFixed(&s, row.keyframeMs, "%.3f");
    s += ",";
    appendFixed(&s, row.pFrameMs, "%.3f");
    s += "," + std::to_string(row.bytes);
    s += ",";
    appendFixed(&s, row.outKbps, "%.1f");
    s += ",";
    appendFixed(&s, row.targetKbps, "%.1f");
    s += ",";
    appendFixed(&s, row.kbpsRatio, "%.4f");
    s += ",";
    appendFixed(&s, row.encDecRatio, "%.4f");
    s += ",";
    s += csvField(row.detail);
    return s;
}

std::string FormatJson(const std::vector<ResultRow>& rows) {
    if (rows.empty()) return "[]\n";
    std::string s = "[\n";
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const ResultRow& row = rows[i];
        const ConfigSpec& spec = row.spec;
        s += "  {\n";
        s += "    \"status\": \"" + jsonEscaped(row.status) + "\",\n";
        s += "    \"tag\": \"" + jsonEscaped(FormatTag(spec)) + "\",\n";
        s += "    \"width\": " + std::to_string(spec.width) + ",\n";
        s += "    \"height\": " + std::to_string(spec.height) + ",\n";
        s += "    \"fps_num\": " + std::to_string(spec.fpsNum) + ",\n";
        s += "    \"fps_den\": " + std::to_string(spec.fpsDen) + ",\n";
        s += "    \"quality_kind\": \"" + std::string(spec.bitrateRow ? "cbr" : "qp") + "\",\n";
        s += "    \"quality_value\": " +
             std::to_string(spec.bitrateRow ? spec.bitrate : spec.qp) + ",\n";
        s += "    \"gop\": " + std::to_string(spec.gop) + ",\n";
        s += "    \"tile_cols\": " + std::to_string(spec.tileCols) + ",\n";
        s += "    \"tile_rows\": " + std::to_string(spec.tileRows) + ",\n";
        s += "    \"filters\": \"" + std::string(filterName(spec.filters)) + "\",\n";
        s += "    \"chroma\": \"" + std::string(chromaName(spec.chroma)) + "\",\n";
        s += "    \"bit_depth\": " + std::to_string(spec.bitDepth) + ",\n";
        s += "    \"pattern\": \"" + std::string(patternName(spec.pattern)) + "\",\n";
        s += "    \"frames\": " + std::to_string(spec.frames) + ",\n";
        s += "    \"encode_ms\": ";
        appendFixed(&s, row.encodeMs, "%.3f");
        s += ",\n";
        s += "    \"encode_ms_per_frame\": ";
        appendFixed(&s, row.encodeMsPerFrame, "%.4f");
        s += ",\n";
        s += "    \"encode_fps\": ";
        appendFixed(&s, row.encodeFps, "%.3f");
        s += ",\n";
        s += "    \"decode_ms\": ";
        appendFixed(&s, row.decodeMs, "%.3f");
        s += ",\n";
        s += "    \"decode_fps\": ";
        appendFixed(&s, row.decodeFps, "%.3f");
        s += ",\n";
        s += "    \"mpix_per_sec\": ";
        appendFixed(&s, row.mpixPerSec, "%.4f");
        s += ",\n";
        s += "    \"keyframe_ms\": ";
        appendFixed(&s, row.keyframeMs, "%.3f");
        s += ",\n";
        s += "    \"p_frame_ms\": ";
        appendFixed(&s, row.pFrameMs, "%.3f");
        s += ",\n";
        s += "    \"bytes\": " + std::to_string(row.bytes) + ",\n";
        s += "    \"out_kbps\": ";
        appendFixed(&s, row.outKbps, "%.1f");
        s += ",\n";
        s += "    \"target_kbps\": ";
        appendFixed(&s, row.targetKbps, "%.1f");
        s += ",\n";
        s += "    \"kbps_ratio\": ";
        appendFixed(&s, row.kbpsRatio, "%.4f");
        s += ",\n";
        s += "    \"enc_dec_ratio\": ";
        appendFixed(&s, row.encDecRatio, "%.4f");
        s += ",\n";
        s += "    \"detail\": \"" + jsonEscaped(row.detail) + "\"\n";
        s += (i + 1 < rows.size()) ? "  },\n" : "  }\n";
    }
    s += "]\n";
    return s;
}

std::vector<ResultRow> RankForOptimization(const std::vector<ResultRow>& rows) {
    std::vector<ResultRow> ok;
    std::vector<ResultRow> other;
    for (const ResultRow& row : rows) {
        if (row.status == "OK") {
            ok.push_back(row);
        } else {
            other.push_back(row);
        }
    }
    std::stable_sort(ok.begin(), ok.end(),
                     [](const ResultRow& a, const ResultRow& b) { return a.encodeFps < b.encodeFps; });
    ok.insert(ok.end(), other.begin(), other.end());
    return ok;
}

std::string FormatResultLine(const ResultRow& row) {
    if (row.status != "OK") {
        return "[" + row.status + "] " + FormatTag(row.spec) + " | " + row.detail;
    }
    std::string s = "[OK] " + FormatTag(row.spec);
    s += " | enc ";
    appendFixed(&s, row.encodeMsPerFrame, "%.3f");
    s += " ms/frame | ";
    appendFixed(&s, row.encodeFps, "%.2f");
    s += " fps | dec ";
    appendFixed(&s, row.decodeFps, "%.2f");
    s += " fps | ";
    appendFixed(&s, row.mpixPerSec, "%.4f");
    s += " MPix/s | out ";
    appendFixed(&s, row.outKbps, "%.1f");
    s += " kbps | tgt ";
    appendFixed(&s, row.targetKbps, "%.1f");
    s += " kbps | enc/dec x";
    appendFixed(&s, row.encDecRatio, "%.3f");
    if (row.spec.gop > 1) {
        s += " | kf ";
        appendFixed(&s, row.keyframeMs, "%.3f");
        s += " ms / p ";
        appendFixed(&s, row.pFrameMs, "%.3f");
        s += " ms";
    }
    return s;
}

int RunSelftest() {
    for (const Test& t : kTests) {
        std::printf("-- %s --\n", t.name);
        t.fn();
    }
    std::printf("selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

}  // namespace bm
