#pragma once

#include <cstdint>
#include <string>
#include <vector>

// P4-8: the y4m input port (Source/App/app_input_y4m.c, 255 nb + the .h,
// 19 nb; the reference parser's header walk and its accepted C-tag table).
// Deviations from the reference, named:
//   - interlace (I t / I b / I ?) is REJECTED (the reference accepts t/b and
//     records scan_type; the encoder has no interlace path);
//   - unknown header tags are REJECTED (the reference silently skips them)
//     while the y4m vendor tag X stays accepted and ignored;
//   - the bit-depth / chroma set is narrowed to the encode surface: 8-bit
//     4:2:0 ("420", "420jpeg", "420mpeg2", "420paldv"), 8-bit mono ("mono"),
//     10-bit 4:2:0 ("420p10") and mono ("mono10"), 8-bit 4:4:4 ("444") and
//     10-bit 4:4:4 ("444p10"), 8-bit 4:2:2 ("422"), 10-bit 4:2:2
//     ("422p10"), 12-bit 4:2:0 ("420p12"), 12-bit monochrome ("mono12"),
//     12-bit 4:4:4 ("444p12") and 12-bit 4:2:2 ("422p12"), little-endian
//     16-bit samples per plane for >8-bit; 9/14/16-bit and 411 are rejected
//     loudly;
//   - a malformed/truncated frame or trailing garbage is rejected (the
//     reference's fread path cannot distinguish a short read).
namespace cli {

struct Y4mInfo {
    int width = 0;
    int height = 0;
    int fpsNum = 0;
    int fpsDen = 0;
    int bitDepth = 8;
    int chroma = 0;  // 0 = 4:2:0, 1 = monochrome, 2 = 4:4:4, 3 = 4:2:2
    std::string chromaTag;
};

enum class Y4mError {
    Ok = 0,
    NotY4m,
    MissingField,
    BadValue,
    Interlaced,
    UnsupportedChroma,
    UnsupportedBitDepth,
    UnknownTag,
    FrameMarker,
    TruncatedFrame,
};

struct Y4mParseResult {
    Y4mError error = Y4mError::Ok;
    Y4mInfo info;
    std::string message;
    bool ok() const { return error == Y4mError::Ok; }
};

// Parses one YUV4MPEG2 header line (with or without the trailing newline).
Y4mParseResult parseY4mHeader(const std::string& headerLine);

struct Y4mFrame {
    std::vector<std::uint8_t> y;
    std::vector<std::uint8_t> u;
    std::vector<std::uint8_t> v;
};

struct Y4mFile {
    Y4mInfo info;
    std::vector<Y4mFrame> frames;
};

// Reads a whole .y4m file (header + all frames). On failure fills *error with
// a human-readable message and returns false.
bool readY4mFile(const std::string& path, Y4mFile* out, std::string* error);

// The same over an in-memory buffer (the unit-test seam and the CLI path).
bool parseY4mBytes(const std::vector<std::uint8_t>& bytes, Y4mFile* out, std::string* error);

}  // namespace cli
