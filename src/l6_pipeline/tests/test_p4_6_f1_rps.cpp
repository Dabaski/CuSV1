// P4-6 F1: the 4-frame low-delay P RPS rows (pure-oracle model in
// tools/golden_gen/main_p4rps_f1.c, expected_p4rps_f1.txt) replayed against
// the landed RPS driver (pipeline::pd::generateRpsInfo) and its header-state
// projection (rpsHeaderState with frame_end_cdf_update_mode = 1).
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
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4rps_f1.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4rps_f1.txt missing: " << path);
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

TEST_CASE("P4-6 F1: 4-frame low-delay P RPS rows + header projection") {
    const auto rows = loadRows();
    // mrp defaults for set_mrp_ctrl_with_level level 0 (enc_handle.c:3332-3353).
    pd::RpsMrpCtrls mrp{};
    mrp.referencing_scheme = 0;
    mrp.base_ref_list0_count = 1;
    mrp.base_ref_list1_count = 0;
    mrp.non_base_ref_list0_count = 1;
    mrp.non_base_ref_list1_count = 0;
    mrp.ld_reduce_ref_buffs = 0;
    mrp.flat_max_refs = 8;

    pd::PdCtx ctx{};
    pd::initPdContextDefaults(&ctx);
    std::uint64_t dpb[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    int rpsRows = 0;
    for (int frame = 0; frame < 4; ++frame) {
        const std::vector<std::string>* row = nullptr;
        for (const auto& r : rows) {
            if (r.size() >= 20 && r[0] == "rps" && tokL(r, 1) == frame) row = &r;
        }
        REQUIRE_MESSAGE(row != nullptr, "rps row " << frame << " missing");

        for (int s = 0; s < 8; ++s) ctx.dpb_picture_number[s] = dpb[s];
        pd::RpsPcs pcs{};
        pcs.allintra = 0;
        pcs.rtc = 0;
        pcs.mrp = mrp;
        pcs.hierarchical_levels = 0;
        pcs.scs_hierarchical_levels = 0;
        pcs.temporal_layer_index = 0;
        pcs.pred_type = pd::kPredLowDelay;
        pcs.pred_structure = pd::kPredLowDelay;
        pcs.rate_control_mode = 0;  // CQP_OR_CRF
        pcs.picture_number = static_cast<std::uint64_t>(frame);
        pcs.pred_struct_entry_count = 4;
        if (frame == 0) {
            pcs.slice_type = pd::kISlice;
            pcs.frame_type = pd::kKeyFrame;
            pcs.update_type = pd::kKfUpdate;
        } else {
            pcs.slice_type = pd::kPSlice;
            pcs.frame_type = pd::kInterFrame;
            pcs.update_type = pd::kLfUpdate;
        }
        pd::SframeEnc enc{};
        pd::generateRpsInfo(pcs, ctx, enc, 0, 0);
        // Reference default frame_end_cdf_update_mode = 1 (enc_mode_config.c:
        // 2162/2357/2507): I_SLICE primary_ref = PRIMARY_REF_NONE (7);
        // non-I primary_ref = ref_index = 0 for P_SLICE
        // (pic_manager_process.c:803/:862-868); refresh_frame_context =
        // REFRESH_FRAME_CONTEXT_BACKWARD (1).
        pd::RpsHeaderState hs{};
        pd::rpsHeaderState(pcs, &hs, 1);

        CAPTURE(frame);
        CHECK((int)hs.frame_type == (int)tokL(*row, 2));
        CHECK((int)pcs.slice_type == (int)tokL(*row, 3));
        CHECK((int)hs.refresh_frame_mask == (int)tokL(*row, 4));
        CHECK((int)hs.is_ref == (int)tokL(*row, 5));
        CHECK((int)hs.ref_list0_count == (int)tokL(*row, 6));
        CHECK((int)hs.ref_list1_count == (int)tokL(*row, 7));
        CHECK((int)hs.show_frame == (int)tokL(*row, 8));
        CHECK((int)hs.has_show_existing == (int)tokL(*row, 9));
        CHECK((int)hs.show_existing_frame == (int)tokL(*row, 10));
        CHECK((int)hs.primary_ref_frame == (int)tokL(*row, 11));
        CHECK((int)hs.refresh_frame_context == (int)tokL(*row, 12));
        for (int i = 0; i < 7; ++i) CHECK((int)hs.ref_dpb_index[i] == (int)tokL(*row, 13 + i));
        ++rpsRows;

        // The reference stores the refreshed picture numbers into the DPB
        // slots after the frame's RPS is generated.
        for (int s = 0; s < 8; ++s)
            if (pcs.av1_ref_signal.refresh_frame_mask & (1 << s))
                dpb[s] = static_cast<std::uint64_t>(frame);
    }
    CHECK(rpsRows == 4);
    // Named constants the rows encode.
    CHECK((int)pd::kPredLowDelay == 1);
    CHECK((int)pd::kKeyFrame == 0);
    CHECK((int)pd::kInterFrame == 1);
    CHECK((int)pd::kISlice == 0);
    CHECK((int)pd::kPSlice == 1);
}
