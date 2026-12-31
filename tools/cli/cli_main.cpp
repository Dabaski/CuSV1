// P4-8: the av1_gpu_cli command line (y4m in -> .obu / .ivf out), the first
// real consumer of the Av1GpuEnc C ABI (src/l20_api).
//
//   av1_gpu_cli -i in.y4m -o out.obu|out.ivf [--qp N] [--lossless] [--recon out.raw]
//               [--tiles CxR] [--bench] [--version]
//
// Exit codes: 0 ok; 2 usage; 3 input parse; 4 encode; 5 write.
// - The output container is selected by extension (reference app_config.c:
//   422-423): .ivf = IVF (DKIF/AV01, tools/cli/ivf_writer), .obu = raw OBU
//   temporal unit(s).
// - P4-8 encodes a single 64x64 8-bit keyframe (4:2:0 or mono) over the
//   existing l6 keyframe walk; P4-3 / P4-3 tail adds the generic keyframe
//   SB-grid walk for other geometries (width/height multiples of 8, max
//   4096; full SB roots are 64x64 leaves, partial edges use the forced
//   recursive partition tree down to 16x16 leaves; e.g. 176x144 and
//   1280x720); --qp is the base_q_idx (0..255; 0 = lossless, also --lossless):
//   lossless keyframes are single-frame or all-intra multi-frame, width/height
//   multiples of 64, single-tile only (P4-9); --tiles or --gop with lossless
//   is refused at create. --level / --sps-max are P4-2.
// - P4-6 F0: a multi-frame y4m is encoded as an all-intra multi-frame stream
//   (gop_size=0: every frame a KEY_FRAME, one complete TU per frame with the
//   SPS repeated on each KEY_FRAME, still_picture=0; RPS refresh all slots,
//   primary_ref none, fresh default CDFs per frame); a single-frame y4m keeps
//   the legacy still_picture=1 path byte-for-byte. Output .obu = all TUs
//   concatenated; .ivf = one IVF frame per TU with frameCount = frame count.
// - P4-6 F1: --gop N (N in 2..255) selects the low-delay P session
//   (gop_size = N): every N-th frame is a KEY_FRAME, the rest are single-
//   reference LAST P frames with primary_ref_frame 0, refresh_frame_context
//   BACKWARD, LD-CQP RPS refresh masks 0x02/0x04/0x01 and carried adapted
//   CDFs (symbol counters reset between frames). The inter replay is the
//   full-RD searched single 64x64 leaf; the F1 surface is 64x64 4:2:0 8-bit
//   q100, 30 fps, level auto, SPS max <= 64x64 (other configs are refused by
//   the session). Without --gop a multi-frame y4m stays F0 all-intra.
// - --recon writes the encoder's reconstructed frame as raw video (Y then U
//   then V for 4:2:0; Y only for mono) for the content-1:1 check; a
//   multi-frame encode writes the per-frame recons concatenated in order.
// - P4-10: y4m C420p10 (10-bit 4:2:0, little-endian 16-bit samples) drives
//   cfg.bit_depth = 10 and writes --recon as 16-bit LE samples (2 bytes per
//   sample). The 10-bit surface is a 128x128 (or other multiple-of-64)
//   single-frame, single-tile, 4:2:0 keyframe with qp 1..255; 10-bit mono,
//   lossless, multi-frame, low-delay P, tiles and 12-bit are refused at create
//   (the y4m bit depth flows from the header, there is no --bit-depth flag).
// - P4-4: --tiles CxR selects uniform multi-tile coding (C tile columns, R
//   tile rows; actual counts such as 2x1, 2x2 or 3x2; default 1x1 = single
//   tile).
// The session validates the tile layout against the reference
//   get_tile_limits / uniform spacing; multi-tile keyframes require
//   width/height multiples of 64 and are supported for single-frame and
//   all-intra multi-frame sessions.
// Low-delay P requires its internal
//   matching tile grid.
// Each tile gets fresh default CDFs, tile-local
//   partition/NA contexts and tile-relative prediction availability; the
//   OBU_FRAME carries the tile group header and LE tile size-1 prefixes.
// - --bench prints one measured wall-clock line (no performance claim is
//   made from a single run; AGENTS bench rule applies to perf changes).
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <cusv1/av1_gpu_enc.h>

