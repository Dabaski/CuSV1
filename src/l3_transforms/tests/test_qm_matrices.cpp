#include <doctest.h>
#include <cstdint>
#include <fstream>
#include <regex>
#include <string>
#include <vector>

#include "qm_matrices.h"

// W28 q_matrices.h COVERAGE-TABLE tests. The landed tables
// (transforms::qm::wtMatrixRef, and in a later slice iwtMatrixRef) are
// MECHANICALLY extracted from the pinned vendored reference - zero
// hand-typed values - and the tests RE-PARSE the reference file at runtime
// (via REPO_ROOT, the RC1/QH1 pattern) and diff-verify entry-for-entry
// against it. The paired-metric caveat applies and is stated in the
// register: this wave moves the coverage number by transcription, not by
// algorithm.
//
// Reference anatomy (third_party/SVT-AV1/Source/Lib/Codec/q_matrices.h):
//   QM_TOTAL_SIZE = 3344 (:22); NUM_QM_LEVELS = 16 (definitions.h:1649-1650);
//   QmVal = uint8_t (definitions.h:987). The tables are
//   [NUM_QM_LEVELS][2][QM_TOTAL_SIZE]: level-major, then plane
//   (0 = Luma, 1 = Chroma, the `c >= 1` face of svt_av1_qm_init,
//   md_config_process.c:234-235), then the 14 tx-size blocks in the
//   reference's own marker order
//   (4x4 8x8 16x16 32x32 4x8 8x4 8x16 16x8 16x32 32x16 4x16 16x4 8x32 32x8),
//   whose w*h values sum to exactly QM_TOTAL_SIZE.

namespace qmtest {

std::string refText(const char* rel) {
    std::ifstream f(std::string(REPO_ROOT "/") + rel, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), rel);
    return std::string((std::istreambuf_iterator<char>(f)),
                       std::istreambuf_iterator<char>());
}

// Remove every /* ... */ comment so number extraction sees only values.
std::string stripComments(const std::string& s) {
    std::string out = s;
    std::size_t pos = 0;
    while ((pos = out.find("/*", pos)) != std::string::npos) {
        const std::size_t end = out.find("*/", pos + 2);
        REQUIRE_MESSAGE(end != std::string::npos, "unterminated comment");
        out.erase(pos, end - pos + 2);
    }
    return out;
}

// Locate decl, take the body up to the matching "};", strip comments, and
// extract every integer in order. expected guards the count (a wrong span
// boundary or a comment-leak changes the count).
std::vector<int> tableNumbers(const std::string& text, const std::string& decl,
                              std::int32_t expected) {
    const std::size_t at = text.find(decl);
    REQUIRE_MESSAGE(at != std::string::npos, decl);
    const std::size_t start = at + decl.size();
    const std::size_t end = text.find("};", start);
    REQUIRE(end != std::string::npos);
    const std::string body = stripComments(text.substr(start, end - start));
    std::vector<int> ref;
    std::regex numRe(R"(\d+)");
    for (auto n = std::regex_iterator<std::string::const_iterator>(
             body.begin(), body.end(), numRe);
         n != std::regex_iterator<std::string::const_iterator>(); ++n) {
        ref.push_back(std::atoi(n->str().c_str()));
    }
    REQUIRE((int)ref.size() == expected);
    return ref;
}

// Parse the "/* Size WxH */" markers inside the reference body (before
// comment stripping) and return the per-block element counts in order.
std::vector<int> markerBlockCounts(const std::string& text,
                                   const std::string& decl) {
    const std::size_t at = text.find(decl);
    REQUIRE_MESSAGE(at != std::string::npos, decl);
    const std::size_t start = at + decl.size();
    const std::size_t end = text.find("};", start);
    REQUIRE(end != std::string::npos);
    const std::string body = text.substr(start, end - start);
    std::vector<int> counts;
    std::regex markerRe(R"(/\*\s*Size\s+(\d+)x(\d+)\s*\*/)");
    for (auto m = std::sregex_iterator(body.begin(), body.end(), markerRe);
         m != std::sregex_iterator(); ++m) {
        const int w = std::atoi((*m)[1].str().c_str());
        const int h = std::atoi((*m)[2].str().c_str());
        counts.push_back(w * h);
    }
    return counts;
}

}  // namespace qmtest

