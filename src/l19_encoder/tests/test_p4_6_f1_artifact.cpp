// P4-6 F1: the 4-frame low-delay P stream (task-74).
// Three-way / structural identity:
//   (1) l19_encoder::encodeF1FourFrame TU == committed
//       src/l8_bitstream/tests/goldens/structural_f1_4frame.obu;
//   (2) the four per-frame recons == committed f1_4frame_recon.raw
//       (24,576 B = 4 x 6,144 B);
//   (3) the stream is 4 self-contained TUs: frame 0 = TD + SPS + OBU_FRAME
//       with the expected_p4rps_f1 khdr row; frames 1..3 = TD + OBU_FRAME with
//       the expected_p4rps_f1 ihdr rows (refresh masks 0x02/0x04/0x01,
//       primary_ref 0, refs last slot 0/1/2, refresh_frame_context BACKWARD);
//   (4) the searched decision/cost pins (dec rows) match the full-RD driver;
//       frame 1's search is the artifact-A cell (chosen 1 NEWMV mv(4,-32),
//       fullCost 90,703,390, fullDist 680,224, totalRate 54,982 from
//       dtrace9 row 0) and its recon equals the committed
//       inter_search64_recon.raw (decode-side A frame 1);
//   (5) frame 0's recon equals the committed F0 frame-0 recon (first 6,144 B
//       of f0_4frame_recon.raw): the same keyframe walk, only the header's
//       refresh_frame_context bit differs.
#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <pixels.h>
#include <forced_inter_driver.h>

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

bool readFileBytes(const std::string& relPath, std::vector<unsigned char>* out) {
    const std::string path = std::string(REPO_ROOT) + "/" + relPath;
    FILE* fp = nullptr;
    fopen_s(&fp, path.c_str(), "rb");
    if (fp == nullptr) return false;
    fseek(fp, 0, SEEK_END);
    const long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (n <= 0) {
        fclose(fp);
        return false;
    }
    out->assign((size_t)n, 0);
    const size_t rd = fread(out->data(), 1, (size_t)n, fp);
    fclose(fp);
    return rd == (size_t)n;
}

std::vector<unsigned char> parseHex(const std::string& s) {
    std::vector<unsigned char> b;
    std::istringstream ss(s);
    std::string h;
    while (ss >> h) b.push_back((unsigned char)std::strtoul(h.c_str(), nullptr, 16));
    return b;
}

}  // namespace

