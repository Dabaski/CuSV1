#pragma once

#include <cstdint>
#include <string>
#include <vector>

// P4-8: the IVF container writer (port of Source/App/app_output_ivf.c, 50 nb;
// referenced by docs/p4_p5_p6_design_2026-12-17.md section 2.1).
//   32-byte stream header: 'DKIF', version le16 = 0, header size le16 = 32,
//     fourcc le32 = 'AV01' (0x31305641), width le16, height le16, rate le32,
//     scale le32, frame count le32, unused le32 = 0;
//   12-byte frame header: byte count le32, timestamp le64 (the reference
//     writes its ivf_count: low le32 then high le32, app_output_ivf.c:55-64).
// The reference writes the final frame count into the stream header (the
// `length` argument of write_ivf_stream_header); writeIvfFile patches the
// count at close, which produces the same bytes.
namespace cli {

void putLe16(std::uint8_t* dst, std::uint32_t v);
void putLe32(std::uint8_t* dst, std::uint32_t v);
void putLe64(std::uint8_t* dst, std::uint64_t v);

void ivfStreamHeader(std::uint8_t out[32], int width, int height, std::uint32_t rateNum,
                     std::uint32_t rateDen, std::uint32_t frameCount);

void ivfFrameHeader(std::uint8_t out[12], std::uint32_t byteCount, std::uint64_t timestamp);

// Writes the complete .ivf: stream header + one 12-byte frame header + packet
// payload per packet. Returns false and fills *error on a write failure.
bool writeIvfFile(const std::string& path, int width, int height, std::uint32_t rateNum,
                  std::uint32_t rateDen, const std::vector<std::vector<std::uint8_t>>& packets,
                  std::string* error);

}  // namespace cli
