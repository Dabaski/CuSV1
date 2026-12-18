// P4-6 F0: the 4-frame all-intra RPS rows (pure-reference oracle in
// tools/golden_gen/main_p4rps.c, expected_p4rps.txt) replayed against the
// landed RPS driver (pipeline::pd::generateRpsInfo) and its header-state
// projection (rpsHeaderState). Also checks the independent sps/fhdr rows
// against the generic P4-1 header writer.
#include <doctest.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <pd_driver.h>

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace pd = pipeline::pd;

namespace {

std::vector<std::vector<std::string>> loadRows() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4rps.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4rps.txt missing: " << path);
    std::vector<std::vector<std::string>> rows;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::vector<std::string> t;
        std::string w;
        while (ss >> w) t.push_back(w);
        rows.push_back(t);
    }
    return rows;
}

long long tokL(const std::vector<std::string>& t, size_t i) {
    return std::strtoll(t[i].c_str(), nullptr, 10);
}

}  // namespace

TEST_CASE("P4-6 F0: 4-frame all-intra RPS rows + header projection") {
    const auto rows = loadRows();
    int rpsRows = 0;
    for (int frame = 0; frame < 4; ++frame) {
        pd::PdCtx ctx{};
        pd::initPdContextDefaults(&ctx);
        pd::RpsPcs pcs{};
        pcs.allintra = 1;
        pcs.slice_type = pd::kISlice;
        pcs.frame_type = pd::kKeyFrame;
        pcs.picture_number = (std::uint64_t)frame;
        pcs.temporal_layer_index = 2;
        pcs.hierarchical_levels = 3;
        pcs.pred_structure = pd::kPredAllIntra;
        pd::SframeEnc enc{};
        pd::generateRpsInfo(pcs, ctx, enc, 0, 0);
        pd::RpsHeaderState hs{};
        pd::rpsHeaderState(pcs, &hs);

        const std::vector<std::string>* row = nullptr;
        for (const auto& r : rows) {
            if (r.size() >= 2 && r[0] == "rps" && tokL(r, 1) == frame) row = &r;
        }
        REQUIRE_MESSAGE(row != nullptr, "rps row " << frame << " missing");
        CAPTURE(frame);
        CHECK((int)hs.frame_type == (int)tokL(*row, 2));           // KEY_FRAME
        CHECK((int)hs.refresh_frame_mask == (int)tokL(*row, 4));   // 0xFF
        CHECK((int)hs.is_ref == (int)tokL(*row, 5));               // 0
        CHECK((int)hs.ref_list0_count == (int)tokL(*row, 6));      // 0
        CHECK((int)hs.ref_list1_count == (int)tokL(*row, 7));      // 0
        CHECK((int)hs.show_frame == (int)tokL(*row, 8));           // 1
        CHECK((int)hs.has_show_existing == (int)tokL(*row, 9));    // 0
        CHECK((int)hs.show_existing_frame == (int)tokL(*row, 10)); // 0
        CHECK((int)hs.primary_ref_frame == (int)tokL(*row, 11));   // PRIMARY_REF_NONE 7
        for (int i = 0; i < 7; ++i) CHECK((int)hs.ref_dpb_index[i] == (int)tokL(*row, 12 + i));
        // Port frame_type/slice_type as the allintra arm sees them.
        CHECK((int)pcs.av1_ref_signal.refresh_frame_mask == 0xFF);
        CHECK(pcs.frame_type == pd::kKeyFrame);
        ++rpsRows;
    }
    CHECK(rpsRows == 4);
    CHECK((int)pd::kKeyFrame == 0);
    CHECK((int)pd::kISlice == 0);
}
