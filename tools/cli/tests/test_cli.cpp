// P4-8: CLI + C ABI tests.
//   - y4m header parse grid (valid tags, 8-bit and C420p10, interlace/
//     bit-depth/chroma/unknown rejections, missing fields, bad values);
//   - y4m frame reader (frames, mono, 10-bit LE samples, truncation, garbage,
//     header-only);
//   - IVF header bytes (32-byte DKIF/AV01 stream header + 12-byte frame
//     header, little-endian fields, frame-count patch);
//   - Av1GpuEnc C ABI contract (create/send/receive/recon/destroy, refusals);
//   - CLI end-to-end: 64x64 4:2:0 q100 == structural_keyframe_color32.obu,
//     64x64 mono q100 == structural_keyframe_d64.obu, .ivf container bytes,
//     --recon == the committed CS4 F0 recon (first 6,144 B of
//     inter_search64_ifs_recon.raw), --bench, --version;
//   - P4-10 10-bit: 128x128 4:2:0 C420p10 == structural_keyframe_10bit_128.obu
//     + keyframe_10bit_128_recon.raw (16-bit LE recon);
//   - bad-input exit codes: 2 usage, 3 input, 4 encode, 5 write.
#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include <cusv1/av1_gpu_enc.h>
#include <cuda.h>

#include "cli.h"
#include "gpurt.h"
#include "gpu_intra64.h"
#include "ivf_writer.h"
#include "y4m_reader.h"

namespace {

bool readFile(const std::string& path, std::vector<std::uint8_t>* out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out->assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return true;
}

void writeFile(const std::string& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.good());
    if (!bytes.empty())
        out.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
    out.flush();
    REQUIRE(out.good());
}

std::filesystem::path testDir() {
    // Scratch lives under the build tree: on this host a sandboxed test
    // process may be denied writes outside the workspace, and build/ is
    // already untracked scratch. Individual files are removed per test.
    const std::filesystem::path dir = std::filesystem::path(REPO_ROOT) / "build" / "cli_test_tmp";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        std::fprintf(stderr, "testDir: dir=[%s] ec=%d %s\n", dir.string().c_str(), ec.value(),
                     ec.message().c_str());
        std::filesystem::create_directories(dir);
    }
    return dir;
}

int runCli(const std::vector<std::string>& args) {
    std::vector<std::string> store = args;
    std::vector<char*> argv;
    for (auto& s : store) argv.push_back(&s[0]);
    argv.push_back(nullptr);
    return cli::cliMain((int)args.size(), argv.data());
}

// The CS4 S=32 (64x64 4:2:0) fixture used by the color keyframe artifacts:
// Y[y<32] = x+y+1, else 0; U[y<16] = 2*(x+y+2), else 0; V = 255-U.
std::vector<std::uint8_t> cs4Y() {
    std::vector<std::uint8_t> y(64 * 64);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y[(std::size_t)r * 64 + c] = (r < 32) ? (std::uint8_t)(c + r + 1) : 0;
    return y;
}
std::vector<std::uint8_t> cs4U() {
    std::vector<std::uint8_t> u(32 * 32);
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) u[(std::size_t)r * 32 + c] = (r < 16) ? (std::uint8_t)(2 * (c + r + 2)) : 0;
    return u;
}
std::vector<std::uint8_t> cs4V() {
    std::vector<std::uint8_t> v = cs4U();
    for (auto& x : v) x = (std::uint8_t)(255 - x);
    return v;
}

// The FS5b 64x64 mono fixture (the d64 artifact): Y[y<32] = 4*(x+y+1), else 0.
std::vector<std::uint8_t> d64Y() {
    std::vector<std::uint8_t> y(64 * 64);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c)
            y[(std::size_t)r * 64 + c] = (r < 32) ? (std::uint8_t)(4 * (c + r + 1)) : 0;
    return y;
}

std::vector<std::uint8_t> makeY4m420(const std::string& header, const std::vector<std::vector<std::uint8_t>>& ys,
                                     const std::vector<std::vector<std::uint8_t>>& us,
                                     const std::vector<std::vector<std::uint8_t>>& vs) {
    std::vector<std::uint8_t> out(header.begin(), header.end());
    out.push_back('\n');
    for (std::size_t i = 0; i < ys.size(); ++i) {
        const char marker[] = "FRAME\n";
        out.insert(out.end(), marker, marker + 6);
        out.insert(out.end(), ys[i].begin(), ys[i].end());
        out.insert(out.end(), us[i].begin(), us[i].end());
        out.insert(out.end(), vs[i].begin(), vs[i].end());
    }
    return out;
}

std::vector<std::uint8_t> makeY4mMono(const std::string& header,
                                      const std::vector<std::vector<std::uint8_t>>& ys) {
    std::vector<std::uint8_t> out(header.begin(), header.end());
    out.push_back('\n');
    for (const auto& y : ys) {
        const char marker[] = "FRAME\n";
        out.insert(out.end(), marker, marker + 6);
        out.insert(out.end(), y.begin(), y.end());
    }
    return out;
}

std::vector<std::uint8_t> makeY4m444(const std::string& header,
                                     const std::vector<std::vector<std::uint8_t>>& ys,
                                     const std::vector<std::vector<std::uint8_t>>& us,
                                     const std::vector<std::vector<std::uint8_t>>& vs) {
    std::vector<std::uint8_t> out(header.begin(), header.end());
    out.push_back('\n');
    for (std::size_t i = 0; i < ys.size(); ++i) {
        const char marker[] = "FRAME\n";
        out.insert(out.end(), marker, marker + 6);
        out.insert(out.end(), ys[i].begin(), ys[i].end());
        out.insert(out.end(), us[i].begin(), us[i].end());
        out.insert(out.end(), vs[i].begin(), vs[i].end());
    }
    return out;
}

const std::string kRepo = REPO_ROOT;

std::vector<std::uint8_t> fixtureY4m420() {
    return makeY4m420("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420", {cs4Y()}, {cs4U()}, {cs4V()});
}
std::vector<std::uint8_t> fixtureY4mMono() {
    return makeY4mMono("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 Cmono", {d64Y()});
}

// P4-3 grid fixture: Y = (3x + 5y + 11) & 0xff; U = (7x + 3y + 29) & 0xff;
// V = 255 - U (the same formula as the l6 generic-walk test and the
// tools/conformance_matrix.ps1 rows).
std::vector<std::uint8_t> gridY(int w, int h) {
    std::vector<std::uint8_t> y((std::size_t)w * h);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) y[(std::size_t)r * w + c] = (std::uint8_t)((c * 3 + r * 5 + 11) & 0xff);
    return y;
}
std::vector<std::uint8_t> gridU(int w, int h) {
    std::vector<std::uint8_t> u((std::size_t)w * h);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) u[(std::size_t)r * w + c] = (std::uint8_t)((c * 7 + r * 3 + 29) & 0xff);
    return u;
}
std::vector<std::uint8_t> gridV(const std::vector<std::uint8_t>& u) {
    std::vector<std::uint8_t> v = u;
    for (auto& x : v) x = (std::uint8_t)(255 - x);
    return v;
}
std::vector<std::uint8_t> fixtureGridY4m420(int w, int h) {
    const std::string hdr = "YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                            " F30:1 Ip A1:1 C420";
    const std::vector<std::uint8_t> u = gridU(w / 2, h / 2);
    return makeY4m420(hdr, {gridY(w, h)}, {u}, {gridV(u)});
}
std::vector<std::uint8_t> fixtureGridY4mMono(int w, int h) {
    const std::string hdr = "YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                            " F30:1 Ip A1:1 Cmono";
    return makeY4mMono(hdr, {gridY(w, h)});
}

// P4-10a 10-bit fixture: w x h 4:2:0 yuv420p10le (2 bytes/sample LE).
// Y[r][c] = (7c + 11r + 64) & 1023, U = (13c + 5r + 200) & 1023, V = 1023 - U
// (same formula as structural_keyframe_10bit_128.obu and
// keyframe_10bit_128_recon.raw).
void appendLe16(std::vector<std::uint8_t>* out, std::uint16_t s) {
    out->push_back((std::uint8_t)(s & 0xff));
    out->push_back((std::uint8_t)(s >> 8));
}
std::vector<std::uint8_t> hbdRaw420p10(int w, int h) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve((std::size_t)w * h * 2 + 2 * (std::size_t)(w / 2) * (h / 2) * 2);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            appendLe16(&bytes, (std::uint16_t)((c * 7 + r * 11 + 64) & 1023));
    for (int r = 0; r < h / 2; ++r)
        for (int c = 0; c < w / 2; ++c)
            appendLe16(&bytes, (std::uint16_t)((c * 13 + r * 5 + 200) & 1023));
    for (int r = 0; r < h / 2; ++r)
        for (int c = 0; c < w / 2; ++c)
            appendLe16(&bytes, (std::uint16_t)(1023 - ((c * 13 + r * 5 + 200) & 1023)));
    return bytes;
}
std::vector<std::uint8_t> hbdY4m420p10(int w, int h) {
    const std::string hdr = "YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                             " F30:1 Ip A1:1 C420p10\nFRAME\n";
    std::vector<std::uint8_t> bytes(hdr.begin(), hdr.end());
    const std::vector<std::uint8_t> raw = hbdRaw420p10(w, h);
    bytes.insert(bytes.end(), raw.begin(), raw.end());
    return bytes;
}
std::vector<std::uint8_t> noisyHbdY4m420p10(int w, int h, int frames = 1) {
    std::vector<std::uint8_t> bytes;
    const std::string hdr = "YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                             " F30:1 Ip A1:1 C420p10\n";
    bytes.insert(bytes.end(), hdr.begin(), hdr.end());
    for (int f = 0; f < frames; ++f) {
        const std::string marker = "FRAME\n";
        bytes.insert(bytes.end(), marker.begin(), marker.end());
        std::uint32_t s = 123456789u + static_cast<std::uint32_t>(f) * 7919u;
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c) {
                s = s * 1664525u + 1013904223u;
                const std::uint16_t val = static_cast<std::uint16_t>(
                    ((((s >> 16) & 0x7u) + (c * 3 + r * 5 + f * 7 + 11)) & 0xff) * 4 +
                    ((c + r) & 3));
                appendLe16(&bytes, static_cast<std::uint16_t>(val & 0x3FF));
            }
        const std::uint32_t sU = s;
        for (int r = 0; r < h / 2; ++r)
            for (int c = 0; c < w / 2; ++c) {
                s = s * 1664525u + 1013904223u;
                const std::uint16_t uv = static_cast<std::uint16_t>(
                    ((((s >> 16) & 0x7u) + (c * 7 + r * 3 + f * 5 + 29)) & 0xff) * 4);
                appendLe16(&bytes, static_cast<std::uint16_t>(uv & 0x3FF));
            }
        s = sU;
        for (int r = 0; r < h / 2; ++r)
            for (int c = 0; c < w / 2; ++c) {
                s = s * 1664525u + 1013904223u;
                const std::uint16_t uv = static_cast<std::uint16_t>(
                    ((((s >> 16) & 0x7u) + (c * 7 + r * 3 + f * 5 + 29)) & 0xff) * 4);
                appendLe16(&bytes, static_cast<std::uint16_t>((1023 - uv) & 0x3FF));
            }
    }
    return bytes;
}

// Checkpoint 1 10-bit 4:4:4 fixture: w x h yuv444p10le (2 bytes/sample LE,
// full-size U and V planes). Y = (7c + 11r + 64) & 1023,
// U = (13c + 5r + 200) & 1023, V = 1023 - U.
std::vector<std::uint8_t> hbdRaw444p10(int w, int h) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve((std::size_t)w * h * 3 * 2);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            appendLe16(&bytes, (std::uint16_t)((c * 7 + r * 11 + 64) & 1023));
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            appendLe16(&bytes, (std::uint16_t)((c * 13 + r * 5 + 200) & 1023));
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            appendLe16(&bytes, (std::uint16_t)(1023 - ((c * 13 + r * 5 + 200) & 1023)));
    return bytes;
}
std::vector<std::uint8_t> hbdY4m444p10(int w, int h, int frames = 1) {
    const std::string hdr = "YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                             " F30:1 Ip A1:1 C444p10\n";
    std::vector<std::uint8_t> bytes(hdr.begin(), hdr.end());
    const std::vector<std::uint8_t> raw = hbdRaw444p10(w, h);
    for (int f = 0; f < frames; ++f) {
        const char marker[] = "FRAME\n";
        bytes.insert(bytes.end(), marker, marker + 6);
        bytes.insert(bytes.end(), raw.begin(), raw.end());
    }
    return bytes;
}

}  // namespace

TEST_CASE("B2: av1_gpu_enc_create precompiles GPU64 kernels into the PTX cache") {
    if (!pipeline::gpuIntra64x64Compiled()) {
        MESSAGE("SKIP: AV1_ENABLE_GPU_64X64 not compiled");
        return;
    }
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    const std::size_t before = gpurt::ptxCacheSize();
    Av1GpuCfg cfg{};
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_MONO;
    cfg.bit_depth = 8;
    cfg.use_gpu_64x64 = 1;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    av1_gpu_enc_destroy(enc);
    const std::size_t after = gpurt::ptxCacheSize();
    CHECK(after == before + 5);

    // A second session reuses the warmed process cache; no extra PTX entries.
    Av1GpuEnc* enc2 = av1_gpu_enc_create(&cfg);
    REQUIRE(enc2 != nullptr);
    av1_gpu_enc_destroy(enc2);
    CHECK(gpurt::ptxCacheSize() == after);
}

// ---------------------------------------------------------------------------
// y4m header parser grid.
// ---------------------------------------------------------------------------
TEST_CASE("P4-8: y4m header parse grid") {
    struct Good {
        const char* line;
        int w, h, fn, fd, chroma, bd;
    };
    static const Good good[] = {
        {"YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420", 64, 64, 30, 1, 0, 8},
        {"YUV4MPEG2 W64 H64 F30:1 C420jpeg", 64, 64, 30, 1, 0, 8},
        {"YUV4MPEG2 W64 H64 F30:1 C420mpeg2", 64, 64, 30, 1, 0, 8},
        {"YUV4MPEG2 W64 H64 F30:1 C420paldv", 64, 64, 30, 1, 0, 8},
        {"YUV4MPEG2 W64 H64 F30:1 Cmono", 64, 64, 30, 1, 1, 8},
        {"YUV4MPEG2 W64 H64 F24000:1001", 64, 64, 24000, 1001, 0, 8},  // default C420
        {"YUV4MPEG2 W128 H64 F60:1 Ip C420 Xvendor=abc", 128, 64, 60, 1, 0, 8},
        {"YUV4MPEG2 A1:1 Cmono W176 H144 F25:1", 176, 144, 25, 1, 1, 8},
        {"YUV4MPEG2 W63 H63 F30:1 Cmono", 63, 63, 30, 1, 1, 8},  // mono odd dims legal
        {"YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420p10", 128, 128, 30, 1, 0, 10},
{"YUV4MPEG2 W64 H64 F30:1 Cmono10", 64, 64, 30, 1, 1, 10},
        {"YUV4MPEG2 W64 H64 F30:1 C444", 64, 64, 30, 1, 2, 8},
        {"YUV4MPEG2 W64 H64 F30:1 C444p10", 64, 64, 30, 1, 2, 10},
        {"YUV4MPEG2 W64 H64 F30:1 C422", 64, 64, 30, 1, 3, 8},
        {"YUV4MPEG2 W64 H64 F30:1 C422p10", 64, 64, 30, 1, 3, 10},
        {"YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420p12", 128, 128, 30, 1, 0, 12},
        {"YUV4MPEG2 W64 H64 F30:1 Cmono12", 64, 64, 30, 1, 1, 12},
    };
    for (const Good& g : good) {
        CAPTURE(g.line);
        const cli::Y4mParseResult r = cli::parseY4mHeader(g.line);
        REQUIRE(r.ok());
        CHECK_EQ(r.info.width, g.w);
        CHECK_EQ(r.info.height, g.h);
        CHECK_EQ(r.info.fpsNum, g.fn);
        CHECK_EQ(r.info.fpsDen, g.fd);
        CHECK_EQ(r.info.chroma, g.chroma);
        CHECK_EQ(r.info.bitDepth, g.bd);
    }
    // Trailing newline / CRLF accepted.
    CHECK(cli::parseY4mHeader("YUV4MPEG2 W64 H64 F30:1 C420\n").ok());
    CHECK(cli::parseY4mHeader("YUV4MPEG2 W64 H64 F30:1 C420\r\n").ok());

    struct Bad {
        const char* line;
        cli::Y4mError want;
    };
    static const Bad bad[] = {
        {"", cli::Y4mError::NotY4m},
        {"YUV4MPEG W64 H64 F30:1", cli::Y4mError::NotY4m},
        {"YUV4MPEG2W64 H64 F30:1", cli::Y4mError::NotY4m},
        {"YUV4MPEG2 F30:1 C420", cli::Y4mError::MissingField},         // no W/H
        {"YUV4MPEG2 W64 H64 C420", cli::Y4mError::MissingField},       // no F
        {"YUV4MPEG2 W0 H64 F30:1", cli::Y4mError::BadValue},
        {"YUV4MPEG2 Wabc H64 F30:1", cli::Y4mError::BadValue},
        {"YUV4MPEG2 W64 H-4 F30:1", cli::Y4mError::BadValue},
        {"YUV4MPEG2 W64 H64 F30", cli::Y4mError::BadValue},
        {"YUV4MPEG2 W64 H64 F30:0", cli::Y4mError::BadValue},
        {"YUV4MPEG2 W63 H64 F30:1 C420", cli::Y4mError::BadValue},     // odd 4:2:0
        {"YUV4MPEG2 W64 H64 F30:1 It", cli::Y4mError::Interlaced},
        {"YUV4MPEG2 W64 H64 F30:1 Ib", cli::Y4mError::Interlaced},
        {"YUV4MPEG2 W64 H64 F30:1 I?", cli::Y4mError::Interlaced},
        {"YUV4MPEG2 W64 H64 F30:1 C411", cli::Y4mError::UnsupportedChroma},
        {"YUV4MPEG2 W64 H64 F30:1 C420p9", cli::Y4mError::UnsupportedBitDepth},
        {"YUV4MPEG2 W64 H64 F30:1 C420p16", cli::Y4mError::UnsupportedBitDepth},
        {"YUV4MPEG2 W64 H64 F30:1 Cxyz", cli::Y4mError::UnsupportedChroma},
        {"YUV4MPEG2 W64 H64 F30:1 Z1", cli::Y4mError::UnknownTag},
        {"YUV4MPEG2 W64 H64 F30:1 X", cli::Y4mError::BadValue},  // empty vendor tag
    };
    for (const Bad& b : bad) {
        CAPTURE(b.line);
        const cli::Y4mParseResult r = cli::parseY4mHeader(b.line);
        CHECK_FALSE(r.ok());
        CHECK_EQ((int)r.error, (int)b.want);
        CHECK_FALSE(r.message.empty());
    }
}

TEST_CASE("P4-8: y4m frame reader: frames, mono, truncation, garbage") {
    // one 4:2:0 frame round-trips byte-exactly
    {
        cli::Y4mFile f;
        std::string err;
        const std::vector<std::uint8_t> bytes = fixtureY4m420();
        REQUIRE(cli::parseY4mBytes(bytes, &f, &err));
        REQUIRE(f.frames.size() == 1);
        CHECK(f.frames[0].y == cs4Y());
        CHECK(f.frames[0].u == cs4U());
        CHECK(f.frames[0].v == cs4V());
        CHECK_EQ(f.info.width, 64);
    }
    // two frames + an X-tagged header
    {
        const std::vector<std::uint8_t> bytes = makeY4m420(
            "YUV4MPEG2 W64 H64 F30:1 C420 Xfoo=bar", {cs4Y(), cs4Y()}, {cs4U(), cs4U()}, {cs4V(), cs4V()});
        cli::Y4mFile f;
        std::string err;
        REQUIRE(cli::parseY4mBytes(bytes, &f, &err));
        CHECK_EQ(f.frames.size(), 2u);
    }
    // mono frame: Y only
    {
        cli::Y4mFile f;
        std::string err;
        REQUIRE(cli::parseY4mBytes(fixtureY4mMono(), &f, &err));
        REQUIRE(f.frames.size() == 1);
        CHECK(f.frames[0].y == d64Y());
        CHECK(f.frames[0].u.empty());
        CHECK(f.frames[0].v.empty());
        CHECK_EQ(f.info.chroma, 1);
    }
    // P4-10a 10-bit 4:2:0 frame: 2 bytes/sample LE, Y 2*w*h, U/V 2*(w/2)*(h/2)
    {
        cli::Y4mFile f;
        std::string err;
        const std::vector<std::uint8_t> bytes = hbdY4m420p10(128, 128);
        REQUIRE(cli::parseY4mBytes(bytes, &f, &err));
        REQUIRE(f.frames.size() == 1);
        CHECK_EQ(f.info.bitDepth, 10);
        CHECK_EQ(f.info.chroma, 0);
        const std::vector<std::uint8_t> raw = hbdRaw420p10(128, 128);
        REQUIRE_EQ(raw.size(), 49152u);
        CHECK_EQ(f.frames[0].y.size(), 32768u);
        CHECK_EQ(f.frames[0].u.size(), 8192u);
        CHECK_EQ(f.frames[0].v.size(), 8192u);
        CHECK(f.frames[0].y == std::vector<std::uint8_t>(raw.begin(), raw.begin() + 32768));
        CHECK(f.frames[0].u == std::vector<std::uint8_t>(raw.begin() + 32768, raw.begin() + 40960));
        CHECK(f.frames[0].v == std::vector<std::uint8_t>(raw.begin() + 40960, raw.end()));
    }
    // P4-10a truncated 10-bit frame is rejected (2 bytes/sample accounting)
    {
        std::vector<std::uint8_t> bytes = hbdY4m420p10(128, 128);
        bytes.resize(bytes.size() - 1);
        cli::Y4mFile f;
        std::string err;
        CHECK_FALSE(cli::parseY4mBytes(bytes, &f, &err));
        CHECK(err.find("truncated") != std::string::npos);
    }
    // P4-10a 10-bit mono is accepted; 9-bit is refused loudly at header parse
    {
        const cli::Y4mParseResult mono = cli::parseY4mHeader("YUV4MPEG2 W64 H64 F30:1 Cmono10");
        REQUIRE(mono.ok());
        CHECK(mono.info.chroma == 1);
        CHECK(mono.info.bitDepth == 10);
        const std::string p9 = "YUV4MPEG2 W64 H64 F30:1 C420p9\n";
        cli::Y4mFile f;
        std::string err;
        CHECK_FALSE(cli::parseY4mBytes(std::vector<std::uint8_t>(p9.begin(), p9.end()), &f, &err));
        CHECK(err.find("bit depth") != std::string::npos);
        // P4-12t: the refusal names the shipped surface, not the P4-10a subset.
        CHECK(err.find("8/10/12-bit 420/422/444/mono") != std::string::npos);
        CHECK(err.find("P4-10a") == std::string::npos);
    }
    // header-only is a readable (empty) stream; the CLI rejects it as a frame error
    {
        const std::string h = "YUV4MPEG2 W64 H64 F30:1 C420\n";
        cli::Y4mFile f;
        std::string err;
        REQUIRE(cli::parseY4mBytes(std::vector<std::uint8_t>(h.begin(), h.end()), &f, &err));
        CHECK(f.frames.empty());
    }
    // truncated frame
    {
        std::vector<std::uint8_t> bytes = fixtureY4m420();
        bytes.resize(bytes.size() - 7);
        cli::Y4mFile f;
        std::string err;
        CHECK_FALSE(cli::parseY4mBytes(bytes, &f, &err));
        CHECK(err.find("truncated") != std::string::npos);
    }
    // bad frame marker
    {
        std::vector<std::uint8_t> bytes = fixtureY4m420();
        bytes[bytes.size() - 6144 - 6] = 'X';  // first char of "FRAME"
        cli::Y4mFile f;
        std::string err;
        CHECK_FALSE(cli::parseY4mBytes(bytes, &f, &err));
        CHECK(err.find("FRAME") != std::string::npos);
    }
    // trailing garbage after the last frame
    {
        std::vector<std::uint8_t> bytes = fixtureY4m420();
        bytes.push_back('j');
        bytes.push_back('u');
        bytes.push_back('n');
        bytes.push_back('k');
        cli::Y4mFile f;
        std::string err;
        CHECK_FALSE(cli::parseY4mBytes(bytes, &f, &err));
    }
    // empty input
    {
        cli::Y4mFile f;
        std::string err;
        CHECK_FALSE(cli::parseY4mBytes({}, &f, &err));
    }
}

// ---------------------------------------------------------------------------
// IVF container bytes (32-byte DKIF header + 12-byte frame header).
// ---------------------------------------------------------------------------
TEST_CASE("P4-8: IVF header bytes (32+12, le fields, DKIF/AV01)") {
    std::uint8_t hdr[32];
    cli::ivfStreamHeader(hdr, 64, 64, 30, 1, 7);
    static const std::uint8_t wantHdr[32] = {
        'D',  'K',  'I',  'F',           // 0..3  magic
        0x00, 0x00,                      // 4..5  version 0
        0x20, 0x00,                      // 6..7  header size 32
        0x41, 0x56, 0x30, 0x31,          // 8..11 fourcc 'AV01' = 0x31305641
        0x40, 0x00,                      // 12..13 width 64 le16
        0x40, 0x00,                      // 14..15 height 64 le16
        0x1e, 0x00, 0x00, 0x00,          // 16..19 rate 30 le32
        0x01, 0x00, 0x00, 0x00,          // 20..23 scale 1 le32
        0x07, 0x00, 0x00, 0x00,          // 24..27 frame count 7 le32
        0x00, 0x00, 0x00, 0x00,          // 28..31 unused
    };
    for (int i = 0; i < 32; ++i) CHECK_EQ((int)hdr[i], (int)wantHdr[i]);
    // width/height are the aggressive little-endian fields (0x1234 -> 34 12)
    std::uint8_t h2[32];
    cli::ivfStreamHeader(h2, 0x1234, 0x5678, 0x01020304u, 0x05060708u, 0x0a0b0c0du);
    CHECK_EQ((int)h2[12], 0x34);
    CHECK_EQ((int)h2[13], 0x12);
    CHECK_EQ((int)h2[14], 0x78);
    CHECK_EQ((int)h2[15], 0x56);
    CHECK_EQ((int)h2[16], 0x04);
    CHECK_EQ((int)h2[17], 0x03);
    CHECK_EQ((int)h2[18], 0x02);
    CHECK_EQ((int)h2[19], 0x01);
    CHECK_EQ((int)h2[20], 0x08);
    CHECK_EQ((int)h2[21], 0x07);
    CHECK_EQ((int)h2[22], 0x06);
    CHECK_EQ((int)h2[23], 0x05);
    CHECK_EQ((int)h2[24], 0x0d);
    CHECK_EQ((int)h2[25], 0x0c);
    CHECK_EQ((int)h2[26], 0x0b);
    CHECK_EQ((int)h2[27], 0x0a);

    // 12-byte frame header: le32 byte count + le64 timestamp (the reference's
    // ivf_count split low/high 32).
    std::uint8_t fh[12];
    cli::ivfFrameHeader(fh, 165, 0);
    static const std::uint8_t wantFh0[12] = {0xa5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 12; ++i) CHECK_EQ((int)fh[i], (int)wantFh0[i]);
    cli::ivfFrameHeader(fh, 0x11223344u, 0x0102030405060708ull);
    static const std::uint8_t wantFh1[12] = {0x44, 0x33, 0x22, 0x11, 0x08, 0x07, 0x06, 0x05,
                                             0x04, 0x03, 0x02, 0x01};
    for (int i = 0; i < 12; ++i) CHECK_EQ((int)fh[i], (int)wantFh1[i]);

    // File writer: header + 12 + payload per packet, total bytes and count.
    const std::filesystem::path p = testDir() / "container.ivf";
    const std::vector<std::vector<std::uint8_t>> packets = {{1, 2, 3}, {4, 5, 6, 7, 8}};
    std::string err;
    REQUIRE(cli::writeIvfFile(p.string(), 64, 64, 30, 1, packets, &err));
    std::vector<std::uint8_t> got;
    REQUIRE(readFile(p.string(), &got));
    REQUIRE(got.size() == 32 + 12 + 3 + 12 + 5);
    // all fields except the patched frame count match the 7-frame header
    for (int i = 0; i < 24; ++i) CHECK_EQ((int)got[i], (int)wantHdr[i]);
    for (int i = 28; i < 32; ++i) CHECK_EQ((int)got[i], (int)wantHdr[i]);
    // patched frame count is the actual packet count (2), not 7
    CHECK_EQ((int)got[24], 2);
    CHECK_EQ((int)got[25], 0);
    CHECK_EQ((int)got[32], 3);       // first frame byte count le32
    CHECK_EQ((int)got[32 + 4], 0);   // timestamp 0
    CHECK_EQ((int)got[32 + 12 + 3], 5);  // second frame byte count
    CHECK_EQ((int)got[32 + 12 + 3 + 4], 1);  // timestamp 1
    std::filesystem::remove(p);
}