#include "ivf_writer.h"
#include "y4m_reader.h"

namespace cli {

namespace {

constexpr int kExitOk = 0;
constexpr int kExitUsage = 2;
constexpr int kExitInput = 3;
constexpr int kExitEncode = 4;
constexpr int kExitWrite = 5;

std::string lowerAscii(const std::string& s) {
    std::string r = s;
    for (char& c : r) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    }
    return r;
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool parseQp(const std::string& s, int* out) {
    if (s.empty() || s.size() > 4) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    *out = std::atoi(s.c_str());
    return true;
}

bool parseLevel(const std::string& s, int* out) {
    if (s.empty() || s.size() > 2) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    *out = std::atoi(s.c_str());
    return true;
}

// P4-12b: --bitrate N (bits per second). The Av1GpuCfg field is int, so the
// accepted range is 1..INT_MAX; 0 is "rate control off" and refused here.
bool parseBitrate(const std::string& s, int* out) {
    if (s.empty() || s.size() > 10) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    long long v = std::strtoll(s.c_str(), nullptr, 10);
    if (v < 1 || v > 2147483647LL) return false;
    *out = static_cast<int>(v);
    return true;
}

// P4-12i: CBR tuning percentages (the reference undershoot-pct / overshoot-pct
// / max-intra-bitrate-pct / max-inter-bitrate-pct). Unsigned decimal in
// 0..maxVal; 0 is the unset sentinel (reference default).
bool parsePct(const std::string& s, int maxVal, int* out) {
    if (s.empty() || s.size() > 4) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    const int v = std::atoi(s.c_str());
    if (v < 0 || v > maxVal) return false;
    *out = v;
    return true;
}

// --sps-max WxH: SPS max frame dims (P4-2; the frame stays the y4m size, so a
// larger max writes frame_size_override_flag = 1).
bool parseMaxDims(const std::string& s, int* w, int* h) {
    const std::size_t x = s.find('x');
    if (x == std::string::npos || x == 0 || x + 1 >= s.size()) return false;
    std::string a = s.substr(0, x), b = s.substr(x + 1);
    int mw = 0, mh = 0;
    if (!parseQp(a, &mw) || !parseQp(b, &mh)) return false;
    *w = mw;
    *h = mh;
    return true;
}

// --tiles CxR: uniform tile grid with actual tile-column/row counts.
// Converts each count to ceil(log2) for the AV1 uniform-spacing syntax; the
// caller validates that the resulting grid has exactly the requested counts.
bool parseTiles(const std::string& s, int* colsLog2, int* rowsLog2, int* colsReq,
                 int* rowsReq) {
    const std::size_t x = s.find('x');
    if (x == std::string::npos || x == 0 || x + 1 >= s.size()) return false;
    int c = 0, r = 0;
    if (!parseQp(s.substr(0, x), &c) || !parseQp(s.substr(x + 1), &r)) return false;
    auto toLog2 = [](int n, int* out) {
        if (n < 1 || n > 64) return false;
        int k = 0;
        while ((1 << k) < n) ++k;
        if (k > 6) return false;
        *out = k;
        return true;
    };
    int cl = 0, rl = 0;
    if (!toLog2(c, &cl) || !toLog2(r, &rl)) return false;
    *colsLog2 = cl;
    *rowsLog2 = rl;
    *colsReq = c;
    *rowsReq = r;
    return true;
}

void usage() {
    std::printf(
        "usage: av1_gpu_cli -i in.y4m -o out.obu|out.ivf [--qp N] [--lossless]\n"
        "                   [--gop N] [--bitrate N] [--tiles CxR] [--recon out.raw]\n"
        "                   [--level N] [--sps-max WxH] [--deblock] [--cdef] [--restoration]\n"
        "                   [--bench] [--version]\n"
        "  -i FILE       input y4m (8-bit 4:2:0, mono, 4:4:4 or 4:2:2; 10-bit C420p10/Cmono10/C444p10/C422p10;\n"
        "                12-bit C420p12/Cmono12/C444p12/C422p12); keyframes, all-intra multi-frame\n"
        "                (N > 1 frames without --gop: one TU per KEY_FRAME, P4-6 F0) and low-delay P\n"
        "                (--gop N); lossless/lossy, deblock/CDEF/restoration on keyframes and\n"
        "                low-delay P. Keyframes cover the generic grid (multiples of 8 up to 4096;\n"
        "                64x64 roots + 16x16/8x8 partial-edge leaves; 8/10/12-bit 4:2:0, mono, 4:4:4,\n"
        "                4:2:2), single-tile or multi-tile; low-delay P uses a 64x64 tile grid (up to\n"
        "                128 tiles)\n"
        "  --gop N       low-delay P GOP length (P4-6 F1; N in 2..255): every N-th\n"
        "                frame is a KEY_FRAME, the rest are single-reference LAST P\n"
        "                frames with primary_ref 0 + carried CDFs on a 64x64 tile grid;\n"
        "                8-bit 4:2:0/mono use the full-RD search; 10/12-bit 4:2:0/mono\n"
        "                use an 8-bit-downshifted proxy decision + real-plane HBD\n"
        "                re-rank; 8/10/12-bit 4:4:4/4:2:2 use the searched P leaf\n"
        "                (proxy candidate set re-ranked on the real planes; searched\n"
        "                mode/MV prediction and symbols on the real format) with the\n"
        "                full filter chain\n"
        "  -o FILE       output .obu (raw OBU) or .ivf (DKIF/AV01 container)\n"
        "  --qp N        base_q_idx 0..255 (default 100); 0 = lossless keyframes (P4-9)\n"
        "  --bitrate N   one-pass CBR rate control (P4-12b / P4-12c / P4-12g; N in\n"
        "                1..2147483647 bits/sec): the l15 RC pick sets the keyframe and\n"
        "                low-delay P qindex from the target; low-delay P carries one RC\n"
        "                session across frames and folds each frame's actual coded bits\n"
        "                into the buffer level (P4-12h). Replaces --qp; conflicts with\n"
        "                --qp/--lossless; 8/10/12-bit single-frame, all-intra multi-frame\n"
        "                and low-delay P\n"
        "  --min-qp N    CBR QP floor min_qp_allowed 0..63 (0 = unset -> the reference\n"
        "                default 4 under rate control; P4-12d)\n"
        "  --max-qp N    CBR QP ceiling max_qp_allowed 0..63 (0 = unset -> 63; P4-12d)\n"
        "  --undershoot-pct N   CBR undershoot tolerance 0..100 percent (0 = reference\n"
        "                default 25; P4-12i; requires --bitrate)\n"
        "  --overshoot-pct N    CBR overshoot tolerance 0..100 percent (0 = reference\n"
        "                default 25; requires --bitrate)\n"
        "  --max-intra-bitrate-pct N   ceiling on the keyframe target 0..1000 percent of\n"
        "                the average frame budget (0 = reference default 300; requires\n"
        "                --bitrate)\n"
        "  --max-inter-bitrate-pct N   ceiling on the P-frame target 0..100 percent of\n"
        "                the average frame budget (0 = reference default: no cap;\n"
        "                requires --bitrate)\n"
        "  --lossless    same as --qp 0: coded_lossless/all_lossless q0 header +\n"
        "                ONLY_4X4 4x4 WHT keyframe walk (generic grid: multiples of 8\n"
        "                up to 4096; 16x16 and 8x8 partial-edge leaves; single-tile or\n"
        "                multi-tile, single-frame or all-intra multi-frame)\n"
        "  --deblock     loop-deblock the recon (P5-3b / CDEF-4d R4b-10): pick the\n"
        "                filter levels by Q, filter the recon, declare the levels in\n"
        "                the frame header (8/10/12-bit 4:2:0, mono, 4:4:4 or 4:2:2;\n"
        "                keyframes, all-intra multi-frame and low-delay P; lossless\n"
        "                bypasses the filter)\n"
        "  --cdef        apply CDEF to the recon (P5 CDEF-1b / R4b-10): pick the\n"
        "                strength by Q (pickCdefFromQp), filter the recon, declare the\n"
        "                strength in the frame header (SPS enable_cdef=1; 8/10/12-bit\n"
        "                4:2:0, mono, 4:4:4 or 4:2:2 keyframes, all-intra multi-frame\n"
        "                and low-delay P; lossless bypasses the filter)\n"
        "  --restoration  apply loop restoration to the recon (CDEF-4d R4b-2 / R10): two-pass\n"
        "                search + filter + emit, declare the per-plane restoration type in the\n"
        "                frame header (SPS enable_restoration=1; 8/10/12-bit 4:2:0, mono,\n"
        "                4:4:4 or 4:2:2 keyframes, all-intra multi-frame and low-delay P;\n"
        "                lossless bypasses restoration)\n"
        "  --level N     explicit AV1 level as major*10+minor (e.g. 40 = 4.0); 0 = derive\n"
        "                from the SPS max dims + fps (P4-2 default)\n"
        "  --sps-max WxH SPS max frame dims (P4-2; default = the y4m frame dims; a larger\n"
        "                max keeps the coded frame size and sets frame_size_override_flag)\n"
        "  --tiles CxR   uniform tile grid: C tile columns x R tile rows\n"
        "                (power-of-two counts matching the frame's 64x64 SB grid;\n"
        "                default 1x1 = one tile; e.g. 2x1, 2x2, 3x2, 4x4)\n"
        "                Counts must match the uniform grid from frame dimensions\n"
        "                Keyframes: single-frame or all-intra multi-frame, 64-multiple\n"
        "                or generic partial-edge grids; low-delay P: up to 128 tiles\n"
        "                and explicit logs must match its internal 64x64 tile grid\n"
        "  --recon FILE  write the reconstructed frame(s) as raw video (per frame)\n"
        "  --bench       print a measured encode timing line\n"
        "  --version     print the CLI/ABI version and exit\n");
}

bool writeRawFile(const std::string& path, const std::vector<std::uint8_t>& bytes,
                  std::string* error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        *error = "cannot open output file: " + path;
        return false;
    }
    if (!bytes.empty())
        out.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
    out.flush();
    if (!out) {
        *error = "write failed: " + path;
        return false;
    }
    return true;
}

}  // namespace

