// tools/bench_matrix/bench_matrix.cpp
// The av1_bench_matrix configuration-matrix benchmark tool (NOT a test; own
// CMake target, same class as tools/bench/bench.cpp).
//
// Purpose: sweep encode configurations (resolution x fps x quality (qp or
// CBR bitrate) x GOP x tiles x filters x chroma x bit-depth x source
// pattern), measure the CuSV1 encode wall time over the Av1GpuEnc C ABI,
// decode each produced stream with the machine's ffmpeg (libdav1d - the same
// decoder the project's decode gates use), and print a ranked report that
// points at where optimization is needed (slowest configs, encode-vs-decode
// ratio, keyframe-vs-P-frame cost, bitrate convergence).
//
// The encoder is correctness-first and deliberately slow (phase 1 of the
// project strategy); these numbers are expected to be far below real-time.
// The tool exists to find WHERE the time goes, not to claim throughput.
//
// Timing caveats (printed in the report header): encode timing excludes
// session create and source synthesis; decode timing includes the ffmpeg
// process start. The decode leg is the REFERENCE decoder for context -
// CuSV1 has no decoder of its own yet. Content 1:1 verification is
// tools/verify_decode4.ps1's job, not this tool's.
//
// The pure logic (axis parsing, expansion, mapping, synthesis, metrics,
// formatting) lives in bench_matrix_core and is covered by --selftest; this
// file is the runner, verified by live runs.

#include <cusv1/av1_gpu_enc.h>

#include <gpurt.h>

#include "bench_matrix_core.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <direct.h>
#include <io.h>
#include <fstream>
#include <string>
#include <vector>

namespace {

using bm::ResultRow;

constexpr int kDefaultFrames = 3;
constexpr int kMaxListedTargets = 5;

void usage() {
    std::printf(
        "av1_bench_matrix - CuSV1 encode/decode configuration-matrix benchmark\n"
        "\n"
        "usage: av1_bench_matrix [options]\n"
        "\n"
        "Axes (each takes a comma-separated list; the sweep is their product):\n"
        "  --resolutions LIST   coded frame sizes, e.g. 64x64,128x128,256x256\n"
        "  --fps LIST           frame rates, e.g. 24,30,60 or 30000/1001\n"
        "  --qp LIST            base_q_idx values 0..255 (0 = lossless)\n"
        "  --bitrate LIST       CBR targets in bits/sec, 1..2147483647\n"
        "  --gop LIST           1 = single-frame still, 0 = all-intra multi,\n"
        "                       N = low-delay P (GOP length)\n"
        "  --tiles LIST         uniform tile grids CxR (powers of two)\n"
        "  --filters LIST       off,deblock,cdef,both\n"
        "  --chroma LIST        420,mono\n"
        "  --bit-depth LIST     8,10\n"
        "  --pattern LIST       flat,gradient,noise,edges (synthetic source)\n"
        "  --preset NAME        quick|std|full axis defaults\n"
        "\n"
        "Run control:\n"
        "  --frames N           frames per encode (still/gop 1 forces 1)\n"
        "  --reps N             timed encode repetitions per config (median)\n"
        "  --warmup N           untimed encode passes before timing\n"
        "  --no-decode          skip the ffmpeg decode leg\n"
        "  --ffmpeg PATH        ffmpeg executable (default: ffmpeg on PATH)\n"
        "  --out-dir DIR        keep .obu streams in DIR instead of a temp dir\n"
        "  --json PATH          write machine-readable results to PATH\n"
        "  --csv PATH           write CSV results to PATH\n"
        "\n"
        "Modes:\n"
        "  --list               expand the matrix and exit without running\n"
        "  --selftest           run the built-in logic self-tests and exit\n"
        "  -h, --help           this text\n"
        "\n"
        "Notes: encode timing excludes session create and source synthesis;\n"
        "decode timing includes ffmpeg process start. The decode leg is the\n"
        "REFERENCE decoder (dav1d) for context - CuSV1 has no decoder of its\n"
        "own yet. Content 1:1 verification is tools/verify_decode4.ps1's job,\n"
        "not this tool's.\n");
}

// ---- options --------------------------------------------------------------------

struct Options {
    std::vector<std::string> resolutions;
    std::vector<std::string> fps;
    std::vector<std::string> qp;
    std::vector<std::string> bitrate;
    std::vector<std::string> gop;
    std::vector<std::string> tiles;
    std::vector<std::string> filters;
    std::vector<std::string> chroma;
    std::vector<std::string> bitDepth;
    std::vector<std::string> pattern;
    std::string preset;
    int frames = 0;  // 0 = unset (preset or default applies)
    int reps = 1;
    int warmup = 0;
    bool noDecode = false;
    std::string ffmpeg = "ffmpeg";
    std::string outDir;
    std::string jsonPath;
    std::string csvPath;
    bool listOnly = false;
};

// ---- argument parsing -------------------------------------------------------------

// All-digits integer within [lo, hi].
bool parseBoundedInt(const std::string& s, long long lo, long long hi, long long* out) {
    if (s.empty() || s.size() > 12) return false;
    long long v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
        if (v > hi) return false;
    }
    if (v < lo) return false;
    *out = v;
    return true;
}