// ---------------------------------------------------------------------------
// Av1GpuEnc C ABI contract.
// ---------------------------------------------------------------------------
TEST_CASE("P4-8: Av1GpuEnc C ABI create/send/receive/recon/destroy") {
    REQUIRE(std::string(av1_gpu_enc_version()) == "0.4.0");
    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    // receive before any frame: no packet yet
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_AGAIN);
        const uint8_t* ry = nullptr;
        CHECK_EQ(av1_gpu_enc_recon(enc, &ry, nullptr, nullptr, nullptr, nullptr),
                 AV1_GPU_ENC_ERR_INVALID);
    }
    // send the CS4 fixture with non-tight strides (stride = width + 4)
    {
        const std::vector<std::uint8_t> y = cs4Y(), u = cs4U(), v = cs4V();
        std::vector<std::uint8_t> yp(64 * 68, 0xEE), up(32 * 36, 0xEE), vp(32 * 36, 0xEE);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) yp[(std::size_t)r * 68 + c] = y[(std::size_t)r * 64 + c];
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) {
                up[(std::size_t)r * 36 + c] = u[(std::size_t)r * 32 + c];
                vp[(std::size_t)r * 36 + c] = v[(std::size_t)r * 32 + c];
            }
        const int strides[3] = {68, 36, 36};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, yp.data(), up.data(), vp.data(), strides, 7),
                   AV1_GPU_ENC_OK);
    }
    // a second send is a state error
    {
        const std::vector<std::uint8_t> y = cs4Y();
        CHECK_EQ(av1_gpu_enc_send_frame(enc, y.data(), cs4U().data(), cs4V().data(), nullptr, 1),
                 AV1_GPU_ENC_ERR_STATE);
    }
    // receive: one packet == structural_keyframe_color32.obu, pts == 7, then EOF
    std::vector<std::uint8_t> artifact;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_color32.obu",
                     &artifact));
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        REQUIRE(size == artifact.size());
        for (std::size_t i = 0; i < size; ++i) CHECK_EQ((int)buf[i], (int)artifact[i]);
        CHECK_EQ(pts, 7);
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_EOF);
    }
    // recon == the committed CS4 frame-0 recon (first 6,144 B of the IFS raw)
    {
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, 64);
        CHECK_EQ(rh, 64);
        REQUIRE(ru != nullptr);
        REQUIRE(rv != nullptr);
        std::vector<std::uint8_t> raw;
        REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/inter_search64_ifs_recon.raw",
                         &raw));
        REQUIRE(raw.size() == 12288);
        for (int r = 0; r < 64; ++r) CHECK(std::memcmp(ry + r * 64, raw.data() + r * 64, 64) == 0);
        for (int r = 0; r < 32; ++r) {
            CHECK(std::memcmp(ru + r * 32, raw.data() + 4096 + r * 32, 32) == 0);
            CHECK(std::memcmp(rv + r * 32, raw.data() + 4096 + 1024 + r * 32, 32) == 0);
        }
    }
    av1_gpu_enc_destroy(enc);

    // Unsupported / invalid configs are refused with a reason.
    struct BadCfg {
        const char* what;
        void (*mutate)(Av1GpuCfg*);
    };
    static const BadCfg bad[] = {
        {"bit_depth 9", [](Av1GpuCfg* c) { c->bit_depth = 9; }},
        {"bit_depth 11", [](Av1GpuCfg* c) { c->bit_depth = 11; }},
        {"bit_depth 12 size 30x30 (not multiple of 8)", [](Av1GpuCfg* c) { c->bit_depth = 12; c->width = 30; c->height = 30; }},
        {"chroma 4 (invalid)", [](Av1GpuCfg* c) { c->chroma = 4; }},
        // qp 0 is handled by the P4-9 lossless keyframe path for this 64x64
        // single-frame config; only out-of-range qp values are create errors.
        {"qp -1", [](Av1GpuCfg* c) { c->qp = -1; }},
        {"qp 256", [](Av1GpuCfg* c) { c->qp = 256; }},
        {"qp 300", [](Av1GpuCfg* c) { c->qp = 300; }},
        // P4-12b: bitrate is no longer a create refusal - a positive bitrate
        // on this 8-bit single-frame config wires the one-pass CBR keyframe
        // pick (the CLI tests pin the surface + refusals below). crf stays
        // refused (P4-12e).
        {"crf", [](Av1GpuCfg* c) { c->crf = 30; }},
        {"preset", [](Av1GpuCfg* c) { c->preset = 4; }},
        {"gop_size -1", [](Av1GpuCfg* c) { c->gop_size = -1; }},
        {"level 10 (major 1)", [](Av1GpuCfg* c) { c->level = 10; }},
        {"level 24 (minor 4)", [](Av1GpuCfg* c) { c->level = 24; }},
        {"max_width 32 < width", [](Av1GpuCfg* c) { c->max_width = 32; }},
        {"max_width 5000", [](Av1GpuCfg* c) { c->max_width = 5000; }},
        // P4-3 geometry refusals: every multiple of 8 up to 4096 is supported
        // through the recursive 16x16 and 8x8 partial-edge leaves; only the
        // non-multiples of 8 are refused.
        {"size 30x30 (not multiple of 8)", [](Av1GpuCfg* c) { c->width = 30; c->height = 30; }},
        {"size 65x65 (not multiple of 8)", [](Av1GpuCfg* c) { c->width = 65; c->height = 65; }},
        {"size 130x128 (not multiple of 8)", [](Av1GpuCfg* c) { c->width = 130; c->height = 128; }},
};
    for (const BadCfg& b : bad) {
        CAPTURE(b.what);
        Av1GpuCfg c = cfg;
        b.mutate(&c);
        CHECK(av1_gpu_enc_create(&c) == nullptr);
        CHECK_FALSE(std::string(av1_gpu_enc_last_create_error()).empty());
    }
    CHECK(av1_gpu_enc_create(nullptr) == nullptr);

    // P4-10a: 10-bit keyframe create matrix. Accepted: 4:2:0, gop 1, single
    // tile, default level, qp 1..255, width and height multiples of 64
    // (128x128 and other multiple-of-64 geometries; 64x128 is exercised
    // below and decode-verified out of tree). Refused with a reason: 11-bit,
    // 10-bit mono, qp 0 (lossless), gop 0 / 2 (multi-frame / low-delay P),
    // tiles, geometry not a multiple of 64.
    {
        Av1GpuCfg c10 = cfg;
        c10.bit_depth = 10;
        c10.width = 128;
        c10.height = 128;
        Av1GpuEnc* enc10 = av1_gpu_enc_create(&c10);
        REQUIRE(enc10 != nullptr);
        // 10-bit send_frame refusals: odd or too-small byte strides, NULL
        // plane. Strides are in BYTES (2 bytes/sample): y >= 256, u/v >= 128
        // and even.
        {
            const std::vector<std::uint8_t> raw = hbdRaw420p10(128, 128);
            const std::uint8_t* y = raw.data();
            const std::uint8_t* u = raw.data() + 32768;
            const std::uint8_t* v = raw.data() + 40960;
            const int oddStride[3] = {257, 132, 132};
            const int smallStride[3] = {254, 132, 132};
            const int smallUv[3] = {256, 126, 132};
            const int oddUv[3] = {256, 131, 132};
            CHECK_EQ(av1_gpu_enc_send_frame(enc10, nullptr, u, v, nullptr, 0),
                     AV1_GPU_ENC_ERR_INVALID);
            CHECK_EQ(av1_gpu_enc_send_frame(enc10, y, nullptr, v, nullptr, 0),
                     AV1_GPU_ENC_ERR_INVALID);
            CHECK_EQ(av1_gpu_enc_send_frame(enc10, y, u, v, oddStride, 0),
                     AV1_GPU_ENC_ERR_INVALID);
            CHECK_EQ(av1_gpu_enc_send_frame(enc10, y, u, v, smallStride, 0),
                     AV1_GPU_ENC_ERR_INVALID);
            CHECK_EQ(av1_gpu_enc_send_frame(enc10, y, u, v, smallUv, 0),
                     AV1_GPU_ENC_ERR_INVALID);
            CHECK_EQ(av1_gpu_enc_send_frame(enc10, y, u, v, oddUv, 0),
                     AV1_GPU_ENC_ERR_INVALID);
        }
        // Encode the 128x128 10-bit fixture with non-tight even byte strides
        // (y 260, u/v 132); the packet == structural_keyframe_10bit_128.obu
        // and recon == keyframe_10bit_128_recon.raw.
        {
            const std::vector<std::uint8_t> raw = hbdRaw420p10(128, 128);
            REQUIRE_EQ(raw.size(), 49152u);
            std::vector<std::uint8_t> yp(128 * 260, 0xEE), up(64 * 132, 0xEE),
                vp(64 * 132, 0xEE);
            for (int r = 0; r < 128; ++r)
                std::memcpy(yp.data() + (std::size_t)r * 260, raw.data() + (std::size_t)r * 256,
                            256);
            for (int r = 0; r < 64; ++r) {
                std::memcpy(up.data() + (std::size_t)r * 132, raw.data() + 32768 + (std::size_t)r * 128,
                            128);
                std::memcpy(vp.data() + (std::size_t)r * 132, raw.data() + 40960 + (std::size_t)r * 128,
                            128);
            }
            const int strides[3] = {260, 132, 132};
            REQUIRE_EQ(av1_gpu_enc_send_frame(enc10, yp.data(), up.data(), vp.data(), strides, 11),
                       AV1_GPU_ENC_OK);
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = 0;
            REQUIRE_EQ(av1_gpu_enc_receive_packet(enc10, &buf, &size, &pts), AV1_GPU_ENC_OK);
            std::vector<std::uint8_t> artifact10;
            REQUIRE(readFile(kRepo +
                                 "/src/l8_bitstream/tests/goldens/structural_keyframe_10bit_128.obu",
                             &artifact10));
            REQUIRE(size == artifact10.size());
            for (std::size_t i = 0; i < size; ++i) CHECK_EQ((int)buf[i], (int)artifact10[i]);
            CHECK_EQ(pts, 11);
            CHECK_EQ(av1_gpu_enc_receive_packet(enc10, &buf, &size, &pts), AV1_GPU_ENC_EOF);
            const uint8_t* ry = nullptr;
            const uint8_t* ru = nullptr;
            const uint8_t* rv = nullptr;
            int rw = 0, rh = 0;
            REQUIRE_EQ(av1_gpu_enc_recon(enc10, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
            CHECK_EQ(rw, 128);
            CHECK_EQ(rh, 128);
            REQUIRE(ry != nullptr);
            REQUIRE(ru != nullptr);
            REQUIRE(rv != nullptr);
            std::vector<std::uint8_t> recon;
            REQUIRE(readFile(kRepo +
                                 "/src/l8_bitstream/tests/goldens/keyframe_10bit_128_recon.raw",
                             &recon));
            REQUIRE_EQ(recon.size(), 49152u);
            CHECK(std::memcmp(ry, recon.data(), 32768) == 0);
            CHECK(std::memcmp(ru, recon.data() + 32768, 8192) == 0);
            CHECK(std::memcmp(rv, recon.data() + 40960, 8192) == 0);
        }
        av1_gpu_enc_destroy(enc10);
    }
    {
        // Non-square multiples of 64 are admitted by the 10-bit HBD walk
        // (full-SB grid, one 64x64 leaf per cell); 64x128 is encode- and
        // decode-verified through the CLI (no committed artifact).
        Av1GpuCfg cns = cfg;
        cns.bit_depth = 10;
        cns.width = 64;
        cns.height = 128;
        Av1GpuEnc* encNs = av1_gpu_enc_create(&cns);
        CHECK(encNs != nullptr);
        if (encNs != nullptr) av1_gpu_enc_destroy(encNs);
    }
    {
        Av1GpuCfg c10 = cfg;
        c10.bit_depth = 10;
        c10.width = 128;
        c10.height = 128;
        struct Bad10 {
            const char* what;
            void (*mutate)(Av1GpuCfg*);
        };
        static const Bad10 bad10[] = {
    {"10-bit chroma 4 (invalid)", [](Av1GpuCfg* c) { c->chroma = 4; }},
            {"10-bit 70x128 (not multiple of 8)",
             [](Av1GpuCfg* c) { c->width = 70; }},
            {"10-bit 128x20 (not multiple of 8)",
             [](Av1GpuCfg* c) { c->height = 20; }},
            {"10-bit 22x128 (not multiple of 8)",
             [](Av1GpuCfg* c) { c->width = 22; }},
            {"10-bit 8x0 (zero dimension)",
             [](Av1GpuCfg* c) { c->width = 8; c->height = 0; }},
        };
        for (const Bad10& b : bad10) {
            CAPTURE(std::string(b.what));
            Av1GpuCfg c = c10;
            b.mutate(&c);
            CHECK(av1_gpu_enc_create(&c) == nullptr);
            CHECK_FALSE(std::string(av1_gpu_enc_last_create_error()).empty());
        }
    }

    // send_frame refusals.
    {
        Av1GpuEnc* mono = av1_gpu_enc_create(&cfg);
        REQUIRE(mono != nullptr);
        std::vector<std::uint8_t> y = cs4Y(), u = cs4U(), v = cs4V();
        CHECK_EQ(av1_gpu_enc_send_frame(mono, nullptr, u.data(), v.data(), nullptr, 0),
                 AV1_GPU_ENC_ERR_INVALID);
        CHECK_EQ(av1_gpu_enc_send_frame(mono, y.data(), nullptr, v.data(), nullptr, 0),
                 AV1_GPU_ENC_ERR_INVALID);
        const int smallStride[3] = {32, 32, 32};
        CHECK_EQ(av1_gpu_enc_send_frame(mono, y.data(), u.data(), v.data(), smallStride, 0),
                 AV1_GPU_ENC_ERR_INVALID);
        av1_gpu_enc_destroy(mono);
    }
    {
        Av1GpuCfg mc = cfg;
        mc.chroma = AV1_GPU_CHROMA_MONO;
        Av1GpuEnc* mono = av1_gpu_enc_create(&mc);
        REQUIRE(mono != nullptr);
        std::vector<std::uint8_t> y = d64Y();
        // mono requires u == v == NULL
        CHECK_EQ(av1_gpu_enc_send_frame(mono, y.data(), y.data(), nullptr, nullptr, 0),
                 AV1_GPU_ENC_ERR_INVALID);
        // mono path -> structural_keyframe_d64.obu
        REQUIRE_EQ(av1_gpu_enc_send_frame(mono, y.data(), nullptr, nullptr, nullptr, 3),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(mono, &buf, &size, &pts), AV1_GPU_ENC_OK);
        std::vector<std::uint8_t> d64;
        REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_d64.obu",
                         &d64));
        REQUIRE(size == d64.size());
        for (std::size_t i = 0; i < size; ++i) CHECK_EQ((int)buf[i], (int)d64[i]);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(mono, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, 64);
        CHECK_EQ(rh, 64);
        CHECK(ru == nullptr);
        CHECK(rv == nullptr);
        av1_gpu_enc_destroy(mono);
    }
}

TEST_CASE("FFmpeg Phase 1: Av1GpuEnc adopts an external CUcontext and optional CUstream") {
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    REQUIRE(cuInit(0) == CUDA_SUCCESS);
    CUdevice dev = 0;
    REQUIRE(cuDeviceGet(&dev, 0) == CUDA_SUCCESS);
    CUcontext ext = nullptr;
    REQUIRE(cuCtxCreate(&ext, CU_CTX_SCHED_AUTO, dev) == CUDA_SUCCESS);
    CUstream extStream = nullptr;
    REQUIRE(cuStreamCreate(&extStream, CU_STREAM_NON_BLOCKING) == CUDA_SUCCESS);
    CUcontext previous = nullptr;
    REQUIRE(cuCtxGetCurrent(&previous) == CUDA_SUCCESS);

    Av1GpuCfg bad;
    std::memset(&bad, 0, sizeof(bad));
    bad.width = 64;
    bad.height = 64;
    bad.qp = 100;
    bad.gop_size = 1;
    bad.chroma = AV1_GPU_CHROMA_420;
    bad.bit_depth = 8;
    bad.cuda_stream = (void*)extStream;
    CHECK(av1_gpu_enc_create(&bad) == nullptr);
    CHECK(std::string(av1_gpu_enc_last_create_error()).find("cuda_stream") != std::string::npos);

    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    cfg.cuda_context = (void*)ext;
    cfg.cuda_stream = (void*)extStream;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);

    const std::vector<std::uint8_t> y = cs4Y();
    const std::vector<std::uint8_t> u = cs4U();
    const std::vector<std::uint8_t> v = cs4V();
    const int strides[3] = {64, 32, 32};
    std::vector<std::uint8_t> artifact;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_color32.obu", &artifact));
    int sendRet = -999;
    int recvRet = -999;
    int64_t gotPts = -1;
    std::vector<std::uint8_t> got;
    // FFmpeg may init on one thread and encode/close on another. gpurt's
    // adoption scope is per operation on the calling thread and must not be
    // shared across threads.
    std::thread worker([&]() {
        sendRet = av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, 0);
        if (sendRet == AV1_GPU_ENC_OK) {
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = 0;
            recvRet = av1_gpu_enc_receive_packet(enc, &buf, &size, &pts);
            if (recvRet == AV1_GPU_ENC_OK) {
                got.assign(buf, buf + size);
                gotPts = pts;
            }
        }
        av1_gpu_enc_destroy(enc);
    });
    worker.join();
    CHECK_EQ(sendRet, AV1_GPU_ENC_OK);
    CHECK_EQ(recvRet, AV1_GPU_ENC_OK);
    CHECK_EQ(gotPts, 0);
    REQUIRE(got.size() == artifact.size());
    for (std::size_t i = 0; i < got.size(); ++i) CHECK_EQ((int)got[i], (int)artifact[i]);

    CUcontext after = nullptr;
    REQUIRE(cuCtxGetCurrent(&after) == CUDA_SUCCESS);
    CHECK(after == previous);
    CUcontext own = gpurt::context();
    CHECK(own != ext);
    cuStreamDestroy(extStream);
    cuCtxDestroy(ext);
}

TEST_CASE("B2: GPU64 encode through an adopted external CUstream matches golden") {
    if (!pipeline::gpuIntra64x64Compiled()) {
        MESSAGE("SKIP: AV1_ENABLE_GPU_64X64 not compiled");
        return;
    }
    if (gpurt::deviceCount() == 0) {
        MESSAGE("SKIP: no CUDA device");
        return;
    }
    REQUIRE(cuInit(0) == CUDA_SUCCESS);
    CUdevice dev = 0;
    REQUIRE(cuDeviceGet(&dev, 0) == CUDA_SUCCESS);
    CUcontext ext = nullptr;
    REQUIRE(cuCtxCreate(&ext, CU_CTX_SCHED_AUTO, dev) == CUDA_SUCCESS);
    CUstream extStream = nullptr;
    REQUIRE(cuStreamCreate(&extStream, CU_STREAM_NON_BLOCKING) == CUDA_SUCCESS);
    CUcontext previous = nullptr;
    REQUIRE(cuCtxGetCurrent(&previous) == CUDA_SUCCESS);

    Av1GpuCfg cfg{};
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_MONO;
    cfg.bit_depth = 8;
    cfg.use_gpu_64x64 = 1;
    cfg.cuda_context = (void*)ext;
    cfg.cuda_stream = (void*)extStream;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);

    const std::vector<std::uint8_t> y = d64Y();
    const int strides[3] = {64, 0, 0};
    std::vector<std::uint8_t> artifact;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_d64.obu", &artifact));
    std::thread worker([&]() {
        REQUIRE(av1_gpu_enc_send_frame(enc, y.data(), nullptr, nullptr, strides, 0) ==
                AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts) == AV1_GPU_ENC_OK);
        CHECK_EQ(pts, 0);
        REQUIRE(size == artifact.size());
        for (std::size_t i = 0; i < size; ++i) CHECK_EQ((int)buf[i], (int)artifact[i]);
        av1_gpu_enc_destroy(enc);
    });
    worker.join();

    CUcontext after = nullptr;
    REQUIRE(cuCtxGetCurrent(&after) == CUDA_SUCCESS);
    CHECK(after == previous);
    cuStreamDestroy(extStream);
    cuCtxDestroy(ext);
}

// ---------------------------------------------------------------------------
// CLI end-to-end gates.
// ---------------------------------------------------------------------------
TEST_CASE("P4-8: CLI 64x64 4:2:0 q100 keyframe == structural_keyframe_color32.obu") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "cs4_420.y4m";
    const std::filesystem::path outObu = dir / "cs4_420.obu";
    const std::filesystem::path outIvf = dir / "cs4_420.ivf";
    const std::filesystem::path outRecon = dir / "cs4_420_recon.raw";
    writeFile(in.string(), fixtureY4m420());

    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outObu.string(), "--qp", "100",
                       "--recon", outRecon.string()}),
               0);
    std::vector<std::uint8_t> got, artifact;
    REQUIRE(readFile(outObu.string(), &got));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_color32.obu",
                     &artifact));
    REQUIRE(got.size() == artifact.size());
    for (std::size_t i = 0; i < got.size(); ++i) CHECK_EQ((int)got[i], (int)artifact[i]);

    // --recon == committed CS4 F0 recon raw (first 6,144 B of the IFS raw)
    {
        std::vector<std::uint8_t> recon, raw;
        REQUIRE(readFile(outRecon.string(), &recon));
        REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/inter_search64_ifs_recon.raw",
                         &raw));
        REQUIRE(recon.size() == 6144);
        for (std::size_t i = 0; i < 6144; ++i) {
            if (recon[i] != raw[i]) {
                FAIL("recon byte " << i << " differs from the committed raw");
            }
        }
    }

    // .ivf container: 32-byte DKIF/AV01 header (frame count 1, 64x64, 30/1) +
    // 12-byte frame header (byte count == TU size) + the TU bytes.
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outIvf.string()}), 0);
    {
        std::vector<std::uint8_t> ivf;
        REQUIRE(readFile(outIvf.string(), &ivf));
        REQUIRE(ivf.size() == 32 + 12 + artifact.size());
        static const std::uint8_t wantHdr[32] = {
            'D',  'K',  'I',  'F',  0x00, 0x00, 0x20, 0x00, 0x41, 0x56, 0x30,
            0x31, 0x40, 0x00, 0x40, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x01, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        };
        for (int i = 0; i < 32; ++i) CHECK_EQ((int)ivf[i], (int)wantHdr[i]);
        CHECK_EQ((int)ivf[32], (int)(artifact.size() & 0xff));
        CHECK_EQ((int)ivf[33], (int)((artifact.size() >> 8) & 0xff));
        for (int i = 0; i < 8; ++i) CHECK_EQ((int)ivf[36 + i], 0);  // timestamp 0
        for (std::size_t i = 0; i < artifact.size(); ++i)
            CHECK_EQ((int)ivf[44 + i], (int)artifact[i]);
    }

    // --bench exits 0 and reports the measured encode
    CHECK_EQ(runCli({"av1_gpu_cli", "--bench", "-i", in.string(), "-o", outObu.string()}), 0);
    // --version exits 0
    CHECK_EQ(runCli({"av1_gpu_cli", "--version"}), 0);

    std::filesystem::remove(in);
    std::filesystem::remove(outObu);
    std::filesystem::remove(outIvf);
    std::filesystem::remove(outRecon);
}

TEST_CASE("P4-8: CLI 64x64 mono q100 keyframe == structural_keyframe_d64.obu") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "d64_mono.y4m";
    const std::filesystem::path outObu = dir / "d64_mono.obu";
    const std::filesystem::path outRecon = dir / "d64_mono_recon.raw";
    writeFile(in.string(), fixtureY4mMono());
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outObu.string(), "--recon",
                       outRecon.string()}),
               0);
    std::vector<std::uint8_t> got, artifact;
    REQUIRE(readFile(outObu.string(), &got));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_d64.obu",
                     &artifact));
    REQUIRE(got.size() == artifact.size());
    for (std::size_t i = 0; i < got.size(); ++i) CHECK_EQ((int)got[i], (int)artifact[i]);
    std::vector<std::uint8_t> recon;
    REQUIRE(readFile(outRecon.string(), &recon));
    CHECK_EQ(recon.size(), (std::size_t)64 * 64);  // mono raw = Y only
    std::filesystem::remove(in);
    std::filesystem::remove(outObu);
    std::filesystem::remove(outRecon);
}

TEST_CASE("P4-2: CLI --sps-max 1280x720 --level 40 keyframe == structural_keyframe_sps720p.obu") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "cs4_420.y4m";
    const std::filesystem::path outObu = dir / "sps720p.obu";
    const std::filesystem::path outRecon = dir / "sps720p_recon.raw";
    writeFile(in.string(), fixtureY4m420());
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outObu.string(), "--qp", "100",
                       "--sps-max", "1280x720", "--level", "40", "--recon", outRecon.string()}),
               0);
    std::vector<std::uint8_t> got, artifact;
    REQUIRE(readFile(outObu.string(), &got));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_sps720p.obu",
                     &artifact));
    REQUIRE(got.size() == artifact.size());
    for (std::size_t i = 0; i < got.size(); ++i) CHECK_EQ((int)got[i], (int)artifact[i]);
    // The frame is still 64x64: the recon is the committed CS4 F0 raw.
    std::vector<std::uint8_t> recon;
    REQUIRE(readFile(outRecon.string(), &recon));
    CHECK_EQ(recon.size(), (std::size_t)6144);

    // Auto level for 1280x720 @30 fps is 3.1, so dropping --level changes the
    // SPS level bits: the 4.0 artifact is NOT what auto derivation emits.
    const std::filesystem::path outAuto = dir / "sps720p_auto.obu";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outAuto.string(), "--qp", "100",
                       "--sps-max", "1280x720"}),
               0);
    std::vector<std::uint8_t> autoBytes;
    REQUIRE(readFile(outAuto.string(), &autoBytes));
    CHECK(autoBytes != artifact);

    // The C ABI carries the same derivation inputs.
    {
        Av1GpuCfg cfg{};
        cfg.width = 64;
        cfg.height = 64;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 100;
        cfg.gop_size = 1;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        cfg.max_width = 1280;
        cfg.max_height = 720;
        cfg.level = 40;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> y = cs4Y(), u = cs4U(), v = cs4V();
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), nullptr, 0),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        REQUIRE(size == artifact.size());
        for (std::size_t i = 0; i < size; ++i) CHECK_EQ((int)buf[i], (int)artifact[i]);
        av1_gpu_enc_destroy(enc);
    }

    std::filesystem::remove(in);
    std::filesystem::remove(outObu);
    std::filesystem::remove(outAuto);
    std::filesystem::remove(outRecon);
}

TEST_CASE("P4-3: CLI generic keyframe geometries == committed grid artifacts") {
    struct G {
        int w, h;
        bool mono;
        const char* obu;
        const char* raw;
    };
    static const G gs[] = {
        {128, 64, false, "structural_keyframe_grid_128x64.obu", "keyframe_grid_128x64_recon.raw"},
        {128, 128, false, "structural_keyframe_grid_128x128.obu",
         "keyframe_grid_128x128_recon.raw"},
        {192, 128, false, "structural_keyframe_grid_192x128.obu",
         "keyframe_grid_192x128_recon.raw"},
        {176, 168, false, "structural_keyframe_grid_176x168.obu",
         "keyframe_grid_176x168_recon.raw"},
        {128, 64, true, "structural_keyframe_grid_128x64_mono.obu",
         "keyframe_grid_128x64_mono_recon.raw"},
        // P4-3 tail: 176x144 bottom SB row splits 64 -> 32 -> 16x16 leaves
        // (gathered 2-symbol aliases + full-CDF 16x16 NONE); 1280x720 =
        // 220 64x64 leaves + 80 16x16 edge leaves.
        {176, 144, false, "structural_keyframe_176x144.obu", "keyframe_176x144_recon.raw"},
        {1280, 720, false, "structural_keyframe_1280x720.obu", "keyframe_1280x720_recon.raw"},
    };
    const std::filesystem::path dir = testDir();
    for (const G& g : gs) {
        CAPTURE(g.w);
        CAPTURE(g.h);
        CAPTURE(g.mono);
        const std::string tag = std::to_string(g.w) + "x" + std::to_string(g.h) +
                                (g.mono ? "_mono" : "");
        const std::filesystem::path in = dir / ("grid_" + tag + ".y4m");
        const std::filesystem::path outObu = dir / ("grid_" + tag + ".obu");
        const std::filesystem::path outRecon = dir / ("grid_" + tag + "_recon.raw");
        writeFile(in.string(), g.mono ? fixtureGridY4mMono(g.w, g.h) : fixtureGridY4m420(g.w, g.h));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outObu.string(), "--qp", "100",
                           "--recon", outRecon.string()}),
                   0);
        std::vector<std::uint8_t> got, artifact, recon, raw;
        REQUIRE(readFile(outObu.string(), &got));
        REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/" + g.obu,
                         &artifact));
        REQUIRE(got.size() == artifact.size());
        for (std::size_t i = 0; i < got.size(); ++i) CHECK_EQ((int)got[i], (int)artifact[i]);
        REQUIRE(readFile(outRecon.string(), &recon));
        REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/" + g.raw,
                         &raw));
        const std::size_t wantSize =
            g.mono ? (std::size_t)g.w * g.h : (std::size_t)g.w * g.h * 3 / 2;
        REQUIRE(recon.size() == wantSize);
        REQUIRE(raw.size() == wantSize);
        for (std::size_t i = 0; i < wantSize; ++i)
            if (recon[i] != raw[i]) FAIL("recon byte " << i << " differs from the committed raw");
        std::filesystem::remove(in);
        std::filesystem::remove(outObu);
        std::filesystem::remove(outRecon);
    }

    // ABI: a non-64x64 supported geometry (176x144, forced recursive tree:
    // bottom SB row 16 px -> 64 alias SPLIT -> 32 alias SPLIT -> 16x16 leaves)
    // goes through send_frame and reports the real recon dims.
    {
        Av1GpuCfg cfg{};
        cfg.width = 176;
        cfg.height = 144;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 100;
        cfg.gop_size = 1;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        const std::vector<std::uint8_t> y = gridY(176, 144);
        const std::vector<std::uint8_t> u = gridU(88, 72);
        const std::vector<std::uint8_t> v = gridV(u);
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), nullptr, 0),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        std::vector<std::uint8_t> artifact;
        REQUIRE(readFile(kRepo +
                             "/src/l8_bitstream/tests/goldens/structural_keyframe_176x144.obu",
                         &artifact));
        REQUIRE(size == artifact.size());
        for (std::size_t i = 0; i < size; ++i) CHECK_EQ((int)buf[i], (int)artifact[i]);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, 176);
        CHECK_EQ(rh, 144);
        av1_gpu_enc_destroy(enc);
    }
}

TEST_CASE("P4-8: CLI bad-input error codes") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path goodIn = dir / "good.y4m";
    const std::filesystem::path outObu = dir / "out.obu";
    writeFile(goodIn.string(), fixtureY4m420());
    // usage errors -> 2
    CHECK_EQ(runCli({"av1_gpu_cli"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string()}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-o", outObu.string()}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--bogus"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", "out.txt"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--qp"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--qp", "abc"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--qp", "300"}),
             2);
    // --qp 0 is the P4-9 lossless keyframe path: the 64x64 CS4 fixture encodes
    // (exit 0); lossless refusals for non-multiple-of-64 / tiles / --gop are
    // covered by the P4-9 refusal case.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--qp", "0"}),
             0);
    // P4-2 level/SPS-max options: malformed -> usage 2; out-of-surface -> encode 4.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--level"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--level",
                     "abc"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--level",
                     "99"}),
             4);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--sps-max"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--sps-max",
                     "1280"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", outObu.string(), "--sps-max",
                     "32x32"}),
             4);
    // input errors -> 3
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", (dir / "missing.y4m").string(), "-o", outObu.string()}),
             3);
    {
        const std::filesystem::path bad = dir / "bad.y4m";
        const std::string s = "not a y4m\n";
        writeFile(bad.string(), std::vector<std::uint8_t>(s.begin(), s.end()));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", bad.string(), "-o", outObu.string()}), 3);
        std::filesystem::remove(bad);
    }
    {
        // truncated frame -> input error
        std::vector<std::uint8_t> bytes = fixtureY4m420();
        bytes.resize(bytes.size() - 10);
        const std::filesystem::path bad = dir / "trunc.y4m";
        writeFile(bad.string(), bytes);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", bad.string(), "-o", outObu.string()}), 3);
        std::filesystem::remove(bad);
    }
    {
        // 10-bit y4m header with no frame -> no frames (exit 3).
        const std::string h = "YUV4MPEG2 W64 H64 F30:1 C420p10\nFRAME\n";
        const std::filesystem::path bad = dir / "tenbit.y4m";
        writeFile(bad.string(), std::vector<std::uint8_t>(h.begin(), h.end()));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", bad.string(), "-o", outObu.string()}), 3);
        std::filesystem::remove(bad);
    }
    {
        // truncated 10-bit frame (raw payload cut by 2 bytes) -> input error.
        std::vector<std::uint8_t> bytes = hbdY4m420p10(128, 128);
        bytes.resize(bytes.size() - 2);
        const std::filesystem::path bad = dir / "tenbit_trunc.y4m";
        writeFile(bad.string(), bytes);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", bad.string(), "-o", outObu.string()}), 3);
        std::filesystem::remove(bad);
    }
    {
        // Unsupported bit depth -> input parse error (12-bit mono).
        const std::string h = "YUV4MPEG2 W64 H64 F30:1 Cmono12\nFRAME\n";
        const std::filesystem::path bad = dir / "twelvebit_mono.y4m";
        writeFile(bad.string(), std::vector<std::uint8_t>(h.begin(), h.end()));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", bad.string(), "-o", outObu.string()}), 3);
        std::filesystem::remove(bad);
    }
    {
        // 10-bit 72x64 needs 8x8 leaves at the right edge -> accepted.
        const std::filesystem::path g = dir / "tenbit_72x64.y4m";
        writeFile(g.string(), hbdY4m420p10(72, 64));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", g.string(), "-o", outObu.string()}), 0);
        CHECK(std::filesystem::exists(outObu));
        std::filesystem::remove(outObu);
        std::filesystem::remove(g);
    }
    {
        // 10-bit partial-edge keyframe 128x96 is accepted on the generic grid.
        const std::filesystem::path g = dir / "tenbit_128x96.y4m";
        writeFile(g.string(), hbdY4m420p10(128, 96));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", g.string(), "-o", outObu.string()}), 0);
        CHECK(std::filesystem::exists(outObu));
        std::filesystem::remove(outObu);
        std::filesystem::remove(g);
    }
    {
        // 10-bit all-intra multi-frame and low-delay P are accepted.
        std::vector<std::uint8_t> two = hbdY4m420p10(128, 128);
        const std::string fr = "FRAME\n";
        two.insert(two.end(), fr.begin(), fr.end());
        const std::vector<std::uint8_t> raw = hbdRaw420p10(128, 128);
        two.insert(two.end(), raw.begin(), raw.end());
        const std::filesystem::path g = dir / "tenbit_two.y4m";
        writeFile(g.string(), two);
        const std::filesystem::path out10multi = dir / "tenbit_two.obu";
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", g.string(), "-o", out10multi.string()}), 0);
        CHECK(std::filesystem::exists(out10multi));
        std::filesystem::remove(out10multi);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", g.string(), "-o", outObu.string(), "--gop",
                         "2"}),
                 0);
        CHECK(std::filesystem::exists(outObu));
        std::filesystem::remove(outObu);
        std::filesystem::remove(g);
    }
    // encode errors -> 4: unsupported geometry, no frames.
    // 128x128 is supported since P4-3; 176x144 and 1280x720 since the P4-3
    // tail recursive tree. 130x128 is not a multiple of 8; 72x64 is accepted
    // through 8x8 partial-edge leaves.
    {
        std::vector<std::uint8_t> y(130 * 128, 0), u(65 * 64, 0), v(65 * 64, 0);
        const std::filesystem::path big = dir / "big.y4m";
        writeFile(big.string(), makeY4m420("YUV4MPEG2 W130 H128 F30:1 C420", {y}, {u}, {v}));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", big.string(), "-o", outObu.string()}), 4);
        std::filesystem::remove(big);
    }
    {
        // 72x64: 64 -> SPLIT, 32 -> SPLIT, 16 -> SPLIT, 8x8 leaf at (64,0).
        std::vector<std::uint8_t> y(72 * 64, 0), u(36 * 32, 0), v(36 * 32, 0);
        const std::filesystem::path g = dir / "g72x64.y4m";
        writeFile(g.string(), makeY4m420("YUV4MPEG2 W72 H64 F30:1 C420", {y}, {u}, {v}));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", g.string(), "-o", outObu.string()}), 0);
        CHECK(std::filesystem::exists(outObu));
        std::filesystem::remove(outObu);
        std::filesystem::remove(g);
    }
    {
        // P4-6 F0: a multi-frame y4m is no longer an encode error (all-intra
        // multi-frame, gop_size=0); two identical CS4 frames encode cleanly.
        const std::filesystem::path two = dir / "two.y4m";
        writeFile(two.string(), makeY4m420("YUV4MPEG2 W64 H64 F30:1 C420",
                                           {cs4Y(), cs4Y()}, {cs4U(), cs4U()}, {cs4V(), cs4V()}));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", two.string(), "-o", outObu.string()}), 0);
        std::filesystem::remove(two);
    }
    {
        const std::string h = "YUV4MPEG2 W64 H64 F30:1 C420\n";
        const std::filesystem::path empty = dir / "empty.y4m";
        writeFile(empty.string(), std::vector<std::uint8_t>(h.begin(), h.end()));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", empty.string(), "-o", outObu.string()}), 3);
        std::filesystem::remove(empty);
    }
    // write errors -> 5: output directory does not exist
    {
        const std::filesystem::path badOut = dir / "no_such_subdir" / "out.obu";
        std::filesystem::remove_all(dir / "no_such_subdir");
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", goodIn.string(), "-o", badOut.string()}), 5);
    }
    std::filesystem::remove(goodIn);
    std::filesystem::remove(outObu);
}

namespace {

// P4-6 F0 fixture: 4 deterministic CS4-derived 64x64 4:2:0 frames; frame 0 =
// the CS4 c32 base, frame 1 = down 4 luma rows / 2 chroma rows, frame 2 =
// right 4 luma cols / 2 chroma cols, frame 3 = down+right. Same formula as
// l19_encoder::f0FourFrameSources (the driver/artifact producer).
void f0Sources(std::vector<std::vector<std::uint8_t>>* ys,
               std::vector<std::vector<std::uint8_t>>* us,
               std::vector<std::vector<std::uint8_t>>* vs) {
    std::uint8_t baseY[64][64];
    std::uint8_t baseU[32][32];
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) baseY[r][c] = (r < 32) ? (std::uint8_t)(c + r + 1) : 0;
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) baseU[r][c] = (r < 16) ? (std::uint8_t)(2 * (c + r + 2)) : 0;
    const int shiftX[4] = {0, 0, 4, 4};
    const int shiftY[4] = {0, 4, 0, 4};
    ys->clear(); us->clear(); vs->clear();
    for (int f = 0; f < 4; ++f) {
        const int sx = shiftX[f] >> 1, sy = shiftY[f] >> 1;
        std::vector<std::uint8_t> y(64 * 64), u(32 * 32), v(32 * 32);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) {
                const int sr = r >= shiftY[f] ? r - shiftY[f] : 0;
                const int sc = c >= shiftX[f] ? c - shiftX[f] : 0;
                y[(std::size_t)r * 64 + c] = baseY[sr][sc];
            }
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) {
                const int sr = r >= sy ? r - sy : 0;
                const int sc = c >= sx ? c - sx : 0;
                u[(std::size_t)r * 32 + c] = baseU[sr][sc];
                v[(std::size_t)r * 32 + c] = (std::uint8_t)(255 - baseU[sr][sc]);
            }
        ys->push_back(std::move(y));
        us->push_back(std::move(u));
        vs->push_back(std::move(v));
    }
}

