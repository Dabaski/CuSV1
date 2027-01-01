// P4-8: y4m reader (port of the Source/App/app_input_y4m.c header parse,
// 255 nb + .h 19 nb; see y4m_reader.h for the named deviations).
#include "y4m_reader.h"

#include <cstddef>
#include <fstream>
#include <sstream>

namespace cli {

namespace {

bool parsePositiveInt(const std::string& s, int* out) {
    if (s.empty() || s.size() > 9) return false;
    long v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
    }
    if (v <= 0 || v > 1000000) return false;
    *out = (int)v;
    return true;
}

bool parseRatio(const std::string& s, int* num, int* den) {
    const std::size_t colon = s.find(':');
    if (colon == std::string::npos) return false;
    if (s.find(':', colon + 1) != std::string::npos) return false;
    return parsePositiveInt(s.substr(0, colon), num) &&
           parsePositiveInt(s.substr(colon + 1), den);
}

Y4mParseResult headFail(Y4mError code, const std::string& message) {
    Y4mParseResult r;
    r.error = code;
    r.message = message;
    return r;
}

}  // namespace

Y4mParseResult parseY4mHeader(const std::string& headerLine) {
    Y4mParseResult res;
    std::string line = headerLine;
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
    if (line.compare(0, 9, "YUV4MPEG2") != 0)
        return headFail(Y4mError::NotY4m, "not a YUV4MPEG2 stream");
    if (line.size() > 9 && line[9] != ' ')
        return headFail(Y4mError::NotY4m, "YUV4MPEG2 header has no tag separator");

    Y4mInfo info;
    bool haveW = false, haveH = false, haveF = false;
    // Defaults per the reference: chroma 420, 8-bit, progressive. W/H/F are
    // required (the reference checks width/height/frame rate after the loop).
    info.chroma = 0;
    info.bitDepth = 8;
    info.chromaTag = "420";

    std::istringstream ss(line.substr(9));
    std::string tok;
    while (ss >> tok) {
        const char tag = tok[0];
        const std::string value = tok.substr(1);
        switch (tag) {
            case 'W':
                if (!parsePositiveInt(value, &info.width))
                    return headFail(Y4mError::BadValue, "W tag is not a positive integer");
                haveW = true;
                break;
            case 'H':
                if (!parsePositiveInt(value, &info.height))
                    return headFail(Y4mError::BadValue, "H tag is not a positive integer");
                haveH = true;
                break;
            case 'F':
                if (!parseRatio(value, &info.fpsNum, &info.fpsDen))
                    return headFail(Y4mError::BadValue, "F tag is not a positive num:den ratio");
                haveF = true;
                break;
            case 'I':
                if (value == "p") {
                    // progressive: accepted
                } else if (value == "t" || value == "b" || value == "?") {
                    return headFail(Y4mError::Interlaced,
                                    "interlaced y4m (I " + value + ") is not supported");
                } else {
                    return headFail(Y4mError::BadValue, "I tag is not p/t/b/?");
                }
                break;
            case 'A': {
                int an = 0, ad = 0;
                if (!parseRatio(value, &an, &ad))
                    return headFail(Y4mError::BadValue, "A tag is not a positive num:den ratio");
                break;
            }
            case 'C': {
                // The reference's accepted table (app_input_y4m.c:96-178).
                if (value == "420" || value == "420jpeg" || value == "420mpeg2" ||
                    value == "420paldv") {
                    info.chroma = 0;
                    info.bitDepth = 8;
                    info.chromaTag = "420";
                } else if (value == "mono") {
                    info.chroma = 1;
                    info.bitDepth = 8;
                    info.chromaTag = "mono";
                } else if (value == "420p10") {
                    // P4-10a: 10-bit 4:2:0 (2 bytes/sample yuv420p10le).
                    info.chroma = 0;
                    info.bitDepth = 10;
                    info.chromaTag = "420p10";
                } else if (value == "mono10") {
                    info.chroma = 1;
                    info.bitDepth = 10;
                    info.chromaTag = "mono10";
                } else if (value == "420p12") {
                    // Checkpoint 1: 12-bit 4:2:0 keyframes (PROFESSIONAL profile).
                    info.chroma = 0;
                    info.bitDepth = 12;
                    info.chromaTag = "420p12";
                } else if (value == "mono12") {
                    // Checkpoint 1: 12-bit monochrome (PROFESSIONAL profile).
                    info.chroma = 1;
                    info.bitDepth = 12;
                    info.chromaTag = "mono12";
                } else if (value == "444") {
                    // Checkpoint 1: 8-bit 4:4:4 lossless keyframes.
                    info.chroma = 2;
                    info.bitDepth = 8;
                    info.chromaTag = "444";
    } else if (value == "444p10") {
        // Checkpoint 1: 10-bit 4:4:4 lossless keyframes.
        info.chroma = 2;
        info.bitDepth = 10;
        info.chromaTag = "444p10";
    } else if (value == "444p12") {
        // Checkpoint 1: 12-bit 4:4:4 keyframes (PROFESSIONAL profile).
        info.chroma = 2;
        info.bitDepth = 12;
        info.chromaTag = "444p12";
                } else if (value == "422") {
                    // Checkpoint 1: 8-bit 4:2:2 lossless keyframes.
                    info.chroma = 3;
                    info.bitDepth = 8;
                    info.chromaTag = "422";
    } else if (value == "422p10") {
        // Checkpoint 1: 10-bit 4:2:2 keyframes and low-delay P.
        info.chroma = 3;
        info.bitDepth = 10;
        info.chromaTag = "422p10";
    } else if (value == "422p12") {
        // Checkpoint 1: 12-bit 4:2:2 keyframes (PROFESSIONAL profile).
        info.chroma = 3;
        info.bitDepth = 12;
        info.chromaTag = "422p12";
                } else if (value == "420p9" || value == "420p14" ||
                           value == "420p16" || value == "mono9" || value == "mono16") {
                    return headFail(Y4mError::UnsupportedBitDepth,
                                    "y4m bit depth (" + value +
                                        ") is not supported (8/10/12-bit 420/422/444/mono only; "
                                        "9/14/16-bit rejected)");
    } else if (value == "411" ||
        value.compare(0, 3, "422") == 0 ||
        value.compare(0, 3, "444") == 0 ||
        value.compare(0, 3, "411") == 0 ||
        value == "422p10" ||
        value == "422p14" || value == "444p14" ||
        value == "422p16" || value == "444p16") {
        return headFail(Y4mError::UnsupportedChroma,
                        "y4m chroma " + value +
                        " is not supported (8/10/12-bit 420/422/444/mono only; 9/14/16-bit rejected)");
                } else {
                    return headFail(Y4mError::UnsupportedChroma,
                                    "unknown y4m chroma tag " + value);
                }
                break;
            }
            case 'X':
                // Vendor tag: accepted and ignored (the reference's default
                // skip; P4-8 keeps X explicit so unknown letters stay loud).
                if (value.empty()) return headFail(Y4mError::BadValue, "X tag has no value");
                break;
            default:
                return headFail(Y4mError::UnknownTag,
                                std::string("unknown y4m header tag '") + tag + "'");
        }
    }
    if (!haveW) return headFail(Y4mError::MissingField, "width (W) not found in y4m header");
    if (!haveH) return headFail(Y4mError::MissingField, "height (H) not found in y4m header");
    if (!haveF) return headFail(Y4mError::MissingField, "frame rate (F) not found in y4m header");
    if (info.width > 65535 || info.height > 65535)
        return headFail(Y4mError::BadValue, "y4m dimensions exceed 65535");
    if (info.chroma == 0 && ((info.width & 1) != 0 || (info.height & 1) != 0))
        return headFail(Y4mError::BadValue, "4:2:0 y4m requires even width and height");
    res.info = info;
    return res;
}