bool parseArgs(int argc, char** argv, Options* opts, std::string* err) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const char* value = nullptr;
        auto next = [&](const char* name) -> bool {
            if (i + 1 >= argc) {
                *err = std::string(name) + " needs a value";
                return false;
            }
            value = argv[++i];
            return true;
        };
        if (arg == "--resolutions") {
            if (!next("--resolutions")) return false;
            if (!bm::ParseList(value, &opts->resolutions)) {
                *err = "--resolutions: bad list (comma-separated WxH, no empty tokens)";
                return false;
            }
        } else if (arg == "--fps") {
            if (!next("--fps")) return false;
            if (!bm::ParseList(value, &opts->fps)) {
                *err = "--fps: bad list (comma-separated N or N/M, no empty tokens)";
                return false;
            }
        } else if (arg == "--qp") {
            if (!next("--qp")) return false;
            if (!bm::ParseList(value, &opts->qp)) {
                *err = "--qp: bad list (comma-separated integers, no empty tokens)";
                return false;
            }
        } else if (arg == "--bitrate") {
            if (!next("--bitrate")) return false;
            if (!bm::ParseList(value, &opts->bitrate)) {
                *err = "--bitrate: bad list (comma-separated integers, no empty tokens)";
                return false;
            }
        } else if (arg == "--gop") {
            if (!next("--gop")) return false;
            if (!bm::ParseList(value, &opts->gop)) {
                *err = "--gop: bad list (comma-separated integers, no empty tokens)";
                return false;
            }
        } else if (arg == "--tiles") {
            if (!next("--tiles")) return false;
            if (!bm::ParseList(value, &opts->tiles)) {
                *err = "--tiles: bad list (comma-separated CxR, no empty tokens)";
                return false;
            }
        } else if (arg == "--filters") {
            if (!next("--filters")) return false;
            if (!bm::ParseList(value, &opts->filters)) {
                *err = "--filters: bad list (off/deblock/cdef/both, no empty tokens)";
                return false;
            }
        } else if (arg == "--chroma") {
            if (!next("--chroma")) return false;
            if (!bm::ParseList(value, &opts->chroma)) {
                *err = "--chroma: bad list (420/mono, no empty tokens)";
                return false;
            }
        } else if (arg == "--bit-depth") {
            if (!next("--bit-depth")) return false;
            if (!bm::ParseList(value, &opts->bitDepth)) {
                *err = "--bit-depth: bad list (8/10, no empty tokens)";
                return false;
            }
        } else if (arg == "--pattern") {
            if (!next("--pattern")) return false;
            if (!bm::ParseList(value, &opts->pattern)) {
                *err = "--pattern: bad list (flat/gradient/noise/edges, no empty tokens)";
                return false;
            }
        } else if (arg == "--preset") {
            if (!next("--preset")) return false;
            const std::string p = value;
            if (p != "quick" && p != "std" && p != "full") {
                *err = "--preset: quick, std or full";
                return false;
            }
            opts->preset = p;
        } else if (arg == "--frames") {
            if (!next("--frames")) return false;
            long long v = 0;
            if (!parseBoundedInt(value, 1, 1000000, &v)) {
                *err = "--frames: integer 1..1000000";
                return false;
            }
            opts->frames = static_cast<int>(v);
        } else if (arg == "--reps") {
            if (!next("--reps")) return false;
            long long v = 0;
            if (!parseBoundedInt(value, 1, 1000000, &v)) {
                *err = "--reps: integer 1..1000000";
                return false;
            }
            opts->reps = static_cast<int>(v);
        } else if (arg == "--warmup") {
            if (!next("--warmup")) return false;
            long long v = 0;
            if (!parseBoundedInt(value, 0, 1000000, &v)) {
                *err = "--warmup: integer 0..1000000";
                return false;
            }
            opts->warmup = static_cast<int>(v);
        } else if (arg == "--no-decode") {
            opts->noDecode = true;
        } else if (arg == "--ffmpeg") {
            if (!next("--ffmpeg")) return false;
            opts->ffmpeg = value;
        } else if (arg == "--out-dir") {
            if (!next("--out-dir")) return false;
            opts->outDir = value;
        } else if (arg == "--json") {
            if (!next("--json")) return false;
            opts->jsonPath = value;
        } else if (arg == "--csv") {
            if (!next("--csv")) return false;
            opts->csvPath = value;
        } else if (arg == "--list") {
            opts->listOnly = true;
        } else {
            *err = "unknown argument: " + arg + " (try --help)";
            return false;
        }
    }
    return true;
}