std::uint32_t le32At(const std::vector<std::uint8_t>& b, std::size_t off) {
    return (std::uint32_t)b[off] | ((std::uint32_t)b[off + 1] << 8) |
           ((std::uint32_t)b[off + 2] << 16) | ((std::uint32_t)b[off + 3] << 24);
}

}  // namespace

// P4-6 F0: the multi-frame all-intra C ABI session (gop_size=0): every sent
// frame is a KEY_FRAME with its own complete TU (TD + SPS + OBU_FRAME, the SPS
// repeated per KEY_FRAME like the reference packetizer), queued in order;
// receive_packet returns one TU per frame with its pts, then AGAIN until the
// flush marker, then EOF. The concatenation of the four TUs is the committed
// structural_f0_4frame.obu artifact.
TEST_CASE("P4-6 F0: C ABI multi-frame all-intra session == structural_f0_4frame.obu") {
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    std::vector<std::uint8_t> artifact;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_f0_4frame.obu",
                     &artifact));

    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 0;  // multi-frame all-intra
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_AGAIN);
    }
    std::vector<std::uint8_t> joined;
    for (int f = 0; f < 4; ++f) {
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, ys[(size_t)f].data(), us[(size_t)f].data(),
                                          vs[(size_t)f].data(), nullptr, (int64_t)(10 + f)),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK_EQ(pts, (int64_t)(10 + f));
        REQUIRE(size > 0);
        joined.insert(joined.end(), buf, buf + size);
        // One packet per frame; nothing else is queued yet; EOS not flushed.
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_AGAIN);
        // recon is the most recent frame's reconstruction (6,144 B layout).
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, 64);
        CHECK_EQ(rh, 64);
        REQUIRE(ru != nullptr);
        REQUIRE(rv != nullptr);
    }
    REQUIRE(joined.size() == artifact.size());
    for (std::size_t i = 0; i < artifact.size(); ++i)
        CHECK_EQ((int)joined[i], (int)artifact[i]);
    // Flush: END-OF-STREAM marker, then EOF; a send after flush is a state error.
    CHECK_EQ(av1_gpu_enc_send_frame(enc, nullptr, nullptr, nullptr, nullptr, 0), AV1_GPU_ENC_OK);
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_EOF);
    }
    CHECK_EQ(av1_gpu_enc_send_frame(enc, ys[0].data(), us[0].data(), vs[0].data(), nullptr, 0),
             AV1_GPU_ENC_ERR_STATE);
    CHECK_EQ(av1_gpu_enc_send_frame(enc, nullptr, nullptr, nullptr, nullptr, 0),
             AV1_GPU_ENC_ERR_STATE);
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("FFmpeg Phase 1: multi-frame C ABI queues sends before receives in PTS order") {
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    std::vector<std::uint8_t> artifact;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_f0_4frame.obu",
                     &artifact));

    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 0; // all-intra multi-frame
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);

    // Queue every send before receiving anything.
    for (int f = 0; f < 4; ++f) {
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, ys[(size_t)f].data(), us[(size_t)f].data(),
                                          vs[(size_t)f].data(), nullptr, (int64_t)(100 + f)),
                   AV1_GPU_ENC_OK);
    }
    std::vector<std::uint8_t> joined;
    for (int f = 0; f < 4; ++f) {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK_EQ(pts, (int64_t)(100 + f));
        REQUIRE(size > 0);
        joined.insert(joined.end(), buf, buf + size);
    }
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_AGAIN);
    }
    REQUIRE(joined.size() == artifact.size());
    for (std::size_t i = 0; i < artifact.size(); ++i)
        CHECK_EQ((int)joined[i], (int)artifact[i]);
    CHECK_EQ(av1_gpu_enc_send_frame(enc, nullptr, nullptr, nullptr, nullptr, 0), AV1_GPU_ENC_OK);
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_EOF);
    }
    av1_gpu_enc_destroy(enc);
}

// P4-6 F0: CLI 4-frame y4m -> all-intra multi-frame .obu == committed
// structural_f0_4frame.obu, --recon == committed f0_4frame_recon.raw (24,576 B
// = 4 frames), .ivf = DKIF/AV01 with frameCount 4 and one IVF frame per TU.
TEST_CASE("P4-6 F0: CLI 4-frame y4m == structural_f0_4frame.obu; IVF 4 frames; recon == raw") {
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    std::vector<std::uint8_t> artifact, rawWant;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_f0_4frame.obu",
                     &artifact));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/f0_4frame_recon.raw", &rawWant));
    REQUIRE(rawWant.size() == 4u * 6144u);

    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "f0_4.y4m";
    const std::filesystem::path outObu = dir / "f0_4.obu";
    const std::filesystem::path outIvf = dir / "f0_4.ivf";
    const std::filesystem::path outRaw = dir / "f0_4_recon.raw";
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W64 H64 F30:1 C420", ys, us, vs));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outObu.string(), "--recon",
                     outRaw.string()}),
             0);
    std::vector<std::uint8_t> gotObu, gotRaw;
    REQUIRE(readFile(outObu.string(), &gotObu));
    REQUIRE(readFile(outRaw.string(), &gotRaw));
    REQUIRE(gotObu.size() == artifact.size());
    for (std::size_t i = 0; i < artifact.size(); ++i) CHECK_EQ((int)gotObu[i], (int)artifact[i]);
    REQUIRE(gotRaw.size() == rawWant.size());
    for (std::size_t i = 0; i < rawWant.size(); ++i) CHECK_EQ((int)gotRaw[i], (int)rawWant[i]);

    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outIvf.string()}), 0);
    std::vector<std::uint8_t> ivf;
    REQUIRE(readFile(outIvf.string(), &ivf));
    REQUIRE(ivf.size() == 32 + 4 * 12 + artifact.size());
    CHECK_EQ((int)ivf[0], 'D');
    CHECK_EQ((int)ivf[1], 'K');
    CHECK_EQ((int)ivf[2], 'I');
    CHECK_EQ((int)ivf[3], 'F');
    CHECK_EQ((int)le32At(ivf, 8), 0x31305641);  // AV01
    CHECK_EQ((int)le32At(ivf, 24), 4);           // frame count = 4
    // Walk the 4 IVF frame headers: byte counts sum to the .obu size and
    // timestamps are 0..3.
    std::size_t pos = 32;
    std::size_t total = 0;
    for (int f = 0; f < 4; ++f) {
        const std::uint32_t n = le32At(ivf, pos);
        CHECK_EQ((int)le32At(ivf, pos + 4), f);
        CHECK_EQ((int)le32At(ivf, pos + 8), 0);
        pos += 12 + n;
        total += n;
    }
    CHECK_EQ(total, artifact.size());
    CHECK_EQ(pos, ivf.size());
    std::filesystem::remove(in);
    std::filesystem::remove(outObu);
    std::filesystem::remove(outIvf);
    std::filesystem::remove(outRaw);
}

// P4-6 F1: the low-delay P C ABI session (gop_size=4): frame 0 KEY_FRAME,
// frames 1..3 single-reference LAST P frames with primary_ref 0,
// refresh_frame_context BACKWARD, carried CDFs (counters reset) and the
// LD-CQP RPS refresh masks 0x02/0x04/0x01; one TU queued per frame with its
// pts, AGAIN until the flush marker, then EOF; same queue contract as F0.
// The four TUs concatenated are the committed structural_f1_4frame.obu and
// the per-frame recon is f1_4frame_recon.raw.
TEST_CASE("P4-10: C ABI 10-bit multi-tile keyframes encode") {
    const std::vector<std::uint8_t> raw = hbdRaw420p10(128, 128);
    struct TileCfg {
        int cols;
        int rows;
    };
    static const TileCfg cases[] = {{1, 0}, {0, 1}, {1, 1}};
    for (const TileCfg& tc : cases) {
        CAPTURE(tc.cols);
        CAPTURE(tc.rows);
        Av1GpuCfg cfg{};
        cfg.width = 128;
        cfg.height = 128;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 100;
        cfg.gop_size = 1;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 10;
        cfg.tile_cols_log2 = tc.cols;
        cfg.tile_rows_log2 = tc.rows;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        const int strides[3] = {256, 128, 128};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, raw.data(), raw.data() + 32768,
                                          raw.data() + 40960, strides, 0),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, 0);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, 128);
        CHECK_EQ(rh, 128);
        av1_gpu_enc_destroy(enc);
    }
}

TEST_CASE("P4-10: C ABI 10-bit low-delay P session encodes") {
    struct Sz {
        int W;
        int H;
    };
    static const Sz sizes[] = {{64, 64}, {128, 128}, {192, 128}};
    for (const Sz& sz : sizes)
    for (int qp : {0, 100}) {
        const int W = sz.W, H = sz.H;
        const std::vector<std::uint8_t> raw = hbdRaw420p10(W, H);
        const int yBytes = W * H * 2;
        const int cBytes = (W / 2) * (H / 2) * 2;
        CAPTURE(qp);
        CAPTURE(W);
        CAPTURE(H);
        Av1GpuCfg cfg{};
        cfg.width = W;
        cfg.height = H;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = qp;
        cfg.gop_size = 4;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 10;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        const int strides[3] = {W * 2, (W / 2) * 2, (W / 2) * 2};
        for (int f = 0; f < 4; ++f) {
            REQUIRE_EQ(av1_gpu_enc_send_frame(enc, raw.data(), raw.data() + yBytes,
                                              raw.data() + yBytes + cBytes, strides, f),
                       AV1_GPU_ENC_OK);
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = -1;
            REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
            CHECK(size > 0);
            CHECK_EQ(pts, (int64_t)f);
            const uint8_t* ry = nullptr;
            const uint8_t* ru = nullptr;
            const uint8_t* rv = nullptr;
            int rw = 0, rh = 0;
            REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
            CHECK_EQ(rw, W);
            CHECK_EQ(rh, H);
            REQUIRE(ry != nullptr);
            REQUIRE(ru != nullptr);
            REQUIRE(rv != nullptr);
            if (qp == 0) {
                CHECK(std::memcmp(ry, raw.data(), (std::size_t)yBytes) == 0);
                CHECK(std::memcmp(ru, raw.data() + yBytes, (std::size_t)cBytes) == 0);
                CHECK(std::memcmp(rv, raw.data() + yBytes + cBytes, (std::size_t)cBytes) == 0);
            }
        }
        av1_gpu_enc_destroy(enc);
    }
}

TEST_CASE("P4-10: C ABI 10-bit lossless multi-tile keyframes reconstruct exactly") {
    const std::vector<std::uint8_t> raw = hbdRaw420p10(128, 128);
    Av1GpuCfg cfg{};
    cfg.width = 128;
    cfg.height = 128;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 0;
    cfg.gop_size = 0;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 10;
    cfg.tile_cols_log2 = 1;
    cfg.tile_rows_log2 = 1;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    const int strides[3] = {256, 128, 128};
    for (int f = 0; f < 2; ++f) {
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, raw.data(), raw.data() + 32768,
                                          raw.data() + 40960, strides, f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        REQUIRE_EQ(rw, 128);
        REQUIRE_EQ(rh, 128);
        REQUIRE(ry != nullptr);
        REQUIRE(ru != nullptr);
        REQUIRE(rv != nullptr);
        CHECK(std::memcmp(ry, raw.data(), 32768) == 0);
        CHECK(std::memcmp(ru, raw.data() + 32768, 8192) == 0);
        CHECK(std::memcmp(rv, raw.data() + 40960, 8192) == 0);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-10: C ABI lossless 10-bit keyframes reconstruct exactly") {
    for (int ci = 0; ci < 2; ++ci) {
        const int W = ci == 0 ?
            64
            : 176;
        const int H = ci == 0 ?
            64
            : 144;
        CAPTURE(W);
        CAPTURE(H);
        const std::vector<std::uint8_t> raw = hbdRaw420p10(W, H);
        Av1GpuCfg cfg{};
        cfg.width = W;
        cfg.height = H;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 0;
        cfg.gop_size = 1;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 10;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        const int yBytes = W * H * 2;
        const int cBytes = (W / 2) * (H / 2) * 2;
        const int strides[3] = {W * 2, (W / 2) * 2, (W / 2) * 2};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, raw.data(), raw.data() + yBytes,
                                          raw.data() + yBytes + cBytes, strides, 7),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, 7);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, W);
        CHECK_EQ(rh, H);
        REQUIRE(ry != nullptr);
        REQUIRE(ru != nullptr);
        REQUIRE(rv != nullptr);
        CHECK(std::memcmp(ry, raw.data(), (std::size_t)yBytes) == 0);
        CHECK(std::memcmp(ru, raw.data() + yBytes, (std::size_t)cBytes) == 0);
        CHECK(std::memcmp(rv, raw.data() + yBytes + cBytes, (std::size_t)cBytes) == 0);
        av1_gpu_enc_destroy(enc);
    }
}

TEST_CASE("P4-10: C ABI 10-bit mono keyframes encode and lossless reconstructs") {
    std::vector<std::uint8_t> y(64 * 64 * 2);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) {
            const unsigned val = (unsigned)((c * 7 + r * 11 + 64) & 1023);
            y[(std::size_t)(r * 64 + c) * 2] = (std::uint8_t)(val & 255);
            y[(std::size_t)(r * 64 + c) * 2 + 1] = (std::uint8_t)(val >> 8);
        }
    for (int qp : {0, 100}) {
        CAPTURE(qp);
        Av1GpuCfg cfg{};
        cfg.width = 64;
        cfg.height = 64;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = qp;
        cfg.gop_size = 1;
        cfg.chroma = AV1_GPU_CHROMA_MONO;
        cfg.bit_depth = 10;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        const int strides[3] = {128, 0, 0};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), nullptr, nullptr, strides, 0),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, 0);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, 64);
        CHECK_EQ(rh, 64);
        REQUIRE(ry != nullptr);
        CHECK(ru == nullptr);
        CHECK(rv == nullptr);
        if (qp == 0) CHECK(std::memcmp(ry, y.data(), y.size()) == 0);
        av1_gpu_enc_destroy(enc);
    }
}

TEST_CASE("P4-10: C ABI 10-bit mono multi-tile lossless keyframes reconstruct exactly") {
    const int W = 128, H = 128;
    std::vector<std::uint8_t> y((std::size_t)W * H * 2);
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c) {
            const unsigned val = (unsigned)((c * 7 + r * 11 + 64) & 1023);
            y[(std::size_t)(r * W + c) * 2] = (std::uint8_t)(val & 255);
            y[(std::size_t)(r * W + c) * 2 + 1] = (std::uint8_t)(val >> 8);
        }
    Av1GpuCfg cfg{};
    cfg.width = W;
    cfg.height = H;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 0;
    cfg.gop_size = 0;
    cfg.chroma = AV1_GPU_CHROMA_MONO;
    cfg.bit_depth = 10;
    cfg.tile_cols_log2 = 1;
    cfg.tile_rows_log2 = 0;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    const int strides[3] = {W * 2, 0, 0};
    for (int f = 0; f < 2; ++f) {
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), nullptr, nullptr, strides, f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        REQUIRE_EQ(rw, W);
        REQUIRE_EQ(rh, H);
        REQUIRE(ry != nullptr);
        CHECK(ru == nullptr);
        CHECK(rv == nullptr);
        CHECK(std::memcmp(ry, y.data(), y.size()) == 0);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-6 F1: C ABI low-delay P session (gop_size=4) == structural_f1_4frame.obu") {
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    std::vector<std::uint8_t> artifact, rawWant;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_f1_4frame.obu",
                     &artifact));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/f1_4frame_recon.raw", &rawWant));
    REQUIRE(rawWant.size() == 4u * 6144u);

    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 4;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_AGAIN);
    }
    std::vector<std::uint8_t> joined, recon;
    for (int f = 0; f < 4; ++f) {
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, ys[(size_t)f].data(), us[(size_t)f].data(),
                                          vs[(size_t)f].data(), nullptr, (int64_t)(20 + f)),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK_EQ(pts, (int64_t)(20 + f));
        REQUIRE(size > 0);
        joined.insert(joined.end(), buf, buf + size);
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_AGAIN);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, 64);
        CHECK_EQ(rh, 64);
        REQUIRE(ru != nullptr);
        REQUIRE(rv != nullptr);
        recon.insert(recon.end(), ry, ry + 64 * 64);
        recon.insert(recon.end(), ru, ru + 32 * 32);
        recon.insert(recon.end(), rv, rv + 32 * 32);
    }
    REQUIRE(joined.size() == artifact.size());
    for (std::size_t i = 0; i < artifact.size(); ++i)
        CHECK_EQ((int)joined[i], (int)artifact[i]);
    REQUIRE(recon.size() == rawWant.size());
    for (std::size_t i = 0; i < rawWant.size(); ++i) CHECK_EQ((int)recon[i], (int)rawWant[i]);
    // Flush then EOF; sends after flush are state errors (frames before flush
    // are accepted: the low-delay P session is multi-frame).
    CHECK_EQ(av1_gpu_enc_send_frame(enc, nullptr, nullptr, nullptr, nullptr, 0), AV1_GPU_ENC_OK);
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_EOF);
    }
    CHECK_EQ(av1_gpu_enc_send_frame(enc, ys[0].data(), us[0].data(), vs[0].data(), nullptr, 0),
             AV1_GPU_ENC_ERR_STATE);
    CHECK_EQ(av1_gpu_enc_send_frame(enc, nullptr, nullptr, nullptr, nullptr, 0),
             AV1_GPU_ENC_ERR_STATE);
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-6 F1: low-delay P accepts non-30 fps and non-100 qp") {
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    auto run = [&](int qp, int fn, int fd, int maxW, int maxH, int level,
                   std::vector<std::uint8_t>* packets,
                   std::vector<std::uint8_t>* recon) -> bool {
        Av1GpuCfg cfg;
        std::memset(&cfg, 0, sizeof(cfg));
        cfg.width = 64;
        cfg.height = 64;
        cfg.max_width = maxW;
        cfg.max_height = maxH;
        cfg.level = level;
        cfg.fps_num = fn;
        cfg.fps_den = fd;
        cfg.qp = qp;
        cfg.gop_size = 4;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        if (enc == nullptr) return false;
        for (int f = 0; f < 4; ++f) {
            if (av1_gpu_enc_send_frame(enc, ys[(size_t)f].data(), us[(size_t)f].data(),
                                        vs[(size_t)f].data(), nullptr, (int64_t)f) !=
                AV1_GPU_ENC_OK) {
                av1_gpu_enc_destroy(enc);
                return false;
            }
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = 0;
            if (av1_gpu_enc_receive_packet(enc, &buf, &size, &pts) != AV1_GPU_ENC_OK ||
                size == 0 || pts != (int64_t)f) {
                av1_gpu_enc_destroy(enc);
                return false;
            }
            packets->insert(packets->end(), buf, buf + size);
            const uint8_t* ry = nullptr;
            const uint8_t* ru = nullptr;
            const uint8_t* rv = nullptr;
            int rw = 0, rh = 0;
            if (av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh) != AV1_GPU_ENC_OK) {
                av1_gpu_enc_destroy(enc);
                return false;
            }
            recon->insert(recon->end(), ry, ry + rw * rh);
        }
        av1_gpu_enc_destroy(enc);
        return true;
    };
    std::vector<std::uint8_t> p100, r100, p50, r50, p25, r25, p60, r60;
    std::vector<std::uint8_t> pmax, rmax, plevel, rlevel;
    REQUIRE(run(100, 30, 1, 0, 0, 0, &p100, &r100));
    REQUIRE(run(50, 30, 1, 0, 0, 0, &p50, &r50));
    REQUIRE(run(100, 25, 1, 0, 0, 0, &p25, &r25));
    REQUIRE(run(100, 60, 1, 0, 0, 0, &p60, &r60));
    REQUIRE(run(100, 30, 1, 128, 64, 0, &pmax, &rmax));
    REQUIRE(run(100, 30, 1, 0, 0, 40, &plevel, &rlevel));
    CHECK(p50 != p100);
    CHECK(r50 != r100);
    CHECK(!p25.empty());
    CHECK(!p60.empty());
    CHECK(!pmax.empty());
    CHECK(!plevel.empty());
}

TEST_CASE("P4-6 F1: low-delay P supports multi-tile 64x64 grids") {
    struct Cell {
        int W;
        int H;
        int tileCols;
        int tileRows;
        int restoration;
    };
    static const Cell cells[] = {{128, 128, 0, 0, 0}, {128, 128, 0, 0, 1},
                                  {128, 128, 1, 1, 0}, {128, 64, 0, 0, 0},
                                  {64, 128, 0, 0, 0}, {256, 128, 0, 0, 0},
                                  {192, 128, 0, 0, 0}, {192, 128, 2, 1, 0}};
    for (const Cell& c : cells) {
        CAPTURE(c.W);
        CAPTURE(c.H);
        Av1GpuCfg cfg{};
        cfg.width = c.W;
        cfg.height = c.H;
        cfg.tile_cols_log2 = c.tileCols;
        cfg.tile_rows_log2 = c.tileRows;
        cfg.restoration = c.restoration;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 100;
        cfg.gop_size = 4;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        const int cw = c.W / 2, ch = c.H / 2;
        std::vector<std::uint8_t> y((std::size_t)c.W * c.H);
        std::vector<std::uint8_t> u((std::size_t)cw * ch);
        std::vector<std::uint8_t> v((std::size_t)cw * ch);
        for (int f = 0; f < 4; ++f) {
            for (int r = 0; r < c.H; ++r)
                for (int x = 0; x < c.W; ++x)
                    y[(std::size_t)r * c.W + x] =
                        static_cast<std::uint8_t>((x * 3 + r * 5 + f * 7 + 11) & 255);
            for (int r = 0; r < ch; ++r)
                for (int x = 0; x < cw; ++x) {
                    const std::uint8_t uv =
                        static_cast<std::uint8_t>((x * 7 + r * 3 + f * 5 + 29) & 255);
                    u[(std::size_t)r * cw + x] = uv;
                    v[(std::size_t)r * cw + x] = static_cast<std::uint8_t>(255 - uv);
                }
            const int strides[3] = {c.W, cw, cw};
            REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, f),
                       AV1_GPU_ENC_OK);
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = -1;
            REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
            CHECK(size > 0);
            CHECK_EQ(pts, (int64_t)f);
        }
        av1_gpu_enc_destroy(enc);
    }
}

TEST_CASE("P4-6 F1: lossless low-delay P session reconstructs exactly") {
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    Av1GpuCfg cfg{};
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 0;
    cfg.gop_size = 4;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    for (int f = 0; f < 4; ++f) {
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, ys[(size_t)f].data(), us[(size_t)f].data(),
                                           vs[(size_t)f].data(), nullptr, (int64_t)f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        REQUIRE_EQ(rw, 64);
        REQUIRE_EQ(rh, 64);
        CHECK(std::memcmp(ry, ys[(size_t)f].data(), ys[(size_t)f].size()) == 0);
        CHECK(std::memcmp(ru, us[(size_t)f].data(), us[(size_t)f].size()) == 0);
        CHECK(std::memcmp(rv, vs[(size_t)f].data(), vs[(size_t)f].size()) == 0);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-6 F1: mono low-delay P session encodes") {
    Av1GpuCfg cfg{};
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 4;
    cfg.chroma = AV1_GPU_CHROMA_MONO;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> y(64 * 64);
    for (int f = 0; f < 4; ++f) {
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                y[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>((c * 3 + r * 5 + f * 7 + 11) & 255);
        const int strides[3] = {64, 0, 0};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), nullptr, nullptr, strides, f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        CHECK_EQ(rw, 64);
        CHECK_EQ(rh, 64);
        CHECK(ru == nullptr);
        CHECK(rv == nullptr);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-9: lossless multi-tile low-delay P reconstructs exactly") {
    Av1GpuCfg cfg{};
    cfg.width = 128;
    cfg.height = 128;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 0;
    cfg.gop_size = 4;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> y(128 * 128), u(64 * 64), v(64 * 64);
    for (int f = 0; f < 4; ++f) {
        for (int r = 0; r < 128; ++r)
            for (int c = 0; c < 128; ++c)
                y[(std::size_t)r * 128 + c] =
                    static_cast<std::uint8_t>((c * 3 + r * 5 + f * 7 + 11) & 255);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) {
                u[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>((c * 7 + r * 3 + f * 5 + 29) & 255);
                v[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>(255 - u[(std::size_t)r * 64 + c]);
            }
        const int strides[3] = {128, 64, 64};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        REQUIRE_EQ(rw, 128);
        REQUIRE_EQ(rh, 128);
        CHECK(std::memcmp(ry, y.data(), y.size()) == 0);
        CHECK(std::memcmp(ru, u.data(), u.size()) == 0);
        CHECK(std::memcmp(rv, v.data(), v.size()) == 0);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-9: mono lossless low-delay P reconstructs exactly") {
    Av1GpuCfg cfg{};
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 0;
    cfg.gop_size = 4;
    cfg.chroma = AV1_GPU_CHROMA_MONO;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> y(64 * 64);
    for (int f = 0; f < 4; ++f) {
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                y[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>((c * 3 + r * 5 + f * 7 + 11) & 255);
        const int strides[3] = {64, 0, 0};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), nullptr, nullptr, strides, f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        REQUIRE_EQ(rw, 64);
        REQUIRE_EQ(rh, 64);
        CHECK(std::memcmp(ry, y.data(), y.size()) == 0);
        CHECK(ru == nullptr);
        CHECK(rv == nullptr);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("Checkpoint 1: C ABI keyframes cover every accepted residue class") {
    const int residues[6] = {0, 16, 32, 40, 48, 56};
    const auto splitOk = [](int r) { return r == 0 || r == 16 || r == 32 || r == 48; };
    const auto leafOk = [](int r) { return r == 0 || r == 40 || r == 48 || r == 56; };
    int cases = 0;
    for (int rw : residues) {
        for (int rh : residues) {
            if (!((splitOk(rw) && splitOk(rh)) || (leafOk(rw) && leafOk(rh)))) continue;
            const int W = rw == 0 ? 64 : rw;
            const int H = rh == 0 ? 64 : rh;
            CAPTURE(W);
            CAPTURE(H);
            std::vector<std::uint8_t> y((std::size_t)W * H), u((std::size_t)(W / 2) * (H / 2)),
                v((std::size_t)(W / 2) * (H / 2));
            for (int r = 0; r < H; ++r)
                for (int c = 0; c < W; ++c)
                    y[(std::size_t)r * W + c] = static_cast<std::uint8_t>((c * 3 + r * 5 + 11) & 255);
            for (int r = 0; r < H / 2; ++r)
                for (int c = 0; c < W / 2; ++c) {
                    const std::uint8_t uv =
                        static_cast<std::uint8_t>((c * 7 + r * 3 + 29) & 255);
                    u[(std::size_t)r * (W / 2) + c] = uv;
                    v[(std::size_t)r * (W / 2) + c] = static_cast<std::uint8_t>(255 - uv);
                }
            Av1GpuCfg cfg{};
            cfg.width = W;
            cfg.height = H;
            cfg.fps_num = 30;
            cfg.fps_den = 1;
            cfg.qp = 100;
            cfg.gop_size = 1;
            cfg.chroma = AV1_GPU_CHROMA_420;
            cfg.bit_depth = 8;
            Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
            REQUIRE(enc != nullptr);
            const int strides[3] = {W, W / 2, W / 2};
            REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, 0),
                       AV1_GPU_ENC_OK);
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = -1;
            REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
            CHECK(size > 0);
            CHECK_EQ(pts, 0);
            const uint8_t* ry = nullptr;
            const uint8_t* ru = nullptr;
            const uint8_t* rv = nullptr;
            int recW = 0, recH = 0;
            REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &recW, &recH), AV1_GPU_ENC_OK);
            CHECK_EQ(recW, W);
            CHECK_EQ(recH, H);
            av1_gpu_enc_destroy(enc);
            ++cases;
        }
    }
    CHECK(cases == 28);
}

TEST_CASE("Checkpoint 1: lossless mono single and two-frame keyframes reconstruct exactly") {
    std::vector<std::uint8_t> y0(64 * 64), y1(64 * 64);
    for (int i = 0; i < 64 * 64; ++i) {
        y0[(std::size_t)i] = static_cast<std::uint8_t>((i * 3 + 7) & 255);
        y1[(std::size_t)i] = static_cast<std::uint8_t>((i * 5 + 19) & 255);
    }
    Av1GpuCfg cfg{};
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 0;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_MONO;
    cfg.bit_depth = 8;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    const int strides[3] = {64, 0, 0};
    REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y0.data(), nullptr, nullptr, strides, 0),
               AV1_GPU_ENC_OK);
    std::uint8_t* buf = nullptr;
    std::size_t size = 0;
    int64_t pts = -1;
    REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
    CHECK(size > 0);
    const uint8_t* ry = nullptr;
    const uint8_t* ru = nullptr;
    const uint8_t* rv = nullptr;
    int rw = 0, rh = 0;
    REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
    REQUIRE_EQ(rw, 64);
    REQUIRE_EQ(rh, 64);
    CHECK(std::memcmp(ry, y0.data(), y0.size()) == 0);
    av1_gpu_enc_destroy(enc);

    cfg.gop_size = 0;  // all-intra multi-frame
    enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    for (int f = 0; f < 2; ++f) {
        const std::vector<std::uint8_t>& src = f == 0 ? y0 : y1;
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, src.data(), nullptr, nullptr, strides, f),
                   AV1_GPU_ENC_OK);
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
        int rw2 = 0, rh2 = 0;
        const uint8_t* ry2 = nullptr;
        const uint8_t* ru2 = nullptr;
        const uint8_t* rv2 = nullptr;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry2, &ru2, &rv2, &rw2, &rh2), AV1_GPU_ENC_OK);
        REQUIRE_EQ(rw2, 64);
        REQUIRE_EQ(rh2, 64);
        CHECK(std::memcmp(ry2, src.data(), src.size()) == 0);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-10: C ABI 10-bit all-intra multi-frame queues complete frames") {
    const std::vector<std::uint8_t> raw = hbdRaw420p10(128, 128);
    REQUIRE(raw.size() == 49152u);
    const std::uint8_t* y = raw.data();
    const std::uint8_t* u = raw.data() + 32768;
    const std::uint8_t* v = raw.data() + 40960;
    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 128;
    cfg.height = 128;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 0; // all-intra multi-frame
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 10;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y, u, v, nullptr, 101), AV1_GPU_ENC_OK);
    REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y, u, v, nullptr, 102), AV1_GPU_ENC_OK);
    for (int i = 0; i < 2; ++i) {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK_EQ(pts, (int64_t)(101 + i));
        CHECK(size > 0);
    }
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_AGAIN);
    }
    CHECK_EQ(av1_gpu_enc_send_frame(enc, nullptr, nullptr, nullptr, nullptr, 0), AV1_GPU_ENC_OK);
    {
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        CHECK_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_EOF);
    }
    av1_gpu_enc_destroy(enc);
}

// P4-6 F1: CLI --gop 4 over the same 4-frame y4m == structural_f1_4frame.obu,
// --recon == f1_4frame_recon.raw, .ivf = DKIF/AV01 with frameCount 4 and one
// IVF frame per TU. Without --gop the multi-frame path stays F0 all-intra.
TEST_CASE("P4-6 F1: CLI 4-frame y4m --gop 4 == structural_f1_4frame.obu; IVF 4 frames; recon == raw") {
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    std::vector<std::uint8_t> artifact, rawWant;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_f1_4frame.obu",
                     &artifact));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/f1_4frame_recon.raw", &rawWant));
    REQUIRE(rawWant.size() == 4u * 6144u);

    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "f1_4.y4m";
    const std::filesystem::path outObu = dir / "f1_4.obu";
    const std::filesystem::path outIvf = dir / "f1_4.ivf";
    const std::filesystem::path outRaw = dir / "f1_4_recon.raw";
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W64 H64 F30:1 C420", ys, us, vs));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outObu.string(), "--gop", "4",
                     "--recon", outRaw.string()}),
             0);
    std::vector<std::uint8_t> gotObu, gotRaw;
    REQUIRE(readFile(outObu.string(), &gotObu));
    REQUIRE(readFile(outRaw.string(), &gotRaw));
    REQUIRE(gotObu.size() == artifact.size());
    for (std::size_t i = 0; i < artifact.size(); ++i) CHECK_EQ((int)gotObu[i], (int)artifact[i]);
    REQUIRE(gotRaw.size() == rawWant.size());
    for (std::size_t i = 0; i < rawWant.size(); ++i) CHECK_EQ((int)gotRaw[i], (int)rawWant[i]);

    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outIvf.string(), "--gop", "4"}), 0);
    std::vector<std::uint8_t> ivf;
    REQUIRE(readFile(outIvf.string(), &ivf));
    REQUIRE(ivf.size() == 32 + 4 * 12 + artifact.size());
    CHECK_EQ((int)le32At(ivf, 8), 0x31305641);  // AV01
    CHECK_EQ((int)le32At(ivf, 24), 4);           // frame count = 4
    std::size_t pos = 32, total = 0;
    for (int f = 0; f < 4; ++f) {
        const std::uint32_t n = le32At(ivf, pos);
        CHECK_EQ((int)le32At(ivf, pos + 4), f);
        CHECK_EQ((int)le32At(ivf, pos + 8), 0);
        pos += 12 + n;
        total += n;
    }
    CHECK_EQ(total, artifact.size());
    CHECK_EQ(pos, ivf.size());
    std::filesystem::remove(in);
    std::filesystem::remove(outObu);
    std::filesystem::remove(outIvf);
    std::filesystem::remove(outRaw);
}

// P4-6 F1: --gop usage errors (exit 2) + low-delay P create surface refusals.
TEST_CASE("P4-6 F1: --gop usage errors + low-delay P create refusals") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "f1_bad.y4m";
    const std::filesystem::path out = dir / "f1_bad.obu";
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W64 H64 F30:1 C420", {cs4Y()}, {cs4U()},
                                      {cs4V()}));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--gop"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--gop", "1"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--gop", "0"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--gop", "abc"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--gop", "256"}), 2);

    Av1GpuCfg base;
    std::memset(&base, 0, sizeof(base));
    base.width = 64;
    base.height = 64;
    base.fps_num = 30;
    base.fps_den = 1;
    base.qp = 100;
    base.gop_size = 4;
    base.chroma = AV1_GPU_CHROMA_420;
    base.bit_depth = 8;
    struct BadCfg {
        const char* what;
        void (*mutate)(Av1GpuCfg*);
    };
    static const BadCfg bad[] = {
        {"gop_size -1", [](Av1GpuCfg* c) { c->gop_size = -1; }},
        {"gop_size 4 96x64 (not a multiple of 64)",
         [](Av1GpuCfg* c) { c->width = 96; }},
    };
    for (const BadCfg& b : bad) {
        CAPTURE(b.what);
        Av1GpuCfg c = base;
        b.mutate(&c);
        CHECK(av1_gpu_enc_create(&c) == nullptr);
        CHECK_FALSE(std::string(av1_gpu_enc_last_create_error()).empty());
    }
    std::filesystem::remove(in);
    std::filesystem::remove(out);
}

