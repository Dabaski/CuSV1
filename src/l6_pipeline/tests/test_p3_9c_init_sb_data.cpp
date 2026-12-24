// P3-9c tests: svt_aom_init_sb_data (product_coding_loop.c:10652-10699),
// the SB-init call the reference runs once per SB. The dispatch is the
// pd_pass / skip_intra / lpd1_level ladder over the landed
// updateNeighbourArrays(Pd0) walls; the reference body also pads the 16-bit
// input pic (pad_hbd_pictures, :10031-:10112) for the hbd/10bit-bypass arms -
// parked in the port (the hbd surface is P4-10) and named here.
#include <doctest.h>
#include <cstdint>

#include <md_core.h>

namespace mdc = pipeline::mdc;

namespace {

pipeline::NeighborArrayUnit kNa;

void fillNas(pipeline::MdPcs& nas) {
    nas.mdleaf_partition_na[1] = &kNa;
    nas.md_luma_recon_na[1] = &kNa;
    nas.md_cb_recon_na[1] = &kNa;
    nas.md_cr_recon_na[1] = &kNa;
    nas.md_luma_recon_na_16bit[1] = &kNa;
    nas.md_cb_recon_na_16bit[1] = &kNa;
    nas.md_cr_recon_na_16bit[1] = &kNa;
    nas.md_y_dcs_na[1] = &kNa;
    nas.md_txfm_context_array[1] = &kNa;
}

}  // namespace

TEST_CASE("P3-9c initSbData PD_PASS_0: pd0 arm selects recon_neigh_y and resets the SB state") {
    pipeline::MdPcs nas{};
    fillNas(nas);
    mdc::FlCtx ctx{};
    ctx.tile_index = 1;
    ctx.pd_pass = 0;              // PD_PASS_0
    ctx.skip_intra = 0;
    ctx.indUvAvail = 7;         // pre-set: must be cleared
    ctx.params_status = 5;
    ctx.copied_neigh_arrays = 9;
    ctx.coded_area_sb = 12345;
    ctx.coded_area_sb_uv = 12345;
    ctx.tx_depth = 3;
    ctx.txb_itr = 11;
    ctx.txb_1d_offset = 123;
    ctx.lumaTxbSkipContext = 42;
    ctx.lumaDcSignContext = 43;
    ctx.rateEstPd0FastCoeffEstLevel = 6;

    mdc::initSbData(&ctx, nas);

    CHECK(ctx.reconNeighY == &kNa);          // the pd0 wall's writes
    CHECK(ctx.leafPartitionNa == nullptr);   // untouched by the pd0 arm
    CHECK(ctx.coded_area_sb == 0);
    CHECK(ctx.coded_area_sb_uv == 0);
    CHECK(ctx.params_status == 0);
    CHECK(ctx.copied_neigh_arrays == 0);
    CHECK(ctx.tx_depth == 0);
    CHECK(ctx.txb_itr == 0);
    CHECK(ctx.txb_1d_offset == 0);
    CHECK(ctx.lumaTxbSkipContext == 0);
    CHECK(ctx.lumaDcSignContext == 0);
    CHECK(ctx.indUvAvail == 0);
    CHECK(ctx.mds_do_rdoq == 1);
    CHECK(ctx.mds_do_spatial_sse == 0);
    CHECK(ctx.mds_fast_coeff_est_level == 6);  // the pd0 fast coeff est level
}

TEST_CASE("P3-9c initSbData PD_PASS_0 + skip_intra: the pd0 arm is not selected") {
    pipeline::MdPcs nas{};
    fillNas(nas);
    mdc::FlCtx ctx{};
    ctx.tile_index = 1;
    ctx.pd_pass = 0;
    ctx.skip_intra = 1;
    ctx.indUvAvail = 3;
    mdc::initSbData(&ctx, nas);

    CHECK(ctx.reconNeighY == nullptr);   // skip_intra gates the pd0 wall
    CHECK(ctx.indUvAvail == 0);        // still cleared
    CHECK(ctx.mds_do_rdoq == 1);
    CHECK(ctx.mds_fast_coeff_est_level == 0);  // rateEstPd0FastCoeffEstLevel untouched
}

TEST_CASE("P3-9c initSbData PD_PASS_1 + LPD1: the full NA set and the packed tx writes") {
    pipeline::MdPcs nas{};
    fillNas(nas);
    mdc::FlCtx ctx{};
    ctx.tile_index = 1;
    ctx.pd_pass = 1;              // PD_PASS_1
    ctx.lpd1_pd1_level = 3;       // a light-PD1 level (> REGULAR_PD1)
    ctx.indUvAvail = 4;
    ctx.tx_depth = 2;
    ctx.lumaTxbSkipContext = 12;
    ctx.cbTxbSkipContext = 13;
    ctx.crDcSignContext = 14;
    mdc::initSbData(&ctx, nas);

    CHECK(ctx.leafPartitionNa == &kNa);  // the full updateNeighbourArrays arm
    CHECK(ctx.indUvAvail == 0);
    CHECK(ctx.tx_depth == 0);
    CHECK(ctx.cbTxbSkipContext == 0);
    CHECK(ctx.crDcSignContext == 0);
    CHECK(ctx.lumaTxbSkipContext == 0);
}

TEST_CASE("P3-9c initSbData PD_PASS_1 + regular PD1: neighbour arrays selected, tx state untouched") {
    pipeline::MdPcs nas{};
    fillNas(nas);
    mdc::FlCtx ctx{};
    ctx.tile_index = 1;
    ctx.pd_pass = 1;
    ctx.lpd1_pd1_level = -1;      // REGULAR_PD1
    ctx.tx_depth = 2;
    ctx.indUvAvail = 1;
    mdc::initSbData(&ctx, nas);

    CHECK(ctx.leafPartitionNa == &kNa);
    CHECK(ctx.tx_depth == 2);     // regular-PD1 path: no tx resets
    CHECK(ctx.indUvAvail == 1); // not cleared by either arm
}