int cliMain(int argc, char** argv) {
    std::string inPath, outPath, reconPath;
    int qp = 100;
    bool lossless = false;
    bool bench = false;
    bool deblock = false;
    bool cdef = false;
    bool restoration = false;
    bool sawQp = false;
    int gop = 0;
    bool sawGop = false;
    int level = 0;
    int spsMaxW = 0, spsMaxH = 0;
    int tileColsLog2 = 0, tileRowsLog2 = 0;
    int tileColsReq = 1, tileRowsReq = 1;
    int bitrate = 0;
    bool sawBitrate = false;
    int minQpAllowed = 0;
    int maxQpAllowed = 0;
    int undershootPct = 0;
    int overshootPct = 0;
    int maxIntraPct = 0;
    int maxInterPct = 0;
    bool sawUndershoot = false;
    bool sawOvershoot = false;
    bool sawMaxIntra = false;
    bool sawMaxInter = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--version") {
            std::printf("av1_gpu_cli %s\n", CUSV1_VERSION_STRING);
            std::printf("av1_gpu_enc ABI %s (CuSV1 8-bit keyframe: 64x64 decision walk + generic "
                        "keyframe tree walk; P4-4 multi-tile; P4-6 multi-frame all-intra + "
                        "low-delay P; P4-10 10-bit 4:2:0 keyframe)\n",
                        av1_gpu_enc_version());
            return kExitOk;
        }
        if (arg == "-h" || arg == "--help") {
            usage();
            return kExitOk;
        }
        if (arg == "-i") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "av1_gpu_cli: -i needs a file argument\n");
                return kExitUsage;
            }
            inPath = argv[++i];
        } else if (arg == "-o") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "av1_gpu_cli: -o needs a file argument\n");
                return kExitUsage;
            }
            outPath = argv[++i];
        } else if (arg == "--qp") {
            if (i + 1 >= argc || !parseQp(argv[++i], &qp)) {
                std::fprintf(stderr, "av1_gpu_cli: --qp needs an integer 0..255\n");
                return kExitUsage;
            }
            sawQp = true;
        } else if (arg == "--lossless") {
            lossless = true;
        } else if (arg == "--deblock") {
            deblock = true;
        } else if (arg == "--cdef") {
            cdef = true;
        } else if (arg == "--restoration") {
            restoration = true;
        } else if (arg == "--recon") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "av1_gpu_cli: --recon needs a file argument\n");
                return kExitUsage;
            }
            reconPath = argv[++i];
        } else if (arg == "--level") {
            if (i + 1 >= argc || !parseLevel(argv[++i], &level)) {
                std::fprintf(stderr, "av1_gpu_cli: --level needs an integer 0..63\n");
                return kExitUsage;
            }
        } else if (arg == "--sps-max") {
            if (i + 1 >= argc || !parseMaxDims(argv[++i], &spsMaxW, &spsMaxH)) {
                std::fprintf(stderr, "av1_gpu_cli: --sps-max needs WxH (e.g. 1280x720)\n");
                return kExitUsage;
            }
        } else if (arg == "--tiles") {
            if (i + 1 >= argc ||
                !parseTiles(argv[++i], &tileColsLog2, &tileRowsLog2, &tileColsReq,
                            &tileRowsReq)) {
                std::fprintf(stderr,
                             "av1_gpu_cli: --tiles needs CxR with tile counts 1..64 "
                             "(e.g. 2x1, 2x2, 3x2)\n");
                return kExitUsage;
            }
        } else if (arg == "--gop") {
            if (i + 1 >= argc || !parseQp(argv[++i], &gop) || gop < 2 || gop > 255) {
                std::fprintf(stderr,
                             "av1_gpu_cli: --gop needs an integer 2..255 (low-delay P GOP length)\n");
                return kExitUsage;
            }
            sawGop = true;
        } else if (arg == "--bitrate") {
            if (i + 1 >= argc || !parseBitrate(argv[++i], &bitrate)) {
                std::fprintf(stderr,
                             "av1_gpu_cli: --bitrate needs an integer 1..2147483647 (bits per "
                             "second; one-pass CBR keyframe rate control)\n");
                return kExitUsage;
            }
            sawBitrate = true;
        } else if (arg == "--min-qp") {
            if (i + 1 >= argc || !parseQp(argv[++i], &minQpAllowed)) {
                std::fprintf(stderr, "av1_gpu_cli: --min-qp needs an integer 0..63\n");
                return kExitUsage;
            }
        } else if (arg == "--max-qp") {
            if (i + 1 >= argc || !parseQp(argv[++i], &maxQpAllowed)) {
                std::fprintf(stderr, "av1_gpu_cli: --max-qp needs an integer 0..63\n");
                return kExitUsage;
            }
        } else if (arg == "--undershoot-pct") {
            if (i + 1 >= argc || !parsePct(argv[++i], 100, &undershootPct)) {
                std::fprintf(stderr,
                             "av1_gpu_cli: --undershoot-pct needs an integer 0..100 (0 = reference "
                             "default 25)\n");
                return kExitUsage;
            }
            sawUndershoot = true;
        } else if (arg == "--overshoot-pct") {
            if (i + 1 >= argc || !parsePct(argv[++i], 100, &overshootPct)) {
                std::fprintf(stderr,
                             "av1_gpu_cli: --overshoot-pct needs an integer 0..100 (0 = reference "
                             "default 25)\n");
                return kExitUsage;
            }
            sawOvershoot = true;
        } else if (arg == "--max-intra-bitrate-pct") {
            if (i + 1 >= argc || !parsePct(argv[++i], 1000, &maxIntraPct)) {
                std::fprintf(stderr,
                             "av1_gpu_cli: --max-intra-bitrate-pct needs an integer 0..1000 (0 = "
                             "reference default 300)\n");
                return kExitUsage;
            }
            sawMaxIntra = true;
        } else if (arg == "--max-inter-bitrate-pct") {
            if (i + 1 >= argc || !parsePct(argv[++i], 100, &maxInterPct)) {
                std::fprintf(stderr,
                             "av1_gpu_cli: --max-inter-bitrate-pct needs an integer 0..100 (0 = "
                             "reference default: no cap)\n");
                return kExitUsage;
            }
            sawMaxInter = true;
        } else if (arg == "--bench") {
            bench = true;
        } else {
            std::fprintf(stderr, "av1_gpu_cli: unknown argument: %s\n", arg.c_str());
            return kExitUsage;
        }
    }
    if (inPath.empty() || outPath.empty()) {
        std::fprintf(stderr, "av1_gpu_cli: -i and -o are required (try --help)\n");
        return kExitUsage;
    }
    if (sawQp && (qp < 0 || qp > 255)) {
        std::fprintf(stderr, "av1_gpu_cli: --qp must be 0..255\n");
        return kExitUsage;
    }
    if (lossless && sawQp && qp != 0) {
        std::fprintf(stderr, "av1_gpu_cli: --lossless conflicts with --qp %d (use one)\n", qp);
        return kExitUsage;
    }
    // P4-12b: --bitrate is the one-pass CBR keyframe rate control; it replaces
    // the fixed --qp quality and is refused together with it (and with
    // --lossless, which has no qindex to regulate).
    if (sawBitrate && sawQp) {
        std::fprintf(stderr, "av1_gpu_cli: --bitrate conflicts with --qp %d (use one)\n", qp);
        return kExitUsage;
    }
    if (sawBitrate && lossless) {
        std::fprintf(stderr, "av1_gpu_cli: --bitrate conflicts with --lossless (use one)\n");
        return kExitUsage;
    }
    // P4-12i: the CBR tuning knobs are CBR-only (the reference's undershoot-pct
    // / overshoot-pct / max-intra-bitrate-pct / max-inter-bitrate-pct are
    // rate-control options); refuse them when no --bitrate session is active.
    if ((sawUndershoot || sawOvershoot || sawMaxIntra || sawMaxInter) && !sawBitrate) {
        std::fprintf(stderr,
                     "av1_gpu_cli: CBR tuning options (--undershoot-pct/--overshoot-pct/"
                     "--max-intra-bitrate-pct/--max-inter-bitrate-pct) require --bitrate\n");
        return kExitUsage;
    }
    if (lossless) qp = 0;
    const std::string outLower = lowerAscii(outPath);
    const bool isIvf = endsWith(outLower, ".ivf");
    const bool isObu = endsWith(outLower, ".obu");
    if (!isIvf && !isObu) {
        std::fprintf(stderr, "av1_gpu_cli: output must end in .obu or .ivf (got %s)\n",
                     outPath.c_str());
        return kExitUsage;
    }
    // ---- input ----
    Y4mFile y4m;
    std::string err;
    if (!readY4mFile(inPath, &y4m, &err)) {
        std::fprintf(stderr, "av1_gpu_cli: input error: %s\n", err.c_str());
        return kExitInput;
    }
    if (y4m.frames.empty()) {
        std::fprintf(stderr, "av1_gpu_cli: input error: y4m has no frames\n");
        return kExitInput;
    }
    if (tileColsReq > 1 || tileRowsReq > 1) {
        const int sbCols = (y4m.info.width + 63) / 64;
        const int sbRows = (y4m.info.height + 63) / 64;
        const int sizeCols =
            ((sbCols + ((1 << tileColsLog2) - 1)) & ~((1 << tileColsLog2) - 1)) >>
            tileColsLog2;
        const int sizeRows =
            ((sbRows + ((1 << tileRowsLog2) - 1)) & ~((1 << tileRowsLog2) - 1)) >>
            tileRowsLog2;
        const int actualCols = (sbCols + sizeCols - 1) / sizeCols;
        const int actualRows = (sbRows + sizeRows - 1) / sizeRows;
        if (actualCols != tileColsReq || actualRows != tileRowsReq) {
            std::fprintf(stderr,
                         "av1_gpu_cli: encode error: --tiles %dx%d does not match the "
                         "frame's uniform %dx%d tile grid\n",
                         tileColsReq, tileRowsReq, actualCols, actualRows);
            return kExitEncode;
        }
    }
    // P4-6 F0: a multi-frame y4m is encoded as an all-intra multi-frame stream
    // (gop_size = 0: every frame a KEY_FRAME, one TU per frame); a single-
    // frame y4m keeps the legacy still_picture=1 gop_size = 1 path, so the
    // committed single-frame CLI outputs stay byte-identical.
    const bool multiFrame = y4m.frames.size() > 1;
    // P4-6 F1: --gop N (N >= 2) selects the low-delay P session; without it a
    // multi-frame y4m keeps the F0 all-intra gop_size = 0 path and a single-
    // frame y4m keeps the legacy still_picture=1 gop_size = 1 path.
    const bool lowDelayP = sawGop && gop > 1;
    const bool multiFrameSession = multiFrame || lowDelayP;

    // ---- session ----
    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = y4m.info.width;
    cfg.height = y4m.info.height;
    cfg.fps_num = y4m.info.fpsNum;
    cfg.fps_den = y4m.info.fpsDen;
    cfg.qp = qp;
    cfg.gop_size = lowDelayP ? gop : (multiFrame ? 0 : 1);
    cfg.chroma = (y4m.info.chroma == 1) ? AV1_GPU_CHROMA_MONO
                 : (y4m.info.chroma == 2) ? AV1_GPU_CHROMA_444
                 : (y4m.info.chroma == 3) ? AV1_GPU_CHROMA_422
                                          : AV1_GPU_CHROMA_420;
    cfg.bit_depth = y4m.info.bitDepth;
    cfg.level = level;
    cfg.max_width = spsMaxW;
    cfg.max_height = spsMaxH;
    cfg.tile_cols_log2 = tileColsLog2;
    cfg.tile_rows_log2 = tileRowsLog2;
    cfg.deblock = deblock ? 1 : 0;
    cfg.cdef = cdef ? 1 : 0;  // P5 CDEF-1b: CDEF application on the keyframe recon
    cfg.restoration = restoration ? 1 : 0;  // CDEF-4d R4b-2: loop restoration of the keyframe recon
    cfg.bitrate = bitrate;  // P4-12b: 0 = rate control off (the fixed --qp path)
    cfg.min_qp_allowed = minQpAllowed;  // P4-12d-3: 0 = unset (the reference default)
    cfg.max_qp_allowed = maxQpAllowed;
    cfg.undershoot_pct = undershootPct;  // P4-12i: 0 = unset (reference default 25)
    cfg.overshoot_pct = overshootPct;
    cfg.max_intra_bitrate_pct = maxIntraPct;  // 0 = unset (reference default 300)
    cfg.max_inter_bitrate_pct = maxInterPct;  // 0 = unset (reference default: no cap)
    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    if (enc == nullptr) {
        std::fprintf(stderr, "av1_gpu_cli: encode error: %s\n", av1_gpu_enc_last_create_error());
        return kExitEncode;
    }
    int rc = AV1_GPU_ENC_OK;
    std::vector<std::uint8_t> recon;
    std::vector<std::vector<std::uint8_t>> packets;
    double encodeMs = 0.0;
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (std::size_t fi = 0; fi < y4m.frames.size(); ++fi) {
            const Y4mFrame& f = y4m.frames[fi];
            const void* up = f.u.empty() ? nullptr : f.u.data();
            const void* vp = f.v.empty() ? nullptr : f.v.data();
            rc = av1_gpu_enc_send_frame(enc, f.y.data(), up, vp, nullptr,
                                        static_cast<int64_t>(fi));
            if (rc != AV1_GPU_ENC_OK) break;
            // Drain the queued packet(s) for this frame (multi-frame: one TU
            // per KEY_FRAME; legacy single-frame: one TU then EOF).
            std::uint8_t* buf = nullptr;
            std::size_t size = 0;
            int64_t pts = 0;
            while (true) {
                rc = av1_gpu_enc_receive_packet(enc, &buf, &size, &pts);
                if (rc == AV1_GPU_ENC_OK) {
                    packets.emplace_back(buf, buf + size);
                    continue;
                }
                break;  // AV1_GPU_ENC_EOF (legacy) or AV1_GPU_ENC_AGAIN (multi)
            }
            // Per-frame --recon raw (the encoder keeps the most recent frame's
            // reconstruction until the next send_frame).
            if (!reconPath.empty() && rc != AV1_GPU_ENC_ERR_INVALID) {
                const uint8_t* ry = nullptr;
                const uint8_t* ru = nullptr;
                const uint8_t* rv = nullptr;
                int rw = 0, rh = 0;
                if (av1_gpu_enc_recon(enc, &ry, &ru, &rv, &rw, &rh) != AV1_GPU_ENC_OK) {
                    std::fprintf(stderr, "av1_gpu_cli: encode error: recon unavailable\n");
                    av1_gpu_enc_destroy(enc);
                    return kExitEncode;
                }
                const std::size_t bps = y4m.info.bitDepth > 8 ? 2 : 1;
                recon.insert(recon.end(), ry, ry + (std::size_t)rw * rh * bps);
                if (ru != nullptr && rv != nullptr) {
                    const bool is444 = y4m.info.chroma == 2;
                    const bool is422 = y4m.info.chroma == 3;
                    const std::size_t cw = is444 ? (std::size_t)rw : (std::size_t)rw / 2;
                    const std::size_t ch =
                        (is444 || is422) ? (std::size_t)rh : (std::size_t)rh / 2;
                    recon.insert(recon.end(), ru, ru + cw * ch * bps);
                    recon.insert(recon.end(), rv, rv + cw * ch * bps);
                }
            }
        }
        const bool loopOk = (rc == AV1_GPU_ENC_OK || rc == AV1_GPU_ENC_AGAIN ||
                             rc == AV1_GPU_ENC_EOF);
        if (loopOk && multiFrameSession) {
            // End-of-stream flush marker; drain anything still queued.
            rc = av1_gpu_enc_send_frame(enc, nullptr, nullptr, nullptr, nullptr, 0);
            if (rc == AV1_GPU_ENC_OK) {
                std::uint8_t* buf = nullptr;
                std::size_t size = 0;
                int64_t pts = 0;
                while (true) {
                    rc = av1_gpu_enc_receive_packet(enc, &buf, &size, &pts);
                    if (rc == AV1_GPU_ENC_OK) {
                        packets.emplace_back(buf, buf + size);
                        continue;
                    }
                    break;
                }
            }
        }
        const auto t1 = std::chrono::steady_clock::now();
        encodeMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    }
    if (rc != AV1_GPU_ENC_OK && rc != AV1_GPU_ENC_EOF && rc != AV1_GPU_ENC_AGAIN) {
        std::fprintf(stderr, "av1_gpu_cli: encode error: %s (rc=%d)\n",
                     av1_gpu_enc_last_error(enc), rc);
        av1_gpu_enc_destroy(enc);
        return kExitEncode;
    }
    if (packets.empty()) {
        std::fprintf(stderr, "av1_gpu_cli: encode error: encoder produced no packet\n");
        av1_gpu_enc_destroy(enc);
        return kExitEncode;
    }

    av1_gpu_enc_destroy(enc);

    // ---- output ----
    std::string writeErr;
    if (isIvf) {
        if (!writeIvfFile(outPath, y4m.info.width, y4m.info.height, (std::uint32_t)y4m.info.fpsNum,
                          (std::uint32_t)y4m.info.fpsDen, packets, &writeErr)) {
            std::fprintf(stderr, "av1_gpu_cli: write error: %s\n", writeErr.c_str());
            return kExitWrite;
        }
    } else {
        std::vector<std::uint8_t> flat;
        for (const auto& p : packets) flat.insert(flat.end(), p.begin(), p.end());
        if (!writeRawFile(outPath, flat, &writeErr)) {
            std::fprintf(stderr, "av1_gpu_cli: write error: %s\n", writeErr.c_str());
            return kExitWrite;
        }
    }
    if (!reconPath.empty()) {
        if (!writeRawFile(reconPath, recon, &writeErr)) {
            std::fprintf(stderr, "av1_gpu_cli: write error: %s\n", writeErr.c_str());
            return kExitWrite;
        }
    }
    if (bench) {
        std::size_t total = 0;
        for (const auto& p : packets) total += p.size();
        const double fps = encodeMs > 0.0 ? 1000.0 / encodeMs : 0.0;
        std::printf("bench: frames=%zu bytes=%zu encode_ms=%.3f fps=%.1f\n", packets.size(), total,
                    encodeMs, fps);
    }
    return kExitOk;
}

}  // namespace cli