// P4-4: multi-tile keyframe CLI/C ABI. 128x128 --tiles 2x1 == the committed
// 2-tile-column artifact; 256x128 --tiles 2x2 == the committed 4-tile
// artifact; --recon == the committed recon raw; .ivf wraps the same TU;
// --tiles 1x1 (and no --tiles) keeps the single-tile grid artifact
// byte-identical; the C ABI tile_cols_log2/tile_rows_log2 fields drive the
// same streams.
TEST_CASE("P4-4: CLI/C ABI --tiles 2x1 (128x128) and 2x2 (256x128) == committed multi-tile artifacts") {
    std::vector<std::uint8_t> obu2, raw2, obu4, raw4, single128;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_128x128_tiles2.obu",
                     &obu2));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/keyframe_128x128_tiles2_recon.raw",
                     &raw2));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_256x128_tiles4.obu",
                     &obu4));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/keyframe_256x128_tiles4_recon.raw",
                     &raw4));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_grid_128x128.obu",
                     &single128));
    REQUIRE(raw2.size() == 24576u);
    REQUIRE(raw4.size() == 49152u);

    const std::filesystem::path dir = testDir();
    const std::filesystem::path in2 = dir / "tiles2_128.y4m";
    const std::filesystem::path in4 = dir / "tiles4_256x128.y4m";
    const std::filesystem::path out2 = dir / "tiles2_128.obu";
    const std::filesystem::path out4 = dir / "tiles4_256x128.obu";
    const std::filesystem::path rawOut2 = dir / "tiles2_128_recon.raw";
    const std::filesystem::path rawOut4 = dir / "tiles4_256x128_recon.raw";
    const std::filesystem::path outIvf = dir / "tiles2_128.ivf";
    const std::filesystem::path out11 = dir / "tiles_1x1.obu";
    writeFile(in2.string(), fixtureGridY4m420(128, 128));
    writeFile(in4.string(), fixtureGridY4m420(256, 128));

    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in2.string(), "-o", out2.string(), "--qp", "100",
                     "--tiles", "2x1", "--recon", rawOut2.string()}),
             0);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in4.string(), "-o", out4.string(), "--qp", "100",
                     "--tiles", "2x2", "--recon", rawOut4.string()}),
             0);
    std::vector<std::uint8_t> got2, got4, gotRaw2, gotRaw4;
    REQUIRE(readFile(out2.string(), &got2));
    REQUIRE(readFile(out4.string(), &got4));
    REQUIRE(readFile(rawOut2.string(), &gotRaw2));
    REQUIRE(readFile(rawOut4.string(), &gotRaw4));
    REQUIRE(got2.size() == obu2.size());
    REQUIRE(got4.size() == obu4.size());
    for (std::size_t i = 0; i < obu2.size(); ++i) CHECK_EQ((int)got2[i], (int)obu2[i]);
    for (std::size_t i = 0; i < obu4.size(); ++i) CHECK_EQ((int)got4[i], (int)obu4[i]);
    REQUIRE(gotRaw2.size() == raw2.size());
    REQUIRE(gotRaw4.size() == raw4.size());
    for (std::size_t i = 0; i < raw2.size(); ++i) CHECK_EQ((int)gotRaw2[i], (int)raw2[i]);
    for (std::size_t i = 0; i < raw4.size(); ++i) CHECK_EQ((int)gotRaw4[i], (int)raw4[i]);

    // 1x1 (and the default) stays the single-tile grid stream: byte-identical
    // to the committed 128x128 single-tile artifact.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in2.string(), "-o", out11.string(), "--qp", "100",
                     "--tiles", "1x1"}),
             0);
    std::vector<std::uint8_t> got11;
    REQUIRE(readFile(out11.string(), &got11));
    REQUIRE(got11.size() == single128.size());
    for (std::size_t i = 0; i < single128.size(); ++i)
        CHECK_EQ((int)got11[i], (int)single128[i]);

    // IVF wraps the same multi-tile TU: DKIF/AV01, one frame.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in2.string(), "-o", outIvf.string(), "--qp", "100",
                     "--tiles", "2x1"}),
             0);
    std::vector<std::uint8_t> ivf;
    REQUIRE(readFile(outIvf.string(), &ivf));
    REQUIRE(ivf.size() == 32 + 12 + obu2.size());
    CHECK_EQ((int)le32At(ivf, 8), 0x31305641);
    CHECK_EQ((int)le32At(ivf, 24), 1);
    CHECK_EQ((int)le32At(ivf, 32), (int)obu2.size());
    for (std::size_t i = 0; i < obu2.size(); ++i)
        CHECK_EQ((int)ivf[32 + 12 + i], (int)obu2[i]);

    // C ABI: tile_cols_log2/tile_rows_log2 (additive tail fields).
    {
        struct One {
            int w, h, tcl, trl;
            const std::vector<std::uint8_t>* obu;
            const std::vector<std::uint8_t>* raw;
        };
        const One cases[2] = {{128, 128, 1, 0, &obu2, &raw2}, {256, 128, 1, 1, &obu4, &raw4}};
        for (const One& c : cases) {
            CAPTURE(c.w);
            CAPTURE(c.h);
            Av1GpuCfg cfg;
            std::memset(&cfg, 0, sizeof(cfg));
            cfg.width = c.w;
            cfg.height = c.h;
            cfg.fps_num = 30;
            cfg.fps_den = 1;
            cfg.qp = 100;
            cfg.gop_size = 1;
            cfg.chroma = AV1_GPU_CHROMA_420;
            cfg.bit_depth = 8;
            cfg.tile_cols_log2 = c.tcl;
            cfg.tile_rows_log2 = c.trl;
            Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
            REQUIRE(enc != nullptr);
            const std::vector<std::uint8_t> y = gridY(c.w, c.h);
            const std::vector<std::uint8_t> u = gridU(c.w / 2, c.h / 2);
            const std::vector<std::uint8_t> v = gridV(u);
            REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), nullptr, 7),
                       AV1_GPU_ENC_OK);
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = 0;
            REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
            CHECK_EQ(pts, 7);
            REQUIRE(size == c.obu->size());
            for (std::size_t i = 0; i < size; ++i) CHECK_EQ((int)buf[i], (int)(*c.obu)[i]);
            const uint8_t* ry = nullptr;
            const uint8_t* ru = nullptr;
            const uint8_t* rv = nullptr;
            int rw = 0, rh = 0;
            REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
            REQUIRE(rw == c.w);
            REQUIRE(rh == c.h);
            const std::size_t ysz = (std::size_t)c.w * c.h;
            const std::size_t csz = ysz / 4;
            REQUIRE(c.raw->size() == ysz + 2 * csz);
            for (std::size_t i = 0; i < ysz; ++i) CHECK_EQ((int)ry[i], (int)(*c.raw)[i]);
            for (std::size_t i = 0; i < csz; ++i) {
                CHECK_EQ((int)ru[i], (int)(*c.raw)[ysz + i]);
                CHECK_EQ((int)rv[i], (int)(*c.raw)[ysz + csz + i]);
            }
            av1_gpu_enc_destroy(enc);
        }
    }
    std::filesystem::remove(in2);
    std::filesystem::remove(in4);
    std::filesystem::remove(out2);
    std::filesystem::remove(out4);
    std::filesystem::remove(rawOut2);
    std::filesystem::remove(rawOut4);
    std::filesystem::remove(outIvf);
    std::filesystem::remove(out11);
}

// P4-4: --tiles usage errors (exit 2) + multi-tile session create refusals.
TEST_CASE("P4-6 F0: all-intra multi-frame restoration encodes") {
    Av1GpuCfg cfg{};
    cfg.width = 128;
    cfg.height = 128;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 0;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    cfg.restoration = 1;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> y(128 * 128), u(64 * 64), v(64 * 64);
    for (int f = 0; f < 2; ++f) {
        for (int r = 0; r < 128; ++r)
            for (int c = 0; c < 128; ++c)
                y[(std::size_t)r * 128 + c] =
                    static_cast<std::uint8_t>((c * 3 + r * 5 + f * 7 + 11) & 255);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) {
                u[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>((c * 7 + r * 3 + f * 5 + 29) & 255);
                v[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>(255 - u[(std::size_t)r * 64 + c]);
            }
        const int strides[3] = {128, 64, 64};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("CDEF-4d R4b-3: C ABI multi-tile keyframe restoration encodes") {
    const int W = 128, H = 128;
    std::vector<std::uint8_t> y(static_cast<std::size_t>(W) * H);
    std::vector<std::uint8_t> u(static_cast<std::size_t>(W / 2) * (H / 2));
    std::vector<std::uint8_t> v(u.size());
    std::uint32_t s = 123456789u;
    for (int r = 0; r < H; ++r)
        for (int c = 0; c < W; ++c) {
            s = s * 1664525u + 1013904223u;
            y[static_cast<std::size_t>(r) * W + c] = static_cast<std::uint8_t>(
                (((s >> 16) & 0x7u) + (c * 3 + r * 5 + 11)) & 0xff);
        }
    for (int r = 0; r < H / 2; ++r)
        for (int c = 0; c < W / 2; ++c) {
            s = s * 1664525u + 1013904223u;
            const std::size_t i = static_cast<std::size_t>(r) * (W / 2) + c;
            u[i] = static_cast<std::uint8_t>((((s >> 16) & 0x7u) + (c * 7 + r * 3 + 29)) & 0xff);
            v[i] = static_cast<std::uint8_t>(255 - u[i]);
        }
    auto encodeKey = [&](int restoration, std::vector<std::uint8_t>* packet,
                          std::vector<std::uint8_t>* recon) {
        Av1GpuCfg cfg{};
        cfg.width = W;
        cfg.height = H;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 100;
        cfg.gop_size = 1;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        cfg.tile_cols_log2 = 1;
        cfg.restoration = restoration;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        if (enc == nullptr) return false;
        const int strides[3] = {W, W / 2, W / 2};
        bool ok = av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, 0) ==
                  AV1_GPU_ENC_OK;
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        if (ok) ok = av1_gpu_enc_receive_packet(enc, &buf, &size, &pts) == AV1_GPU_ENC_OK;
        if (ok && (pts != 0 || size == 0)) ok = false;
        if (ok) packet->assign(buf, buf + size);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        if (ok) ok = av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh) == AV1_GPU_ENC_OK;
        if (ok && (rw != W || rh != H)) ok = false;
        if (ok) {
            recon->assign(ry, ry + static_cast<std::size_t>(W) * H);
            recon->insert(recon->end(), ru, ru + static_cast<std::size_t>(W / 2) * (H / 2));
            recon->insert(recon->end(), rv, rv + static_cast<std::size_t>(W / 2) * (H / 2));
        }
        av1_gpu_enc_destroy(enc);
        return ok;
    };
    std::vector<std::uint8_t> basePkt, baseRec, restPkt, restRec;
    REQUIRE(encodeKey(0, &basePkt, &baseRec));
    REQUIRE(encodeKey(1, &restPkt, &restRec));
    CHECK(basePkt != restPkt);
    REQUIRE(baseRec.size() == restRec.size());
    std::size_t diff = 0;
    for (std::size_t i = 0; i < baseRec.size(); ++i)
        if (baseRec[i] != restRec[i]) ++diff;
    CHECK(diff > 0);

    // All-intra multi-frame + explicit 2x1 tiles + restoration.
    {
        Av1GpuCfg cfg{};
        cfg.width = W;
        cfg.height = H;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 100;
        cfg.gop_size = 0;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        cfg.tile_cols_log2 = 1;
        cfg.restoration = 1;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        const int strides[3] = {W, W / 2, W / 2};
        for (int f = 0; f < 2; ++f) {
            REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, f),
                       AV1_GPU_ENC_OK);
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = -1;
            REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
            CHECK(size > 0);
            CHECK_EQ(pts, static_cast<int64_t>(f));
        }
        av1_gpu_enc_destroy(enc);
    }
    // Low-delay P + explicit 2x2 tile grid (its internal 64x64 grid) + restoration.
    {
        Av1GpuCfg cfg{};
        cfg.width = W;
        cfg.height = H;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 100;
        cfg.gop_size = 4;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        cfg.tile_cols_log2 = 1;
        cfg.tile_rows_log2 = 1;
        cfg.restoration = 1;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        const int strides[3] = {W, W / 2, W / 2};
        for (int f = 0; f < 2; ++f) {
            REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, f),
                       AV1_GPU_ENC_OK);
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = -1;
            REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
            CHECK(size > 0);
            CHECK_EQ(pts, static_cast<int64_t>(f));
        }
        av1_gpu_enc_destroy(enc);
    }
}

TEST_CASE("P4-9: lossless multi-tile all-intra multi-frame reconstructs exactly") {
    Av1GpuCfg cfg{};
    cfg.width = 128;
    cfg.height = 128;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 0;
    cfg.gop_size = 0;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    cfg.tile_cols_log2 = 1;
    cfg.tile_rows_log2 = 0;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> y(128 * 128), u(64 * 64), v(64 * 64);
    for (int f = 0; f < 2; ++f) {
        for (int r = 0; r < 128; ++r)
            for (int c = 0; c < 128; ++c)
                y[(std::size_t)r * 128 + c] =
                    static_cast<std::uint8_t>((c * 3 + r * 5 + f * 7 + 11) & 255);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) {
                u[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>((c * 7 + r * 3 + f * 5 + 29) & 255);
                v[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>(255 - u[(std::size_t)r * 64 + c]);
            }
        const int strides[3] = {128, 64, 64};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
        const uint8_t* ry = nullptr;
        const uint8_t* ru = nullptr;
        const uint8_t* rv = nullptr;
        int rw = 0, rh = 0;
        REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
        REQUIRE_EQ(rw, 128);
        REQUIRE_EQ(rh, 128);
        CHECK(std::memcmp(ry, y.data(), y.size()) == 0);
        CHECK(std::memcmp(ru, u.data(), u.size()) == 0);
        CHECK(std::memcmp(rv, v.data(), v.size()) == 0);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-6 F0: multi-tile all-intra multi-frame session encodes") {
    Av1GpuCfg cfg{};
    cfg.width = 128;
    cfg.height = 128;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 0;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    cfg.tile_cols_log2 = 1;
    cfg.tile_rows_log2 = 0;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    std::vector<std::uint8_t> y(128 * 128), u(64 * 64), v(64 * 64);
    for (int f = 0; f < 2; ++f) {
        for (int r = 0; r < 128; ++r)
            for (int c = 0; c < 128; ++c)
                y[(std::size_t)r * 128 + c] =
                    static_cast<std::uint8_t>((c * 3 + r * 5 + f * 7 + 11) & 255);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) {
                u[(std::size_t)r * 64 + c] =
                    static_cast<std::uint8_t>((c * 7 + r * 3 + f * 5 + 29) & 255);
                v[(std::size_t)r * 64 + c] = static_cast<std::uint8_t>(255 - u[(std::size_t)r * 64 + c]);
            }
        const int strides[3] = {128, 64, 64};
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, f),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = -1;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        CHECK(size > 0);
        CHECK_EQ(pts, (int64_t)f);
    }
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-4: --tiles usage errors + multi-tile create refusals") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in128 = dir / "tiles_bad_128.y4m";
    const std::filesystem::path out = dir / "tiles_bad.obu";
    writeFile(in128.string(), fixtureGridY4m420(128, 128));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles", "0x1"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles", "1x0"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles", "3x1"}),
             4);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles", "2"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles", "abc"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles",
                     "2x2x1"}),
             2);
    // Valid parse but invalid layout for the frame -> create error (exit 4).
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles", "4x1"}),
             4);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles", "1x4"}),
             4);
    // low-delay P with explicit tiles is refused at create (exit 4).
    // Multi-tile all-intra multi-frame is covered by the positive test above.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--tiles", "2x1",
                     "--gop", "4"}),
             4);
    // 64x64 has a single SB in each dimension: no tile split is possible.
    const std::filesystem::path in64 = dir / "tiles_bad_64.y4m";
    writeFile(in64.string(), fixtureGridY4m420(64, 64));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--tiles", "2x1"}),
             4);
// 176x144 partial-edge geometry is supported on the multi-tile surface
// (2x1 tiles: 128 + 48 wide).
const std::filesystem::path in176 = dir / "tiles_bad_176x144.y4m";
writeFile(in176.string(), fixtureGridY4m420(176, 144));
CHECK_EQ(runCli({"av1_gpu_cli", "-i", in176.string(), "-o", out.string(), "--tiles", "2x1"}),
        0);
CHECK(std::filesystem::exists(out));
std::filesystem::remove(out);
    {
        // Explicit non-power-of-two counts: 192x128 has a uniform 3x2 grid of 64x64 tiles.
        const std::filesystem::path in192 = dir / "tiles_192x128.y4m";
        writeFile(in192.string(), fixtureGridY4m420(192, 128));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in192.string(), "-o", out.string(), "--tiles", "3x2"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        std::filesystem::remove(in192);
    }

    Av1GpuCfg base;
    std::memset(&base, 0, sizeof(base));
    base.width = 128;
    base.height = 128;
    base.fps_num = 30;
    base.fps_den = 1;
    base.qp = 100;
    base.gop_size = 1;
    base.chroma = AV1_GPU_CHROMA_420;
    base.bit_depth = 8;
    base.tile_cols_log2 = 1;
    base.tile_rows_log2 = 0;
    struct BadCfg {
        const char* what;
        void (*mutate)(Av1GpuCfg*);
    };
    static const BadCfg bad[] = {
        {"tile_cols_log2 -1", [](Av1GpuCfg* c) { c->tile_cols_log2 = -1; }},
        {"tile_rows_log2 -1", [](Av1GpuCfg* c) { c->tile_rows_log2 = -1; }},
        {"tile_cols_log2 7", [](Av1GpuCfg* c) { c->tile_cols_log2 = 7; }},
        {"tile_rows_log2 7", [](Av1GpuCfg* c) { c->tile_rows_log2 = 7; }},
        {"128x128 4 tile cols", [](Av1GpuCfg* c) { c->tile_cols_log2 = 2; }},
        {"128x128 4 tile rows", [](Av1GpuCfg* c) { c->tile_cols_log2 = 0; c->tile_rows_log2 = 2;
                                              }},
        {"64x64 tiles", [](Av1GpuCfg* c) { c->width = 64; c->height = 64; }},
        {"40x64 tiles", [](Av1GpuCfg* c) { c->width = 40; c->height = 64; }},
        {"low-delay P 64x64 tiles", [](Av1GpuCfg* c) {
             c->width = 64;
             c->height = 64;
             c->gop_size = 4;
         }},
    };
    for (const BadCfg& b : bad) {
        CAPTURE(b.what);
        Av1GpuCfg c = base;
        b.mutate(&c);
        CHECK(av1_gpu_enc_create(&c) == nullptr);
        CHECK_FALSE(std::string(av1_gpu_enc_last_create_error()).empty());
    }
    std::filesystem::remove(in128);
    std::filesystem::remove(in64);
    std::filesystem::remove(in176);
    std::filesystem::remove(out);
}

// P4-9: lossless keyframe CLI/C ABI. qp 0 / --lossless encode 64x64 CS4 and
// 128x128 grid cells whose decoded output equals the source exactly; the
// committed lossless artifacts (coded_lossless q0 header, ONLY_4X4 4x4 WHT
// keyframe walk) and recon raws are byte-pinned, and --recon == source.
TEST_CASE("P4-9: CLI/C ABI lossless keyframes (64x64, 128x128) == committed lossless artifacts") {
    std::vector<std::uint8_t> obu64, raw64, obu128, raw128;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_lossless_64.obu",
                     &obu64));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/keyframe_lossless_64_recon.raw",
                     &raw64));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_lossless_128.obu",
                     &obu128));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/keyframe_lossless_128_recon.raw",
                     &raw128));
    REQUIRE(raw64.size() == 6144u);
    REQUIRE(raw128.size() == 24576u);
    // The committed lossless recon raw IS the source frame (100% lossless).
    {
        std::vector<std::uint8_t> src;
        const std::vector<std::uint8_t> y = cs4Y(), u = cs4U(), v = cs4V();
        src.insert(src.end(), y.begin(), y.end());
        src.insert(src.end(), u.begin(), u.end());
        src.insert(src.end(), v.begin(), v.end());
        REQUIRE(src.size() == raw64.size());
        for (std::size_t i = 0; i < src.size(); ++i) CHECK_EQ((int)src[i], (int)raw64[i]);
    }
    {
        std::vector<std::uint8_t> src;
        const std::vector<std::uint8_t> y = gridY(128, 128), u = gridU(64, 64);
        const std::vector<std::uint8_t> v = gridV(u);
        src.insert(src.end(), y.begin(), y.end());
        src.insert(src.end(), u.begin(), u.end());
        src.insert(src.end(), v.begin(), v.end());
        REQUIRE(src.size() == raw128.size());
        for (std::size_t i = 0; i < src.size(); ++i) CHECK_EQ((int)src[i], (int)raw128[i]);
    }

    const std::filesystem::path dir = testDir();
    const std::filesystem::path in64 = dir / "ll64.y4m";
    const std::filesystem::path in128 = dir / "ll128.y4m";
    const std::filesystem::path out64 = dir / "ll64.obu";
    const std::filesystem::path out64q0 = dir / "ll64_qp0.obu";
    const std::filesystem::path out128 = dir / "ll128.obu";
    const std::filesystem::path rawOut64 = dir / "ll64_recon.raw";
    const std::filesystem::path rawOut128 = dir / "ll128_recon.raw";
    const std::filesystem::path outIvf = dir / "ll64.ivf";
    writeFile(in64.string(), fixtureY4m420());
    writeFile(in128.string(), fixtureGridY4m420(128, 128));

    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out64.string(), "--lossless",
                     "--recon", rawOut64.string()}),
             0);
    std::vector<std::uint8_t> got64, gotRaw64;
    REQUIRE(readFile(out64.string(), &got64));
    REQUIRE(readFile(rawOut64.string(), &gotRaw64));
    REQUIRE(got64.size() == obu64.size());
    for (std::size_t i = 0; i < obu64.size(); ++i) CHECK_EQ((int)got64[i], (int)obu64[i]);
    REQUIRE(gotRaw64.size() == raw64.size());
    for (std::size_t i = 0; i < raw64.size(); ++i) CHECK_EQ((int)gotRaw64[i], (int)raw64[i]);

    // --qp 0 is the same lossless path as --lossless.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out128.string(), "--qp", "0",
                     "--recon", rawOut128.string()}),
             0);
    std::vector<std::uint8_t> got128, gotRaw128;
    REQUIRE(readFile(out128.string(), &got128));
    REQUIRE(readFile(rawOut128.string(), &gotRaw128));
    REQUIRE(got128.size() == obu128.size());
    for (std::size_t i = 0; i < obu128.size(); ++i) CHECK_EQ((int)got128[i], (int)obu128[i]);
    REQUIRE(gotRaw128.size() == raw128.size());
    for (std::size_t i = 0; i < raw128.size(); ++i)
        CHECK_EQ((int)gotRaw128[i], (int)raw128[i]);

    // --lossless and --qp 0 together are accepted; --lossless == --qp 0.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out64q0.string(), "--lossless",
                     "--qp", "0"}),
             0);
    std::vector<std::uint8_t> got64q0;
    REQUIRE(readFile(out64q0.string(), &got64q0));
    REQUIRE(got64q0.size() == obu64.size());
    for (std::size_t i = 0; i < obu64.size(); ++i) CHECK_EQ((int)got64q0[i], (int)obu64[i]);

    // IVF wraps the lossless TU (one frame).
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", outIvf.string(), "--lossless"}),
             0);
    std::vector<std::uint8_t> ivf;
    REQUIRE(readFile(outIvf.string(), &ivf));
    REQUIRE(ivf.size() == 32 + 12 + obu64.size());
    CHECK_EQ((int)le32At(ivf, 24), 1);
    CHECK_EQ((int)le32At(ivf, 32), (int)obu64.size());
    for (std::size_t i = 0; i < obu64.size(); ++i)
        CHECK_EQ((int)ivf[32 + 12 + i], (int)obu64[i]);

    // C ABI: qp = 0 selects the same lossless keyframe path for both sizes.
    {
        struct One {
            int w, h;
            const std::vector<std::uint8_t>* obu;
            const std::vector<std::uint8_t>* raw;
        };
        const One ones[] = {{64, 64, &obu64, &raw64}, {128, 128, &obu128, &raw128}};
        for (const One& o : ones) {
            CAPTURE(o.w);
            Av1GpuCfg cfg;
            std::memset(&cfg, 0, sizeof(cfg));
            cfg.width = o.w;
            cfg.height = o.h;
            cfg.fps_num = 30;
            cfg.fps_den = 1;
            cfg.qp = 0;
            cfg.gop_size = 1;
            cfg.chroma = AV1_GPU_CHROMA_420;
            cfg.bit_depth = 8;
            Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
            REQUIRE(enc != nullptr);
            std::vector<std::uint8_t> y, u, v;
            if (o.w == 64) {
                y = cs4Y();
                u = cs4U();
                v = cs4V();
            } else {
                y = gridY(128, 128);
                u = gridU(64, 64);
                v = gridV(u);
            }
            const int strides[3] = {o.w, o.w / 2, o.w / 2};
            REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, 3),
                       AV1_GPU_ENC_OK);
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = 0;
            REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
            REQUIRE(size == o.obu->size());
            for (std::size_t i = 0; i < size; ++i) CHECK_EQ((int)buf[i], (int)(*o.obu)[i]);
            CHECK_EQ(pts, 3);
            const uint8_t* ry = nullptr;
            const uint8_t* ru = nullptr;
            const uint8_t* rv = nullptr;
            int rw = 0, rh = 0;
            REQUIRE_EQ(av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh), AV1_GPU_ENC_OK);
            CHECK_EQ(rw, o.w);
            CHECK_EQ(rh, o.h);
            REQUIRE(ru != nullptr);
            REQUIRE(rv != nullptr);
            const std::size_t yn = (std::size_t)o.w * o.h;
            const std::size_t cn = (std::size_t)(o.w / 2) * (o.h / 2);
            for (std::size_t i = 0; i < yn; ++i) CHECK_EQ((int)ry[i], (int)(*o.raw)[i]);
            for (std::size_t i = 0; i < cn; ++i) {
                CHECK_EQ((int)ru[i], (int)(*o.raw)[yn + i]);
                CHECK_EQ((int)rv[i], (int)(*o.raw)[yn + cn + i]);
            }
            av1_gpu_enc_destroy(enc);
        }
    }
    std::filesystem::remove(in64);
    std::filesystem::remove(in128);
    std::filesystem::remove(out64);
    std::filesystem::remove(out64q0);
    std::filesystem::remove(out128);
    std::filesystem::remove(rawOut64);
    std::filesystem::remove(rawOut128);
    std::filesystem::remove(outIvf);
}

// P4-9: --lossless usage errors + lossless create refusals.
// Lossless covers the generic keyframe grid (including 8x8 partial-edge
// leaves), single-tile and multi-tile; invalid geometry is refused at create
// (exit 4).
TEST_CASE("P4-9: --lossless usage errors + lossless create refusals") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in64 = dir / "ll_bad64.y4m";
    const std::filesystem::path in128 = dir / "ll_bad128.y4m";
    const std::filesystem::path in176 = dir / "ll_bad176.y4m";
    const std::filesystem::path in72 = dir / "ll_bad72.y4m";
    const std::filesystem::path out = dir / "ll_bad.obu";
    writeFile(in64.string(), fixtureY4m420());
    writeFile(in128.string(), fixtureGridY4m420(128, 128));
    writeFile(in176.string(), fixtureGridY4m420(176, 144));
    writeFile(in72.string(), fixtureGridY4m420(72, 64));

    // usage: --lossless conflicts with a non-zero --qp
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--lossless",
                     "--qp", "100"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--lossless",
                     "--qp", "1"}),
             2);
    // 72x64 needs an 8x8 leaf at (64,0); lossless covers it.
    {
        const std::filesystem::path rec = dir / "ll_bad72.raw";
        writeFile(in72.string(), fixtureGridY4m420(72, 64));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in72.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        std::vector<std::uint8_t> gotRec;
        REQUIRE(readFile(rec.string(), &gotRec));
        CHECK_EQ(gotRec.size(), (std::size_t)72 * 64 + 2u * 36u * 32u);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
    }

    Av1GpuCfg base;
    std::memset(&base, 0, sizeof(base));
    base.width = 64;
    base.height = 64;
    base.fps_num = 30;
    base.fps_den = 1;
    base.qp = 0;
    base.gop_size = 1;
    base.chroma = AV1_GPU_CHROMA_420;
    base.bit_depth = 8;
    struct BadCfg {
        const char* what;
        void (*mutate)(Av1GpuCfg*);
    };
static const BadCfg bad[] = {
    {"qp -1", [](Av1GpuCfg* c) { c->qp = -1; }},
    {"qp 256", [](Av1GpuCfg* c) { c->qp = 256; }},
};
    for (const BadCfg& b : bad) {
        CAPTURE(b.what);
        Av1GpuCfg c = base;
        b.mutate(&c);
        CHECK(av1_gpu_enc_create(&c) == nullptr);
        CHECK_FALSE(std::string(av1_gpu_enc_last_create_error()).empty());
    }
    std::filesystem::remove(in64);
    std::filesystem::remove(in128);
    std::filesystem::remove(in176);
    std::filesystem::remove(in72);
    std::filesystem::remove(out);
}