TEST_CASE("qm constants match the reference defines") {
    CHECK(transforms::qm::kQmTotalSize == 3344);  // QM_TOTAL_SIZE q_matrices.h:22
    CHECK(transforms::qm::kNumQmLevels == 16);    // 1 << QM_LEVEL_BITS definitions.h:1649-1650
}

TEST_CASE("qm wt_matrix_ref layout: 14 size blocks sum to QM_TOTAL_SIZE per plane") {
    const std::string text =
        qmtest::refText("/third_party/SVT-AV1/Source/Lib/Codec/q_matrices.h");
    const char* decl = "static const QmVal wt_matrix_ref[NUM_QM_LEVELS][2][QM_TOTAL_SIZE] = {";
    const std::vector<int> counts = qmtest::markerBlockCounts(text, decl);
    // The body spans all NUM_QM_LEVELS x 2 planes, each carrying the same 14
    // explicit sizes (4x4..32x8); the 64x64-family sizes are re-mapped by
    // av1_get_adjusted_tx_size (common_utils.h:100-113) and reuse blocks
    // (svt_av1_qm_init, md_config_process.c:229-231). So the marker list is
    // 16 x 2 x 14 = 448 markers, grouped per (level, plane).
    REQUIRE(counts.size() == 448);
    for (int block = 0; block < 32; ++block) {
        int sum = 0;
        for (int i = 0; i < 14; ++i) sum += counts[block * 14 + i];
        CHECK(sum == transforms::qm::kQmTotalSize);
    }
    // Every (level, plane) block starts with the same 14 sizes in the same
    // order (4x4 8x8 16x16 32x32 4x8 8x4 8x16 16x8 16x32 32x16 4x16 16x4
    // 8x32 32x8) - the reference block layout is identical across blocks.
    for (int block = 1; block < 32; ++block) {
        for (int i = 0; i < 14; ++i) CHECK(counts[block * 14 + i] == counts[i]);
    }
}

TEST_CASE("qm wt_matrix_ref matches q_matrices.h entry-for-entry") {
    const std::string text =
        qmtest::refText("/third_party/SVT-AV1/Source/Lib/Codec/q_matrices.h");
    const char* decl = "static const QmVal wt_matrix_ref[NUM_QM_LEVELS][2][QM_TOTAL_SIZE] = {";
    const std::vector<int> ref = qmtest::tableNumbers(
        text, decl, transforms::qm::kNumQmLevels * 2 * transforms::qm::kQmTotalSize);
    // ref is level-major then plane-major over 3344 positions - the landing's
    // own layout. Every entry must match the reference verbatim.
    int mismatches = 0;
    for (int q = 0; q < transforms::qm::kNumQmLevels; ++q) {
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < transforms::qm::kQmTotalSize; ++i) {
                const std::int32_t got = transforms::qm::wtMatrixRef[q][c][i];
                if (got != ref[q * 2 * transforms::qm::kQmTotalSize + c *
                                    transforms::qm::kQmTotalSize + i]) {
                    ++mismatches;
                }
            }
        }
    }
    CHECK(mismatches == 0);
}

TEST_CASE("qm iwt_matrix_ref matches q_matrices.h entry-for-entry") {
    const std::string text =
        qmtest::refText("/third_party/SVT-AV1/Source/Lib/Codec/q_matrices.h");
    const char* decl = "static const QmVal iwt_matrix_ref[NUM_QM_LEVELS][2][QM_TOTAL_SIZE] = {";
    const std::vector<int> ref = qmtest::tableNumbers(
        text, decl, transforms::qm::kNumQmLevels * 2 * transforms::qm::kQmTotalSize);
    int mismatches = 0;
    for (int q = 0; q < transforms::qm::kNumQmLevels; ++q) {
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < transforms::qm::kQmTotalSize; ++i) {
                const std::int32_t got = transforms::qm::iwtMatrixRef[q][c][i];
                if (got != ref[q * 2 * transforms::qm::kQmTotalSize + c *
                                    transforms::qm::kQmTotalSize + i]) {
                    ++mismatches;
                }
            }
        }
    }
    CHECK(mismatches == 0);
}

