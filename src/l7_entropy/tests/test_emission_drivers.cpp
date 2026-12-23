#include <doctest.h>

#include <cstring>
#include <cstdint>

#include <transform.h>

#include "emission_drivers.h"

// A5 emission-driver token-chain drivers (entropy_coding.c:546-609, :611-717,
// :722-914). Structural assertions: the per-txb walk drives the chain, the
// cursor advances by the txb's pixel extent, and the NA writes land at the
// txb's mi extent. Whole-block TUs (tx_depth 0, 1 txb) and a var-tx row
// (8X8, depth 1, 4 txbs at the canonical 4x4 sub-positions).

namespace {

entropy::AomWriter makeWriter(unsigned char* buf, int buf_bytes) {
    entropy::AomWriter w{};
    w.ec.buf = buf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    (void)buf_bytes;
    return w;
}

}  // namespace

// av1_encode_tx_coef_y (entropy_coding.c:546-609), single 4x4 txb:
// the chain drives writeBlockCoeffs, the cursor advances by tx_width*tx_height
// (4*4 = 16), and the NA write lands at the TU's mi extent with the packed
// cul_level (level 3 -> cul = 3 + 2<<6 = 131).
TEST_CASE("av1_encode_tx_coef_y: single 4x4 txb drives the chain (entropy_coding.c:546-609)") {
    std::int16_t scan[16];
    transforms::defaultScan4x4(scan);

    // 1x16 raster coeff buffer, ONE txb: level 3 at scan position 0.
    std::int32_t coeff[16] = {3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int16_t eob_y[1] = {1};
    entropy::TxOrgEntry tx_org[1] = {{0, 0}};
    entropy::TxType luma_tx_type[1] = {entropy::DCT_DCT};

    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    unsigned char buf[64] = {0};
    auto w = makeWriter(buf, sizeof(buf));

    entropy::DcSignLevelCoeffNa na;
    std::memset(&na, 0xFF, sizeof(na));  // INVALID_NEIGHBOR_DATA

    int coded_area_sb = 0;
    entropy::encodeTxCoefY(&w, &fc, entropy::BLOCK_4X4, 0 /*tx_depth*/, false /*is_inter*/,
                           0 /*blk_org_x*/, 0 /*blk_org_y*/, entropy::DC_PRED /*intraLumaDir*/,
                           entropy::BLOCK_4X4 /*plane_bsize*/, coeff, scan, eob_y,
                           luma_tx_type, tx_org, 1 /*txb_count*/, &na, 1 /*reduced_tx_set*/,
                           0 /*base_q_idx*/, &coded_area_sb);
    entropy::odEcStopEncode(&w);

    // cursor advanced by the 4x4 txb's pixel extent
    CHECK(coded_area_sb == 16);
    // the chain wrote a real stream (the eob==1 fast path emits symbols)
    CHECK(w.pos > 0);
    // NA above/left packed: level 3 -> cul = min(3, 63) + dc-sign(+3) = 3 + 128 = 131
    CHECK(na.above[0] == 131);
    CHECK(na.left[0] == 131);
    // the neighbouring extent is untouched
    CHECK(na.above[1] == 0xFF);
    CHECK(na.left[1] == 0xFF);
}

// av1_encode_tx_coef_y (entropy_coding.c:546-609), 8x8 block, depth 1 ->
// tx_blocks_per_depth[8X8][1] = 4 txbs at the canonical (0,0),(4,0),(0,4),(4,4)
// sub-positions; levels 1..4 per txb so the NA bytes distinguish the writers.
// cursor advances by 4 txbs * 4*4 = 64; NA above[0]=131 (txb 2), above[1]=132
// (txb 3), left[0]=130 (txb 1), left[1]=132 (txb 3).
TEST_CASE("av1_encode_tx_coef_y: the multi-txb walk advances the cursor and writes every extent (entropy_coding.c:546-609)") {
    std::int16_t scan[16];
    transforms::defaultScan4x4(scan);

    // 4 txbs x 16 raster slots
    std::int32_t coeff[64] = {0};
    for (int t = 0; t < 4; ++t) coeff[t * 16] = 1 + t;  // levels 1..4
    std::int16_t eob_y[4] = {1, 1, 1, 1};
    entropy::TxOrgEntry tx_org[4] = {{0, 0}, {4, 0}, {0, 4}, {4, 4}};
    entropy::TxType luma_tx_type[4] = {entropy::DCT_DCT, entropy::DCT_DCT, entropy::DCT_DCT,
                                      entropy::DCT_DCT};

    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    unsigned char buf[128] = {0};
    auto w = makeWriter(buf, sizeof(buf));

    entropy::DcSignLevelCoeffNa na;
    std::memset(&na, 0xFF, sizeof(na));

    int coded_area_sb = 0;
    entropy::encodeTxCoefY(&w, &fc, entropy::BLOCK_8X8, 1 /*tx_depth*/, false /*is_inter*/,
                           0 /*blk_org_x*/, 0 /*blk_org_y*/, entropy::DC_PRED /*intraLumaDir*/,
                           entropy::BLOCK_8X8 /*plane_bsize*/, coeff, scan, eob_y,
                           luma_tx_type, tx_org, 4 /*txb_count*/, &na, 1 /*reduced_tx_set*/,
                           0 /*base_q_idx*/, &coded_area_sb);
    entropy::odEcStopEncode(&w);

    // cursor advanced by 4 txbs x 16 pixels = 64
    CHECK(coded_area_sb == 64);
    CHECK(w.pos > 0);
    // NA writes: txb i lands at mi (org.x>>2, org.y>>2); cul for level L is
    // L + 2<<6 = L + 128. above[0] = txb 2 (level 3 -> 131); left[0] = txb 1
    // (level 2 -> 130); above[1]/left[1] = txb 3 (level 4 -> 132).
    CHECK(na.above[0] == 131);
    CHECK(na.above[1] == 132);
    CHECK(na.left[0] == 130);
    CHECK(na.left[1] == 132);
    // untouched extents
    CHECK(na.above[2] == 0xFF);
    CHECK(na.left[2] == 0xFF);
}

// av1_encode_tx_coef_uv (entropy_coding.c:611-717), has_uv = true at a
// 4x4 block: both cb and cr chains run, each NA write lands on the chroma mi
// extent, and the chroma cursor advances by tx_width_uv*tx_height_uv (16).
TEST_CASE("av1_encode_tx_coef_uv: cb/cr chains drive the chroma NA and cursor (entropy_coding.c:611-717)") {
    std::int16_t scan[16];
    transforms::defaultScan4x4(scan);

    std::int32_t u_buffer[16] = {12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int32_t v_buffer[16] = {5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int16_t eob_u[1] = {1};
    std::int16_t eob_v[1] = {1};
    entropy::TxOrgEntry tx_org[1] = {{0, 0}};

    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    unsigned char buf[128] = {0};
    auto w = makeWriter(buf, sizeof(buf));

    entropy::DcSignLevelCoeffNa cb_na;
    entropy::DcSignLevelCoeffNa cr_na;
    std::memset(&cb_na, 0xFF, sizeof(cb_na));
    std::memset(&cr_na, 0xFF, sizeof(cr_na));

    int coded_area_sb_uv = 0;
    // blk_org = {4, 4} -> mi (1, 1), odd -> has_uv = TRUE for a 4x4 block.
    entropy::encodeTxCoefUv(&w, &fc, entropy::BLOCK_4X4,
                            4 /*blk_org_x*/, 4 /*blk_org_y*/, entropy::DC_PRED /*intraLumaDir*/,
                            u_buffer, v_buffer, scan,
                            eob_u, eob_v, entropy::DCT_DCT /*uv_tx_type*/, tx_org,
                            1 /*txb_count*/, &cb_na, &cr_na, 1 /*reduced_tx_set*/,
                            0 /*base_q_idx*/, &coded_area_sb_uv);
    entropy::odEcStopEncode(&w);

    CHECK(coded_area_sb_uv == 16);  // TX_4X4 chroma: 4*4 px
    CHECK(w.pos > 0);
    // cb level 12 -> cul = 12 + 128 = 140; cr level 5 -> cul = 5 + 128 = 133
    CHECK(cb_na.above[0] == 140);
    CHECK(cb_na.left[0] == 140);
    CHECK(cr_na.above[0] == 133);
    CHECK(cr_na.left[0] == 133);
    // untouched extents
    CHECK(cb_na.above[1] == 0xFF);
    CHECK(cr_na.above[1] == 0xFF);
}

// av1_encode_tx_coef_uv (entropy_coding.c:611-717), has_uv = false at a
// 4x4 block (even mi at even block): the early return swallows the whole
// driver - no symbols, no NA writes, no cursor advance.
TEST_CASE("av1_encode_tx_coef_uv: the !has_uv early return writes nothing (entropy_coding.c:611-717)") {
    std::int16_t scan[16];
    transforms::defaultScan4x4(scan);

    std::int32_t u_buffer[16] = {12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int32_t v_buffer[16] = {5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int16_t eob_u[1] = {1};
    std::int16_t eob_v[1] = {1};
    entropy::TxOrgEntry tx_org[1] = {{0, 0}};

    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    unsigned char buf[64] = {0};
    auto w = makeWriter(buf, sizeof(buf));

    entropy::DcSignLevelCoeffNa cb_na;
    entropy::DcSignLevelCoeffNa cr_na;
    std::memset(&cb_na, 0xFF, sizeof(cb_na));
    std::memset(&cr_na, 0xFF, sizeof(cr_na));

    int coded_area_sb_uv = 0;
    // blk_org = {0, 0} -> mi (0, 0); 4x4 block has bw == bh == 1, no even-side
    // tolerance -> has_uv = FALSE.
    entropy::encodeTxCoefUv(&w, &fc, entropy::BLOCK_4X4,
                            0 /*blk_org_x*/, 0 /*blk_org_y*/, entropy::DC_PRED /*intraLumaDir*/,
                            u_buffer, v_buffer, scan,
                            eob_u, eob_v, entropy::DCT_DCT /*uv_tx_type*/, tx_org,
                            1 /*txb_count*/, &cb_na, &cr_na, 1 /*reduced_tx_set*/,
                            0 /*base_q_idx*/, &coded_area_sb_uv);
    entropy::odEcStopEncode(&w);

    CHECK(coded_area_sb_uv == 0);
    // no chain ran: the NA arrays stay INVALID and nothing was written.
    // (odEcStopEncode's own flush byte is not the driver's contract.)
    CHECK(cb_na.above[0] == 0xFF);
    CHECK(cr_na.above[0] == 0xFF);
    CHECK(cb_na.left[0] == 0xFF);
    CHECK(cr_na.left[0] == 0xFF);
}

// av1_encode_coeff_1d (entropy_coding.c:722-914), tx_depth == 0 free path
// with has_uv = false: the luma chain runs, the cursor advances, nothing
// chroma happens.
TEST_CASE("av1_encode_coeff_1d: tx_depth == 0 free path, has_uv = false (entropy_coding.c:722-914)") {
    std::int16_t scan[16];
    transforms::defaultScan4x4(scan);

    std::int32_t y_buffer[16] = {3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int32_t u_buffer[16] = {12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int32_t v_buffer[16] = {5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int16_t eob_y[1] = {1};
    std::int16_t eob_u[1] = {1};
    std::int16_t eob_v[1] = {1};
    entropy::TxOrgEntry tx_org[1] = {{0, 0}};
    entropy::TxType luma_tx_type[1] = {entropy::DCT_DCT};

    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    unsigned char buf[128] = {0};
    auto w = makeWriter(buf, sizeof(buf));

    entropy::DcSignLevelCoeffNa luma_na;
    entropy::DcSignLevelCoeffNa cb_na;
    entropy::DcSignLevelCoeffNa cr_na;
    std::memset(&luma_na, 0xFF, sizeof(luma_na));
    std::memset(&cb_na, 0xFF, sizeof(cb_na));
    std::memset(&cr_na, 0xFF, sizeof(cr_na));

    int coded_area_sb = 0;
    int coded_area_sb_uv = 0;
    // blk_org = {0, 0}, BLOCK_4X4: has_uv = FALSE (even mi, odd block)
    entropy::encodeCoeff1d(&w, &fc, entropy::BLOCK_4X4, 0 /*tx_depth*/, false /*is_inter*/,
                           0 /*blk_org_x*/, 0 /*blk_org_y*/, entropy::DC_PRED /*intraLumaDir*/,
                           y_buffer, u_buffer, v_buffer, scan, scan, eob_y, eob_u, eob_v,
                           luma_tx_type, entropy::DCT_DCT /*uv_tx_type*/, tx_org,
                           1 /*txb_count*/, &luma_na, &cb_na, &cr_na, 1 /*reduced_tx_set*/,
                           0 /*base_q_idx*/, &coded_area_sb, &coded_area_sb_uv);
    entropy::odEcStopEncode(&w);

    CHECK(coded_area_sb == 16);
    CHECK(coded_area_sb_uv == 0);  // has_uv = false -> chroma untouched
    CHECK(w.pos > 0);
    CHECK(luma_na.above[0] == 131);
    CHECK(cb_na.above[0] == 0xFF);  // no chroma chain
    CHECK(cr_na.above[0] == 0xFF);
}

// av1_encode_coeff_1d (entropy_coding.c:722-914), tx_depth == 0 free path
// with has_uv = TRUE (an even-size block at an even mi): the luma chain walks
// the single 8x8 txb, the cb/cr chains run, and both cursors advance -
// luma by tx_width*tx_height = 64 (TX_8X8), chroma by the 4x4 chroma extent.
TEST_CASE("av1_encode_coeff_1d: tx_depth == 0 free path with has_uv = true (entropy_coding.c:722-914)") {
    std::int16_t scan_y[64];
    transforms::defaultScan8x8(scan_y);
    std::int16_t scan_uv[16];
    transforms::defaultScan4x4(scan_uv);

    std::int32_t y_buffer[64] = {0};
    y_buffer[0] = 1;  // level 1 (one coeff)
    std::int32_t u_buffer[16] = {12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int32_t v_buffer[16] = {5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int16_t eob_y[1] = {1};
    std::int16_t eob_u[1] = {1};
    std::int16_t eob_v[1] = {1};
    entropy::TxOrgEntry tx_org[1] = {{0, 0}};
    entropy::TxType luma_tx_type[1] = {entropy::DCT_DCT};

    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    unsigned char buf[256] = {0};
    auto w = makeWriter(buf, sizeof(buf));

    entropy::DcSignLevelCoeffNa luma_na;
    entropy::DcSignLevelCoeffNa cb_na;
    entropy::DcSignLevelCoeffNa cr_na;
    std::memset(&luma_na, 0xFF, sizeof(luma_na));
    std::memset(&cb_na, 0xFF, sizeof(cb_na));
    std::memset(&cr_na, 0xFF, sizeof(cr_na));

    int coded_area_sb = 0;
    int coded_area_sb_uv = 0;
    // BLOCK_8X8 (even size) at (0,0) -> has_uv = TRUE
    entropy::encodeCoeff1d(&w, &fc, entropy::BLOCK_8X8, 0 /*tx_depth*/, false /*is_inter*/,
                           0 /*blk_org_x*/, 0 /*blk_org_y*/, entropy::DC_PRED /*intraLumaDir*/,
                           y_buffer, u_buffer, v_buffer, scan_y, scan_uv, eob_y, eob_u, eob_v,
                           luma_tx_type, entropy::DCT_DCT /*uv_tx_type*/, tx_org,
                           1 /*txb_count*/, &luma_na, &cb_na, &cr_na, 1 /*reduced_tx_set*/,
                           0 /*base_q_idx*/, &coded_area_sb, &coded_area_sb_uv);
    entropy::odEcStopEncode(&w);

    CHECK(coded_area_sb == 64);       // TX_8X8 luma: 8*8
    CHECK(coded_area_sb_uv == 16);    // TX_4X4 chroma: 4*4
    CHECK(w.pos > 0);
    // luma: level 1 -> cul = 1 + 2<<6 = 129 over the whole 2-mi extent
    CHECK(luma_na.above[0] == 129);
    CHECK(luma_na.above[1] == 129);
    CHECK(luma_na.left[0] == 129);
    CHECK(luma_na.left[1] == 129);
    // chroma: cb = 12 + 128 = 140, cr = 5 + 128 = 133 at col/row 0
    CHECK(cb_na.above[0] == 140);
    CHECK(cb_na.left[0] == 140);
    CHECK(cr_na.above[0] == 133);
    CHECK(cr_na.left[0] == 133);
}

// av1_encode_coeff_1d (entropy_coding.c:722-914), tx_depth > 0 dispatch:
// the luma chain walks 4 txbs (8X8 block, depth 1), the chroma chain walks
// the single (0,0)-origin txb, both cursors advance, and both NA sets fill.
TEST_CASE("av1_encode_coeff_1d: tx_depth > 0 dispatches luma walk + chroma chain (entropy_coding.c:722-914)") {
    std::int16_t scan[16];
    transforms::defaultScan4x4(scan);

    std::int32_t y_buffer[64] = {0};
    for (int t = 0; t < 4; ++t) y_buffer[t * 16] = 1 + t;  // levels 1..4
    std::int32_t u_buffer[16] = {12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int32_t v_buffer[16] = {5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::int16_t eob_y[4] = {1, 1, 1, 1};
    std::int16_t eob_u[1] = {1};
    std::int16_t eob_v[1] = {1};
    entropy::TxOrgEntry tx_org[4] = {{0, 0}, {4, 0}, {0, 4}, {4, 4}};
    entropy::TxType luma_tx_type[4] = {entropy::DCT_DCT, entropy::DCT_DCT, entropy::DCT_DCT,
                                      entropy::DCT_DCT};

    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    unsigned char buf[256] = {0};
    auto w = makeWriter(buf, sizeof(buf));

    entropy::DcSignLevelCoeffNa luma_na;
    entropy::DcSignLevelCoeffNa cb_na;
    entropy::DcSignLevelCoeffNa cr_na;
    std::memset(&luma_na, 0xFF, sizeof(luma_na));
    std::memset(&cb_na, 0xFF, sizeof(cb_na));
    std::memset(&cr_na, 0xFF, sizeof(cr_na));

    int coded_area_sb = 0;
    int coded_area_sb_uv = 0;
    // BLOCK_8X8 (even size) at (0,0) -> has_uv = TRUE (even block even mi)
    entropy::encodeCoeff1d(&w, &fc, entropy::BLOCK_8X8, 1 /*tx_depth*/, false /*is_inter*/,
                           0 /*blk_org_x*/, 0 /*blk_org_y*/, entropy::DC_PRED /*intraLumaDir*/,
                           y_buffer, u_buffer, v_buffer, scan, scan, eob_y, eob_u, eob_v,
                           luma_tx_type, entropy::DCT_DCT /*uv_tx_type*/, tx_org,
                           4 /*txb_count*/, &luma_na, &cb_na, &cr_na, 1 /*reduced_tx_set*/,
                           0 /*base_q_idx*/, &coded_area_sb, &coded_area_sb_uv);
    entropy::odEcStopEncode(&w);

    CHECK(coded_area_sb == 64);       // 4 txbs x 16 px
    CHECK(coded_area_sb_uv == 16);    // chroma: TX_4X4 -> 4*4
    CHECK(w.pos > 0);
    // luma NA: txb 2 at (mi col 0, row 1) -> above[0] = 131; txb 3 level 4 ->
    // above[1] = 132
    CHECK(luma_na.above[0] == 131);
    CHECK(luma_na.above[1] == 132);
    CHECK(luma_na.left[1] == 132);
    CHECK(luma_na.above[2] == 0xFF);
    // chroma chain: cb cul = 12 + 128 = 140; cr = 5 + 128 = 133
    CHECK(cb_na.above[0] == 140);
    CHECK(cr_na.above[0] == 133);
}