// Checkpoint 1: keyframes whose partial edge needs 8x8 leaves (width/height
// residues 8 or 24 mod 64, and the small 24x24 / 72x72 grids). Covers both
// lossless and lossy 8-bit and 10-bit 4:2:0, 4:4:4 and 4:2:2, single-tile and
// multi-tile. Lossy 8x8 leaves use TX_8X8 luma and TX_4X4 / TX_8X8 / TX_4X8
// chroma.
TEST_CASE("Checkpoint 1: 8x8 partial-edge keyframe leaves (lossless and lossy)") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "lossless8.y4m";
    const std::filesystem::path out = dir / "lossless8.obu";
    const std::filesystem::path rec = dir / "lossless8.raw";
    auto make420 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y((std::size_t)w * h),
                u((std::size_t)(w / 2) * (h / 2)), v((std::size_t)(w / 2) * (h / 2));
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    y[(std::size_t)r * w + c] =
                        static_cast<std::uint8_t>((c * 5 + r * 3 + f * 11 + 7) & 0xff);
            for (int r = 0; r < h / 2; ++r)
                for (int c = 0; c < w / 2; ++c) {
                    const std::size_t i = (std::size_t)r * (w / 2) + c;
                    u[i] = static_cast<std::uint8_t>((c * 3 + r * 7 + f * 13 + 29) & 0xff);
                    v[i] = static_cast<std::uint8_t>(255 - u[i]);
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m420("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C420",
                          ys, us, vs);
    };
    auto make444 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y((std::size_t)w * h), u((std::size_t)w * h),
                v((std::size_t)w * h);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c) {
                    const std::size_t i = (std::size_t)r * w + c;
                    y[i] = static_cast<std::uint8_t>((c * 5 + r * 3 + f * 11 + 7) & 0xff);
                    u[i] = static_cast<std::uint8_t>((c * 3 + r * 7 + f * 13 + 29) & 0xff);
                    v[i] = static_cast<std::uint8_t>(255 - u[i]);
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C444",
                          ys, us, vs);
    };
    auto make422 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y((std::size_t)w * h),
                u((std::size_t)(w / 2) * h), v((std::size_t)(w / 2) * h);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    y[(std::size_t)r * w + c] =
                        static_cast<std::uint8_t>((c * 5 + r * 3 + f * 11 + 7) & 0xff);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w / 2; ++c) {
                    const std::size_t i = (std::size_t)r * (w / 2) + c;
                    u[i] = static_cast<std::uint8_t>((c * 3 + r * 7 + f * 13 + 29) & 0xff);
                    v[i] = static_cast<std::uint8_t>(255 - u[i]);
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C422",
                          ys, us, vs);
    };
    auto make422p10 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y, u, v;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 1023));
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w / 2; ++c) {
                    const std::uint16_t uv =
                        static_cast<std::uint16_t>((c * 13 + r * 5 + f * 7 + 200) & 1023);
                    appendLe16(&u, uv);
                    appendLe16(&v, static_cast<std::uint16_t>(1023 - uv));
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C422p10",
                          ys, us, vs);
    };
    auto check = [&](const char* what, const std::vector<std::uint8_t>& y4m,
                     const std::vector<std::uint8_t>& raw, const char* tiles) {
        CAPTURE(what);
        writeFile(in.string(), y4m);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o", out.string(),
                                         "--lossless", "--recon", rec.string()};
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw);
    };
    auto checkLossy = [&](const char* what, const std::vector<std::uint8_t>& y4m,
                          const std::vector<std::uint8_t>& raw, const char* tiles) {
        CAPTURE(what);
        writeFile(in.string(), y4m);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o", out.string(),
                                         "--qp", "100", "--recon", rec.string()};
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        CHECK(got != raw);
    };
    {
        // 8-bit 4:2:0: 72x64 (8x8 at x=64), 88x64 (16+8), 24x24 (all sides),
        // 72x72 2-frame, and 72x72 2x2 tiles (8x8 at right, bottom and corner).
        std::vector<std::uint8_t> raw;
        check("420 8b 72x64", make420(72, 64, 1, &raw), raw, nullptr);
        raw.clear();
        check("420 8b 88x64", make420(88, 64, 1, &raw), raw, nullptr);
        raw.clear();
        check("420 8b 24x24", make420(24, 24, 1, &raw), raw, nullptr);
        raw.clear();
        check("420 8b 72x72 2f", make420(72, 72, 2, &raw), raw, nullptr);
        raw.clear();
        check("420 8b 72x72 2x2", make420(72, 72, 1, &raw), raw, "2x2");
    }
    {
        // 10-bit 4:2:0.
        const std::vector<std::uint8_t> raw72 = hbdRaw420p10(72, 64);
        check("420 10b 72x64", hbdY4m420p10(72, 64), raw72, nullptr);
        const std::vector<std::uint8_t> raw88 = hbdRaw420p10(88, 64);
        check("420 10b 88x64", hbdY4m420p10(88, 64), raw88, nullptr);
        const std::vector<std::uint8_t> raw24 = hbdRaw420p10(24, 24);
        check("420 10b 24x24", hbdY4m420p10(24, 24), raw24, nullptr);
    }
    {
        // 8-bit 4:4:4.
        std::vector<std::uint8_t> raw;
        check("444 8b 72x64", make444(72, 64, 1, &raw), raw, nullptr);
        raw.clear();
        check("444 8b 88x64 2f", make444(88, 64, 2, &raw), raw, nullptr);
        raw.clear();
        check("444 8b 72x72 2x2", make444(72, 72, 1, &raw), raw, "2x2");
    }
    {
        // 10-bit 4:4:4.
        std::vector<std::uint8_t> raw72;
        const std::vector<std::uint8_t> f72 = hbdRaw444p10(72, 64);
        raw72.insert(raw72.end(), f72.begin(), f72.end());
        check("444 10b 72x64", hbdY4m444p10(72, 64), raw72, nullptr);
        std::vector<std::uint8_t> raw88;
        const std::vector<std::uint8_t> f88 = hbdRaw444p10(88, 64);
        raw88.insert(raw88.end(), f88.begin(), f88.end());
        raw88.insert(raw88.end(), f88.begin(), f88.end());
        check("444 10b 88x64 2f", hbdY4m444p10(88, 64, 2), raw88, nullptr);
    }
    {
        // 8-bit 4:2:2.
        std::vector<std::uint8_t> raw;
        check("422 8b 72x64", make422(72, 64, 1, &raw), raw, nullptr);
        raw.clear();
        check("422 8b 88x64 2f", make422(88, 64, 2, &raw), raw, nullptr);
        raw.clear();
        check("422 8b 72x72 2x2", make422(72, 72, 1, &raw), raw, "2x2");
    }
    {
        // 10-bit 4:2:2.
        std::vector<std::uint8_t> raw;
        check("422 10b 72x64", make422p10(72, 64, 1, &raw), raw, nullptr);
        raw.clear();
        check("422 10b 88x64 2f", make422p10(88, 64, 2, &raw), raw, nullptr);
    }
    {
        // 8-bit 4:2:0 lossy 8x8 leaves.
        std::vector<std::uint8_t> raw;
        checkLossy("420 8b q100 72x64", make420(72, 64, 1, &raw), raw, nullptr);
        raw.clear();
        checkLossy("420 8b q100 88x64", make420(88, 64, 1, &raw), raw, nullptr);
        raw.clear();
        checkLossy("420 8b q100 24x24", make420(24, 24, 1, &raw), raw, nullptr);
        raw.clear();
        checkLossy("420 8b q100 72x72 2f", make420(72, 72, 2, &raw), raw, nullptr);
        raw.clear();
        checkLossy("420 8b q100 72x72 2x2", make420(72, 72, 1, &raw), raw, "2x2");
    }
    {
        // 10-bit 4:2:0 lossy 8x8 leaves.
        const std::vector<std::uint8_t> r72 = hbdRaw420p10(72, 64);
        checkLossy("420 10b q100 72x64", hbdY4m420p10(72, 64), r72, nullptr);
        const std::vector<std::uint8_t> r88 = hbdRaw420p10(88, 64);
        checkLossy("420 10b q100 88x64", hbdY4m420p10(88, 64), r88, nullptr);
        const std::vector<std::uint8_t> r24 = hbdRaw420p10(24, 24);
        checkLossy("420 10b q100 24x24", hbdY4m420p10(24, 24), r24, nullptr);
        const std::vector<std::uint8_t> r72x72 = hbdRaw420p10(72, 72);
        checkLossy("420 10b q100 72x72 2x2", hbdY4m420p10(72, 72), r72x72, "2x2");
    }
    {
        // 8-bit 4:4:4 lossy 8x8 leaves.
        std::vector<std::uint8_t> raw;
        checkLossy("444 8b q100 72x64", make444(72, 64, 1, &raw), raw, nullptr);
        raw.clear();
        checkLossy("444 8b q100 88x64 2f", make444(88, 64, 2, &raw), raw, nullptr);
        raw.clear();
        checkLossy("444 8b q100 72x72 2x2", make444(72, 72, 1, &raw), raw, "2x2");
    }
    {
        // 10-bit 4:4:4 lossy 8x8 leaves.
        std::vector<std::uint8_t> raw72;
        const std::vector<std::uint8_t> f72 = hbdRaw444p10(72, 64);
        raw72.insert(raw72.end(), f72.begin(), f72.end());
        checkLossy("444 10b q100 72x64", hbdY4m444p10(72, 64), raw72, nullptr);
        std::vector<std::uint8_t> raw88;
        const std::vector<std::uint8_t> f88 = hbdRaw444p10(88, 64);
        raw88.insert(raw88.end(), f88.begin(), f88.end());
        raw88.insert(raw88.end(), f88.begin(), f88.end());
        checkLossy("444 10b q100 88x64 2f", hbdY4m444p10(88, 64, 2), raw88, nullptr);
    }
    {
        // 8-bit 4:2:2 lossy 8x8 leaves (TX_4X8 chroma).
        std::vector<std::uint8_t> raw;
        checkLossy("422 8b q100 72x64", make422(72, 64, 1, &raw), raw, nullptr);
        raw.clear();
        checkLossy("422 8b q100 88x64 2f", make422(88, 64, 2, &raw), raw, nullptr);
        raw.clear();
        checkLossy("422 8b q100 72x72 2x2", make422(72, 72, 1, &raw), raw, "2x2");
    }
    {
        // 10-bit 4:2:2 lossy 8x8 leaves.
        std::vector<std::uint8_t> raw;
        checkLossy("422 10b q100 72x64", make422p10(72, 64, 1, &raw), raw, nullptr);
        raw.clear();
        checkLossy("422 10b q100 88x64 2f", make422p10(88, 64, 2, &raw), raw, nullptr);
    }
    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 8-bit and 10-bit low-delay P for 4:4:4 and 4:2:2. P frames use
// zero-MV LAST prediction; lossless uses 4x4 WHT residual TUs, lossy uses
// TX_64X64 luma and TX_32X32 chroma TUs with the full filter chain. Keyframes
// at GOP boundaries use the keyframe tree walk.
TEST_CASE("Checkpoint 1: low-delay P 4:4:4 and 4:2:2 (8-bit and 10-bit)") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "ldp_ll_chroma.y4m";
    const std::filesystem::path out = dir / "ldp_ll_chroma.obu";
    const std::filesystem::path rec = dir / "ldp_ll_chroma.raw";
    auto make444 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y((std::size_t)w * h), u((std::size_t)w * h),
                v((std::size_t)w * h);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c) {
                    const std::size_t i = (std::size_t)r * w + c;
                    y[i] = static_cast<std::uint8_t>((c * 5 + r * 3 + f * 11 + 7) & 0xff);
                    u[i] = static_cast<std::uint8_t>((c * 3 + r * 7 + f * 13 + 29) & 0xff);
                    v[i] = static_cast<std::uint8_t>(255 - u[i]);
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C444",
                          ys, us, vs);
    };
    auto make422 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y((std::size_t)w * h),
                u((std::size_t)(w / 2) * h), v((std::size_t)(w / 2) * h);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    y[(std::size_t)r * w + c] =
                        static_cast<std::uint8_t>((c * 5 + r * 3 + f * 11 + 7) & 0xff);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w / 2; ++c) {
                    const std::size_t i = (std::size_t)r * (w / 2) + c;
                    u[i] = static_cast<std::uint8_t>((c * 3 + r * 7 + f * 13 + 29) & 0xff);
                    v[i] = static_cast<std::uint8_t>(255 - u[i]);
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C422",
                          ys, us, vs);
    };
    auto make422p10 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y, u, v;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 1023));
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w / 2; ++c) {
                    const std::uint16_t uv =
                        static_cast<std::uint16_t>((c * 13 + r * 5 + f * 7 + 200) & 1023);
                    appendLe16(&u, uv);
                    appendLe16(&v, static_cast<std::uint16_t>(1023 - uv));
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C422p10",
                          ys, us, vs);
    };
    auto check = [&](const char* what, const std::vector<std::uint8_t>& y4m,
                     const std::vector<std::uint8_t>& raw, const char* gop,
                     const char* tiles) {
        CAPTURE(what);
        writeFile(in.string(), y4m);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o", out.string(),
                                         "--lossless", "--gop", gop, "--recon", rec.string()};
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw);
    };
    auto checkLossy = [&](const char* what, const std::vector<std::uint8_t>& y4m,
                          const std::vector<std::uint8_t>& raw, const char* gop,
                          const char* tiles, bool filters) {
        CAPTURE(what);
        writeFile(in.string(), y4m);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o",
                                         out.string(), "--qp", "100", "--gop", gop};
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        if (filters) {
            args.push_back("--deblock");
            args.push_back("--cdef");
            args.push_back("--restoration");
        }
        args.push_back("--recon");
        args.push_back(rec.string());
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        CHECK(got != raw);
    };
    {
        std::vector<std::uint8_t> raw;
        check("444 64x64 4f gop4", make444(64, 64, 4, &raw), raw, "4", nullptr);
        raw.clear();
        check("444 128x128 4f gop4", make444(128, 128, 4, &raw), raw, "4", nullptr);
        raw.clear();
        check("444 192x128 4f gop4 3x2", make444(192, 128, 4, &raw), raw, "4", "3x2");
        raw.clear();
        check("444 64x64 6f gop3", make444(64, 64, 6, &raw), raw, "3", nullptr);
    }
    {
        std::vector<std::uint8_t> raw;
        check("422 64x64 4f gop4", make422(64, 64, 4, &raw), raw, "4", nullptr);
        raw.clear();
        check("422 128x128 4f gop4", make422(128, 128, 4, &raw), raw, "4", nullptr);
        raw.clear();
        check("422 192x128 4f gop4 3x2", make422(192, 128, 4, &raw), raw, "4", "3x2");
        raw.clear();
        check("422 64x64 6f gop3", make422(64, 64, 6, &raw), raw, "3", nullptr);
    }
    {
        // 8-bit 4:4:4 lossy low-delay P (zero-MV, TX_64X64/TX_32X32 residual).
        std::vector<std::uint8_t> raw;
        checkLossy("444 8b q100 64x64 4f gop4", make444(64, 64, 4, &raw), raw, "4",
                   nullptr, false);
        raw.clear();
        checkLossy("444 8b q100 128x128 4f gop4 full", make444(128, 128, 4, &raw), raw,
                   "4", nullptr, true);
        raw.clear();
        checkLossy("444 8b q100 192x128 4f gop4 3x2 full", make444(192, 128, 4, &raw),
                   raw, "4", "3x2", true);
        raw.clear();
        checkLossy("444 8b q100 64x64 6f gop3 full", make444(64, 64, 6, &raw), raw, "3",
                   nullptr, true);
    }
    {
        // 8-bit 4:2:2 lossy low-delay P (zero-MV, TX_64X64/TX_32X32 residual).
        std::vector<std::uint8_t> raw;
        checkLossy("422 8b q100 64x64 4f gop4", make422(64, 64, 4, &raw), raw, "4",
                   nullptr, false);
        raw.clear();
        checkLossy("422 8b q100 128x128 4f gop4 full", make422(128, 128, 4, &raw), raw,
                   "4", nullptr, true);
        raw.clear();
        checkLossy("422 8b q100 192x128 4f gop4 3x2 full", make422(192, 128, 4, &raw),
                   raw, "4", "3x2", true);
        raw.clear();
        checkLossy("422 8b q100 64x64 6f gop3 full", make422(64, 64, 6, &raw), raw, "3",
                   nullptr, true);
    }
    {
        // 10-bit 4:4:4 lossless and lossy low-delay P.
        std::vector<std::uint8_t> raw;
        const std::vector<std::uint8_t> f64 = hbdRaw444p10(64, 64);
        for (int f = 0; f < 4; ++f) raw.insert(raw.end(), f64.begin(), f64.end());
        check("444 10b 64x64 4f gop4", hbdY4m444p10(64, 64, 4), raw, "4", nullptr);
        raw.clear();
        const std::vector<std::uint8_t> f128 = hbdRaw444p10(128, 128);
        for (int f = 0; f < 4; ++f) raw.insert(raw.end(), f128.begin(), f128.end());
        checkLossy("444 10b q100 128x128 4f gop4 full", hbdY4m444p10(128, 128, 4), raw,
                   "4", nullptr, true);
        raw.clear();
        const std::vector<std::uint8_t> f192 = hbdRaw444p10(192, 128);
        for (int f = 0; f < 4; ++f) raw.insert(raw.end(), f192.begin(), f192.end());
        checkLossy("444 10b q100 192x128 4f gop4 3x2 full", hbdY4m444p10(192, 128, 4),
                   raw, "4", "3x2", true);
        raw.clear();
        for (int f = 0; f < 6; ++f) raw.insert(raw.end(), f64.begin(), f64.end());
        checkLossy("444 10b q100 64x64 6f gop3 full", hbdY4m444p10(64, 64, 6), raw, "3",
                   nullptr, true);
    }
    {
        // 10-bit 4:2:2 lossless and lossy low-delay P.
        std::vector<std::uint8_t> raw;
        check("422 10b 64x64 4f gop4", make422p10(64, 64, 4, &raw), raw, "4", nullptr);
        raw.clear();
        checkLossy("422 10b q100 128x128 4f gop4 full", make422p10(128, 128, 4, &raw),
                   raw, "4", nullptr, true);
        raw.clear();
        checkLossy("422 10b q100 192x128 4f gop4 3x2 full", make422p10(192, 128, 4, &raw),
                   raw, "4", "3x2", true);
        raw.clear();
        checkLossy("422 10b q100 64x64 6f gop3 full", make422p10(64, 64, 6, &raw), raw,
                   "3", nullptr, true);
    }
    {
        // Low-delay P still requires 64-multiple dimensions for 4:4:4/4:2:2.
        writeFile(in.string(), hbdY4m444p10(72, 64, 4));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--lossless",
                         "--gop", "4"}),
                 4);
        writeFile(in.string(), make422p10(72, 64, 4, nullptr));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--lossless",
                         "--gop", "4"}),
                 4);
    }
    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 12-bit 4:4:4 and 4:2:2 keyframes (PROFESSIONAL profile).
// Lossless and lossy keyframes on the generic grid (single/multi-tile,
// 16x16/8x8 partial-edge leaves); 12-bit low-delay P and in-loop filters are
// refused for now.
TEST_CASE("Checkpoint 1: 12-bit 4:4:4 and 4:2:2 keyframes") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "key12.y4m";
    const std::filesystem::path out = dir / "key12.obu";
    const std::filesystem::path rec = dir / "key12.raw";
    auto make444 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y, u, v;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 4095));
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c) {
                    const std::uint16_t uv =
                        static_cast<std::uint16_t>((c * 13 + r * 5 + f * 7 + 200) & 4095);
                    appendLe16(&u, uv);
                    appendLe16(&v, static_cast<std::uint16_t>(4095 - uv));
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C444p12",
                          ys, us, vs);
    };
    auto make422 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y, u, v;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 4095));
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w / 2; ++c) {
                    const std::uint16_t uv =
                        static_cast<std::uint16_t>((c * 13 + r * 5 + f * 7 + 200) & 4095);
                    appendLe16(&u, uv);
                    appendLe16(&v, static_cast<std::uint16_t>(4095 - uv));
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C422p12",
                          ys, us, vs);
    };
    auto check = [&](const char* what, const std::vector<std::uint8_t>& y4m,
                      const std::vector<std::uint8_t>& raw, bool lossless,
                      const char* tiles, const char* filter = nullptr) {
        CAPTURE(what);
        writeFile(in.string(), y4m);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o",
                                         out.string(), "--recon", rec.string()};
        if (lossless) {
            args.push_back("--lossless");
        } else {
            args.push_back("--qp");
            args.push_back("100");
        }
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        if (filter != nullptr) args.push_back(filter);
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        if (lossless) {
            CHECK(got == raw);
        } else {
            CHECK(got != raw);
        }
    };
    {
        std::vector<std::uint8_t> raw;
        check("444p12 64x64 ll", make444(64, 64, 1, &raw), raw, true, nullptr);
        raw.clear();
        check("444p12 64x64 q100", make444(64, 64, 1, &raw), raw, false, nullptr);
        raw.clear();
        check("444p12 128x128 2f q100", make444(128, 128, 2, &raw), raw, false, nullptr);
        raw.clear();
        check("444p12 192x128 2x2 q100", make444(192, 128, 1, &raw), raw, false, "2x2");
        raw.clear();
        check("444p12 176x144 ll", make444(176, 144, 1, &raw), raw, true, nullptr);
        raw.clear();
        check("444p12 176x144 q100", make444(176, 144, 1, &raw), raw, false, nullptr);
        raw.clear();
        check("444p12 72x64 ll", make444(72, 64, 1, &raw), raw, true, nullptr);
        raw.clear();
        check("444p12 72x64 q100", make444(72, 64, 1, &raw), raw, false, nullptr);
    }
    {
        std::vector<std::uint8_t> raw;
        check("422p12 64x64 ll", make422(64, 64, 1, &raw), raw, true, nullptr);
        raw.clear();
        check("422p12 64x64 q100", make422(64, 64, 1, &raw), raw, false, nullptr);
        raw.clear();
        check("422p12 128x128 2f q100", make422(128, 128, 2, &raw), raw, false, nullptr);
        raw.clear();
        check("422p12 192x128 2x2 q100", make422(192, 128, 1, &raw), raw, false, "2x2");
        raw.clear();
        check("422p12 176x144 ll", make422(176, 144, 1, &raw), raw, true, nullptr);
        raw.clear();
        check("422p12 176x144 q100", make422(176, 144, 1, &raw), raw, false, nullptr);
        raw.clear();
        check("422p12 72x64 ll", make422(72, 64, 1, &raw), raw, true, nullptr);
        raw.clear();
        check("422p12 72x64 q100", make422(72, 64, 1, &raw), raw, false, nullptr);
    }
    {
        // 12-bit deblock: accepted on lossy 4:4:4 and 4:2:2 keyframes; the
        // filtered recon differs from the unfiltered recon of the same source.
        for (int fmt = 0; fmt < 2; ++fmt) {
            std::vector<std::uint8_t> raw;
            const std::vector<std::uint8_t> y4m =
                fmt == 0 ? make444(128, 128, 2, &raw) : make422(128, 128, 2, &raw);
            check(fmt == 0 ? "444p12 128x128 2f q100 deblock"
                           : "422p12 128x128 2f q100 deblock",
                  y4m, raw, false, nullptr, "--deblock");
            writeFile(in.string(), y4m);
            std::filesystem::remove(out);
            std::filesystem::remove(rec);
            REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(),
                               "--qp", "100", "--recon", rec.string()}),
                       0);
            std::vector<std::uint8_t> base;
            REQUIRE(readFile(rec.string(), &base));
            std::filesystem::remove(out);
            std::filesystem::remove(rec);
            REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(),
                               "--qp", "100", "--deblock", "--recon", rec.string()}),
                       0);
            std::vector<std::uint8_t> filt;
            REQUIRE(readFile(rec.string(), &filt));
            REQUIRE(filt.size() == base.size());
            CHECK(filt != base);
            // 12-bit CDEF, restoration and the deblock+CDEF+restoration
            // chain: accepted, recon differs from the unfiltered recon.
            for (int chain = 0; chain < 4; ++chain) {
                std::filesystem::remove(out);
                std::filesystem::remove(rec);
                std::vector<std::string> cargs = {"av1_gpu_cli", "-i", in.string(),
                                                  "-o", out.string(), "--qp", "100",
                                                  "--recon", rec.string()};
                if (chain >= 2) cargs.push_back("--restoration");
                if (chain == 1 || chain == 3) cargs.push_back("--deblock");
                if (chain <= 1 || chain == 3) cargs.push_back("--cdef");
                REQUIRE_EQ(runCli(cargs), 0);
                std::vector<std::uint8_t> cf;
                REQUIRE(readFile(rec.string(), &cf));
                REQUIRE(cf.size() == base.size());
                CHECK(cf != base);
            }
        }
    }
    // 12-bit low-delay P is covered by the next test case.
    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 12-bit 4:2:0 keyframes (PROFESSIONAL profile): lossless and
// lossy, generic grid (16x16/8x8 leaves), single/multi-tile, deblock/CDEF/
// restoration chain. 12-bit 4:2:0 low-delay P and 12-bit monochrome are
// refused for now.
TEST_CASE("Checkpoint 1: 12-bit 4:2:0 keyframes") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "key12_420.y4m";
    const std::filesystem::path out = dir / "key12_420.obu";
    const std::filesystem::path rec = dir / "key12_420.raw";
    auto make420 = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        const int cw = w / 2, ch = h / 2;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y, u, v;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 4095));
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    const std::uint16_t uv =
                        static_cast<std::uint16_t>((c * 13 + r * 5 + f * 7 + 200) & 4095);
                    appendLe16(&u, uv);
                    appendLe16(&v, static_cast<std::uint16_t>(4095 - uv));
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C420p12",
                          ys, us, vs);
    };
    auto check = [&](const char* what, int w, int h, int n, bool lossless,
                     const char* tiles, bool filters) {
        CAPTURE(what);
        std::vector<std::uint8_t> raw;
        writeFile(in.string(), make420(w, h, n, &raw));
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o",
                                         out.string(), "--recon", rec.string()};
        if (lossless) {
            args.push_back("--lossless");
        } else {
            args.push_back("--qp");
            args.push_back("100");
        }
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        if (filters) {
            args.push_back("--deblock");
            args.push_back("--cdef");
            args.push_back("--restoration");
        }
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        if (lossless) {
            CHECK(got == raw);
        } else {
            CHECK(got != raw);
        }
    };
    check("420p12 64x64 ll", 64, 64, 1, true, nullptr, false);
    check("420p12 64x64 q100", 64, 64, 1, false, nullptr, false);
    check("420p12 128x128 2f q100", 128, 128, 2, false, nullptr, false);
    check("420p12 192x128 2x2 q100", 192, 128, 1, false, "2x2", false);
    check("420p12 176x144 ll", 176, 144, 1, true, nullptr, false);
    check("420p12 176x144 q100", 176, 144, 1, false, nullptr, false);
    check("420p12 72x64 ll", 72, 64, 1, true, nullptr, false);
    check("420p12 72x64 q100", 72, 64, 1, false, nullptr, false);
    check("420p12 128x128 2f q100 full", 128, 128, 2, false, nullptr, true);
    check("420p12 176x144 q100 full", 176, 144, 1, false, nullptr, true);
    // 12-bit 4:2:0 low-delay P is covered by the next test case.
    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 12-bit 4:2:0 low-delay P (HBD 4:2:0 leaf with the
// 8-bit-downshifted P decision, deblock/CDEF/restoration chain on 64x64 tile
// grids, single and multi-tile).
TEST_CASE("Checkpoint 1: 12-bit 4:2:0 low-delay P") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "ldp12_420.y4m";
    const std::filesystem::path out = dir / "ldp12_420.obu";
    const std::filesystem::path rec = dir / "ldp12_420.raw";
    auto build = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        const int cw = w / 2, ch = h / 2;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y, u, v;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 4095));
            for (int r = 0; r < ch; ++r)
                for (int c = 0; c < cw; ++c) {
                    const std::uint16_t uv =
                        static_cast<std::uint16_t>((c * 13 + r * 5 + f * 7 + 200) & 4095);
                    appendLe16(&u, uv);
                    appendLe16(&v, static_cast<std::uint16_t>(4095 - uv));
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C420p12",
                          ys, us, vs);
    };
    auto check = [&](const char* what, int w, int h, int n, bool lossless,
                     const char* gop, const char* tiles, bool filters) {
        CAPTURE(what);
        std::vector<std::uint8_t> raw;
        writeFile(in.string(), build(w, h, n, &raw));
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o",
                                         out.string(), "--gop", gop, "--recon",
                                         rec.string()};
        if (lossless) {
            args.push_back("--lossless");
        } else {
            args.push_back("--qp");
            args.push_back("100");
        }
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        if (filters) {
            args.push_back("--deblock");
            args.push_back("--cdef");
            args.push_back("--restoration");
        }
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        if (lossless) {
            CHECK(got == raw);
        } else {
            CHECK(got != raw);
        }
    };
    check("420p12 64x64 4f gop4 ll", 64, 64, 4, true, "4", nullptr, false);
    check("420p12 128x128 4f gop4 ll", 128, 128, 4, true, "4", nullptr, false);
    check("420p12 64x64 4f gop4 q100", 64, 64, 4, false, "4", nullptr, false);
    check("420p12 128x128 4f gop4 full", 128, 128, 4, false, "4", nullptr, true);
    check("420p12 192x128 4f gop4 3x2 full", 192, 128, 4, false, "4", "3x2", true);
    check("420p12 64x64 6f gop3 full", 64, 64, 6, false, "3", nullptr, true);
    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 12-bit monochrome keyframes and low-delay P (PROFESSIONAL
// profile, HBD 4:2:0 walk/leaf with monochrome plane count, deblock/CDEF/
// restoration chain).
TEST_CASE("Checkpoint 1: 12-bit monochrome keyframes and low-delay P") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "mono12.y4m";
    const std::filesystem::path out = dir / "mono12.obu";
    const std::filesystem::path rec = dir / "mono12.raw";
    auto build = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 4095));
            if (raw != nullptr) raw->insert(raw->end(), y.begin(), y.end());
            ys.push_back(std::move(y));
        }
        return makeY4mMono("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                               " F30:1 Ip A1:1 Cmono12",
                           ys);
    };
    auto check = [&](const char* what, int w, int h, int n, bool lossless,
                     const char* gop, const char* tiles, bool filters) {
        CAPTURE(what);
        std::vector<std::uint8_t> raw;
        writeFile(in.string(), build(w, h, n, &raw));
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o",
                                         out.string(), "--recon", rec.string()};
        if (gop != nullptr) {
            args.push_back("--gop");
            args.push_back(gop);
        }
        if (lossless) {
            args.push_back("--lossless");
        } else {
            args.push_back("--qp");
            args.push_back("100");
        }
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        if (filters) {
            args.push_back("--deblock");
            args.push_back("--cdef");
            args.push_back("--restoration");
        }
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        if (lossless) {
            CHECK(got == raw);
        } else {
            CHECK(got != raw);
        }
    };
    // Keyframes (single-frame and all-intra multi-frame).
    check("mono12 64x64 ll", 64, 64, 1, true, nullptr, nullptr, false);
    check("mono12 64x64 q100", 64, 64, 1, false, nullptr, nullptr, false);
    check("mono12 128x128 2f q100", 128, 128, 2, false, nullptr, nullptr, false);
    check("mono12 192x128 2x2 q100", 192, 128, 1, false, nullptr, "2x2", false);
    check("mono12 176x144 ll", 176, 144, 1, true, nullptr, nullptr, false);
    check("mono12 176x144 q100", 176, 144, 1, false, nullptr, nullptr, false);
    check("mono12 72x64 ll", 72, 64, 1, true, nullptr, nullptr, false);
    check("mono12 72x64 q100", 72, 64, 1, false, nullptr, nullptr, false);
    check("mono12 128x128 2f q100 full", 128, 128, 2, false, nullptr, nullptr, true);
    check("mono12 176x144 q100 full", 176, 144, 1, false, nullptr, nullptr, true);
    // Low-delay P (4:2:0/mono driver branch, monochrome plane count).
    check("mono12 64x64 4f gop4 ll", 64, 64, 4, true, "4", nullptr, false);
    check("mono12 128x128 4f gop4 ll", 128, 128, 4, true, "4", nullptr, false);
    check("mono12 64x64 4f gop4 q100", 64, 64, 4, false, "4", nullptr, false);
    check("mono12 128x128 4f gop4 full", 128, 128, 4, false, "4", nullptr, true);
    check("mono12 64x64 6f gop3 full", 64, 64, 6, false, "3", nullptr, true);
    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 12-bit low-delay P for 4:4:4 and 4:2:2 (zero-MV HBD leaf,
// lossless WHT4x4 or lossy TX_64X64/TX_32X32 residual, deblock/CDEF/
// restoration chain on 64x64 tile grids, single and multi-tile).
TEST_CASE("Checkpoint 1: 12-bit low-delay P for 4:4:4 and 4:2:2") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "ldp12.y4m";
    const std::filesystem::path out = dir / "ldp12.obu";
    const std::filesystem::path rec = dir / "ldp12.raw";
    auto build = [](int w, int h, int n, bool is444, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        const int cw = is444 ? w : w / 2;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y, u, v;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 4095));
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < cw; ++c) {
                    const std::uint16_t uv =
                        static_cast<std::uint16_t>((c * 13 + r * 5 + f * 7 + 200) & 4095);
                    appendLe16(&u, uv);
                    appendLe16(&v, static_cast<std::uint16_t>(4095 - uv));
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 " + (is444 ? "C444p12" : "C422p12"),
                          ys, us, vs);
    };
    auto run = [&](const char* what, int w, int h, int n, bool is444, bool lossless,
                   const char* gop, const char* tiles, bool filters) {
        CAPTURE(what);
        std::vector<std::uint8_t> raw;
        writeFile(in.string(), build(w, h, n, is444, &raw));
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
        std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o",
                                         out.string(), "--gop", gop, "--recon",
                                         rec.string()};
        if (lossless) {
            args.push_back("--lossless");
        } else {
            args.push_back("--qp");
            args.push_back("100");
        }
        if (tiles != nullptr) {
            args.push_back("--tiles");
            args.push_back(tiles);
        }
        if (filters) {
            args.push_back("--deblock");
            args.push_back("--cdef");
            args.push_back("--restoration");
        }
        REQUIRE_EQ(runCli(args), 0);
        CHECK(std::filesystem::exists(out));
        std::vector<std::uint8_t> got;
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        if (lossless) {
            CHECK(got == raw);
        } else {
            CHECK(got != raw);
        }
    };
    for (int fmt = 0; fmt < 2; ++fmt) {
        const bool is444 = fmt == 0;
        run(is444 ? "444p12 64x64 4f gop4 ll" : "422p12 64x64 4f gop4 ll",
            64, 64, 4, is444, true, "4", nullptr, false);
        run(is444 ? "444p12 128x128 4f gop4 ll" : "422p12 128x128 4f gop4 ll",
            128, 128, 4, is444, true, "4", nullptr, false);
        run(is444 ? "444p12 192x128 4f gop4 3x2 ll" : "422p12 192x128 4f gop4 3x2 ll",
            192, 128, 4, is444, true, "4", "3x2", false);
        run(is444 ? "444p12 64x64 6f gop3 ll" : "422p12 64x64 6f gop3 ll",
            64, 64, 6, is444, true, "3", nullptr, false);
        run(is444 ? "444p12 64x64 4f gop4 q100" : "422p12 64x64 4f gop4 q100",
            64, 64, 4, is444, false, "4", nullptr, false);
        run(is444 ? "444p12 128x128 4f gop4 full" : "422p12 128x128 4f gop4 full",
            128, 128, 4, is444, false, "4", nullptr, true);
        run(is444 ? "444p12 192x128 4f gop4 3x2 full"
                  : "422p12 192x128 4f gop4 3x2 full",
            192, 128, 4, is444, false, "4", "3x2", true);
        run(is444 ? "444p12 64x64 6f gop3 full" : "422p12 64x64 6f gop3 full",
            64, 64, 6, is444, false, "3", nullptr, true);
    }
    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// P4-9: 2-frame all-intra lossless F0 cell (still_picture=0; frame 0 = CS4
// 64x64, frame 1 = grid 64x64; both q0 ONLY_4X4 WHT keyframes). --lossless
// reproduces the committed 2-frame artifact, the 2-frame source raw and the
// 2-frame IVF wrapper.
TEST_CASE("P4-9: CLI 2-frame all-intra lossless F0 cell == committed artifact") {
    std::vector<std::uint8_t> obu, raw;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_f0_lossless_2frame.obu",
                     &obu));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/f0_lossless_2frame_recon.raw",
                     &raw));
    REQUIRE(raw.size() == 12288u);
    // The committed 2-frame recon raw is the two source frames concatenated.
    {
        const std::vector<std::uint8_t> u1 = gridU(32, 32);
        const std::vector<std::uint8_t> v1 = gridV(u1);
        std::vector<std::uint8_t> src;
        const std::vector<std::uint8_t> y0 = cs4Y(), u0 = cs4U(), v0 = cs4V();
        src.insert(src.end(), y0.begin(), y0.end());
        src.insert(src.end(), u0.begin(), u0.end());
        src.insert(src.end(), v0.begin(), v0.end());
        const std::vector<std::uint8_t> y1 = gridY(64, 64);
        src.insert(src.end(), y1.begin(), y1.end());
        src.insert(src.end(), u1.begin(), u1.end());
        src.insert(src.end(), v1.begin(), v1.end());
        REQUIRE(src.size() == raw.size());
        for (std::size_t i = 0; i < src.size(); ++i) CHECK_EQ((int)src[i], (int)raw[i]);
    }
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "ll_f0_2frame.y4m";
    const std::filesystem::path out = dir / "ll_f0_2frame.obu";
    const std::filesystem::path rawOut = dir / "ll_f0_2frame_recon.raw";
    const std::filesystem::path outIvf = dir / "ll_f0_2frame.ivf";
    {
        const std::vector<std::uint8_t> u1 = gridU(32, 32);
        const std::vector<std::uint8_t> v1 = gridV(u1);
        writeFile(in.string(),
                  makeY4m420("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420",
                             {cs4Y(), gridY(64, 64)}, {cs4U(), u1}, {cs4V(), v1}));
    }
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--lossless",
                     "--recon", rawOut.string()}),
             0);
    std::vector<std::uint8_t> got, gotRaw;
    REQUIRE(readFile(out.string(), &got));
    REQUIRE(readFile(rawOut.string(), &gotRaw));
    REQUIRE(got.size() == obu.size());
    for (std::size_t i = 0; i < obu.size(); ++i) CHECK_EQ((int)got[i], (int)obu[i]);
    REQUIRE(gotRaw.size() == raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) CHECK_EQ((int)gotRaw[i], (int)raw[i]);

    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outIvf.string(), "--lossless"}), 0);
    std::vector<std::uint8_t> ivf;
    REQUIRE(readFile(outIvf.string(), &ivf));
    REQUIRE(ivf.size() == 32 + 24 + obu.size());
    CHECK_EQ((int)le32At(ivf, 24), 2);
    const std::size_t s0 = (std::size_t)le32At(ivf, 32);
    REQUIRE(s0 > 0);
    const std::size_t s1 = (std::size_t)le32At(ivf, 32 + 12 + s0);
    REQUIRE(s1 > 0);
    CHECK(s0 + s1 == obu.size());
    for (std::size_t i = 0; i < s0; ++i)
        CHECK_EQ((int)ivf[32 + 12 + i], (int)obu[i]);
    for (std::size_t i = 0; i < s1; ++i)
        CHECK_EQ((int)ivf[32 + 12 + s0 + 12 + i], (int)obu[s0 + i]);

    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rawOut);
    std::filesystem::remove(outIvf);
}