// ---- presets and axis typing --------------------------------------------------------

// Fills an axis list from the preset when the user left it unset.
void fillAxis(std::vector<std::string>* dst, std::initializer_list<const char*> values) {
    if (!dst->empty()) return;
    for (const char* v : values) dst->push_back(v);
}

void applyPreset(Options* work) {
    if (work->preset.empty()) return;
    if (work->preset == "quick") {
        fillAxis(&work->resolutions, {"64x64", "128x128"});
        fillAxis(&work->fps, {"30"});
        fillAxis(&work->qp, {"100"});
        fillAxis(&work->gop, {"1"});
        if (work->frames == 0) work->frames = 3;
    } else if (work->preset == "std") {
        fillAxis(&work->resolutions, {"64x64", "128x128", "256x256", "320x240", "640x480"});
        fillAxis(&work->fps, {"30"});
        fillAxis(&work->qp, {"32", "100"});
        fillAxis(&work->bitrate, {"1000000"});
        fillAxis(&work->gop, {"1", "0"});
        if (work->frames == 0) work->frames = 5;
    } else {  // full
        fillAxis(&work->resolutions, {"64x64", "128x128", "256x256", "640x480"});
        fillAxis(&work->fps, {"30"});
        fillAxis(&work->qp, {"100"});
        fillAxis(&work->bitrate, {"1000000"});
        fillAxis(&work->gop, {"1", "0"});
        if (work->frames == 0) work->frames = 5;
    }
}

void applyDefaults(Options* work) {
    fillAxis(&work->resolutions, {"64x64", "128x128", "256x256"});
    fillAxis(&work->fps, {"30"});
    fillAxis(&work->qp, {"100"});
    fillAxis(&work->gop, {"1"});
    fillAxis(&work->tiles, {"1x1"});
    fillAxis(&work->filters, {"off"});
    fillAxis(&work->chroma, {"420"});
    fillAxis(&work->bitDepth, {"8"});
    fillAxis(&work->pattern, {"gradient"});
    if (work->frames == 0) work->frames = kDefaultFrames;
}

struct TypedAxes {
    std::vector<std::pair<int, int>> resolutions;
    std::vector<std::pair<int, int>> fps;
    std::vector<int> qp;
    std::vector<long long> bitrate;
    std::vector<int> gop;
    std::vector<std::pair<int, int>> tiles;
    std::vector<int> filters;
    std::vector<int> chroma;
    std::vector<int> bitDepth;
    std::vector<bm::Pattern> pattern;
    int frames = kDefaultFrames;
};