bool parseY4mBytes(const std::vector<std::uint8_t>& bytes, Y4mFile* out, std::string* error) {
    if (out == nullptr) return false;
    out->frames.clear();
    if (error != nullptr) error->clear();
    auto failWith = [&](const std::string& msg) {
        if (error != nullptr) *error = msg;
        return false;
    };
    if (bytes.empty()) return failWith("empty y4m input");
    const std::string data(bytes.begin(), bytes.end());
    const std::size_t firstNl = data.find('\n');
    if (firstNl == std::string::npos) return failWith("y4m header has no newline");
    const Y4mParseResult hdr = parseY4mHeader(data.substr(0, firstNl));
    if (!hdr.ok()) return failWith(hdr.message);
    out->info = hdr.info;
    const std::size_t w = (std::size_t)hdr.info.width;
    const std::size_t h = (std::size_t)hdr.info.height;
    const std::size_t bytesPerSample = hdr.info.bitDepth > 8 ? 2 : 1;
    const std::size_t ySize = w * h * bytesPerSample;
    const std::size_t cSize =
        hdr.info.chroma == 0
            ? (w / 2) * (h / 2) * bytesPerSample
            : (hdr.info.chroma == 2
                   ? w * h * bytesPerSample
                   : (hdr.info.chroma == 3 ? (w / 2) * h * bytesPerSample : 0));
    const std::size_t frameBytes = ySize + 2 * cSize;
    std::size_t pos = firstNl + 1;
    while (pos < data.size()) {
        const std::size_t nl = data.find('\n', pos);
        if (nl == std::string::npos) return failWith("truncated frame marker at end of y4m");
        const std::string marker = data.substr(pos, nl - pos);
        if (marker.compare(0, 5, "FRAME") != 0 ||
            (marker.size() > 5 && marker[5] != ' ' && marker[5] != '\r'))
            return failWith("expected FRAME marker at byte " + std::to_string(pos));
        pos = nl + 1;
        if (pos + frameBytes > data.size())
            return failWith("truncated y4m frame at byte " + std::to_string(pos));
        Y4mFrame f;
        f.y.assign(bytes.begin() + (std::ptrdiff_t)pos, bytes.begin() + (std::ptrdiff_t)(pos + ySize));
        pos += ySize;
        if (cSize > 0) {
            f.u.assign(bytes.begin() + (std::ptrdiff_t)pos,
                       bytes.begin() + (std::ptrdiff_t)(pos + cSize));
            pos += cSize;
            f.v.assign(bytes.begin() + (std::ptrdiff_t)pos,
                       bytes.begin() + (std::ptrdiff_t)(pos + cSize));
            pos += cSize;
        }
        out->frames.push_back(std::move(f));
    }
    return true;
}

bool readY4mFile(const std::string& path, Y4mFile* out, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error != nullptr) *error = "cannot open input file: " + path;
        return false;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    return parseY4mBytes(bytes, out, error);
}

}  // namespace cli