// P4-10: 10-bit CLI end-to-end. A 128x128 4:2:0 10-bit y4m (YUV4MPEG2 C420p10,
// raw little-endian 16-bit samples) encodes to the committed 10-bit keyframe
// artifact and recon raw byte-for-byte; --recon writes 16-bit samples (2 bytes
// per sample) in Y/U/V plane order.
TEST_CASE("P4-10: CLI 10-bit keyframe 128x128 == committed artifact + recon") {
    std::vector<std::uint8_t> obu, raw;
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/structural_keyframe_10bit_128.obu",
                     &obu));
    REQUIRE(readFile(kRepo + "/src/l8_bitstream/tests/goldens/keyframe_10bit_128_recon.raw",
                     &raw));
    // P3-8e 64x64-leaf intra mode search, P3-8p independent 64x64-leaf chroma
    // search (2,898 -> 2,831 B, re-baselined with both decoders == recon).
    CHECK_EQ((int)obu.size(), 2831);
    REQUIRE(raw.size() == 49152u);
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "hbd128.y4m";
    const std::filesystem::path out = dir / "hbd128.obu";
    const std::filesystem::path rawOut = dir / "hbd128_recon.raw";
    writeFile(in.string(), hbdY4m420p10(128, 128));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                     "--recon", rawOut.string()}),
             0);
    std::vector<std::uint8_t> got, gotRaw;
    REQUIRE(readFile(out.string(), &got));
    REQUIRE(readFile(rawOut.string(), &gotRaw));
    REQUIRE(got.size() == obu.size());
    for (std::size_t i = 0; i < obu.size(); ++i) CHECK_EQ((int)got[i], (int)obu[i]);
    REQUIRE(gotRaw.size() == raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) CHECK_EQ((int)gotRaw[i], (int)raw[i]);
    std::filesystem::remove(in);
    std::filesystem::remove(out);
    std::filesystem::remove(rawOut);
}

// P4-12b: --bitrate wires the one-pass CBR keyframe rate control. The l15
// pick entry picks qindex 16 for 320x240 @ 1 Mbps / 30 fps (measured with
// the pick probe against av1_rc.lib). The equivalence below pins the whole
// chain - --bitrate -> cfg.bitrate -> session pick -> effQ -> keyframe walk
// - because the --bitrate stream must be byte-identical to the same geometry
// encoded at the picked qindex (the RC pick is the only difference between
// the two runs).
TEST_CASE("P4-12b: CLI --bitrate one-pass CBR keyframe == --qp picked-q stream") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "rc_320x240.y4m";
    writeFile(in.string(), fixtureGridY4m420(320, 240));
    const std::filesystem::path outBw = dir / "rc_bitrate.obu";
    const std::filesystem::path outQ = dir / "rc_qp16.obu";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outBw.string(), "--bitrate",
                       "1000000"}),
               0);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outQ.string(), "--qp", "16"}), 0);
    std::vector<std::uint8_t> a, b;
    REQUIRE(readFile(outBw.string(), &a));
    REQUIRE(readFile(outQ.string(), &b));
    REQUIRE(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) CHECK_EQ((int)a[i], (int)b[i]);
    std::filesystem::remove(in);
    std::filesystem::remove(outBw);
    std::filesystem::remove(outQ);
}

// P4-12b: --bitrate usage errors (2) + create refusals (4). The refusals are
// the named surface bounds: lossless conflicts are named (multi-frame /
// low-delay RC is P4-12c; high-bit-depth CBR is P4-12g).
TEST_CASE("P4-12b: --bitrate usage errors + create refusals") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in64 = dir / "rc64.y4m";
    writeFile(in64.string(), fixtureGridY4m420(64, 64));
    const std::filesystem::path out = dir / "rc_out.obu";
    // usage errors: missing / non-integer / out-of-range values + conflicts
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--bitrate"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--bitrate", "abc"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--bitrate", "0"}), 2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--bitrate", "-5"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--bitrate",
                     "2147483648"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--bitrate", "1000000",
                     "--qp", "50"}),
             2);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--bitrate", "1000000",
                     "--lossless"}),
             2);
    // P4-12c F1-2: low-delay P (--gop 4) + --bitrate is now ALLOWED (the F1-2
    // wires the per-frame one-pass CBR pick + lambda). It is pinned by the F1-2
    // equivalence case below. The multi-frame all-intra (gop_size 0) + --bitrate
    // case is also ALLOWED (P4-12c F0-1).
    // P4-12g: 10-bit/12-bit + --bitrate is no longer refused (the pick entries
    // already take the session bit depth; pinned by the P4-12g equivalence and
    // low-delay P tests).
    std::filesystem::remove(in64);
    std::filesystem::remove(out);
}

// P4-12c F0-1: multi-frame all-intra (gop_size == 0) --bitrate equivalence.
// The F0-0 grounding established that the reference's all-intra CBR forces
// every frame after frame 0 to frame 0's qindex (the forced-key arm: q =
// last_boosted_qindex, rc_vbr_cbr.c:1032-1033), so the F0 @ bitrate stream
// must be byte-identical to the F0 @ --qp <picked q> stream. At 320x240 /
// 1 Mbps / 30 fps the pick is qindex 16 (measured with the pick probe). If
// the session re-regulated q per frame (no forced arm) the streams would
// diverge and this equivalence would fail.
TEST_CASE("P4-12c F0-1: CLI --bitrate 4-frame all-intra == --qp picked-q 4-frame") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "rc_f0_4.y4m";
    // 4 shifted frames (the f*40 / f*20 offsets keep the frames distinct).
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    for (int f = 0; f < 4; ++f) {
        std::vector<std::uint8_t> y(320u * 240u), u(160u * 120u);
        for (int r = 0; r < 240; ++r)
            for (int c = 0; c < 320; ++c)
                y[(std::size_t)r * 320u + c] =
                    (std::uint8_t)((c * 3 + r * 5 + 11 + f * 40) & 0xff);
        for (int r = 0; r < 120; ++r)
            for (int c = 0; c < 160; ++c)
                u[(std::size_t)r * 160u + c] = (std::uint8_t)((c * 7 + r * 3 + 29 + f * 20) & 0xff);
        std::vector<std::uint8_t> v = u;
        for (auto& x : v) x = (std::uint8_t)(255 - x);
        ys.push_back(std::move(y));
        us.push_back(std::move(u));
        vs.push_back(std::move(v));
    }
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W320 H240 F30:1 Ip A1:1 C420", ys, us, vs));
    const std::filesystem::path outBw = dir / "rc_f0_bitrate.obu";
    const std::filesystem::path outQ = dir / "rc_f0_qp16.obu";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outBw.string(), "--bitrate",
                       "1000000"}),
               0);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outQ.string(), "--qp", "16"}), 0);
    std::vector<std::uint8_t> a, b;
    REQUIRE(readFile(outBw.string(), &a));
    REQUIRE(readFile(outQ.string(), &b));
    REQUIRE(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) CHECK_EQ((int)a[i], (int)b[i]);
    std::filesystem::remove(in);
    std::filesystem::remove(outBw);
    std::filesystem::remove(outQ);
}

// P4-12c F1-2: low-delay P (gop_size > 1) --bitrate one-pass CBR. The F1-2
// wires the per-frame pick + MD lambda (emitLowDelayFrame -> the l19
// lowDelayPEncodeFrame baseQIdx/fullLambda thread-through). The observable
// behavior pinned here: (1) the F1 --bitrate session is accepted (previously a
// create refusal) and produces a stream; (2) the RC moved the qindex off q100,
// so the F1 --bitrate stream is NOT byte-identical to the fixed-q100 F1 stream
// (the F0 all-intra forced-key equivalence does NOT hold for the per-frame
// low-delay P regulation).
TEST_CASE("P4-12c F1-2: CLI --bitrate low-delay P produces an RC-regulated stream") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "rc_f1_4.y4m";
    // 4 shifted 64x64 frames, the same fixture the F0-1 equivalence uses.
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    for (int f = 0; f < 4; ++f) {
        std::vector<std::uint8_t> y(64u * 64u), u(32u * 32u);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                y[(std::size_t)r * 64u + c] = (std::uint8_t)((c * 3 + r * 5 + 11 + f * 40) & 0xff);
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c)
                u[(std::size_t)r * 32u + c] = (std::uint8_t)((c * 7 + r * 3 + 29 + f * 20) & 0xff);
        std::vector<std::uint8_t> v = u;
        for (auto& x : v) x = (std::uint8_t)(255 - x);
        ys.push_back(std::move(y));
        us.push_back(std::move(u));
        vs.push_back(std::move(v));
    }
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420", ys, us, vs));
    const std::filesystem::path outBw = dir / "rc_f1_bitrate.obu";
    const std::filesystem::path outQ100 = dir / "rc_f1_qp100.obu";
    // (1) accepted + produces a stream.
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outBw.string(), "--gop", "4",
                       "--bitrate", "1000000"}),
               0);
    // the fixed-q100 reference F1 stream (rate control off).
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outQ100.string(), "--gop", "4",
                       "--qp", "100"}),
               0);
    std::vector<std::uint8_t> bw, q100;
    REQUIRE(readFile(outBw.string(), &bw));
    REQUIRE(readFile(outQ100.string(), &q100));
    // (2) the RC moved the qindex: the streams differ.
    CHECK(bw != q100);
    std::filesystem::remove(in);
    std::filesystem::remove(outBw);
    std::filesystem::remove(outQ100);
}

// P4-12e: the CRF create refusal must name the P4-12e design label (P4-12e is
// CRF; P4-12g is the HBD one-pass CBR slice). The refusal message was
// accidentally renamed to P4-12g by the P4-12g label cleanup; this pins it.
TEST_CASE("P4-12e: CRF create refusal names the P4-12e design label") {
    Av1GpuCfg cfg{};
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    cfg.crf = 30;
    CHECK(av1_gpu_enc_create(&cfg) == nullptr);
    const std::string why = av1_gpu_enc_last_create_error();
    CHECK(why.find("crf rate control is not wired yet") != std::string::npos);
    CHECK(why.find("P4-12e") != std::string::npos);
    CHECK(why.find("P4-12g") == std::string::npos);
}

// P4-12h: stateful one-pass CBR for low-delay P. The stateless per-frame pick
// rebuilt the RC state every frame, so at 1 Mbps the low-delay P stream was
// byte-identical to the fixed --qp 16 stream (measured on the pre-slice code:
// the 8-frame 128x128 8-bit ramp 44,022 B and the 4-frame 10-bit noise 65,590 B
// both equal to --qp 16, 1.32 / 1.40 Mbps against a 1 Mbps target). With the
// reference's carried buffer level + post-encode update the later P frames
// regulate up from the floor and the CBR stream differs from the fixed-qp
// stream.
TEST_CASE("P4-12h: CLI --bitrate low-delay P CBR regulates away from the fixed-qp floor") {
    const std::filesystem::path dir = testDir();
    // 10-bit 8-frame 128x128 4:2:0 noise (the HBD low-delay P surface).
    {
        const std::filesystem::path in = dir / "rc10_state.y4m";
        writeFile(in.string(), noisyHbdY4m420p10(128, 128, 8));
        const std::filesystem::path outBw = dir / "rc10_state_bw.obu";
        const std::filesystem::path outQ16 = dir / "rc10_state_q16.obu";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outBw.string(), "--gop", "4",
                           "--bitrate", "1000000"}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outQ16.string(), "--gop", "4",
                           "--qp", "16"}),
                   0);
        std::vector<std::uint8_t> bw, q16;
        REQUIRE(readFile(outBw.string(), &bw));
        REQUIRE(readFile(outQ16.string(), &q16));
        CHECK(bw != q16);
        CHECK(bw.size() < q16.size());
        std::filesystem::remove(in);
        std::filesystem::remove(outBw);
        std::filesystem::remove(outQ16);
    }
    // 8-bit 8-frame 128x128 4:2:0 ramp (the full-RD low-delay P surface).
    {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < 8; ++f) {
            std::vector<std::uint8_t> y(128u * 128u), u(64u * 64u);
            for (int r = 0; r < 128; ++r)
                for (int c = 0; c < 128; ++c)
                    y[(std::size_t)r * 128u + c] = (std::uint8_t)((c * 7 + r * 11 + 64 + f * 13) & 0xff);
            for (int r = 0; r < 64; ++r)
                for (int c = 0; c < 64; ++c)
                    u[(std::size_t)r * 64u + c] = (std::uint8_t)((c * 13 + r * 5 + 200 + f * 7) & 0xff);
            std::vector<std::uint8_t> v = u;
            for (auto& x : v) x = (std::uint8_t)(255 - x);
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        const std::filesystem::path in = dir / "rc8_state.y4m";
        writeFile(in.string(), makeY4m420("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420", ys, us, vs));
        const std::filesystem::path outBw = dir / "rc8_state_bw.obu";
        const std::filesystem::path outQ16 = dir / "rc8_state_q16.obu";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outBw.string(), "--gop", "4",
                           "--bitrate", "1000000"}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outQ16.string(), "--gop", "4",
                           "--qp", "16"}),
                   0);
        std::vector<std::uint8_t> bw, q16;
        REQUIRE(readFile(outBw.string(), &bw));
        REQUIRE(readFile(outQ16.string(), &q16));
        CHECK(bw != q16);
        CHECK(bw.size() < q16.size());
        std::filesystem::remove(in);
        std::filesystem::remove(outBw);
        std::filesystem::remove(outQ16);
    }
}

// P4-12i: the reference CBR tuning knobs exposed through --bitrate sessions:
// --undershoot-pct / --overshoot-pct / --max-intra-bitrate-pct /
// --max-inter-bitrate-pct. Measured on the pre-knob code: the options are
// unknown arguments (exit 2) and the picks always use 25/25/300/0.
TEST_CASE("P4-12i: CLI --bitrate CBR tuning knobs and usage refusals") {
    const std::filesystem::path dir = testDir();
    // 10-bit 128x128 keyframe ramp at 1 Mbps: the default keyframe target is
    // clamped by max_frame_bandwidth (2x the average frame budget, 66,666
    // bits) so the pick sits at the q16 floor; --max-intra-bitrate-pct 100
    // cuts the target to the 33,333-bit average and moves the pick off the
    // floor.
    {
        const std::filesystem::path in = dir / "rc_tune_kf.y4m";
        writeFile(in.string(), hbdY4m420p10(128, 128));
        const std::filesystem::path outDef = dir / "rc_tune_def.obu";
        const std::filesystem::path outCap = dir / "rc_tune_cap.obu";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outDef.string(), "--bitrate",
                           "1000000"}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outCap.string(), "--bitrate",
                           "1000000", "--max-intra-bitrate-pct", "100"}),
                   0);
        std::vector<std::uint8_t> def, cap;
        REQUIRE(readFile(outDef.string(), &def));
        REQUIRE(readFile(outCap.string(), &cap));
        CHECK(cap != def);
        CHECK(cap.size() < def.size());
        std::filesystem::remove(in);
        std::filesystem::remove(outDef);
        std::filesystem::remove(outCap);
    }
    // Low-delay P 10-bit noise 8 frames at 1 Mbps: the carried session's P
    // targets respond to the undershoot tolerance (the buffer deficit is past
    // the default 25 percent cap but inside 100: calcPframeTargetSizeOnePassCbr
    // takes the pctLow from under_shoot_pct when the buffer is below optimal)
    // and to the inter cap.
    {
        const std::filesystem::path in = dir / "rc_tune_ldp.y4m";
        writeFile(in.string(), noisyHbdY4m420p10(128, 128, 8));
        const std::filesystem::path outDef = dir / "rc_tune_ldp_def.obu";
        const std::filesystem::path outOver = dir / "rc_tune_ldp_over.obu";
        const std::filesystem::path outInter = dir / "rc_tune_ldp_inter.obu";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outDef.string(), "--gop", "4",
                           "--bitrate", "1000000"}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outOver.string(), "--gop", "4",
                           "--bitrate", "1000000", "--undershoot-pct", "100"}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outInter.string(), "--gop", "4",
                           "--bitrate", "1000000", "--max-inter-bitrate-pct", "50"}),
                   0);
        std::vector<std::uint8_t> def, over, inter;
        REQUIRE(readFile(outDef.string(), &def));
        REQUIRE(readFile(outOver.string(), &over));
        REQUIRE(readFile(outInter.string(), &inter));
        CHECK(over != def);
        CHECK(inter != def);
        std::filesystem::remove(in);
        std::filesystem::remove(outDef);
        std::filesystem::remove(outOver);
        std::filesystem::remove(outInter);
    }
    // usage refusals: out-of-range values, non-integers, and a tuning knob
    // without --bitrate.
    {
        const std::filesystem::path in = dir / "rc_tune_64.y4m";
        writeFile(in.string(), fixtureGridY4m420(64, 64));
        const std::filesystem::path out = dir / "rc_tune_out.obu";
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--bitrate",
                         "1000000", "--undershoot-pct", "101"}),
                 2);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--bitrate",
                         "1000000", "--overshoot-pct", "101"}),
                 2);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--bitrate",
                         "1000000", "--max-intra-bitrate-pct", "1001"}),
                 2);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--bitrate",
                         "1000000", "--max-inter-bitrate-pct", "101"}),
                 2);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--bitrate",
                         "1000000", "--overshoot-pct", "abc"}),
                 2);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                         "--undershoot-pct", "25"}),
                 2);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                         "--max-intra-bitrate-pct", "100"}),
                 2);
        std::filesystem::remove(in);
        std::filesystem::remove(out);
    }
}

// P4-12g: one-pass CBR rate control now covers the high-bit-depth surfaces
// (10-bit/12-bit keyframes and 10-bit low-delay P). The l15 pick entries
// already take the session bit depth (carriers + lambdaAssign); the slice
// removes the 8-bit-only create refusal and keeps the fixed-qp lambda path for
// the downshifted 8-bit proxy of the HBD low-delay P decision, so a CBR stream
// is byte-identical to the fixed-qp stream at the picked qindex.
TEST_CASE("P4-12g: CLI --bitrate one-pass CBR 10-bit and 12-bit keyframe == --qp picked-q stream") {
    const std::filesystem::path dir = testDir();
    // 10-bit 128x128 4:2:0 keyframe: 1 Mbps sits at the CBR qindex-16 floor.
    {
        const std::filesystem::path in = dir / "rc10_kf.y4m";
        writeFile(in.string(), hbdY4m420p10(128, 128));
        const std::filesystem::path outBw = dir / "rc10_kf_bw.obu";
        const std::filesystem::path outQ = dir / "rc10_kf_q16.obu";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outBw.string(), "--bitrate",
                           "1000000"}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outQ.string(), "--qp", "16"}),
                   0);
        std::vector<std::uint8_t> a, b;
        REQUIRE(readFile(outBw.string(), &a));
        REQUIRE(readFile(outQ.string(), &b));
        REQUIRE(a.size() == b.size());
        for (std::size_t i = 0; i < a.size(); ++i) CHECK_EQ((int)a[i], (int)b[i]);
        std::filesystem::remove(in);
        std::filesystem::remove(outBw);
        std::filesystem::remove(outQ);
    }
    // 12-bit 4:4:4 64x64 keyframe (PROFESSIONAL profile): same qindex-16 floor.
    {
        std::vector<std::uint8_t> bytes;
        const std::string hdr = "YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C444p12\nFRAME\n";
        bytes.insert(bytes.end(), hdr.begin(), hdr.end());
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                appendLe16(&bytes, (std::uint16_t)((c * 7 + r * 11 + 64) & 4095));
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                appendLe16(&bytes, (std::uint16_t)((c * 13 + r * 5 + 200) & 4095));
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c)
                appendLe16(&bytes, (std::uint16_t)(4095 - ((c * 13 + r * 5 + 200) & 4095)));
        const std::filesystem::path in = dir / "rc12_kf.y4m";
        writeFile(in.string(), bytes);
        const std::filesystem::path outBw = dir / "rc12_kf_bw.obu";
        const std::filesystem::path outQ = dir / "rc12_kf_q16.obu";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outBw.string(), "--bitrate",
                           "1000000"}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outQ.string(), "--qp", "16"}),
                   0);
        std::vector<std::uint8_t> a, b;
        REQUIRE(readFile(outBw.string(), &a));
        REQUIRE(readFile(outQ.string(), &b));
        REQUIRE(a.size() == b.size());
        for (std::size_t i = 0; i < a.size(); ++i) CHECK_EQ((int)a[i], (int)b[i]);
        std::filesystem::remove(in);
        std::filesystem::remove(outBw);
        std::filesystem::remove(outQ);
    }
}

TEST_CASE("P4-12g: CLI --bitrate low-delay P 10-bit produces an RC-regulated stream") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "rc10_ldp.y4m";
    // 4-frame 128x128 10-bit 4:2:0 low-delay P fixture (moving noise).
    writeFile(in.string(), noisyHbdY4m420p10(128, 128, 4));
    const std::filesystem::path outBw = dir / "rc10_ldp_bw.obu";
    const std::filesystem::path outQ100 = dir / "rc10_ldp_q100.obu";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outBw.string(), "--gop", "4",
                       "--bitrate", "1000000"}),
               0);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outQ100.string(), "--gop", "4",
                       "--qp", "100"}),
               0);
    std::vector<std::uint8_t> bw, q100;
    REQUIRE(readFile(outBw.string(), &bw));
    REQUIRE(readFile(outQ100.string(), &q100));
    // The RC moved the qindex off q100: the streams differ.
    CHECK(bw != q100);
    std::filesystem::remove(in);
    std::filesystem::remove(outBw);
    std::filesystem::remove(outQ100);
}

// P5 CDEF-1b: CLI --cdef applies CDEF to the keyframe recon and signals it
// (SPS enable_cdef=1 + the frame cdef params). The noisy 128x128 fixture makes
// CDEF active (the strength-4 QP pick filters it - measured 2,274/24,576 recon
// bytes vs no-cdef); the --cdef stream must differ from the --qp 100 stream
// (CDEF signalled) and its recon must differ (CDEF applied). The real-decoder
// content gate (decoder recon == CDEF-filtered encoder recon, libdav1d +
// libaom) is the conformance-matrix row - the TS/TD conformance rule.
TEST_CASE("P5 CDEF-1b: CLI --cdef changes the stream + recon; refusals") {
    const std::filesystem::path dir = testDir();
    const int w = 128, h = 128;
    // Noisy 4:2:0 8-bit fixture (LCG noise on the gradient so CDEF filters).
    std::vector<std::uint8_t> y(static_cast<std::size_t>(w) * h);
    std::vector<std::uint8_t> u(static_cast<std::size_t>(w / 2) * (h / 2));
    std::vector<std::uint8_t> v(u.size());
    std::uint32_t s = 987654321u;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            s = s * 1664525u + 1013904223u;
            y[static_cast<std::size_t>(r) * w + c] =
                static_cast<std::uint8_t>((((s >> 16) & 0x7u) + (c * 3 + r * 5 + 11)) & 0xff);
        }
    for (int r = 0; r < h / 2; ++r)
        for (int c = 0; c < w / 2; ++c) {
            s = s * 1664525u + 1013904223u;
            const std::size_t i = static_cast<std::size_t>(r) * (w / 2) + c;
            u[i] = static_cast<std::uint8_t>((((s >> 16) & 0x7u) + (c * 7 + r * 3 + 29)) & 0xff);
            v[i] = static_cast<std::uint8_t>(255 - u[i]);
        }
    const std::filesystem::path in = dir / "cdef_128.y4m";
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420", {y}, {u}, {v}));
    const std::filesystem::path outCdef = dir / "cdef.obu";
    const std::filesystem::path outNo = dir / "nocdef.obu";
    const std::filesystem::path reconCdef = dir / "cdef_recon.raw";
    const std::filesystem::path reconNo = dir / "nocdef_recon.raw";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outCdef.string(), "--cdef",
                       "--recon", reconCdef.string()}),
               0);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outNo.string(), "--qp", "100",
                       "--recon", reconNo.string()}),
               0);
    std::vector<std::uint8_t> ca, cb, ra, rb;
    REQUIRE(readFile(outCdef.string(), &ca));
    REQUIRE(readFile(outNo.string(), &cb));
    // CDEF is signalled: the streams differ (the frame header carries the cdef
    // params + the SPS enable_cdef bit).
    CHECK(ca != cb);
    REQUIRE(readFile(reconCdef.string(), &ra));
    REQUIRE(readFile(reconNo.string(), &rb));
    // CDEF is applied: the recons differ.
    REQUIRE(ra.size() == rb.size());
    std::size_t diff = 0;
    for (std::size_t i = 0; i < ra.size(); ++i)
        if (ra[i] != rb[i]) ++diff;
    CHECK(diff > 0);

    // Multi-tile CDEF: the 128x128 noisy fixture with 2x1 tiles must apply
    // CDEF (stream and recon differ from the same-tiles baseline).
    const std::filesystem::path outCdefTiles = dir / "cdef_tiles.obu";
    const std::filesystem::path outNoTiles = dir / "nocdef_tiles.obu";
    const std::filesystem::path reconCdefTiles = dir / "cdef_tiles_recon.raw";
    const std::filesystem::path reconNoTiles = dir / "nocdef_tiles_recon.raw";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outCdefTiles.string(), "--cdef",
                       "--tiles", "2x1", "--recon", reconCdefTiles.string()}),
               0);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outNoTiles.string(), "--qp", "100",
                       "--tiles", "2x1", "--recon", reconNoTiles.string()}),
               0);
    REQUIRE(readFile(outCdefTiles.string(), &ca));
    REQUIRE(readFile(outNoTiles.string(), &cb));
    CHECK(ca != cb);
    REQUIRE(readFile(reconCdefTiles.string(), &ra));
    REQUIRE(readFile(reconNoTiles.string(), &rb));
    REQUIRE(ra.size() == rb.size());
    std::size_t tileDiff = 0;
    for (std::size_t i = 0; i < ra.size(); ++i)
        if (ra[i] != rb[i]) ++tileDiff;
    CHECK(tileDiff > 0);

    const std::filesystem::path out = dir / "cdef_rc.obu";
    // All-intra multi-frame CDEF, single-tile and multi-tile.
    {
        const std::filesystem::path in2 = dir / "cdef_2f.y4m";
        writeFile(in2.string(),
                  makeY4m420("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420", {y, y}, {u, u}, {v, v}));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in2.string(), "-o", out.string(), "--cdef"}), 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in2.string(), "-o", out.string(), "--cdef", "--tiles",
                         "2x1"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        std::filesystem::remove(in2);
    }
// Lossless accepts the flag and bypasses CDEF (CDEF-4d R4b-11).
CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--cdef", "--lossless"}), 0);
CHECK(std::filesystem::exists(out));
std::filesystem::remove(out);
// Partial-edge 176x144 CDEF is wired: the CDEF recon differs from the
// unfiltered qp 100 recon.
{
const std::filesystem::path inBad = dir / "cdef_176.y4m";
writeFile(inBad.string(), fixtureGridY4m420(176, 144));
const std::filesystem::path outPeNo = dir / "nocdef_176.obu";
const std::filesystem::path outPeC = dir / "cdef_176.obu";
const std::filesystem::path recPeNo = dir / "nocdef_176.raw";
const std::filesystem::path recPeC = dir / "cdef_176.raw";
REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inBad.string(), "-o", outPeNo.string(), "--qp", "100",
                   "--recon", recPeNo.string()}),
           0);
REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inBad.string(), "-o", outPeC.string(), "--qp", "100",
                   "--cdef", "--recon", recPeC.string()}),
           0);
std::vector<std::uint8_t> rNo, rPe;
REQUIRE(readFile(recPeNo.string(), &rNo));
REQUIRE(readFile(recPeC.string(), &rPe));
REQUIRE(rPe.size() == rNo.size());
CHECK(rPe != rNo);
std::filesystem::remove(inBad);
std::filesystem::remove(outPeNo);
std::filesystem::remove(outPeC);
std::filesystem::remove(recPeNo);
std::filesystem::remove(recPeC);
}
    {
        const std::filesystem::path in10 = dir / "cdef_10.y4m";
        writeFile(in10.string(), hbdY4m420p10(128, 128));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out.string(), "--cdef"}), 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        std::filesystem::remove(in10);
    }
    {
        const std::filesystem::path inMono = dir / "cdef_mono.y4m";
        writeFile(inMono.string(),
                  makeY4mMono("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 Cmono", {y}));
        const std::filesystem::path outMonoBase = dir / "base_mono.obu";
        const std::filesystem::path outMonoCdef = dir / "cdef_mono.obu";
        const std::filesystem::path outMonoDb = dir / "deblock_mono.obu";
        const std::filesystem::path recMonoBase = dir / "base_mono_recon.raw";
        const std::filesystem::path recMonoCdef = dir / "cdef_mono_recon.raw";
        const std::filesystem::path recMonoDb = dir / "deblock_mono_recon.raw";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inMono.string(), "-o", outMonoBase.string(),
                           "--qp", "100", "--recon", recMonoBase.string()}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inMono.string(), "-o", outMonoCdef.string(),
                           "--cdef", "--recon", recMonoCdef.string()}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inMono.string(), "-o", outMonoDb.string(),
                           "--deblock", "--recon", recMonoDb.string()}),
                   0);
        std::vector<std::uint8_t> mbase, mfiltered;
        REQUIRE(readFile(outMonoBase.string(), &mbase));
        REQUIRE(readFile(outMonoCdef.string(), &mfiltered));
        CHECK(mbase != mfiltered);
        REQUIRE(readFile(recMonoBase.string(), &mbase));
        REQUIRE(readFile(recMonoCdef.string(), &mfiltered));
        REQUIRE(mbase.size() == mfiltered.size());
        std::size_t cdiff = 0;
        for (std::size_t i = 0; i < mbase.size(); ++i)
            if (mbase[i] != mfiltered[i]) ++cdiff;
        CHECK(cdiff > 0);
        REQUIRE(readFile(outMonoBase.string(), &mbase));
        REQUIRE(readFile(outMonoDb.string(), &mfiltered));
        CHECK(mbase != mfiltered);
        REQUIRE(readFile(recMonoBase.string(), &mbase));
        REQUIRE(readFile(recMonoDb.string(), &mfiltered));
        REQUIRE(mbase.size() == mfiltered.size());
        std::size_t ddiff = 0;
        for (std::size_t i = 0; i < mbase.size(); ++i)
            if (mbase[i] != mfiltered[i]) ++ddiff;
        CHECK(ddiff > 0);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMono.string(), "-o", out.string(), "--cdef",
                         "--tiles", "2x1"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMono.string(), "-o", out.string(), "--deblock",
                         "--tiles", "2x1"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        std::filesystem::remove(inMono);
        std::filesystem::remove(outMonoBase);
        std::filesystem::remove(outMonoCdef);
        std::filesystem::remove(outMonoDb);
        std::filesystem::remove(recMonoBase);
        std::filesystem::remove(recMonoCdef);
        std::filesystem::remove(recMonoDb);
    }
    std::filesystem::remove(in);
    std::filesystem::remove(outCdef);
    std::filesystem::remove(outNo);
    std::filesystem::remove(reconCdef);
    std::filesystem::remove(reconNo);
    std::filesystem::remove(outCdefTiles);
    std::filesystem::remove(outNoTiles);
    std::filesystem::remove(reconCdefTiles);
    std::filesystem::remove(reconNoTiles);
}