bool typeAxes(const Options& work, TypedAxes* out, std::string* err) {
    for (const std::string& tok : work.resolutions) {
        int w = 0;
        int h = 0;
        if (!bm::ParseDims(tok, &w, &h)) {
            *err = "--resolutions: bad token '" + tok + "' (want WxH)";
            return false;
        }
        out->resolutions.emplace_back(w, h);
    }
    for (const std::string& tok : work.fps) {
        int num = 0;
        int den = 0;
        if (!bm::ParseFps(tok, &num, &den)) {
            *err = "--fps: bad token '" + tok + "' (want N or N/M)";
            return false;
        }
        out->fps.emplace_back(num, den);
    }
    for (const std::string& tok : work.qp) {
        long long v = 0;
        if (!parseBoundedInt(tok, 0, 255, &v)) {
            *err = "--qp: bad token '" + tok + "' (want 0..255)";
            return false;
        }
        out->qp.push_back(static_cast<int>(v));
    }
    for (const std::string& tok : work.bitrate) {
        long long v = 0;
        if (!parseBoundedInt(tok, 1, 2147483647LL, &v)) {
            *err = "--bitrate: bad token '" + tok + "' (want 1..2147483647)";
            return false;
        }
        out->bitrate.push_back(v);
    }
    for (const std::string& tok : work.gop) {
        long long v = 0;
        if (!parseBoundedInt(tok, 0, 255, &v)) {
            *err = "--gop: bad token '" + tok + "' (want 0..255)";
            return false;
        }
        out->gop.push_back(static_cast<int>(v));
    }
    for (const std::string& tok : work.tiles) {
        int c = 0;
        int r = 0;
        if (!bm::ParseTiles(tok, &c, &r)) {
            *err = "--tiles: bad token '" + tok + "' (want CxR, powers of two 1..128)";
            return false;
        }
        out->tiles.emplace_back(c, r);
    }
    for (const std::string& tok : work.filters) {
        int f = 0;
        if (!bm::ParseFilter(tok, &f)) {
            *err = "--filters: bad token '" + tok + "' (want off/deblock/cdef/both)";
            return false;
        }
        out->filters.push_back(f);
    }
    for (const std::string& tok : work.chroma) {
        int c = 0;
        if (!bm::ParseChroma(tok, &c)) {
            *err = "--chroma: bad token '" + tok + "' (want 420/mono)";
            return false;
        }
        out->chroma.push_back(c);
    }
    for (const std::string& tok : work.bitDepth) {
        long long v = 0;
        if (!parseBoundedInt(tok, 8, 10, &v) || (v != 8 && v != 10)) {
            *err = "--bit-depth: bad token '" + tok + "' (want 8 or 10)";
            return false;
        }
        out->bitDepth.push_back(static_cast<int>(v));
    }
    for (const std::string& tok : work.pattern) {
        bm::Pattern p = bm::Pattern::Gradient;
        if (!bm::ParsePattern(tok, &p)) {
            *err = "--pattern: bad token '" + tok + "' (want flat/gradient/noise/edges)";
            return false;
        }
        out->pattern.push_back(p);
    }
    out->frames = work.frames;
    return true;
}

// ---- run directory --------------------------------------------------------------------

bool makeRunDir(const std::string& requested, std::string* dir, std::string* err) {
    std::string base = requested;
    if (base.empty()) {
        // _dupenv_s: MSVC refuses getenv under /WX (C4996).
        char* tempBuf = nullptr;
        std::size_t tempSize = 0;
        const bool haveTemp = _dupenv_s(&tempBuf, &tempSize, "TEMP") == 0 && tempBuf != nullptr;
        const bool haveTmp = !haveTemp && _dupenv_s(&tempBuf, &tempSize, "TMP") == 0 &&
                             tempBuf != nullptr;
        if (!haveTemp && !haveTmp) {
            if (tempBuf != nullptr) std::free(tempBuf);
            *err = "no TEMP/TMP env var; pass --out-dir";
            return false;
        }
        const std::time_t t = std::time(nullptr);
        std::tm tmv{};
        localtime_s(&tmv, &t);
        char stamp[32];
        std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tmv);
        base = std::string(tempBuf) + "\\av1_bm_" + stamp;
        std::free(tempBuf);
    }
    const int mkdirRc = _mkdir(base.c_str());
    if (mkdirRc != 0 && _access(base.c_str(), 0) != 0) {
        if (requested.empty()) {
            // The default (TEMP/TMP) location was refused - e.g. a sandboxed
            // session where child processes cannot create directories there.
            // Fall back to a directory under the current working directory
            // and say so; an explicit --out-dir failure stays a hard error.
            const std::string fallback = ".\\av1_bm_run";
            if (_mkdir(fallback.c_str()) == 0 || _access(fallback.c_str(), 0) == 0) {
                std::fprintf(stderr,
                             "av1_bench_matrix: warning: cannot create %s; using %s\n",
                             base.c_str(), fallback.c_str());
                *dir = fallback;
                return true;
            }
        }
        *err = "cannot create stream dir: " + base + " (_mkdir rc " + std::to_string(mkdirRc) + ")";
        return false;
    }
    *dir = base;
    return true;
}