TEST_CASE("P4-6 F1: 4-frame low-delay P stream - TU == artifact, recon == raw, RPS/header/dec rows") {
    // expected_p4rps_f1 rows.
    std::vector<unsigned char> spsWant, khdrWant, ihdrWant[4];
    std::vector<std::vector<std::string>> rpsRows;
    {
        const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4rps_f1.txt";
        std::ifstream f(path, std::ios::binary);
        REQUIRE_MESSAGE(f.good(), "expected_p4rps_f1.txt missing: " << path);
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty()) continue;
            std::istringstream ss(line);
            std::vector<std::string> t;
            std::string w;
            while (ss >> w) t.push_back(w);
            if (t[0] == "sps") {
                for (size_t i = 2; i < t.size(); ++i) spsWant.push_back((unsigned char)std::strtoul(t[i].c_str(), nullptr, 16));
            } else if (t[0] == "khdr") {
                for (size_t i = 2; i < t.size(); ++i) khdrWant.push_back((unsigned char)std::strtoul(t[i].c_str(), nullptr, 16));
            } else if (t[0] == "ihdr") {
                const int fi = (int)std::strtol(t[1].c_str(), nullptr, 10);
                for (size_t i = 3; i < t.size(); ++i) ihdrWant[fi].push_back((unsigned char)std::strtoul(t[i].c_str(), nullptr, 16));
            } else if (t[0] == "rps") {
                rpsRows.push_back(t);
            }
        }
    }
    REQUIRE(spsWant.size() == 11);
    REQUIRE(khdrWant.size() == 6);
    for (int fi = 1; fi <= 3; ++fi) REQUIRE(ihdrWant[fi].size() == 11);
    REQUIRE(rpsRows.size() == 4);

    std::vector<unsigned char> tu(8u * 4096u, 0), recon(4u * 6144u, 0);
    l19_encoder::F1FrameDecision dec[4];
    std::memset(dec, 0, sizeof(dec));
    const std::uint32_t tuSize = l19_encoder::encodeF1FourFrame(
        tu.data(), (std::uint32_t)tu.size(), recon.data(), (std::uint32_t)recon.size(), dec);
    REQUIRE(tuSize > 0);
    tu.resize(tuSize);
    {
        char* v = nullptr;
        size_t n = 0;
        _dupenv_s(&v, &n, "P4F1_DUMP_OBU");
        if (v != nullptr && n > 1) {
            FILE* fp = nullptr;
            if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
                std::fwrite(tu.data(), 1, tu.size(), fp);
                std::fclose(fp);
            }
        }
        std::free(v);
    }
    {
        char* v = nullptr;
        size_t n = 0;
        _dupenv_s(&v, &n, "P4F1_DUMP_RAW");
        if (v != nullptr && n > 1) {
            FILE* fp = nullptr;
            if (fopen_s(&fp, v, "wb") == 0 && fp != nullptr) {
                std::fwrite(recon.data(), 1, recon.size(), fp);
                std::fclose(fp);
            }
        }
        std::free(v);
    }

    // (1) TU == committed artifact (RED until the artifact is installed).
    std::vector<unsigned char> artifact;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_f1_4frame.obu", &artifact));
    REQUIRE(tu.size() == artifact.size());
    for (std::size_t i = 0; i < artifact.size(); ++i) CHECK((unsigned)tu[i] == (unsigned)artifact[i]);

    // (2) recon == committed raw.
    std::vector<unsigned char> raw;
    REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/f1_4frame_recon.raw", &raw));
    REQUIRE(raw.size() == 4u * 6144u);
    for (std::size_t i = 0; i < raw.size(); ++i) CHECK((unsigned)recon[i] == (unsigned)raw[i]);

    // (5) frame 0 recon == F0 frame-0 recon; (4) frame 1 recon == artifact A
    // frame-1 recon (the same searched leaf / reference / source).
    {
        std::vector<unsigned char> f0raw, araw;
        REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/f0_4frame_recon.raw", &f0raw));
        REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/inter_search64_recon.raw", &araw));
        for (int i = 0; i < 6144; ++i) CHECK((unsigned)recon[i] == (unsigned)f0raw[i]);
        for (int i = 0; i < 6144; ++i) CHECK((unsigned)recon[6144 + i] == (unsigned)araw[i]);
    }

    // (3) Structural parse: 4 TUs; frame 0 = TD + SPS + OBU_FRAME(khdr);
    // frames 1..3 = TD + OBU_FRAME(ihdr fi). The frame headers are the
    // expected_p4rps_f1 rows; the SPS is the expected row.
    std::size_t pos = 0;
    for (int fi = 0; fi < 4; ++fi) {
        CAPTURE(fi);
        REQUIRE(pos + 2 <= tu.size());
        CHECK((int)tu[pos] == 0x12);
        CHECK((int)tu[pos + 1] == 0x00);
        pos += 2;
        if (fi == 0) {
            REQUIRE(pos + spsWant.size() <= tu.size());
            for (std::size_t i = 0; i < spsWant.size(); ++i)
                CHECK((int)tu[pos + i] == (int)spsWant[i]);
            pos += spsWant.size();
        }
        REQUIRE(pos + 1 < tu.size());
        CHECK((int)tu[pos] == 0x32);  // OBU_FRAME, has_size = 1
        pos += 1;
        std::uint32_t payload = 0;
        int shift = 0;
        while (pos < tu.size() && shift < 28) {
            const int byte = (int)tu[pos++];
            payload |= (std::uint32_t)(byte & 0x7f) << shift;
            if ((byte & 0x80) == 0) break;
            shift += 7;
        }
        const std::vector<unsigned char>& hdrWant = fi == 0 ? khdrWant : ihdrWant[fi];
        REQUIRE(payload >= hdrWant.size());
        REQUIRE(pos + payload <= tu.size());
        for (std::size_t i = 0; i < hdrWant.size(); ++i)
            CHECK((int)tu[pos + i] == (int)hdrWant[i]);
        const std::uint32_t tileSize = payload - (std::uint32_t)hdrWant.size();
        CHECK(tileSize > 0);
        pos += payload;
    }
    CHECK(pos == tu.size());

    // (4) decision/cost pins. Measured on the first full-RD run of the F1
    // chain (2026-12-18) and frozen here; frame 1 is the artifact-A cell, so
    // its trace equals dtrace9 row 0 (chosenIndex 1 NEWMV mv(4,-32), fullCost
    // 90,703,390, fullDist 680,224, totalRate 54,982). Frame 2 is the cell
    // that chose txDepth 1 (four 32x32 luma TUs), which forced the single-leaf
    // carried TX_32X32/TX_16X16 emission path; frame 3's decision moved when
    // frame 2's recon became decoder-conformant (recon is frame 3's reference).
    CHECK(dec[0].chosenCost == 0);
    CHECK(dec[1].chosenIndex == 1);
    CHECK(dec[1].chosenCost == 90703390ULL);
    CHECK(dec[1].fullDist == 680224ULL);
    CHECK(dec[1].totalRate == 54982ULL);
    CHECK(dec[1].mode == 16);
    CHECK(dec[1].mvX == 4);
    CHECK(dec[1].mvY == -32);
    CHECK(dec[1].skip == 0);
    CHECK(dec[1].txDepth == 0);
    CHECK(dec[2].chosenIndex == 1);
    CHECK(dec[2].chosenCost == 43329824ULL);
    CHECK(dec[2].fullDist == 261088ULL);
    CHECK(dec[2].totalRate == 149916ULL);
    CHECK(dec[2].mode == 16);
    CHECK(dec[2].mvX == -30);
    CHECK(dec[2].mvY == 32);
    CHECK(dec[2].skip == 0);
    CHECK(dec[2].txDepth == 1);
    CHECK(dec[3].chosenIndex == 1);
    CHECK(dec[3].chosenCost == 31387612ULL);
    CHECK(dec[3].fullDist == 220992ULL);
    CHECK(dec[3].totalRate == 46903ULL);
    CHECK(dec[3].mode == 16);
    CHECK(dec[3].mvX == 2);
    CHECK(dec[3].mvY == -32);
    CHECK(dec[3].skip == 0);
    CHECK(dec[3].txDepth == 0);
}
