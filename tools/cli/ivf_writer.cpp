// P4-8: IVF container writer (port of Source/App/app_output_ivf.c, 50 nb).
#include "ivf_writer.h"

#include <fstream>

namespace cli {

namespace {
constexpr std::uint32_t kAv1FourCC = 0x31305641u;  // 'AV01' (app_output_ivf.c:24)
constexpr std::size_t kStreamHeaderSize = 32;      // app_output_ivf.c:25
constexpr std::size_t kFrameHeaderSize = 12;       // app_output_ivf.c:26
}  // namespace

void putLe16(std::uint8_t* dst, std::uint32_t v) {
    dst[0] = (std::uint8_t)(v & 0xff);
    dst[1] = (std::uint8_t)((v >> 8) & 0xff);
}

void putLe32(std::uint8_t* dst, std::uint32_t v) {
    dst[0] = (std::uint8_t)(v & 0xff);
    dst[1] = (std::uint8_t)((v >> 8) & 0xff);
    dst[2] = (std::uint8_t)((v >> 16) & 0xff);
    dst[3] = (std::uint8_t)((v >> 24) & 0xff);
}

void putLe64(std::uint8_t* dst, std::uint64_t v) {
    putLe32(dst, (std::uint32_t)(v & 0xffffffffu));
    putLe32(dst + 4, (std::uint32_t)(v >> 32));
}

void ivfStreamHeader(std::uint8_t out[32], int width, int height, std::uint32_t rateNum,
                     std::uint32_t rateDen, std::uint32_t frameCount) {
    for (std::size_t i = 0; i < kStreamHeaderSize; ++i) out[i] = 0;
    out[0] = 'D';
    out[1] = 'K';
    out[2] = 'I';
    out[3] = 'F';
    putLe16(out + 4, 0);                        // version
    putLe16(out + 6, (std::uint32_t)kStreamHeaderSize);  // header size 32
    putLe32(out + 8, kAv1FourCC);               // fourcc AV01
    putLe16(out + 12, (std::uint32_t)(width & 0xffff));
    putLe16(out + 14, (std::uint32_t)(height & 0xffff));
    putLe32(out + 16, rateNum);                 // rate
    putLe32(out + 20, rateDen);                 // scale
    putLe32(out + 24, frameCount);              // length (frame count)
    putLe32(out + 28, 0);                       // unused
}

void ivfFrameHeader(std::uint8_t out[12], std::uint32_t byteCount, std::uint64_t timestamp) {
    putLe32(out + 0, byteCount);
    // app_output_ivf.c:60-61: low 32 bits then high 32 bits of ivf_count.
    putLe32(out + 4, (std::uint32_t)(timestamp & 0xffffffffu));
    putLe32(out + 8, (std::uint32_t)(timestamp >> 32));
}

bool writeIvfFile(const std::string& path, int width, int height, std::uint32_t rateNum,
                  std::uint32_t rateDen, const std::vector<std::vector<std::uint8_t>>& packets,
                  std::string* error) {
    auto fail = [&](const std::string& msg) {
        if (error != nullptr) *error = msg;
        return false;
    };
    if (packets.size() > 0xffffffffu) return fail("too many packets for the IVF frame count");
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return fail("cannot open output file: " + path);
    std::uint8_t hdr[kStreamHeaderSize];
    ivfStreamHeader(hdr, width, height, rateNum, rateDen, (std::uint32_t)packets.size());
    out.write(reinterpret_cast<const char*>(hdr), (std::streamsize)kStreamHeaderSize);
    for (std::size_t i = 0; i < packets.size(); ++i) {
        std::uint8_t fh[kFrameHeaderSize];
        if (packets[i].size() > 0xffffffffu) return fail("packet larger than 2^32-1 bytes");
        ivfFrameHeader(fh, (std::uint32_t)packets[i].size(), (std::uint64_t)i);
        out.write(reinterpret_cast<const char*>(fh), (std::streamsize)kFrameHeaderSize);
        out.write(reinterpret_cast<const char*>(packets[i].data()),
                  (std::streamsize)packets[i].size());
    }
    out.flush();
    if (!out) return fail("write failed: " + path);
    return true;
}

}  // namespace cli
