// P3-5: compiled-SVT replay for svt_aom_product_full_mode_decision
// (mode_decision.c:3882-4132) + the av1_drl_ctx helper rows.
//
// Oracle: tools/golden_gen/expected_p3rd.txt Section 12 tags full_md_drl (12
// rows: av1_drl_ctx over four 4-entry ref_mv_stack weight fixtures x refIdx
// 0..2, including the REF_CAT_LEVEL 640 boundary stacks) and full_md (19 rows,
// each carrying its own 78 input columns and 66
// output columns; see main_p3rd.c emit_full_md for the column order). The
// replay builds the candidate buffers from the row inputs, calls
// pipeline::productFullModeDecision, and compares every output column.
//
// The full-RD inputs (full_cost / total_rate / full_dist / eob / quant_dc /
// tx types / has_coeff bits) are the P3-4 full_loop_core outputs by contract;
// P3-5's rows feed them directly so the selector + block-signal commit is
// isolated from the full-loop arithmetic (pinned by test_p3_4_full_loop).
// The SSIM selector, palette copy, bypass_encdec coeff copy and compound
// av1_ref_frame_type arms are named gates (assert), exercised only through
// the pd_pass=0 compound row (no av1_ref_frame_type read).
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <entropy.h>

#pragma warning(push)
#pragma warning(disable : 4005)
#include "full_mode_decision.h"
#include "md_core.h"
#pragma warning(pop)

#include <md_slices2.h>

using namespace l16_rdo;

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

using namespace l16_rdo;

struct Rows {
    std::map<std::string, std::vector<std::vector<long long>>> byTag;
    bool load(const std::string& path) {
        std::ifstream in(path);
        if (!in) return false;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::istringstream ss(line);
            std::string tag;
            ss >> tag;
            std::vector<long long> v;
            long long x;
            while (ss >> x) v.push_back(x);
            byTag[tag].push_back(std::move(v));
        }
        return true;
    }
};

Rows gRows;
bool gRowsLoaded = [] {
    gRows.load(std::string(REPO_ROOT) + "/tools/golden_gen/expected_p3rd.txt");
    return true;
}();

constexpr int kInputs = 78;
constexpr int kCols = 144;

}  // namespace

// ===========================================================================
// 1. full_md_drl: av1_drl_ctx over the two 4-entry weight stacks.
// ===========================================================================
TEST_CASE("P3-5 full_md_drl replay: av1DrlCtx weight thresholds") {
    const auto& rows = gRows.byTag["full_md_drl"];
    REQUIRE(rows.size() == 12);
    for (const auto& r : rows) {
        CandidateMv stack[4];
        std::memset(stack, 0, sizeof(stack));
        for (int i = 0; i < 4; ++i) stack[i].weight = static_cast<std::int32_t>(r[1 + i]);
        const std::uint8_t got = av1DrlCtx(stack, static_cast<std::int32_t>(r[5]));
        CHECK(static_cast<long long>(got) == r[6]);
    }
}