// ---- decode leg ------------------------------------------------------------------------

// Runs ffmpeg decoding one stream to null and times the whole process.
double runDecode(const std::string& ffmpegExe, const std::string& obuPath, int* exitCode) {
    const std::string cmd =
        "\"" + ffmpegExe + "\" -hide_banner -loglevel error -y -i \"" + obuPath + "\" -f null -";
    // _popen runs the command through cmd.exe /c. cmd mis-parses a command
    // that starts with a quoted executable but does not end with a quote
    // ("The system cannot find the path specified."); wrapping the WHOLE
    // command in an extra quote pair makes cmd strip the outer pair and keep
    // the inner ones (the documented cmd /c quoting behavior).
    const std::string wrapped = "\"" + cmd + "\"";
    const auto t0 = std::chrono::steady_clock::now();
    FILE* p = _popen(wrapped.c_str(), "r");
    if (p == nullptr) {
        *exitCode = -1;
        return 0.0;
    }
    while (std::fgetc(p) != EOF) {
    }
    const int rc = _pclose(p);
    const auto t1 = std::chrono::steady_clock::now();
    *exitCode = rc;
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

// ---- encode pass -------------------------------------------------------------------------

// One frame's planes: {y, u, v} byte vectors (u/v empty for mono).
using Planes = std::vector<std::vector<std::vector<std::uint8_t>>>;

Planes synthesizePlanes(const bm::ConfigSpec& spec) {
    Planes planes(static_cast<std::size_t>(spec.frames));
    for (int fi = 0; fi < spec.frames; ++fi) {
        planes[static_cast<std::size_t>(fi)].resize(3);
        std::vector<std::uint8_t>* u =
            spec.chroma == 0 ? &planes[static_cast<std::size_t>(fi)][1] : nullptr;
        std::vector<std::uint8_t>* v =
            spec.chroma == 0 ? &planes[static_cast<std::size_t>(fi)][2] : nullptr;
        bm::SynthesizeFrame(spec.pattern, spec.width, spec.height, spec.bitDepth, fi,
                            &planes[static_cast<std::size_t>(fi)][0], u, v);
    }
    return planes;
}

struct PassResult {
    bool ok = false;
    double encodeMs = 0.0;  // first send -> final drain (create excluded)
    std::vector<double> sendMs;
    std::vector<std::vector<std::uint8_t>> packets;
    std::string error;
};

PassResult encodePass(const Av1GpuCfg& cfg, const Planes& planes, int gop) {
    PassResult result;
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    if (enc == nullptr) {
        result.error = av1_gpu_enc_last_create_error();
        return result;
    }
    const auto tStart = std::chrono::steady_clock::now();
    for (std::size_t fi = 0; fi < planes.size(); ++fi) {
        const std::vector<std::uint8_t>& y = planes[fi][0];
        const void* up =
            planes[fi][1].empty() ? nullptr : static_cast<const void*>(planes[fi][1].data());
        const void* vp =
            planes[fi][2].empty() ? nullptr : static_cast<const void*>(planes[fi][2].data());
        const auto ts = std::chrono::steady_clock::now();
        const int rc =
            av1_gpu_enc_send_frame(enc, static_cast<const void*>(y.data()), up, vp, nullptr,
                                   static_cast<std::int64_t>(fi));
        const auto te = std::chrono::steady_clock::now();
        result.sendMs.push_back(std::chrono::duration<double, std::milli>(te - ts).count());
        if (rc != AV1_GPU_ENC_OK) {
            result.error = av1_gpu_enc_last_error(enc);
            av1_gpu_enc_destroy(enc);
            return result;
        }
        while (true) {
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            std::int64_t pts = 0;
            const int drc = av1_gpu_enc_receive_packet(enc, &buf, &size, &pts);
            if (drc != AV1_GPU_ENC_OK) break;
            result.packets.emplace_back(buf, buf + size);
        }
    }
    if (gop != 1) {
        // End-of-stream flush marker (multi-frame sessions only; a still
        // session refuses a second send_frame).
        const int frc = av1_gpu_enc_send_frame(enc, nullptr, nullptr, nullptr, nullptr, 0);
        if (frc == AV1_GPU_ENC_OK) {
            while (true) {
                std::uint8_t* buf = nullptr;
                std::size_t size = 0;
                std::int64_t pts = 0;
                const int drc = av1_gpu_enc_receive_packet(enc, &buf, &size, &pts);
                if (drc != AV1_GPU_ENC_OK) break;
                result.packets.emplace_back(buf, buf + size);
            }
        }
    }
    const auto tEnd = std::chrono::steady_clock::now();
    result.encodeMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
    result.ok = true;
    av1_gpu_enc_destroy(enc);
    return result;
}

double meanOf(const std::vector<double>& v) {
    if (v.empty()) return 0.0;
    double s = 0.0;
    for (double d : v) s += d;
    return s / static_cast<double>(v.size());
}

// ---- one configuration -------------------------------------------------------------------

ResultRow runConfig(const bm::ConfigSpec& spec, const Options& opts, const std::string& runDir,
                    int configIndex) {
    ResultRow row;
    row.spec = spec;
    row.status = "OK";

    const bm::CfgView v = bm::ToCfgView(spec);
    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = v.width;
    cfg.height = v.height;
    cfg.fps_num = v.fps_num;
    cfg.fps_den = v.fps_den;
    cfg.bitrate = v.bitrate;
    cfg.qp = v.qp;
    cfg.gop_size = v.gop_size;
    cfg.chroma = v.chroma;
    cfg.bit_depth = v.bit_depth;
    cfg.level = v.level;
    cfg.max_width = v.max_width;
    cfg.max_height = v.max_height;
    cfg.tile_cols_log2 = v.tile_cols_log2;
    cfg.tile_rows_log2 = v.tile_rows_log2;
    cfg.deblock = v.deblock;
    cfg.cdef = v.cdef;
    cfg.min_qp_allowed = v.min_qp_allowed;
    cfg.max_qp_allowed = v.max_qp_allowed;

    // Probe: a config the ABI refuses at create is a REJECTED row (the ABI
    // names the reason; no validation is duplicated here).
    Av1GpuEnc* probe = av1_gpu_enc_create(&cfg);
    if (probe == nullptr) {
        row.status = "REJECTED";
        row.detail = av1_gpu_enc_last_create_error();
        return row;
    }
    av1_gpu_enc_destroy(probe);

    const Planes planes = synthesizePlanes(spec);

    std::vector<double> repMs;
    std::vector<double> kfMs;
    std::vector<double> pMs;
    std::vector<std::vector<std::uint8_t>> lastPackets;
    bool failed = false;
    std::string failMsg;
    for (int w = 0; w < opts.warmup && !failed; ++w) {
        const PassResult pr = encodePass(cfg, planes, spec.gop);
        if (!pr.ok) {
            failed = true;
            failMsg = pr.error;
        }
    }
    for (int r = 0; r < opts.reps && !failed; ++r) {
        const PassResult pr = encodePass(cfg, planes, spec.gop);
        if (!pr.ok) {
            failed = true;
            failMsg = pr.error;
            break;
        }
        repMs.push_back(pr.encodeMs);
        if (spec.gop > 1) {
            for (std::size_t fi = 0; fi < pr.sendMs.size(); ++fi) {
                if (static_cast<int>(fi) % spec.gop == 0) {
                    kfMs.push_back(pr.sendMs[fi]);
                } else {
                    pMs.push_back(pr.sendMs[fi]);
                }
            }
        }
        if (r + 1 == opts.reps) lastPackets = pr.packets;
    }
    if (failed) {
        row.status = "ENCODE_ERROR";
        row.detail = failMsg;
        return row;
    }
    if (lastPackets.empty()) {
        row.status = "ENCODE_ERROR";
        row.detail = "encoder produced no packet";
        return row;
    }

    row.encodeMs = bm::MedianOf(repMs);
    row.encodeMsPerFrame = spec.frames > 0 ? row.encodeMs / spec.frames : 0.0;
    row.encodeFps = row.encodeMs > 0.0 ? spec.frames * 1000.0 / row.encodeMs : 0.0;
    row.mpixPerSec = row.encodeMs > 0.0
                         ? static_cast<double>(spec.frames) * spec.width * spec.height * 1000.0 /
                               row.encodeMs / 1000000.0
                         : 0.0;
    long long bytes = 0;
    for (const auto& p : lastPackets) bytes += static_cast<long long>(p.size());
    row.bytes = bytes;
    row.outKbps = bm::KbpsFromBytes(bytes, spec.frames, spec.fpsNum, spec.fpsDen);
    row.targetKbps = spec.bitrateRow ? spec.bitrate / 1000.0 : 0.0;
    row.kbpsRatio = row.targetKbps > 0.0 ? row.outKbps / row.targetKbps : 0.0;
    row.keyframeMs = meanOf(kfMs);
    row.pFrameMs = meanOf(pMs);

    if (!opts.noDecode) {
        const std::string obuPath = runDir + "\\cfg" + std::to_string(configIndex) + ".obu";
        std::ofstream out(obuPath, std::ios::binary | std::ios::trunc);
        if (!out) {
            row.status = "ENCODE_ERROR";
            row.detail = "cannot write stream file: " + obuPath;
            return row;
        }
        for (const auto& p : lastPackets) {
            if (!p.empty()) {
                out.write(reinterpret_cast<const char*>(p.data()), static_cast<std::streamsize>(p.size()));
            }
        }
        out.close();
        int decExit = 0;
        row.decodeMs = runDecode(opts.ffmpeg, obuPath, &decExit);
        if (decExit != 0) {
            row.status = "DECODE_FAIL";
            row.detail = "ffmpeg exit " + std::to_string(decExit);
        } else {
            row.decodeFps = row.decodeMs > 0.0 ? spec.frames * 1000.0 / row.decodeMs : 0.0;
            row.encDecRatio = row.decodeMs > 0.0 ? row.encodeMs / row.decodeMs : 0.0;
        }
        if (opts.outDir.empty()) std::remove(obuPath.c_str());
    }
    return row;
}

// ---- report --------------------------------------------------------------------------------

void printEnvHeader(const Options& opts, int effectiveFrames, std::size_t configCount,
                    const std::string& runDir) {
    std::printf("== environment ==\n");
    const char* cmd =
        "nvidia-smi --query-gpu=name,driver_version,clocks.sm,clocks.mem "
        "--format=csv,noheader";
    FILE* p = _popen(cmd, "r");
    if (p == nullptr) {
        std::printf("nvidia-smi unavailable; GPU not recorded\n");
    } else {
        char line[512] = {0};
        bool any = false;
        while (std::fgets(line, sizeof(line), p) != nullptr) {
            std::printf("GPU: %s", line);
            any = true;
        }
        const int rc = _pclose(p);
        if (!any || rc != 0) std::printf("nvidia-smi query failed (exit %d)\n", rc);
    }
    std::printf("encoder ABI: %s\n", av1_gpu_enc_version());
    std::printf("ffmpeg: %s\n", opts.ffmpeg.c_str());
    std::printf("frames/config: %d  reps: %d  warmup: %d  decode: %s\n", effectiveFrames,
                opts.reps, opts.warmup, opts.noDecode ? "off" : "on");
    std::printf("stream dir: %s\n", runDir.c_str());
    std::printf("configs: %zu\n", configCount);
    std::printf("\n");
    std::printf("caveats: encode timing excludes session create and source synthesis;\n");
    std::printf("decode timing includes the ffmpeg process start. The decode leg is the\n");
    std::printf("REFERENCE decoder (dav1d) for context - CuSV1 has no decoder yet. The\n");
    std::printf("encoder is correctness-first and deliberately slow (project phase 1);\n");
    std::printf("these numbers are expected far below real-time.\n\n");
}

void printSummary(const std::vector<ResultRow>& results) {
    int ok = 0;
    int rejected = 0;
    int encodeErr = 0;
    int decodeFail = 0;
    for (const ResultRow& r : results) {
        if (r.status == "OK") {
            ++ok;
        } else if (r.status == "REJECTED") {
            ++rejected;
        } else if (r.status == "ENCODE_ERROR") {
            ++encodeErr;
        } else if (r.status == "DECODE_FAIL") {
            ++decodeFail;
        }
    }
    std::printf("== summary ==\n");
    std::printf("configs: %zu  OK: %d  REJECTED: %d  ENCODE_ERROR: %d  DECODE_FAIL: %d\n",
                results.size(), ok, rejected, encodeErr, decodeFail);

    const std::vector<ResultRow> ranked = bm::RankForOptimization(results);
    std::printf("\n-- top optimization targets (slowest encode fps) --\n");
    int shown = 0;
    for (const ResultRow& r : ranked) {
        if (r.status != "OK") break;
        if (shown >= kMaxListedTargets) break;
        std::printf("%s\n", bm::FormatResultLine(r).c_str());
        ++shown;
    }
    if (shown == 0) std::printf("(no OK configs)\n");

    std::printf("\n-- worst bitrate convergence (|1 - out/target|, CBR rows) --\n");
    std::vector<ResultRow> cbr;
    for (const ResultRow& r : results) {
        if (r.status == "OK" && r.targetKbps > 0.0) cbr.push_back(r);
    }
    std::stable_sort(cbr.begin(), cbr.end(), [](const ResultRow& a, const ResultRow& b) {
        return std::fabs(1.0 - a.kbpsRatio) > std::fabs(1.0 - b.kbpsRatio);
    });
    shown = 0;
    for (const ResultRow& r : cbr) {
        if (shown >= kMaxListedTargets) break;
        std::printf("%s\n", bm::FormatResultLine(r).c_str());
        ++shown;
    }
    if (cbr.empty()) std::printf("(no CBR rows)\n");
}

bool writeTextFile(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    out << content;
    return out.good();
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "-h" || a == "--help") {
            usage();
            return 0;
        }
        if (a == "--selftest") {
            return bm::RunSelftest();
        }
    }

    Options opts;
    std::string err;
    if (!parseArgs(argc, argv, &opts, &err)) {
        std::fprintf(stderr, "av1_bench_matrix: %s\n", err.c_str());
        return 2;
    }

    Options work = opts;
    applyPreset(&work);
    applyDefaults(&work);
    TypedAxes axes;
    if (!typeAxes(work, &axes, &err)) {
        std::fprintf(stderr, "av1_bench_matrix: %s\n", err.c_str());
        return 2;
    }

    bm::ExpandInput in;
    in.resolutions = axes.resolutions;
    in.fps = axes.fps;
    in.qp = axes.qp;
    in.bitrate = axes.bitrate;
    in.gop = axes.gop;
    in.tiles = axes.tiles;
    in.filters = axes.filters;
    in.chroma = axes.chroma;
    in.bitDepth = axes.bitDepth;
    in.pattern = axes.pattern;
    in.frames = axes.frames;
    const std::vector<bm::ConfigSpec> specs = bm::ExpandMatrix(in);
    if (specs.empty()) {
        std::fprintf(stderr, "av1_bench_matrix: the matrix expanded to zero configs\n");
        return 2;
    }

    if (opts.listOnly) {
        for (std::size_t i = 0; i < specs.size(); ++i) {
            std::printf("%3zu  %s\n", i, bm::FormatTag(specs[i]).c_str());
        }
        std::printf("matrix: %zu configs\n", specs.size());
        return 0;
    }

    if (gpurt::deviceCount() == 0) {
        std::printf("SKIP: no CUDA device; encode matrix not run\n");
        return 0;
    }

    std::string runDir;
    if (!makeRunDir(opts.outDir, &runDir, &err)) {
        std::fprintf(stderr, "av1_bench_matrix: %s\n", err.c_str());
        return 2;
    }

    printEnvHeader(opts, axes.frames, specs.size(), runDir);

    std::printf("== results ==\n");
    std::vector<ResultRow> results;
    results.reserve(specs.size());
    for (std::size_t i = 0; i < specs.size(); ++i) {
        const ResultRow row = runConfig(specs[i], opts, runDir, static_cast<int>(i));
        results.push_back(row);
        std::printf("[%zu/%zu] %s\n", i + 1, specs.size(),
                    bm::FormatResultLine(row).c_str());
        std::fflush(stdout);
    }

    printSummary(results);

    if (!opts.csvPath.empty()) {
        std::string csv = bm::FormatCsvHeader();
        csv += "\n";
        for (const ResultRow& r : results) {
            csv += bm::FormatCsvRow(r);
            csv += "\n";
        }
        if (!writeTextFile(opts.csvPath, csv)) {
            std::fprintf(stderr, "warning: cannot write %s\n", opts.csvPath.c_str());
        }
    }
    if (!opts.jsonPath.empty()) {
        if (!writeTextFile(opts.jsonPath, bm::FormatJson(results))) {
            std::fprintf(stderr, "warning: cannot write %s\n", opts.jsonPath.c_str());
        }
    }
    return 0;
}