// CDEF-4d R4b-2: CLI --restoration runs the two-pass loop-restoration
// orchestration on the keyframe recon and signals it (SPS enable_restoration=1
// + the per-plane frame restoration type/unit size). The noisy 64x64 fixture
// makes the luma Wiener search active, so the --restoration stream must differ
// from the --qp 100 stream (restoration signalled + coefficients emitted) and
// its recon must differ (the filter applied).
// The 64x64 case exercises one restoration unit per plane; the multi-tile cases
// below exercise multiple units per plane and per-tile coefficient emission.
// The real-decoder content gate is the R6 conformance-matrix row.
TEST_CASE("CDEF-4d R4b-2: CLI --restoration changes the stream + recon; refusals") {
    const std::filesystem::path dir = testDir();
    const int w = 64, h = 64;
    // Noisy 4:2:0 8-bit fixture (LCG noise on the gradient so the luma Wiener
    // search picks a filter).
    std::vector<std::uint8_t> y(static_cast<std::size_t>(w) * h);
    std::vector<std::uint8_t> u(static_cast<std::size_t>(w / 2) * (h / 2));
    std::vector<std::uint8_t> v(u.size());
    std::uint32_t s = 123456789u;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            s = s * 1664525u + 1013904223u;
            y[static_cast<std::size_t>(r) * w + c] =
                static_cast<std::uint8_t>((((s >> 16) & 0x7u) + (c * 3 + r * 5 + 11)) & 0xff);
        }
    for (int r = 0; r < h / 2; ++r)
        for (int c = 0; c < w / 2; ++c) {
            s = s * 1664525u + 1013904223u;
            const std::size_t i = static_cast<std::size_t>(r) * (w / 2) + c;
            u[i] = static_cast<std::uint8_t>((((s >> 16) & 0x7u) + (c * 7 + r * 3 + 29)) & 0xff);
            v[i] = static_cast<std::uint8_t>(255 - u[i]);
        }
    const std::filesystem::path in = dir / "rest_64.y4m";
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420", {y}, {u}, {v}));
    const std::filesystem::path outRes = dir / "rest.obu";
    const std::filesystem::path outNo = dir / "noRest.obu";
    const std::filesystem::path reconRes = dir / "rest_recon.raw";
    const std::filesystem::path reconNo = dir / "noRest_recon.raw";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outRes.string(), "--restoration",
                       "--recon", reconRes.string()}),
               0);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outNo.string(), "--qp", "100",
                       "--recon", reconNo.string()}),
               0);
    std::vector<std::uint8_t> ra, rb;
    REQUIRE(readFile(outRes.string(), &ra));
    REQUIRE(readFile(outNo.string(), &rb));
    // Restoration is signalled: the streams differ.
    CHECK(ra != rb);
    REQUIRE(readFile(reconRes.string(), &ra));
    REQUIRE(readFile(reconNo.string(), &rb));
    // Restoration is applied: the recons differ.
    REQUIRE(ra.size() == rb.size());
    std::size_t diff = 0;
    for (std::size_t i = 0; i < ra.size(); ++i)
        if (ra[i] != rb[i]) ++diff;
    CHECK(diff > 0);

    // CDEF-4d R4b-3: explicit multi-tile restoration (128x128 noisy, 2x1 tiles).
    // The noisy fixture makes the luma restoration search active, so both the
    // stream and the recon must differ from the same-tiles baseline.
    const int mw = 128, mh = 128;
    std::vector<std::uint8_t> my(static_cast<std::size_t>(mw) * mh);
    std::vector<std::uint8_t> mu(static_cast<std::size_t>(mw / 2) * (mh / 2));
    std::vector<std::uint8_t> mv(mu.size());
    std::uint32_t ms = 123456789u;
    for (int r = 0; r < mh; ++r)
        for (int c = 0; c < mw; ++c) {
            ms = ms * 1664525u + 1013904223u;
            my[static_cast<std::size_t>(r) * mw + c] = static_cast<std::uint8_t>(
                (((ms >> 16) & 0x7u) + (c * 3 + r * 5 + 11)) & 0xff);
        }
    for (int r = 0; r < mh / 2; ++r)
        for (int c = 0; c < mw / 2; ++c) {
            ms = ms * 1664525u + 1013904223u;
            const std::size_t i = static_cast<std::size_t>(r) * (mw / 2) + c;
            mu[i] = static_cast<std::uint8_t>((((ms >> 16) & 0x7u) + (c * 7 + r * 3 + 29)) & 0xff);
            mv[i] = static_cast<std::uint8_t>(255 - mu[i]);
        }
    const std::filesystem::path inMt = dir / "rest_128_mt.y4m";
    writeFile(inMt.string(), makeY4m420("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420", {my}, {mu}, {mv}));
    const std::filesystem::path outMtRes = dir / "rest_128_mt.obu";
    const std::filesystem::path outMtNo = dir / "noRest_128_mt.obu";
    const std::filesystem::path recMtRes = dir / "rest_128_mt_recon.raw";
    const std::filesystem::path recMtNo = dir / "noRest_128_mt_recon.raw";
    const std::filesystem::path out = dir / "rest_rc.obu";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inMt.string(), "-o", outMtRes.string(), "--qp", "100",
                       "--restoration", "--tiles", "2x1", "--recon", recMtRes.string()}),
               0);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inMt.string(), "-o", outMtNo.string(), "--qp", "100",
                       "--tiles", "2x1", "--recon", recMtNo.string()}),
               0);
    std::vector<std::uint8_t> mra, mrb;
    REQUIRE(readFile(outMtRes.string(), &mra));
    REQUIRE(readFile(outMtNo.string(), &mrb));
    CHECK(mra != mrb);
    REQUIRE(readFile(recMtRes.string(), &mra));
    REQUIRE(readFile(recMtNo.string(), &mrb));
    REQUIRE(mra.size() == mrb.size());
    std::size_t mdiff = 0;
    for (std::size_t i = 0; i < mra.size(); ++i)
        if (mra[i] != mrb[i]) ++mdiff;
    CHECK(mdiff > 0);
    // Full in-loop filter chain on a multi-tile keyframe: deblock, CDEF, restoration.
    // The stream and recon must differ from restoration-only.
    const std::filesystem::path outMtFull = dir / "rest_128_mt_full.obu";
    const std::filesystem::path recMtFull = dir / "rest_128_mt_full_recon.raw";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inMt.string(), "-o", outMtFull.string(), "--qp", "100",
                       "--restoration", "--deblock", "--cdef", "--tiles", "2x1", "--recon",
                       recMtFull.string()}),
               0);
    REQUIRE(readFile(outMtFull.string(), &mra));
    REQUIRE(readFile(outMtRes.string(), &mrb));
    CHECK(mra != mrb);
    REQUIRE(readFile(recMtFull.string(), &mra));
    REQUIRE(readFile(recMtRes.string(), &mrb));
    REQUIRE(mra.size() == mrb.size());
    std::size_t fullDiff = 0;
    for (std::size_t i = 0; i < mra.size(); ++i)
        if (mra[i] != mrb[i]) ++fullDiff;
    CHECK(fullDiff > 0);
    // Standalone deblock on a multi-tile keyframe.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMt.string(), "-o", out.string(), "--qp", "100",
                     "--deblock", "--tiles", "2x1"}),
             0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMt.string(), "-o", out.string(), "--qp", "100",
                     "--restoration", "--tiles", "2x2"}),
             0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    // All-intra multi-frame + explicit tiles + restoration.
    const std::filesystem::path inMt2 = dir / "rest_128_mt_2f.y4m";
    writeFile(inMt2.string(),
              makeY4m420("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420", {my, my}, {mu, mu}, {mv, mv}));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMt2.string(), "-o", out.string(), "--qp", "100",
                     "--restoration", "--tiles", "2x1"}),
             0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    // Low-delay P + explicit 2x2 tile grid (its internal 64x64 grid) + restoration.
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMt2.string(), "-o", out.string(), "--qp", "100",
                     "--restoration", "--gop", "4", "--tiles", "2x2"}),
             0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    std::filesystem::remove(inMt);
    std::filesystem::remove(inMt2);
    std::filesystem::remove(outMtRes);
    std::filesystem::remove(outMtNo);
    std::filesystem::remove(recMtRes);
    std::filesystem::remove(recMtNo);
    std::filesystem::remove(outMtFull);
    std::filesystem::remove(recMtFull);

// Lossless accepts the flag and bypasses restoration (CDEF-4d R4b-11).
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--restoration", "--lossless"}), 0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    {
        const std::filesystem::path in2 = dir / "rest_2f.y4m";
        writeFile(in2.string(),
                  makeY4m420("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420", {y, y}, {u, u}, {v, v}));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in2.string(), "-o", out.string(), "--restoration"}), 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        std::filesystem::remove(in2);
    }
// Partial-edge 176x144 restoration is wired on the generic keyframe grid:
// the restored recon differs from the unfiltered qp 100 recon.
{
const std::filesystem::path inPe = dir / "rest_176.y4m";
std::vector<std::uint8_t> yPe((std::size_t)176 * 144), uPe((std::size_t)88 * 72),
vPe((std::size_t)88 * 72);
std::uint32_t seed = 987654321u;
for (int r = 0; r < 144; ++r)
for (int c = 0; c < 176; ++c) {
seed = seed * 1664525u + 1013904223u;
yPe[(std::size_t)r * 176 + c] =
static_cast<std::uint8_t>((((seed >> 16) & 0x7u) + (c * 3 + r * 5 + 11)) & 0xff);
}
for (int r = 0; r < 72; ++r)
for (int c = 0; c < 88; ++c) {
seed = seed * 1664525u + 1013904223u;
const std::size_t i = (std::size_t)r * 88 + c;
uPe[i] = static_cast<std::uint8_t>((((seed >> 16) & 0x7u) + (c * 7 + r * 3 + 29)) & 0xff);
vPe[i] = static_cast<std::uint8_t>(255 - uPe[i]);
}
writeFile(inPe.string(),
makeY4m420("YUV4MPEG2 W176 H144 F30:1 Ip A1:1 C420", {yPe}, {uPe}, {vPe}));
const std::filesystem::path outPeNo = dir / "rest176_no.obu";
const std::filesystem::path outPeRes = dir / "rest176_res.obu";
const std::filesystem::path recPeNo = dir / "rest176_no.raw";
const std::filesystem::path recPeRes = dir / "rest176_res.raw";
REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", outPeNo.string(), "--qp", "100",
"--recon", recPeNo.string()}),
0);
REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", outPeRes.string(), "--qp", "100",
"--restoration", "--recon", recPeRes.string()}),
0);
std::vector<std::uint8_t> rNo, rRes;
REQUIRE(readFile(recPeNo.string(), &rNo));
REQUIRE(readFile(recPeRes.string(), &rRes));
REQUIRE(rRes.size() == rNo.size());
CHECK(rRes != rNo);
std::filesystem::remove(inPe);
std::filesystem::remove(outPeNo);
std::filesystem::remove(outPeRes);
std::filesystem::remove(recPeNo);
std::filesystem::remove(recPeRes);
}
    // 64x64 cannot form a 2x1 tile grid (independent of restoration).
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--restoration", "--tiles",
                     "2x1"}),
             4);
    {
        // 10-bit restoration: noisy 128x128 4:2:0 fixture.
        const std::filesystem::path in10 = dir / "rest_10.y4m";
        writeFile(in10.string(), noisyHbdY4m420p10(128, 128));
        const std::filesystem::path out10Res = dir / "rest_10.obu";
        const std::filesystem::path out10No = dir / "noRest_10.obu";
        const std::filesystem::path rec10Res = dir / "rest_10_recon.raw";
        const std::filesystem::path rec10No = dir / "noRest_10_recon.raw";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out10Res.string(), "--qp",
                           "100", "--restoration", "--recon", rec10Res.string()}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out10No.string(), "--qp",
                           "100", "--recon", rec10No.string()}),
                   0);
        std::vector<std::uint8_t> r10a, r10b;
        REQUIRE(readFile(out10Res.string(), &r10a));
        REQUIRE(readFile(out10No.string(), &r10b));
        CHECK(r10a != r10b);
        REQUIRE(readFile(rec10Res.string(), &r10a));
        REQUIRE(readFile(rec10No.string(), &r10b));
        REQUIRE(r10a.size() == r10b.size());
        std::size_t d10 = 0;
        for (std::size_t i = 0; i < r10a.size(); ++i)
            if (r10a[i] != r10b[i]) ++d10;
        CHECK(d10 > 0);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out.string(), "--qp", "100",
                         "--restoration", "--tiles", "2x1"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        const std::filesystem::path in10_2f = dir / "rest_10_2f.y4m";
        writeFile(in10_2f.string(), noisyHbdY4m420p10(128, 128, 2));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", in10_2f.string(), "-o", out.string(), "--qp",
                         "100", "--restoration", "--tiles", "2x1"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        const std::filesystem::path out10LdpRes = dir / "rest_10_ldp.obu";
        const std::filesystem::path out10LdpNo = dir / "noRest_10_ldp.obu";
        const std::filesystem::path rec10LdpRes = dir / "rest_10_ldp_recon.raw";
        const std::filesystem::path rec10LdpNo = dir / "noRest_10_ldp_recon.raw";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in10_2f.string(), "-o", out10LdpRes.string(),
                           "--qp", "100", "--restoration", "--gop", "4", "--tiles", "2x2",
                           "--recon", rec10LdpRes.string()}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in10_2f.string(), "-o", out10LdpNo.string(),
                           "--qp", "100", "--gop", "4", "--tiles", "2x2", "--recon",
                           rec10LdpNo.string()}),
                   0);
        REQUIRE(readFile(out10LdpRes.string(), &r10a));
        REQUIRE(readFile(out10LdpNo.string(), &r10b));
        CHECK(r10a != r10b);
        REQUIRE(readFile(rec10LdpRes.string(), &r10a));
        REQUIRE(readFile(rec10LdpNo.string(), &r10b));
        REQUIRE(r10a.size() == r10b.size());
        std::size_t d10Ldp = 0;
        for (std::size_t i = 0; i < r10a.size(); ++i)
            if (r10a[i] != r10b[i]) ++d10Ldp;
        CHECK(d10Ldp > 0);
        std::filesystem::remove(in10);
        std::filesystem::remove(in10_2f);
        std::filesystem::remove(out10Res);
        std::filesystem::remove(out10No);
        std::filesystem::remove(rec10Res);
        std::filesystem::remove(rec10No);
        std::filesystem::remove(out10LdpRes);
        std::filesystem::remove(out10LdpNo);
        std::filesystem::remove(rec10LdpRes);
        std::filesystem::remove(rec10LdpNo);
    }
    {
        // Mono restoration: noisy 128x128 monochrome fixture (the noisy luma
        // makes restoration active), so both the stream and the recon must
        // differ from the same fixture without --restoration; single-tile and
        // explicit multi-tile 2x1 must encode.
        const std::filesystem::path inMono = dir / "rest_mono.y4m";
        std::vector<std::uint8_t> myMono(128 * 128);
        std::uint32_t sMono = 123456789u;
        for (int r = 0; r < 128; ++r)
            for (int c = 0; c < 128; ++c) {
                sMono = sMono * 1664525u + 1013904223u;
                myMono[static_cast<std::size_t>(r) * 128 + c] = static_cast<std::uint8_t>(
                    (((sMono >> 16) & 0x7u) + (c * 3 + r * 5 + 11)) & 0xff);
            }
        writeFile(inMono.string(),
                  makeY4mMono("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 Cmono", {myMono}));
        const std::filesystem::path outMonoRes = dir / "rest_mono.obu";
        const std::filesystem::path outMonoNo = dir / "noRest_mono.obu";
        const std::filesystem::path recMonoRes = dir / "rest_mono_recon.raw";
        const std::filesystem::path recMonoNo = dir / "noRest_mono_recon.raw";
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inMono.string(), "-o", outMonoRes.string(), "--qp",
                           "100", "--restoration", "--recon", recMonoRes.string()}),
                   0);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inMono.string(), "-o", outMonoNo.string(), "--qp",
                           "100", "--recon", recMonoNo.string()}),
                   0);
        std::vector<std::uint8_t> moma, momb;
        REQUIRE(readFile(outMonoRes.string(), &moma));
        REQUIRE(readFile(outMonoNo.string(), &momb));
        CHECK(moma != momb);
        REQUIRE(readFile(recMonoRes.string(), &moma));
        REQUIRE(readFile(recMonoNo.string(), &momb));
        REQUIRE(moma.size() == momb.size());
        std::size_t monodiff = 0;
        for (std::size_t i = 0; i < moma.size(); ++i)
            if (moma[i] != momb[i]) ++monodiff;
        CHECK(monodiff > 0);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMono.string(), "-o", out.string(), "--qp", "100",
                         "--restoration", "--tiles", "2x1"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        const std::filesystem::path inMono64 = dir / "rest_mono64.y4m";
        std::vector<std::uint8_t> myMono64(64 * 64);
        for (int i = 0; i < 64 * 64; ++i)
            myMono64[(std::size_t)i] = static_cast<std::uint8_t>(((i * 37) ^ (i >> 3)) & 0xff);
        writeFile(inMono64.string(),
                  makeY4mMono("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 Cmono", {myMono64}));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMono64.string(), "-o", out.string(), "--qp",
                         "100", "--restoration"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        std::filesystem::remove(inMono64);
        const std::filesystem::path inMono2f = dir / "rest_mono_2f.y4m";
        writeFile(inMono2f.string(),
                  makeY4mMono("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 Cmono", {myMono, myMono}));
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMono2f.string(), "-o", out.string(), "--qp",
                         "100", "--restoration", "--tiles", "2x1"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        CHECK_EQ(runCli({"av1_gpu_cli", "-i", inMono2f.string(), "-o", out.string(), "--qp",
                         "100", "--restoration", "--gop", "4", "--tiles", "2x2"}),
                 0);
        CHECK(std::filesystem::exists(out));
        std::filesystem::remove(out);
        std::filesystem::remove(inMono2f);
        std::filesystem::remove(inMono);
        std::filesystem::remove(outMonoRes);
        std::filesystem::remove(outMonoNo);
        std::filesystem::remove(recMonoRes);
        std::filesystem::remove(recMonoNo);
    }
    std::filesystem::remove(in);
    std::filesystem::remove(outRes);
    std::filesystem::remove(outNo);
    std::filesystem::remove(reconRes);
    std::filesystem::remove(reconNo);
}

TEST_CASE("CDEF-4d R4b-8: CLI low-delay P deblock/CDEF changes recon") {
    const std::filesystem::path dir = testDir();
    const int w = 128, h = 128;
    std::vector<std::uint8_t> y(static_cast<std::size_t>(w) * h);
    std::vector<std::uint8_t> u(static_cast<std::size_t>(w / 2) * (h / 2));
    std::vector<std::uint8_t> v(u.size());
    std::uint32_t s = 123456789u;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            s = s * 1664525u + 1013904223u;
            y[static_cast<std::size_t>(r) * w + c] = static_cast<std::uint8_t>(
                (((s >> 16) & 0x7u) + (c * 3 + r * 5 + 11)) & 0xff);
        }
    for (int r = 0; r < h / 2; ++r)
        for (int c = 0; c < w / 2; ++c) {
            s = s * 1664525u + 1013904223u;
            const std::size_t i = static_cast<std::size_t>(r) * (w / 2) + c;
            u[i] = static_cast<std::uint8_t>((((s >> 16) & 0x7u) + (c * 7 + r * 3 + 29)) & 0xff);
            v[i] = static_cast<std::uint8_t>(255 - u[i]);
        }
    const std::filesystem::path in128 = dir / "ldp_filters_128_2f.y4m";
    writeFile(in128.string(),
              makeY4m420("YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C420", {y, y}, {u, u}, {v, v}));
    std::vector<std::uint8_t> y64(64 * 64), u64(32 * 32), v64(32 * 32);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) y64[static_cast<std::size_t>(r) * 64 + c] = y[r * w + c];
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) {
            u64[r * 32 + c] = u[r * (w / 2) + c];
            v64[r * 32 + c] = v[r * (w / 2) + c];
        }
    const std::filesystem::path in64 = dir / "ldp_filters_64_2f.y4m";
    writeFile(in64.string(),
              makeY4m420("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420", {y64, y64}, {u64, u64},
                         {v64, v64}));
    auto checkPath = [&](const std::filesystem::path& in, const char* tiles,
                          bool requireDeblockDiff) {
        const std::filesystem::path out = dir / "ldp_filters.obu";
        const std::filesystem::path recBase = dir / "ldp_filters_base.raw";
        const std::filesystem::path recGot = dir / "ldp_filters_got.raw";
        auto encode = [&](const std::vector<std::string>& flags, const std::filesystem::path& rec) {
            std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o", out.string(),
                                              "--qp", "100", "--gop", "4"};
            if (tiles != nullptr) {
                args.push_back("--tiles");
                args.push_back(tiles);
            }
            args.insert(args.end(), flags.begin(), flags.end());
            args.push_back("--recon");
            args.push_back(rec.string());
            return runCli(args);
        };
        REQUIRE_EQ(encode({}, recBase), 0);
        std::vector<std::uint8_t> base, got;
        REQUIRE(readFile(recBase.string(), &base));
        REQUIRE_EQ(encode({"--deblock"}, recGot), 0);
        REQUIRE(readFile(recGot.string(), &got));
        if (requireDeblockDiff)
            CHECK(got != base);
        else
            CHECK(got.size() == base.size());
        REQUIRE_EQ(encode({"--cdef"}, recGot), 0);
        REQUIRE(readFile(recGot.string(), &got));
        CHECK(got != base);
        REQUIRE_EQ(encode({"--deblock", "--cdef", "--restoration"}, recGot), 0);
        REQUIRE(readFile(recGot.string(), &got));
        CHECK(got != base);
    };
    checkPath(in128, "2x2", true);
    checkPath(in64, nullptr, false);
    std::filesystem::remove(in128);
    std::filesystem::remove(in64);
    std::filesystem::remove(dir / "ldp_filters.obu");
    std::filesystem::remove(dir / "ldp_filters_base.raw");
    std::filesystem::remove(dir / "ldp_filters_got.raw");
}

TEST_CASE("CDEF-4d R4b-9: CLI 10-bit keyframe deblock/CDEF and restoration") {
    const std::filesystem::path dir = testDir();
    const int w = 128, h = 128;
    const std::filesystem::path in10 = dir / "hbd_filter.y4m";
    writeFile(in10.string(), noisyHbdY4m420p10(w, h));
    const std::filesystem::path out = dir / "hbd_filter.obu";
    const std::filesystem::path recBase = dir / "hbd_filter_base.raw";
    const std::filesystem::path recGot = dir / "hbd_filter_got.raw";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out.string(), "--qp", "100",
                       "--recon", recBase.string()}),
               0);
    std::vector<std::uint8_t> base, got;
    REQUIRE(readFile(recBase.string(), &base));
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out.string(), "--qp", "100",
                       "--deblock", "--recon", recGot.string()}),
               0);
    REQUIRE(readFile(recGot.string(), &got));
    CHECK(got != base);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out.string(), "--qp", "100",
                       "--cdef", "--recon", recGot.string()}),
               0);
    REQUIRE(readFile(recGot.string(), &got));
    CHECK(got != base);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out.string(), "--qp", "100",
                       "--deblock", "--cdef", "--restoration", "--recon", recGot.string()}),
               0);
    REQUIRE(readFile(recGot.string(), &got));
    CHECK(got != base);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in10.string(), "-o", out.string(), "--qp", "100",
                     "--deblock", "--cdef", "--restoration", "--tiles", "2x1"}),
             0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    const std::filesystem::path in10_2f = dir / "hbd_filter_2f.y4m";
    writeFile(in10_2f.string(), noisyHbdY4m420p10(w, h, 2));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in10_2f.string(), "-o", out.string(), "--qp", "100",
                     "--deblock", "--cdef", "--restoration", "--tiles", "2x1"}),
             0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in10_2f.string(), "-o", out.string(), "--qp", "100",
                     "--gop", "4", "--tiles", "2x2", "--deblock"}),
             0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in10_2f.string(), "-o", out.string(), "--qp", "100",
                     "--gop", "4", "--tiles", "2x2", "--cdef"}),
             0);
    CHECK(std::filesystem::exists(out));
    std::filesystem::remove(out);
    std::filesystem::remove(in10);
    std::filesystem::remove(in10_2f);
    std::filesystem::remove(out);
    std::filesystem::remove(recBase);
    std::filesystem::remove(recGot);
}

TEST_CASE("CDEF-4d R4b-10: CLI 10-bit low-delay deblock/CDEF changes recon") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path out = dir / "hbd_ldp_filters.obu";
    const std::filesystem::path recBase = dir / "hbd_ldp_filters_base.raw";
    const std::filesystem::path recGot = dir / "hbd_ldp_filters_got.raw";
    auto checkPath = [&](const std::filesystem::path& in, const char* tiles,
                          bool requireDeblockDiff) {
        auto encode = [&](const std::vector<std::string>& flags,
                          const std::filesystem::path& rec) {
            std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o",
                                              out.string(), "--qp", "100", "--gop", "4"};
            if (tiles != nullptr) {
                args.push_back("--tiles");
                args.push_back(tiles);
            }
            args.insert(args.end(), flags.begin(), flags.end());
            args.push_back("--recon");
            args.push_back(rec.string());
            return runCli(args);
        };
        REQUIRE_EQ(encode({}, recBase), 0);
        std::vector<std::uint8_t> base, got;
        REQUIRE(readFile(recBase.string(), &base));
        REQUIRE_EQ(encode({"--deblock"}, recGot), 0);
        REQUIRE(readFile(recGot.string(), &got));
        REQUIRE(got.size() == base.size());
        if (requireDeblockDiff)
            CHECK(got != base);
        else
            CHECK(got.size() == base.size());
        REQUIRE_EQ(encode({"--cdef"}, recGot), 0);
        REQUIRE(readFile(recGot.string(), &got));
        REQUIRE(got.size() == base.size());
        CHECK(got != base);
        REQUIRE_EQ(encode({"--deblock", "--cdef", "--restoration"}, recGot), 0);
        REQUIRE(readFile(recGot.string(), &got));
        REQUIRE(got.size() == base.size());
        CHECK(got != base);
    };
    const std::filesystem::path in128 = dir / "hbd_ldp_filters_128_2f.y4m";
    writeFile(in128.string(), noisyHbdY4m420p10(128, 128, 2));
    checkPath(in128, "2x2", true);
    const std::filesystem::path in64 = dir / "hbd_ldp_filters_64_2f.y4m";
    writeFile(in64.string(), noisyHbdY4m420p10(64, 64, 2));
    checkPath(in64, nullptr, false);
    std::filesystem::remove(in128);
    std::filesystem::remove(in64);
    std::filesystem::remove(out);
    std::filesystem::remove(recBase);
    std::filesystem::remove(recGot);
}

TEST_CASE("CDEF-4d R4b-11: lossless bypasses deblock/CDEF/restoration flags") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path outBase = dir / "ll_filters_base.obu";
    const std::filesystem::path outGot = dir / "ll_filters_got.obu";
    const std::filesystem::path recBase = dir / "ll_filters_base.raw";
    const std::filesystem::path recGot = dir / "ll_filters_got.raw";
    auto check = [&](const std::filesystem::path& in, const std::vector<std::string>& extra) {
        auto encode = [&](const std::vector<std::string>& flags,
                          const std::filesystem::path& out,
                          const std::filesystem::path& rec) {
            std::vector<std::string> args = {"av1_gpu_cli", "-i", in.string(), "-o", out.string(),
                                              "--lossless"};
            args.insert(args.end(), extra.begin(), extra.end());
            args.insert(args.end(), flags.begin(), flags.end());
            args.push_back("--recon");
            args.push_back(rec.string());
            return runCli(args);
        };
        REQUIRE_EQ(encode({}, outBase, recBase), 0);
        REQUIRE_EQ(encode({"--deblock", "--cdef", "--restoration"}, outGot, recGot), 0);
        std::vector<std::uint8_t> base, got, baseOut, gotOut;
        REQUIRE(readFile(recBase.string(), &base));
        REQUIRE(readFile(recGot.string(), &got));
        CHECK(got == base);
        CHECK(!base.empty());
        REQUIRE(readFile(outBase.string(), &baseOut));
        REQUIRE(readFile(outGot.string(), &gotOut));
        CHECK(!baseOut.empty());
        CHECK(!gotOut.empty());
    };
    const std::filesystem::path inKf = dir / "ll_filters_kf_128.y4m";
    writeFile(inKf.string(), fixtureGridY4m420(128, 128));
    check(inKf, {});
    check(inKf, {"--tiles", "2x1"});
    const std::filesystem::path inHbd = dir / "ll_filters_hbd_128.y4m";
    writeFile(inHbd.string(), noisyHbdY4m420p10(128, 128));
    check(inHbd, {});
    const std::filesystem::path in176 = dir / "ll_filters_176x144.y4m";
    writeFile(in176.string(), fixtureGridY4m420(176, 144));
    check(in176, {});
    const std::filesystem::path inHbd176 = dir / "ll_filters_hbd_176x144.y4m";
    writeFile(inHbd176.string(), noisyHbdY4m420p10(176, 144));
    check(inHbd176, {});
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    const std::filesystem::path inLdp = dir / "ll_filters_ldp_64.y4m";
    writeFile(inLdp.string(),
              makeY4m420("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420", {ys[0], ys[1]},
                         {us[0], us[1]}, {vs[0], vs[1]}));
    check(inLdp, {"--gop", "4"});
    const std::filesystem::path inHbdLdp = dir / "ll_filters_hbd_ldp_64.y4m";
    writeFile(inHbdLdp.string(), noisyHbdY4m420p10(64, 64, 2));
    check(inHbdLdp, {"--gop", "4"});
    std::filesystem::remove(inKf);
    std::filesystem::remove(inHbd);
    std::filesystem::remove(in176);
    std::filesystem::remove(inHbd176);
    std::filesystem::remove(inLdp);
    std::filesystem::remove(inHbdLdp);
    std::filesystem::remove(outBase);
    std::filesystem::remove(outGot);
    std::filesystem::remove(recBase);
    std::filesystem::remove(recGot);
}

TEST_CASE("Checkpoint 1: 8-bit 4:4:4 keyframes") {
    const std::filesystem::path dir = testDir();
    auto makeFrames = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y((std::size_t)w * h), u((std::size_t)w * h),
                v((std::size_t)w * h);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c) {
                    y[(std::size_t)r * w + c] =
                        static_cast<std::uint8_t>((c * 5 + r * 3 + f * 11 + 7) & 0xff);
                    u[(std::size_t)r * w + c] =
                        static_cast<std::uint8_t>((c * 3 + r * 7 + f * 13 + 29) & 0xff);
                    v[(std::size_t)r * w + c] =
                        static_cast<std::uint8_t>(255 - u[(std::size_t)r * w + c]);
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return std::make_tuple(ys, us, vs);
    };
    const std::filesystem::path in64 = dir / "y444_64.y4m";
    const std::filesystem::path in128 = dir / "y444_128_2f.y4m";
    const std::filesystem::path out = dir / "y444.obu";
    const std::filesystem::path rec = dir / "y444.raw";
    std::vector<std::uint8_t> raw64, raw128;
    {
        auto f = makeFrames(64, 64, 1, &raw64);
        std::vector<std::uint8_t> bytes = makeY4m444(
            "YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C444", std::get<0>(f), std::get<1>(f),
            std::get<2>(f));
        writeFile(in64.string(), bytes);
    }
    {
        auto f = makeFrames(128, 128, 2, &raw128);
        std::vector<std::uint8_t> bytes = makeY4m444(
            "YUV4MPEG2 W128 H128 F30:1 Ip A1:1 C444", std::get<0>(f), std::get<1>(f),
            std::get<2>(f));
        writeFile(in128.string(), bytes);
    }
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--lossless",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    CHECK(std::filesystem::file_size(out) > 0);
    std::vector<std::uint8_t> got;
    REQUIRE(readFile(rec.string(), &got));
    CHECK(got == raw64);
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    CHECK(std::filesystem::file_size(out) > 0);
    REQUIRE(readFile(rec.string(), &got));
    CHECK(got == raw128);
    // Lossy 4:4:4 keyframes (64-multiple single-tile): recon must differ from
    // the lossless source, and decoders verify it in the external probe.
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw64.size());
    CHECK(got != raw64);
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw128.size());
    CHECK(got != raw128);
// 8-bit lossless 4:4:4 low-delay P is wired (zero-MV, WHT4x4): two frames
    // (keyframe + P) reconstruct the source exactly. Lossy 4:4:4 low-delay P is
    // wired too: its recon differs from the source.
std::filesystem::remove(out);
REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                   "--gop", "4", "--recon", rec.string()}),
           0);
CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    CHECK(got == raw128);
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--gop", "4", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw128.size());
    CHECK(got != raw128);
    // Multi-tile 4:4:4 keyframes (2x1 on 128x128): lossless recon equals the
    // source; lossy recon differs from it.
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                       "--tiles", "2x1", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    CHECK(got == raw128);
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--tiles", "2x1", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw128.size());
    CHECK(got != raw128);
    // 4:4:4 lossy deblock is wired: the recon differs from the unfiltered
    // lossy recon and from the source; CDEF and restoration remain refused.
    // qp 200 gives a non-zero chroma filter level (qp 100 filters luma only,
    // and a single 64x64 SB has no internal luma edge).
    {
        std::vector<std::uint8_t> plain;
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "200",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "200",
                           "--deblock", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw64.size());
        CHECK(got != raw64);
        CHECK(got != plain);
    }
    // 4:4:4 lossy CDEF is wired: the recon differs from the unfiltered lossy
    // recon and from the source; restoration remains refused.
    {
        std::vector<std::uint8_t> plain;
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                           "--cdef", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw64.size());
        CHECK(got != raw64);
        CHECK(got != plain);
    }
    // 4:4:4 lossy restoration is wired (alone and in the full deblock -> CDEF
    // -> restoration chain): the recon differs from the unfiltered lossy recon.
    {
        std::vector<std::uint8_t> plain;
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--restoration", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw128.size());
        CHECK(got != plain);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--deblock", "--cdef", "--restoration", "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw128.size());
        CHECK(got != plain);
    }
    std::filesystem::remove(in64);
    std::filesystem::remove(in128);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 8-bit 4:4:4 partial-edge keyframes (non-64-multiple dims):
// 176x144 exercises partial-edge 16x16 leaves; 40x48 exercises a clipped 64x64
// leaf. Lossless recon equals the source; lossy recon differs. In-loop filters
// remain restricted to 64-multiple dimensions.
TEST_CASE("Checkpoint 1: 8-bit 4:4:4 partial-edge keyframes") {
    const std::filesystem::path dir = testDir();
    auto makeY4m = [](int w, int h, std::vector<std::uint8_t>* raw) {
        std::vector<std::uint8_t> y((std::size_t)w * h), u((std::size_t)w * h),
            v((std::size_t)w * h);
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c) {
                y[(std::size_t)r * w + c] =
                    static_cast<std::uint8_t>((c * 5 + r * 3 + 7) & 0xff);
                u[(std::size_t)r * w + c] =
                    static_cast<std::uint8_t>((c * 3 + r * 7 + 29) & 0xff);
                v[(std::size_t)r * w + c] =
                    static_cast<std::uint8_t>(255 - u[(std::size_t)r * w + c]);
            }
        raw->insert(raw->end(), y.begin(), y.end());
        raw->insert(raw->end(), u.begin(), u.end());
        raw->insert(raw->end(), v.begin(), v.end());
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C444",
                          {y}, {u}, {v});
    };
    const int dims[2][2] = {{176, 144}, {40, 48}};
    for (int d = 0; d < 2; ++d) {
        const int w = dims[d][0], h = dims[d][1];
        CAPTURE(w);
        CAPTURE(h);
        const std::filesystem::path in =
            dir / ("y444_pe_" + std::to_string(w) + "x" + std::to_string(h) + ".y4m");
        const std::filesystem::path out =
            dir / ("y444_pe_" + std::to_string(w) + "x" + std::to_string(h) + ".obu");
        const std::filesystem::path rec =
            dir / ("y444_pe_" + std::to_string(w) + "x" + std::to_string(h) + ".raw");
        std::vector<std::uint8_t> raw;
        writeFile(in.string(), makeY4m(w, h, &raw));
        std::vector<std::uint8_t> got;
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw);
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        CHECK(got != raw);
        std::filesystem::remove(in);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
    }
