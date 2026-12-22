// tools/bench_matrix/bench_matrix_core.h
// Pure logic of the av1_bench_matrix tool (no CUDA, no ABI): axis-spec
// parsing, matrix expansion, config mapping, synthetic source frames,
// metrics and result formatting. Exercised by the tool's --selftest mode
// (the tool is a measurement instrument, not a ctest target - same class as
// tools/bench; the selftest is its RED/GREEN harness).
#ifndef BM_CORE_H
#define BM_CORE_H

#include <string>
#include <utility>
#include <vector>
#include <cstdint>

namespace bm {

// ---- axis-spec parsing (slice S2) ------------------------------------------

// Parse a comma-separated axis list into trimmed, non-empty tokens, order
// preserved. Empty spec, whitespace-only spec, or any empty token is a
// parse failure (out is cleared).
bool ParseList(const std::string& spec, std::vector<std::string>* out);

// One fps token: "30" -> 30/1; "30000/1001" -> 30000/1001. Both parts must
// be positive integers (num >= 1, den >= 1); anything else fails.
bool ParseFps(const std::string& token, int* num, int* den);

// One resolution token: "WxH", both positive integers. Shape check only -
// the encoder's own dimension rules are enforced by the ABI at create, and
// a refusal there is recorded as a REJECTED row (honest, no duplication).
bool ParseDims(const std::string& token, int* w, int* h);

// ---- axis enum parsing (slice S3) --------------------------------------------

// Synthetic source pattern names: flat, gradient, noise, edges.
enum class Pattern { Flat, Gradient, Noise, Edges };
bool ParsePattern(const std::string& token, Pattern* out);

// Filter sets: off, deblock, cdef, both -> 0, 1, 2, 3 (ConfigSpec.filters).
bool ParseFilter(const std::string& token, int* out);

// Chroma: 420 -> 0 (AV1_GPU_CHROMA_420), mono -> 1 (AV1_GPU_CHROMA_MONO).
bool ParseChroma(const std::string& token, int* out);

// One tile token: "CxR" uniform tile counts; both powers of two, 1..128
// (the CLI's parseTiles rule). The ABI validates the layout against the
// reference tile limits at create; a refusal there is a REJECTED row.
bool ParseTiles(const std::string& token, int* cols, int* rows);

// ---- matrix expansion (slice S3) ---------------------------------------------

// One fully parsed configuration of the sweep.
struct ConfigSpec {
    int width = 0;
    int height = 0;
    int fpsNum = 30;
    int fpsDen = 1;
    int qp = 100;      // base_q_idx on a fixed-quality row
    int bitrate = 0;   // > 0 on a CBR row (qp is then 100)
    int gop = 1;       // 1 = still, 0 = all-intra multi, > 1 = low-delay P
    int tileCols = 1;  // uniform tile counts; 1x1 = single tile
    int tileRows = 1;
    int filters = 0;  // FilterSet: 0 off, 1 deblock, 2 cdef, 3 both
    int chroma = 0;   // 0 = 420, 1 = mono
    int bitDepth = 8; // 8 or 10
    Pattern pattern = Pattern::Gradient;
    int frames = 1;        // frames per encode (still/gop 1 forces 1)
    bool bitrateRow = false;  // true when this row is a CBR target row
};

// The parsed axis lists. The caller validates every axis; expansion assumes
// non-empty lists. frames is run control (requested per-encode frame count),
// not an axis.
struct ExpandInput {
    std::vector<std::pair<int, int>> resolutions;  // WxH
    std::vector<std::pair<int, int>> fps;          // num/den
    std::vector<int> qp;                           // 0..255
    std::vector<long long> bitrate;                // bits/sec
    std::vector<int> gop;
    std::vector<std::pair<int, int>> tiles;  // cols x rows counts
    std::vector<int> filters;                // FilterSet values
    std::vector<int> chroma;                 // 0/1
    std::vector<int> bitDepth;               // 8/10
    std::vector<Pattern> pattern;
    int frames = 1;
};

// Deterministic product expansion. Loop order, outermost to innermost:
// resolutions, fps, quality (all qp rows, then all bitrate rows), gop, tiles,
// filters, chroma, bitDepth, pattern. A gop == 1 (still) row forces
// frames = 1; bitrate rows carry qp = 100 and bitrateRow = true.
std::vector<ConfigSpec> ExpandMatrix(const ExpandInput& in);

// ---- config mapping (slice S4) -----------------------------------------------

// The cfg fields the runner copies into Av1GpuCfg (kept CUDA-free here so
// the mapping is testable). level / max dims / QP bounds stay at their
// "derive / unset" defaults; the tool does not sweep them.
struct CfgView {
    int width = 0;
    int height = 0;
    int fps_num = 30;
    int fps_den = 1;
    int bitrate = 0;
    int qp = 100;
    int gop_size = 1;
    int chroma = 0;  // 0 = 420, 1 = mono
    int bit_depth = 8;
    int level = 0;                  // 0 = derive from dims + fps
    int max_width = 0;              // 0 = same as frame dims
    int max_height = 0;
    int tile_cols_log2 = 0;         // log2 of the tile count
    int tile_rows_log2 = 0;
    int deblock = 0;
    int cdef = 0;
    int min_qp_allowed = 0;  // 0 = unset (reference default)
    int max_qp_allowed = 0;
};

CfgView ToCfgView(const ConfigSpec& spec);

// ---- synthetic source frames (slice S4) ---------------------------------------

// Fills the deterministic synthetic source for one frame. *y receives the
// luma plane (width*height bytes for 8-bit); for 4:20 *u/*v receive the
// chroma planes ((width/2)*(height/2) bytes each). Mono passes nullptr for
// *u/*v (they are left untouched). frameIndex varies the pattern per frame
// (flat/edges are static; gradient/noise shift with the frame). The patterns:
//   flat     - constant 128
//   gradient - (x*3 + y*5 + frameIndex*11) & 0xFF
//   noise    - deterministic per-pixel hash (xorshift32 over frameIndex/x/y)
//   edges    - static 32x32 checkerboard of 40/216 (easy P-frames)
// bitDepth 8 writes 1-byte samples; bitDepth 10 writes 2-byte little-endian
// samples scaled x4 (0..1020).
void SynthesizeFrame(Pattern pattern, int width, int height, int bitDepth, int frameIndex,
                     std::vector<std::uint8_t>* y, std::vector<std::uint8_t>* u,
                     std::vector<std::uint8_t>* v);

// ---- metrics (slice S5) --------------------------------------------------------

// Median of a non-empty sample vector (even count: mean of the two middle
// values).
double MedianOf(std::vector<double> samples);

// Output bitrate in kbps from the encoded byte count, the frame count and
// the frame rate: bytes * 8 / duration_sec / 1000 with
// duration_sec = frames * fpsDen / fpsNum.
double KbpsFromBytes(long long bytes, int frames, int fpsNum, int fpsDen);

// ---- results (slice S5) ---------------------------------------------------------

// One measured row of the sweep. status is one of:
//   OK            - encoded (and decoded, unless --no-decode) successfully
//   REJECTED      - the ABI refused the config at create (detail = reason)
//   ENCODE_ERROR  - send_frame/receive_packet failed (detail = message)
//   DECODE_FAIL   - the ffmpeg decode leg failed (detail = exit code)
//   SKIP          - no CUDA device (detail = reason)
struct ResultRow {
    ConfigSpec spec;
    std::string status;
    std::string detail;
    double encodeMs = 0;          // median over timed reps (whole encode)
    double encodeMsPerFrame = 0;  // encodeMs / frames
    double encodeFps = 0;         // frames / (encodeMs / 1000)
    double decodeMs = 0;          // ffmpeg wall time (incl. process start)
    double decodeFps = 0;         // frames / (decodeMs / 1000)
    double mpixPerSec = 0;        // frames * w * h / (encodeMs / 1000) / 1e6
    double keyframeMs = 0;        // mean keyframe send time (gop > 1, else 0)
    double pFrameMs = 0;          // mean P-frame send time (gop > 1, else 0)
    long long bytes = 0;          // last rep's total packet bytes
    double outKbps = 0;           // measured output bitrate
    double targetKbps = 0;        // spec.bitrate / 1000 (0 on qp rows)
    double kbpsRatio = 0;         // outKbps / targetKbps (0 when no target)
    double encDecRatio = 0;       // encodeMs / decodeMs (0 when no decode)
};

// The one-line config tag used by every output surface, e.g.
//   64x64@30/1 q100 g1 t1x1 f-off c420 bd8 gradient n1
//   128x128@30000/1001 br1000k g0 t2x1 f-both cmono bd10 noise n5
std::string FormatTag(const ConfigSpec& spec);

// CSV surface: a header line and one row per result (same field order).
// Text fields are CSV-escaped (quoted + doubled quotes when they contain a
// comma, quote or newline).
std::string FormatCsvHeader();
std::string FormatCsvRow(const ResultRow& row);

// JSON surface: one array of objects with the same fields (numbers bare,
// text escaped). Empty input yields "[]\n".
std::string FormatJson(const std::vector<ResultRow>& rows);

// Ranking for the report: a copy of the rows, OK rows sorted by encode fps
// ascending (the slowest encodes are the top optimization targets; stable
// for ties), then the non-OK rows in input order. The input is not mutated.
std::vector<ResultRow> RankForOptimization(const std::vector<ResultRow>& rows);

// One console-report line. OK rows:
//   [OK] <tag> | enc <ms/frame> ms/frame | <fps> fps | dec <fps> fps |
//        <mpix> MPix/s | out <kbps> kbps | tgt <kbps> kbps | enc/dec x<ratio>
//   with " | kf <ms> ms / p <ms> ms" appended when gop > 1.
// Non-OK rows: [<STATUS>] <tag> | <detail>
std::string FormatResultLine(const ResultRow& row);

// ---- selftest ----------------------------------------------------------------

// Runs every registered selftest; prints one line per check. Returns 0 when
// all checks passed, 1 otherwise.
int RunSelftest();

}  // namespace bm

#endif  // BM_CORE_H