// ===========================================================================
// 2. full_md: product_full_mode_decision replay (19 rows).
// ===========================================================================
TEST_CASE("P3-5 full_md replay: product_full_mode_decision selector + block commit") {
    const auto& rows = gRows.byTag["full_md"];
    REQUIRE(rows.size() == 19);
    for (std::size_t ci = 0; ci < rows.size(); ++ci) {
        const auto& r = rows[ci];
        REQUIRE(r.size() == kCols);
        int k = 0;
        auto nxt = [&]() -> long long { return r[k++]; };
        auto nxt_i = [&]() -> int { return static_cast<int>(r[k++]); };
        const int cs = nxt_i();
        int candMode[3], candRf0[3], candRf1[3];
        for (int i = 0; i < 3; ++i) candMode[i] = nxt_i();
        for (int i = 0; i < 3; ++i) candRf0[i] = nxt_i();
        for (int i = 0; i < 3; ++i) candRf1[i] = nxt_i();
        const int uvMode = nxt_i();
        const std::uint32_t mv0 = static_cast<std::uint32_t>(nxt());
        const std::uint32_t mv1 = static_cast<std::uint32_t>(nxt());
        const std::uint32_t pred0 = static_cast<std::uint32_t>(nxt());
        const std::uint32_t pred1 = static_cast<std::uint32_t>(nxt());
        const int interp = nxt_i();
        const int motion = nxt_i();
        const int angle0 = nxt_i();
        const int angle1 = nxt_i();
        const int filterIntra = nxt_i();
        const int txDepth = nxt_i();
        const int isIi = nxt_i();
        const int useWedge = nxt_i();
        const int wIdx = nxt_i();
        const int wSign = nxt_i();
        const int compGroup = nxt_i();
        const int compIdx = nxt_i();
        const int interType = nxt_i();
        const int maskType = nxt_i();
        const int skipAllowed = nxt_i();
        const int candSkip = nxt_i();
        const int hasCoeff = nxt_i();
        const int yHas = nxt_i();
        const int uHas = nxt_i();
        const int vHas = nxt_i();
        const int drlIndex = nxt_i();
        const int tx0 = nxt_i();
        const int txuv = nxt_i();
        const int eob0 = nxt_i();
        const int qdc0 = nxt_i();
        const int cntNz = nxt_i();
        const int wm0t = nxt_i();
        const int wm1t = nxt_i();
        int wm0[6], wm1[6];
        for (int i = 0; i < 6; ++i) wm0[i] = nxt_i();
        for (int i = 0; i < 6; ++i) wm1[i] = nxt_i();
        const int n = nxt_i();
        std::uint64_t cost[3], rate[3], dist[3];
        for (int i = 0; i < 3; ++i) cost[i] = static_cast<std::uint64_t>(nxt());
        for (int i = 0; i < 3; ++i) rate[i] = static_cast<std::uint64_t>(nxt());
        for (int i = 0; i < 3; ++i) dist[i] = static_cast<std::uint64_t>(nxt());
        const int pdPass = nxt_i();
        const int fixedPart = nxt_i();
        const int noise = nxt_i();
        const int qp = nxt_i();
        const int unipred = nxt_i();
        const int palLevel = nxt_i();
        const int palInfo = nxt_i();
        const int stage3 = nxt_i();
        const int refCount = nxt_i();
        int stackW[4];
        for (int i = 0; i < 4; ++i) stackW[i] = nxt_i();
        REQUIRE(k == kInputs);

        pipeline::mdc::FlCtx ctx{};
        ctx.geom.bsize = static_cast<entropy::BlockSize>(entropy::BLOCK_32X32);
        ctx.geom.bwidth = 32;
        ctx.geom.bheight = 32;
        ctx.geom.bwidth_uv = 16;
        ctx.geom.bheight_uv = 16;
        ctx.geom.sq_size = 32;
        ctx.pd_pass = static_cast<std::uint8_t>(pdPass);
        ctx.fixed_partition = static_cast<std::uint8_t>(fixedPart);
        ctx.bypass_encdec = 0;
        ctx.tuneSsimLevel = 0;
        ctx.hbd_md = 0;

        pipeline::mdc::MdCand cand[3]{};
        pipeline::mdc::MdCandBf bf[3]{};
        std::uint64_t costs[3] = {};
        std::uint64_t ssims[3] = {};
        std::uint16_t palDummy[3 * 16] = {};
        for (int i = 0; i < n; ++i) {
            cand[i].mode = static_cast<PredictionMode>(candMode[i]);
            cand[i].ref_frame[0] = candRf0[i];
            cand[i].ref_frame[1] = candRf1[i];
            cand[i].uv_mode = static_cast<std::uint8_t>(uvMode);
            cand[i].mv_as_int[0] = mv0;
            cand[i].mv_as_int[1] = mv1;
            cand[i].pred_mv_as_int[0] = pred0;
            cand[i].pred_mv_as_int[1] = pred1;
            cand[i].interp_filters = static_cast<std::uint32_t>(interp);
            cand[i].motion_mode = static_cast<std::uint8_t>(motion);
            cand[i].angle_delta_y = static_cast<std::int8_t>(angle0);
            cand[i].angle_delta_uv = static_cast<std::int8_t>(angle1);
            cand[i].filter_intra_mode = static_cast<std::uint8_t>(filterIntra);
            cand[i].tx_depth = static_cast<std::uint8_t>(txDepth);
            cand[i].is_interintra_used = static_cast<std::uint8_t>(isIi);
            cand[i].use_wedge_interintra = static_cast<std::uint8_t>(useWedge);
            cand[i].interintra_wedge_index = static_cast<std::uint8_t>(wIdx);
            cand[i].wedge_sign = static_cast<std::uint8_t>(wSign);
            cand[i].comp_group_idx = static_cast<std::uint8_t>(compGroup);
            cand[i].compound_idx = static_cast<std::uint8_t>(compIdx);
            cand[i].interinter_type = static_cast<std::uint8_t>(interType);
            cand[i].mask_type = static_cast<std::uint8_t>(maskType);
            cand[i].skip_mode_allowed = static_cast<std::uint8_t>(skipAllowed);
            cand[i].skip_mode = static_cast<std::uint8_t>(candSkip);
            cand[i].drl_index = static_cast<std::uint8_t>(drlIndex);
            cand[i].transform_type_uv = static_cast<std::uint8_t>(txuv);
            cand[i].palette_size[0] = 0;
            cand[i].palette_size[1] = 0;
            cand[i].palette_colors = palInfo ? palDummy : nullptr;
            cand[i].wm_params[0].wmtype = wm0t;
            cand[i].wm_params[1].wmtype = wm1t;
            for (int m = 0; m < 6; ++m) {
                cand[i].wm_params[0].wmmat[m] = wm0[m];
                cand[i].wm_params[1].wmmat[m] = wm1[m];
            }
            bf[i].cand = &cand[i];
            costs[i] = cost[i];
            ssims[i] = cost[i];
            bf[i].full_cost = &costs[i];
            bf[i].full_cost_ssim = &ssims[i];
            bf[i].total_rate = rate[i];
            bf[i].full_dist = dist[i];
            bf[i].block_has_coeff = static_cast<std::uint8_t>(hasCoeff);
            bf[i].cnt_nz_coeff = static_cast<std::uint16_t>(cntNz);
            bf[i].y_has_coeff = static_cast<std::uint16_t>(yHas);
            bf[i].u_has_coeff = static_cast<std::uint8_t>(uHas);
            bf[i].v_has_coeff = static_cast<std::uint8_t>(vHas);
            bf[i].eob_y[0] = static_cast<std::uint16_t>(eob0);
            bf[i].quant_dc_y[0] = static_cast<std::uint8_t>(qdc0);
            bf[i].transform_type[0] = static_cast<std::uint8_t>(tx0);
            bf[i].transform_type_uv = static_cast<std::uint8_t>(txuv);
        }

        CandidateMv stack[4];
        std::memset(stack, 0, sizeof(stack));
        for (int i = 0; i < 4; ++i) stack[i].weight = stackW[i];
        std::uint8_t refCountArr[MODE_CTX_REF_FRAMES_MV] = {};
        std::int16_t imcArr[MODE_CTX_REF_FRAMES_MV] = {};
        refCountArr[1] = static_cast<std::uint8_t>(refCount);
        imcArr[1] = 77;
        imcArr[2] = 88;

        pipeline::FullMdEnv env{};
        env.stage3TotalCount = static_cast<std::uint32_t>(stage3);
        env.sharpnessUnipredBias = static_cast<std::uint8_t>(unipred);
        env.isNoiseLevel = static_cast<std::uint8_t>(noise);
        env.pictureQp = static_cast<std::uint8_t>(qp);
        env.mdPaletteLevel = static_cast<std::uint8_t>(palLevel);
        env.interpolationFilter = 0;
        env.fullSbLambdaMd[0] = 33847;
        env.fullSbLambdaMd[1] = 33847;
        env.refMvStack[1] = stack;
        env.refMvCount = refCountArr;
        env.interModeCtx = imcArr;

        pipeline::mdc::MdCandBf* ptrs[3] = {&bf[0], &bf[1], &bf[2]};
        std::uint32_t best[3] = {0, 1, 2};
        pipeline::FullMdBlk out{};
        const std::uint32_t chosen =
            pipeline::productFullModeDecision(&ctx, ptrs, static_cast<std::uint32_t>(n), best, env, &out);

        auto chk = [&](int col, long long got) {
            if (got != r[col]) {
                MESSAGE("case " << cs << " col " << col << " got " << got << " want " << r[col]);
            }
            CHECK(got == r[col]);
        };
        CHECK(static_cast<long long>(chosen) == r[78]);
        chk(78, static_cast<long long>(chosen));
        chk(79, static_cast<long long>(out.blk.total_rate));
        chk(80, static_cast<long long>(out.cost));
        chk(81, static_cast<long long>(out.full_dist));
        chk(82, static_cast<long long>(out.blk.block_mi.mode));
        chk(83, static_cast<long long>(out.blk.block_mi.uv_mode));
        chk(84, static_cast<long long>(out.blk.block_mi.ref_frame[0]));
        chk(85, static_cast<long long>(out.blk.block_mi.ref_frame[1]));
        chk(86, static_cast<long long>(out.blk.block_mi.mv[0][0]));
        chk(87, static_cast<long long>(out.blk.block_mi.mv[0][1]));
        chk(88, static_cast<long long>(out.blk.block_mi.mv[1][0]));
        chk(89, static_cast<long long>(out.blk.block_mi.mv[1][1]));
        chk(90, static_cast<long long>(static_cast<std::uint32_t>(out.blk.predmv[0].as_int)));
        chk(91, static_cast<long long>(static_cast<std::uint32_t>(out.blk.predmv[1].as_int)));
        chk(92, static_cast<long long>(out.blk.block_mi.interp_filters));
        chk(93, static_cast<long long>(out.blk.block_mi.motion_mode));
        chk(94, static_cast<long long>(out.blk.block_mi.angle_delta[0]));
        chk(95, static_cast<long long>(out.blk.block_mi.angle_delta[1]));
        chk(96, static_cast<long long>(out.blk.block_mi.filter_intra_mode));
        chk(97, static_cast<long long>(out.blk.block_mi.tx_depth));
        chk(98, static_cast<long long>(out.blk.block_mi.is_interintra_used));
        chk(99, static_cast<long long>(out.blk.block_mi.use_wedge_interintra));
        chk(100, static_cast<long long>(out.blk.block_mi.interintra_wedge_index));
        chk(101, static_cast<long long>(out.blk.block_mi.wedge_sign));
        chk(102, static_cast<long long>(out.blk.block_mi.comp_group_idx));
        chk(103, static_cast<long long>(out.blk.block_mi.compound_idx));
        chk(104, static_cast<long long>(out.blk.block_mi.interinter_type));
        chk(105, static_cast<long long>(out.blk.block_mi.mask_type));
        chk(106, static_cast<long long>(out.blk.block_mi.skip));
        chk(107, static_cast<long long>(out.blk.block_mi.skip_mode));
        chk(108, static_cast<long long>(out.blk.block_mi.use_intrabc));
        chk(109, static_cast<long long>(out.blk.block_has_coeff));
        chk(110, static_cast<long long>(out.blk.y_has_coeff));
        chk(111, static_cast<long long>(out.blk.u_has_coeff));
        chk(112, static_cast<long long>(out.blk.v_has_coeff));
        chk(113, static_cast<long long>(bf[chosen].y_has_coeff));
        chk(114, static_cast<long long>(bf[chosen].u_has_coeff));
        chk(115, static_cast<long long>(bf[chosen].v_has_coeff));
        chk(116, static_cast<long long>(out.blk.drl_index));
        chk(117, static_cast<long long>(out.blk.drl_ctx[0]));
        chk(118, static_cast<long long>(out.blk.drl_ctx[1]));
        chk(119, static_cast<long long>(out.blk.drl_ctx_near[0]));
        chk(120, static_cast<long long>(out.blk.drl_ctx_near[1]));
        chk(121, static_cast<long long>(out.blk.inter_mode_ctx));
        chk(122, static_cast<long long>(out.blk.palette_size[0]));
        chk(123, static_cast<long long>(out.blk.palette_size[1]));
        chk(124, static_cast<long long>(out.blk.tx_type[0]));
        chk(125, static_cast<long long>(out.blk.tx_type_uv));
        chk(126, static_cast<long long>(out.blk.eob.y[0]));
        chk(127, static_cast<long long>(out.blk.quant_dc.y[0]));
        chk(128, static_cast<long long>(out.blk.cnt_nz_coeff));
        chk(129, static_cast<long long>(out.blk.wm[0].wmtype));
        for (int i = 0; i < 6; ++i) chk(130 + i, static_cast<long long>(out.blk.wm[0].wmmat[i]));
        chk(136, static_cast<long long>(out.blk.wm[1].wmtype));
        for (int i = 0; i < 6; ++i) chk(137 + i, static_cast<long long>(out.blk.wm[1].wmmat[i]));
        chk(143, static_cast<long long>(cand[chosen].skip_mode_allowed));
    }
}