// 4:4:4 deblock, CDEF and restoration are wired on the generic keyframe-grid
// geometry.
{
    const std::filesystem::path in = dir / "y444_pe_filter.y4m";
    const std::filesystem::path out = dir / "y444_pe_filter.obu";
    const std::filesystem::path rec = dir / "y444_pe_filter.raw";
    std::vector<std::uint8_t> raw;
    writeFile(in.string(), makeY4m(176, 144, &raw));
    std::vector<std::uint8_t> plain, gotD, gotC, gotR;
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                           "--deblock", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &gotD));
        REQUIRE(gotD.size() == raw.size());
    CHECK(gotD != raw);
    CHECK(gotD != plain);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                       "--cdef", "--recon", rec.string()}),
               0);
    REQUIRE(readFile(rec.string(), &gotC));
    REQUIRE(gotC.size() == raw.size());
    CHECK(gotC != raw);
    CHECK(gotC != plain);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                       "--restoration", "--recon", rec.string()}),
               0);
    REQUIRE(readFile(rec.string(), &gotR));
    REQUIRE(gotR.size() == raw.size());
    CHECK(gotR != plain);
    // Partial-edge multi-tile (2x1: 128 + 48 wide) with the full filter chain.
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                       "--tiles", "2x1", "--deblock", "--cdef", "--restoration", "--recon",
                       rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &gotR));
    REQUIRE(gotR.size() == raw.size());
    CHECK(gotR != plain);
        std::filesystem::remove(in);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
    }
}

// Checkpoint 1: 10-bit 4:4:4 lossless keyframes: C444p10 y4m input at
// 64-multiple dimensions, single-frame and all-intra multi-frame, single-tile
// and multi-tile; lossy 10-bit 4:4:4 is covered by the next test.
TEST_CASE("Checkpoint 1: 10-bit 4:4:4 lossless keyframes") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in64 = dir / "y444p10_64.y4m";
    const std::filesystem::path in128 = dir / "y444p10_128_2f.y4m";
    const std::filesystem::path out = dir / "y444p10.obu";
    const std::filesystem::path rec = dir / "y444p10.raw";
    writeFile(in64.string(), hbdY4m444p10(64, 64, 1));
    writeFile(in128.string(), hbdY4m444p10(128, 128, 2));
    std::vector<std::uint8_t> got;
    {
        const std::vector<std::uint8_t> raw64 = hbdRaw444p10(64, 64);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw64);
    }
    {
        const std::vector<std::uint8_t> raw128 = hbdRaw444p10(128, 128);
        std::vector<std::uint8_t> want = raw128;
        want.insert(want.end(), raw128.begin(), raw128.end());
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == want);
    }
    // Multi-tile lossless 10-bit 4:4:4 (2x1 on 128x128 2-frame): recon equals
    // the source frames.
    {
        const std::vector<std::uint8_t> raw128 = hbdRaw444p10(128, 128);
        std::vector<std::uint8_t> want = raw128;
        want.insert(want.end(), raw128.begin(), raw128.end());
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                           "--tiles", "2x1", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == want);
    }
    std::filesystem::remove(in64);
    std::filesystem::remove(in128);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 10-bit 4:4:4 lossy keyframes: C444p10 y4m input at
// 64-multiple dimensions, single-tile and multi-tile keyframes, single-frame
// and all-intra multi-frame. Recon differs from the source; decoders verify
// it in the external probe. 4:4:4 lossy in-loop filters remain refused.
TEST_CASE("Checkpoint 1: 10-bit 4:4:4 lossy keyframes") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in64 = dir / "y444p10_lossy_64.y4m";
    const std::filesystem::path in128 = dir / "y444p10_lossy_128_2f.y4m";
    const std::filesystem::path out = dir / "y444p10_lossy.obu";
    const std::filesystem::path rec = dir / "y444p10_lossy.raw";
    writeFile(in64.string(), hbdY4m444p10(64, 64, 1));
    writeFile(in128.string(), hbdY4m444p10(128, 128, 2));
    const std::vector<std::uint8_t> raw64 = hbdRaw444p10(64, 64);
    const std::vector<std::uint8_t> raw128 = hbdRaw444p10(128, 128);
    std::vector<std::uint8_t> got;
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    CHECK(std::filesystem::file_size(out) > 0);
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw64.size());
    CHECK(got != raw64);
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw128.size() * 2);
    {
        std::vector<std::uint8_t> want = raw128;
        want.insert(want.end(), raw128.begin(), raw128.end());
        CHECK(got != want);
    }
    // Multi-tile lossy 10-bit 4:4:4 (2x1 on 128x128 2-frame): recon differs
    // from the source frames.
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--tiles", "2x1", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw128.size() * 2);
    {
        std::vector<std::uint8_t> want = raw128;
        want.insert(want.end(), raw128.begin(), raw128.end());
        CHECK(got != want);
    }
    // 4:4:4 lossy deblock is wired: the recon differs from the unfiltered
    // lossy recon and from the source; CDEF and restoration remain refused.
    {
        std::vector<std::uint8_t> plain;
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                           "--deblock", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw64.size());
        CHECK(got != raw64);
        CHECK(got != plain);
    }
    // 4:4:4 lossy CDEF is wired: the recon differs from the unfiltered lossy
    // recon and from the source; restoration remains refused.
    {
        std::vector<std::uint8_t> plain;
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                           "--cdef", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw64.size());
        CHECK(got != raw64);
        CHECK(got != plain);
    }
    // 4:4:4 lossy restoration is wired (alone and in the full deblock -> CDEF
    // -> restoration chain): the recon differs from the unfiltered lossy recon.
    {
        std::vector<std::uint8_t> plain;
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--restoration", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw128.size() * 2);
        CHECK(got != plain);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--deblock", "--cdef", "--restoration", "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw128.size() * 2);
        CHECK(got != plain);
    }
    std::filesystem::remove(in64);
    std::filesystem::remove(in128);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 10-bit 4:4:4 partial-edge keyframes (non-64-multiple dims):
// 176x144 exercises partial-edge 16x16 leaves, 40x48 a clipped 64x64 leaf and
// 16x16 a single 16x16 leaf. Lossless recon equals the source; lossy recon
// differs. Partial-edge 4:4:4 remains unfiltered.
TEST_CASE("Checkpoint 1: 10-bit 4:4:4 partial-edge keyframes") {
    const std::filesystem::path dir = testDir();
    const int dims[3][2] = {{176, 144}, {40, 48}, {16, 16}};
    for (int d = 0; d < 3; ++d) {
        const int w = dims[d][0], h = dims[d][1];
        CAPTURE(w);
        CAPTURE(h);
        const std::string base =
            "y444p10_pe_" + std::to_string(w) + "x" + std::to_string(h);
        const std::filesystem::path in = dir / (base + ".y4m");
        const std::filesystem::path out = dir / (base + ".obu");
        const std::filesystem::path rec = dir / (base + ".raw");
        writeFile(in.string(), hbdY4m444p10(w, h, 1));
        const std::vector<std::uint8_t> raw = hbdRaw444p10(w, h);
        std::vector<std::uint8_t> got;
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw);
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw.size());
        CHECK(got != raw);
        std::filesystem::remove(in);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
    }
// 4:4:4 deblock, CDEF and restoration are wired on the generic keyframe-grid
// geometry.
{
    const std::filesystem::path in = dir / "y444p10_pe_filter.y4m";
    const std::filesystem::path out = dir / "y444p10_pe_filter.obu";
    const std::filesystem::path rec = dir / "y444p10_pe_filter.raw";
    writeFile(in.string(), hbdY4m444p10(176, 144, 1));
    const std::vector<std::uint8_t> raw = hbdRaw444p10(176, 144);
    std::vector<std::uint8_t> plain, gotD, gotC, gotR;
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                           "--deblock", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &gotD));
        REQUIRE(gotD.size() == raw.size());
    CHECK(gotD != raw);
    CHECK(gotD != plain);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                       "--cdef", "--recon", rec.string()}),
               0);
    REQUIRE(readFile(rec.string(), &gotC));
    REQUIRE(gotC.size() == raw.size());
    CHECK(gotC != raw);
    CHECK(gotC != plain);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                       "--restoration", "--recon", rec.string()}),
               0);
    REQUIRE(readFile(rec.string(), &gotR));
    REQUIRE(gotR.size() == raw.size());
    CHECK(gotR != raw);
    // Partial-edge multi-tile (2x1: 128 + 48 wide).
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", out.string(), "--qp", "100",
                       "--tiles", "2x1", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &gotR));
    REQUIRE(gotR.size() == raw.size());
    CHECK(gotR != raw);
        std::filesystem::remove(in);
        std::filesystem::remove(out);
        std::filesystem::remove(rec);
    }
}

// Checkpoint 1: 8-bit 4:2:2 lossless keyframes: C422 y4m input, 64-multiple
// single/multi-tile and generic partial-edge single-tile keyframes (single-
// frame and all-intra multi-frame), plus 8-bit lossy keyframes at 64-multiple
// dimensions, with deblock, CDEF and restoration wired (subsampling 1/0), and
// 8-bit lossy partial-edge keyframes (TX_8X16 chroma for 16x16 leaves; deblock,
// CDEF and restoration wired). Lossy low-delay P 4:2:2 remains refused.
TEST_CASE("Checkpoint 1: 8-bit 4:2:2 lossless keyframes") {
    const std::filesystem::path dir = testDir();
    auto makeY4m = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y((std::size_t)w * h),
                u((std::size_t)(w / 2) * h), v((std::size_t)(w / 2) * h);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    y[(std::size_t)r * w + c] =
                        static_cast<std::uint8_t>((c * 5 + r * 3 + f * 11 + 7) & 0xff);
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w / 2; ++c) {
                    u[(std::size_t)r * (w / 2) + c] =
                        static_cast<std::uint8_t>((c * 3 + r * 7 + f * 13 + 29) & 0xff);
                    v[(std::size_t)r * (w / 2) + c] =
                        static_cast<std::uint8_t>(255 - u[(std::size_t)r * (w / 2) + c]);
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C422",
                          ys, us, vs);
    };
    const std::filesystem::path in64 = dir / "y422_64.y4m";
    const std::filesystem::path in128 = dir / "y422_128_2f.y4m";
    const std::filesystem::path inPe = dir / "y422_176x144.y4m";
    const std::filesystem::path inSmall = dir / "y422_40x48.y4m";
    const std::filesystem::path out = dir / "y422.obu";
    const std::filesystem::path rec = dir / "y422.raw";
    std::vector<std::uint8_t> raw64, raw128, rawPe, rawSmall;
    writeFile(in64.string(), makeY4m(64, 64, 1, &raw64));
    writeFile(in128.string(), makeY4m(128, 128, 2, &raw128));
    writeFile(inPe.string(), makeY4m(176, 144, 1, &rawPe));
    writeFile(inSmall.string(), makeY4m(40, 48, 2, &rawSmall));
    std::vector<std::uint8_t> got;
    {
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw64);
    }
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw128);
    }
    // Multi-tile lossless 4:2:2 (2x1 on 128x128 2-frame): recon equals source.
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                           "--tiles", "2x1", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw128);
    }
    // 8-bit 4:2:2 lossy keyframes at 64-multiple dimensions (single-tile,
    // multi-frame and multi-tile): recon is produced and differs from source.
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw64.size());
        CHECK(got != raw64);
    }
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw128.size());
        CHECK(got != raw128);
    }
    // 8-bit 4:2:2 deblock is wired: qp 200 gives a non-zero chroma filter
// level; the deblocked recon differs from the unfiltered lossy recon and
// from the source.
    {
        std::vector<std::uint8_t> plain;
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "200",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "200",
                           "--deblock", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw64.size());
        CHECK(got != raw64);
        CHECK(got != plain);
    }
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--tiles", "2x1", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw128.size());
        CHECK(got != raw128);
    }
// Partial-edge 4:2:2 single-tile keyframes (176x144 exercises 16x16
// leaves and a partial-width 64x64 leaf; 40x48 a clipped 64x64 leaf).
// Partial-edge multi-tile (2x2: 128 + 48 wide, 128 + 16 high) is also wired.
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--lossless",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    CHECK(got == rawPe);
}
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--lossless",
                       "--tiles", "2x2", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    CHECK(got == rawPe);
}
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--qp", "100",
                       "--tiles", "2x2", "--deblock", "--cdef", "--restoration", "--recon",
                       rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawPe.size());
    CHECK(got != rawPe);
}
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inSmall.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == rawSmall);
    }
// 8-bit 4:2:2 CDEF is wired: qp 100 gives a non-zero strength; the CDEF
// recon differs from the unfiltered lossy recon and from the source.
{
    std::vector<std::uint8_t> plain;
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    REQUIRE(readFile(rec.string(), &plain));
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                       "--cdef", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw64.size());
    CHECK(got != raw64);
    CHECK(got != plain);
}
// 8-bit 4:2:2 restoration is wired: qp 100 on 128x128 gives a filtered recon
// that differs from the unfiltered lossy recon and from the source.
{
    std::vector<std::uint8_t> plain;
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    REQUIRE(readFile(rec.string(), &plain));
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--restoration", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw128.size());
    CHECK(got != raw128);
    CHECK(got != plain);
}
// 8-bit 4:2:2 lossy partial-edge keyframes (176x144 with 16x16 leaves,
// 40x48 clipped leaf): recon is produced and differs from the source.
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawPe.size());
    CHECK(got != rawPe);
}
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inSmall.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawSmall.size());
    CHECK(got != rawSmall);
}
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--qp", "100",
                       "--deblock", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawPe.size());
    CHECK(got != rawPe);
}
// 8-bit 4:2:2 partial-edge restoration is wired: qp 100 at 176x144 restores
// and writes the full recon.
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--qp", "100",
                       "--restoration", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawPe.size());
    CHECK(got != rawPe);
}
    // 8-bit lossy 4:2:2 low-delay P is wired (2 frames): recon differs from
    // the source. 72x64 covers the 8x8 edge leaves at both bit depths.
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--gop", "4", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw128.size());
    CHECK(got != raw128);
    {
        // 72x64 needs 8x8 leaves at the right edge; lossless 4:2:2 covers them.
        const std::filesystem::path inBad = dir / "y422_72x64.y4m";
        std::vector<std::uint8_t> rawBad;
        writeFile(inBad.string(), makeY4m(72, 64, 1, &rawBad));
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inBad.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        std::vector<std::uint8_t> gotBad;
        REQUIRE(readFile(rec.string(), &gotBad));
        CHECK(gotBad == rawBad);
        // Lossy 72x64 4:2:2 covers the 8x8 leaves too (TX_4X8 chroma).
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inBad.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &gotBad));
        REQUIRE(gotBad.size() == rawBad.size());
        CHECK(gotBad != rawBad);
        std::filesystem::remove(inBad);
    }
    std::filesystem::remove(in64);
    std::filesystem::remove(in128);
    std::filesystem::remove(inPe);
    std::filesystem::remove(inSmall);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// Checkpoint 1: 10-bit 4:2:2 lossless keyframes: C422p10 y4m input, 64-multiple
// single/multi-tile and generic partial-edge single-tile keyframes (single-
// frame and all-intra multi-frame), plus 10-bit lossy keyframes at 64-multiple
// dimensions, with deblock, CDEF and restoration wired (subsampling 1/0), and
// 10-bit lossy partial-edge keyframes (TX_8X16 chroma for 16x16 leaves; deblock,
// CDEF and restoration wired). 10-bit lossy low-delay P and non-multiple-of-8
// 4:2:2 remain refused.
TEST_CASE("Checkpoint 1: 10-bit 4:2:2 lossless keyframes") {
    const std::filesystem::path dir = testDir();
    auto makeY4m = [](int w, int h, int n, std::vector<std::uint8_t>* raw) {
        std::vector<std::vector<std::uint8_t>> ys, us, vs;
        for (int f = 0; f < n; ++f) {
            std::vector<std::uint8_t> y, u, v;
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w; ++c)
                    appendLe16(&y, static_cast<std::uint16_t>(
                                       (c * 7 + r * 11 + f * 13 + 64) & 1023));
            for (int r = 0; r < h; ++r)
                for (int c = 0; c < w / 2; ++c) {
                    const std::uint16_t uv =
                        static_cast<std::uint16_t>((c * 13 + r * 5 + f * 7 + 200) & 1023);
                    appendLe16(&u, uv);
                    appendLe16(&v, static_cast<std::uint16_t>(1023 - uv));
                }
            if (raw != nullptr) {
                raw->insert(raw->end(), y.begin(), y.end());
                raw->insert(raw->end(), u.begin(), u.end());
                raw->insert(raw->end(), v.begin(), v.end());
            }
            ys.push_back(std::move(y));
            us.push_back(std::move(u));
            vs.push_back(std::move(v));
        }
        return makeY4m444("YUV4MPEG2 W" + std::to_string(w) + " H" + std::to_string(h) +
                              " F30:1 Ip A1:1 C422p10",
                          ys, us, vs);
    };
    const std::filesystem::path in64 = dir / "y422p10_64.y4m";
    const std::filesystem::path in128 = dir / "y422p10_128_2f.y4m";
    const std::filesystem::path inPe = dir / "y422p10_176x144.y4m";
    const std::filesystem::path inSmall = dir / "y422p10_40x48.y4m";
    const std::filesystem::path out = dir / "y422p10.obu";
    const std::filesystem::path rec = dir / "y422p10.raw";
    std::vector<std::uint8_t> raw64, raw128, rawPe, rawSmall;
    writeFile(in64.string(), makeY4m(64, 64, 1, &raw64));
    writeFile(in128.string(), makeY4m(128, 128, 2, &raw128));
    writeFile(inPe.string(), makeY4m(176, 144, 1, &rawPe));
    writeFile(inSmall.string(), makeY4m(40, 48, 2, &rawSmall));
    std::vector<std::uint8_t> got;
    {
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        CHECK(std::filesystem::file_size(out) > 0);
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw64);
    }
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw128);
    }
    // Multi-tile lossless 4:2:2 (2x1 on 128x128 2-frame): recon equals source.
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--lossless",
                           "--tiles", "2x1", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == raw128);
    }
// Partial-edge 4:2:2 single-tile keyframes (176x144 exercises 16x16
// leaves and a partial-width 64x64 leaf; 40x48 a clipped 64x64 leaf).
// Partial-edge multi-tile (2x2: 128 + 48 wide, 128 + 16 high) is also wired.
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--lossless",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    CHECK(got == rawPe);
}
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--lossless",
                       "--tiles", "2x2", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    CHECK(got == rawPe);
}
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--qp", "100",
                       "--tiles", "2x2", "--deblock", "--cdef", "--restoration", "--recon",
                       rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawPe.size());
    CHECK(got != rawPe);
}
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inSmall.string(), "-o", out.string(), "--lossless",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        CHECK(got == rawSmall);
    }
    // 10-bit 4:2:2 lossy keyframes at 64-multiple dimensions (single-tile,
    // multi-frame and multi-tile): recon is produced and differs from source.
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw64.size());
        CHECK(got != raw64);
    }
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw128.size());
        CHECK(got != raw128);
    }
    {
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                           "--tiles", "2x1", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw128.size());
        CHECK(got != raw128);
    }
    // 10-bit 4:2:2 deblock is wired: qp 200 gives a non-zero chroma filter
// level; the deblocked recon differs from the unfiltered lossy recon and
// from the source.
    {
        std::vector<std::uint8_t> plain;
        std::filesystem::remove(out);
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "200",
                           "--recon", rec.string()}),
                   0);
        REQUIRE(readFile(rec.string(), &plain));
        REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "200",
                           "--deblock", "--recon", rec.string()}),
                   0);
        CHECK(std::filesystem::exists(out));
        REQUIRE(readFile(rec.string(), &got));
        REQUIRE(got.size() == raw64.size());
        CHECK(got != raw64);
        CHECK(got != plain);
    }
// 10-bit 4:2:2 CDEF is wired: qp 100 gives a non-zero strength; the CDEF
// recon differs from the unfiltered lossy recon and from the source.
{
    std::vector<std::uint8_t> plain;
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    REQUIRE(readFile(rec.string(), &plain));
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in64.string(), "-o", out.string(), "--qp", "100",
                       "--cdef", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw64.size());
    CHECK(got != raw64);
    CHECK(got != plain);
}
// 10-bit 4:2:2 restoration is wired: qp 100 on 128x128 gives a filtered recon
// that differs from the unfiltered lossy recon and from the source.
{
    std::vector<std::uint8_t> plain;
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    REQUIRE(readFile(rec.string(), &plain));
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                       "--restoration", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == raw128.size());
    CHECK(got != raw128);
    CHECK(got != plain);
}
// 10-bit 4:2:2 lossy partial-edge keyframes (176x144 with 16x16 leaves,
// 40x48 clipped leaf): recon is produced and differs from the source.
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawPe.size());
    CHECK(got != rawPe);
}
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inSmall.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawSmall.size());
    CHECK(got != rawSmall);
}
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--qp", "100",
                       "--deblock", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawPe.size());
    CHECK(got != rawPe);
}
// 10-bit 4:2:2 partial-edge restoration is wired: qp 100 at 176x144 restores
// and writes the full recon.
{
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inPe.string(), "-o", out.string(), "--qp", "100",
                       "--restoration", "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &got));
    REQUIRE(got.size() == rawPe.size());
    CHECK(got != rawPe);
}
// 10-bit lossy 4:2:2 low-delay P is wired (2 frames): recon differs from the
// source. 72x64 4:2:2 covers the 8x8 edge leaves at both bit depths.
std::filesystem::remove(out);
REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in128.string(), "-o", out.string(), "--qp", "100",
                   "--gop", "4", "--recon", rec.string()}),
           0);
CHECK(std::filesystem::exists(out));
REQUIRE(readFile(rec.string(), &got));
REQUIRE(got.size() == raw128.size());
CHECK(got != raw128);
{
    const std::filesystem::path inBad = dir / "y422p10_72x64.y4m";
    std::vector<std::uint8_t> rawBad;
    writeFile(inBad.string(), makeY4m(72, 64, 1, &rawBad));
    // Lossless 72x64 4:2:2 covers the 8x8 edge leaves.
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inBad.string(), "-o", out.string(), "--lossless",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    std::vector<std::uint8_t> gotBad;
    REQUIRE(readFile(rec.string(), &gotBad));
    CHECK(gotBad == rawBad);
    // Lossy 72x64 4:2:2 covers the 8x8 leaves (TX_4X8 chroma).
    std::filesystem::remove(out);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", inBad.string(), "-o", out.string(), "--qp", "100",
                       "--recon", rec.string()}),
               0);
    CHECK(std::filesystem::exists(out));
    REQUIRE(readFile(rec.string(), &gotBad));
    REQUIRE(gotBad.size() == rawBad.size());
    CHECK(gotBad != rawBad);
    std::filesystem::remove(inBad);
}
    std::filesystem::remove(in64);
    std::filesystem::remove(in128);
    std::filesystem::remove(inPe);
    std::filesystem::remove(inSmall);
    std::filesystem::remove(out);
    std::filesystem::remove(rec);
}

// CDEF-4d R10: CLI --restoration --gop N accepts the low-delay P session and
// produces a decodable keyframe + P stream. Restoration is now emitted on
// both the keyframe and the P frame, and the P frame carries CDF state from
// the keyframe (fixed at 31df94a). The refusal pinned by R4b-2 for the 2-frame
// all-intra y4m (gop_size = 0) is unchanged. The restored 2-frame stream must
// differ from the --gop 2 baseline (restoration signalled + per-frame
// coefficients emitted) and its recons must differ because the filtered
// frames become the references for the P frame. The P-frame tile test in
// test_restore_low_delay.cpp separately pins the P coefficients.
TEST_CASE("CDEF-4d R10: CLI --restoration --gop N keeps restoration wired for low-delay P") {
    const std::filesystem::path dir = testDir();
    std::vector<std::vector<std::uint8_t>> ys, us, vs;
    f0Sources(&ys, &us, &vs);
    // A 2-frame slice of the F1 fixture (frames 0, 1).
    std::vector<std::vector<std::uint8_t>> twoYs{ys[0], ys[1]};
    std::vector<std::vector<std::uint8_t>> twoUs{us[0], us[1]};
    std::vector<std::vector<std::uint8_t>> twoVs{vs[0], vs[1]};
    const std::filesystem::path in = dir / "r10_2f.y4m";
    const std::filesystem::path outRes = dir / "r10_res.obu";
    const std::filesystem::path outNo = dir / "r10_no.obu";
    const std::filesystem::path reconRes = dir / "r10_res_recon.raw";
    const std::filesystem::path reconNo = dir / "r10_no_recon.raw";
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W64 H64 F30:1 C420", twoYs, twoUs, twoVs));
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outRes.string(), "--gop", "2",
                     "--restoration", "--recon", reconRes.string()}),
             0);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outNo.string(), "--gop", "2",
                     "--recon", reconNo.string()}),
             0);
    std::vector<std::uint8_t> ra, rb;
    REQUIRE(readFile(outRes.string(), &ra));
    REQUIRE(readFile(outNo.string(), &rb));
    // Restoration is signalled: the streams differ.
    CHECK(ra != rb);
    REQUIRE(readFile(reconRes.string(), &ra));
    REQUIRE(readFile(reconNo.string(), &rb));
    // Restoration is applied: the recons differ.
    REQUIRE(ra.size() == rb.size());
    std::size_t diff = 0;
    for (std::size_t i = 0; i < ra.size(); ++i)
        if (ra[i] != rb[i]) ++diff;
    CHECK(diff > 0);
    std::filesystem::remove(in);
    std::filesystem::remove(outRes);
    std::filesystem::remove(outNo);
    std::filesystem::remove(reconRes);
    std::filesystem::remove(reconNo);
}

// CDEF-4d R6b: CLI --restoration --deblock --cdef runs the full in-loop filter
// chain (deblock -> CDEF -> restoration) over the keyframe recon. The reference
// saves the internal restoration boundaries from the DEBLOCKED recon (before
// CDEF runs, dlf_process.c:134) and the frame-edge boundaries from the CDEF'd
// recon (after CDEF runs, cdef_process.c:734). The port must do the same, or
// the stripe-overlap context is built from the CDEF'd recon and the decoder
// reconstructs offset taps (the R6b: 5 x +/-1 Y diffs at the stripe boundary).
// The full chain must produce a stream + recon that differ from the
// restoration-only stream (the filters chain) and decode (libdav1d + libaom)
// to 0 diffs - the real-decoder gate is the conformance-matrix row.
TEST_CASE("CDEF-4d R6b: CLI --restoration --deblock --cdef chains all filters") {
    const std::filesystem::path dir = testDir();
    const int w = 64, h = 64;
    std::vector<std::uint8_t> y(static_cast<std::size_t>(w) * h);
    std::vector<std::uint8_t> u(static_cast<std::size_t>(w / 2) * (h / 2));
    std::vector<std::uint8_t> v(u.size());
    std::uint32_t s = 123456789u;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            s = s * 1664525u + 1013904223u;
            y[static_cast<std::size_t>(r) * w + c] =
                static_cast<std::uint8_t>((((s >> 16) & 0x7u) + (c * 3 + r * 5 + 11)) & 0xff);
        }
    for (int r = 0; r < h / 2; ++r)
        for (int c = 0; c < w / 2; ++c) {
            s = s * 1664525u + 1013904223u;
            const std::size_t i = static_cast<std::size_t>(r) * (w / 2) + c;
            u[i] = static_cast<std::uint8_t>((((s >> 16) & 0x7u) + (c * 7 + r * 3 + 29)) & 0xff);
            v[i] = static_cast<std::uint8_t>(255 - u[i]);
        }
    const std::filesystem::path in = dir / "full_chain_64.y4m";
    writeFile(in.string(), makeY4m420("YUV4MPEG2 W64 H64 F30:1 Ip A1:1 C420", {y}, {u}, {v}));
    const std::filesystem::path outFull = dir / "full_chain.obu";
    const std::filesystem::path reconFull = dir / "full_chain_recon.raw";
    const std::filesystem::path outRest = dir / "rest_only.obu";
    const std::filesystem::path reconRest = dir / "rest_only_recon.raw";
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outFull.string(), "--restoration",
                       "--deblock", "--cdef", "--recon", reconFull.string()}),
               0);
    REQUIRE_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outRest.string(), "--restoration",
                       "--recon", reconRest.string()}),
               0);
    std::vector<std::uint8_t> fullOut, restOut, fullRecon, restRecon;
    REQUIRE(readFile(outFull.string(), &fullOut));
    REQUIRE(readFile(outRest.string(), &restOut));
    // The chained flags produce a different stream (the filters signal + the
    // restoration coefficient context changes).
    CHECK(fullOut != restOut);
    REQUIRE(readFile(reconFull.string(), &fullRecon));
    REQUIRE(readFile(reconRest.string(), &restRecon));
    // The chained recon differs (deblock + CDEF filter the recon differently).
    REQUIRE(fullRecon.size() == restRecon.size());
    std::size_t diff = 0;
    for (std::size_t i = 0; i < fullRecon.size(); ++i)
        if (fullRecon[i] != restRecon[i]) ++diff;
    CHECK(diff > 0);

    std::filesystem::remove(in);
    std::filesystem::remove(outFull);
    std::filesystem::remove(reconFull);
    std::filesystem::remove(outRest);
    std::filesystem::remove(reconRest);
}

// ---------------------------------------------------------------------------
// P4-12d-1: the min_qp_allowed / max_qp_allowed config surface.
// ---------------------------------------------------------------------------
TEST_CASE("P4-12d-1: Av1GpuCfg min/max_qp_allowed surface") {
    // 0 = unset (the reference default: min resolves to 4 in rate-control
    // mode per enc_handle.c:4533, max resolves to 63 per enc_settings.c:954).
    // Zero-initialized cfg (the established tail-additive pattern) must
    // therefore keep the current behaviour: create succeeds with bitrate.
    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    cfg.bitrate = 1000000;
    cfg.min_qp_allowed = 0;  // unset -> the reference default
    cfg.max_qp_allowed = 0;  // unset -> 63
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    REQUIRE(enc != nullptr);
    av1_gpu_enc_destroy(enc);
}

TEST_CASE("P4-12d-1: create refuses out-of-range / inverted qp bounds") {
    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    cfg.bitrate = 1000000;
    // Out-of-range fields (MAX_QP_VALUE = 63, enc_settings.c:375-380; the
    // port fields are int, so the reference's uint32 cannot-express-negative
    // case needs an explicit negative refusal).
    cfg.min_qp_allowed = -1;
    CHECK(av1_gpu_enc_create(&cfg) == nullptr);
    cfg.min_qp_allowed = 64;
    CHECK(av1_gpu_enc_create(&cfg) == nullptr);
    cfg.min_qp_allowed = 0;
    cfg.max_qp_allowed = 64;
    CHECK(av1_gpu_enc_create(&cfg) == nullptr);
    cfg.max_qp_allowed = -1;
    CHECK(av1_gpu_enc_create(&cfg) == nullptr);
    // Inverted explicit bounds (enc_settings.c:381-383).
    cfg.min_qp_allowed = 50;
    cfg.max_qp_allowed = 10;
    CHECK(av1_gpu_enc_create(&cfg) == nullptr);
    // Resolution before validation (the reference's order: copy_api_from_app
    // resolves at enc_handle.c:4530-4534 BEFORE svt_av1_verify_settings at
    // :4851): unset min resolves to 4 under rate control (enc_handle.c:4533),
    // so an explicit max = 2 inverts the resolved pair.
    cfg.min_qp_allowed = 0;
    cfg.max_qp_allowed = 2;
    CHECK(av1_gpu_enc_create(&cfg) == nullptr);
    // Valid explicit bounds are accepted.
    cfg.min_qp_allowed = 20;
    cfg.max_qp_allowed = 63;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    CHECK(enc != nullptr);
    if (enc != nullptr) av1_gpu_enc_destroy(enc);
}

// P4-12d-2: the l20 session threads the resolved QP bounds into the CBR
// pick. 64x64 @ 1 Mbps single-frame: the rate never binds, so the pick is
// the floor. Default bounds floor at qindex 16; min_qp_allowed 20 floors at
// 80 (quantizer_to_qindex[20]). The two streams must differ - if the l20
// pick calls ignore the bounds, both encode at q16 and are byte-identical.
TEST_CASE("P4-12d-2: l20 threads min_qp_allowed into the CBR pick") {
    const std::vector<std::uint8_t> y = cs4Y(), u = cs4U(), v = cs4V();
    auto encodeWithMinQp = [&](int minQp) -> std::vector<std::uint8_t> {
        Av1GpuCfg cfg;
        std::memset(&cfg, 0, sizeof(cfg));
        cfg.width = 64;
        cfg.height = 64;
        cfg.fps_num = 30;
        cfg.fps_den = 1;
        cfg.qp = 100;
        cfg.gop_size = 1;
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        cfg.bitrate = 1000000;
        cfg.min_qp_allowed = minQp;
        Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
        REQUIRE(enc != nullptr);
        std::vector<std::uint8_t> stream;
        REQUIRE_EQ(av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), nullptr, 0),
                   AV1_GPU_ENC_OK);
        std::uint8_t* buf = nullptr;
        std::size_t size = 0;
        int64_t pts = 0;
        REQUIRE_EQ(av1_gpu_enc_receive_packet(enc, &buf, &size, &pts), AV1_GPU_ENC_OK);
        stream.assign(buf, buf + size);
        av1_gpu_enc_destroy(enc);
        return stream;
    };
    const std::vector<std::uint8_t> a = encodeWithMinQp(0);  // default bounds -> q16 floor
    const std::vector<std::uint8_t> b = encodeWithMinQp(20);  // user floor -> q80
    CHECK(a != b);
}

// P4-12d-3: the CLI --min-qp/--max-qp flags thread the resolved QP bounds
// into the CBR pick (the reference app option names, enc_settings.c:2260-2261).
// 64x64 @ 1 Mbps --bitrate: the default pick floors at q16; --min-qp 20
// floors at q80 (quantizer_to_qindex[20]), so the streams must differ.
TEST_CASE("P4-12d-3: CLI --min-qp/--max-qp thread into the CBR pick") {
    const std::filesystem::path dir = testDir();
    const std::filesystem::path in = dir / "d3_bounds.y4m";
    writeFile(in.string(), fixtureY4m420());
    const std::filesystem::path outDefault = dir / "d3_default.obu";
    const std::filesystem::path outMin20 = dir / "d3_min20.obu";
    // --min-qp 20 is accepted (exit 0) and the stream differs from the
    // default-bounds stream (the floor moved q16 -> q80).
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outMin20.string(),
                     "--bitrate", "1000000", "--min-qp", "20"}),
             0);
    CHECK_EQ(runCli({"av1_gpu_cli", "-i", in.string(), "-o", outDefault.string(),
                     "--bitrate", "1000000"}),
             0);
    std::vector<std::uint8_t> a, b;
    REQUIRE(readFile(outMin20.string(), &a));
    REQUIRE(readFile(outDefault.string(), &b));
    CHECK(a != b);
    std::filesystem::remove(in);
    std::filesystem::remove(outDefault);
    std::filesystem::remove(outMin20);
}
