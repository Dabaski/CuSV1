// l16_rdo A4 full-RD parity slice 4 - the md_config_process.c port tests.
// Independent oracles transcribe the reference arithmetic in the test
// (a second transcription of the cited span); every expectation cites the
// reference line it derives from. Poisoned carriers throughout: every array
// starts at a poison value and the assertions check the exact writes.
#include <doctest.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <transform_hbd.h>   // the l3 landed helpers (the tables) - BEFORE md_config.h
                              // (the rate_est.h TX_4X4/TX_16X16 macros)
#include <transform.h>       // the l3 landed invertQuant
#include <qm_matrices.h>     // the l3 landed wt/iwt matrix tables
#include "md_config.h"

namespace {

// Poison value for the outputs the functions are expected to overwrite.
constexpr std::int32_t kPoison = -12345;

}  // namespace

TEST_CASE("l16_rdo getBlockPosition: valid center and window checks") {
    // get_block_position (md_config_process.c:400-424): the 8x8 half-grid
    // window check. base_blk_row = (blk_row >> 3) << 3; row_offset = mv.y >>
    // (4 + MI_SIZE_LOG2); sign_bias 1 subtracts, else adds. Window:
    // [base - MAX_OFFSET_HEIGHT/8, base + 8 + MAX_OFFSET_HEIGHT/8) on rows,
    // [base - MAX_OFFSET_WIDTH/8, base + 8 + MAX_OFFSET_WIDTH/8) on cols.
    // MAX_OFFSET_HEIGHT = 0 (:34), MAX_OFFSET_WIDTH = 64 (:33), MI_SIZE_LOG2 = 2.

    // (1) blk 0,0 with mv 0,0: row=0, col=0, valid (inside the window).
    {
        int r = kPoison, c = kPoison;
        const int ret = l16_rdo::getBlockPosition(64, 64, 0, 0, 0, 0, 0, &r, &c);
        CHECK(ret == 1);
        CHECK(r == 0);
        CHECK(c == 0);
    }

    // (2) blk 0,0 with mv (+64,+64): col_offset = 64 >> 6 = 1, row_offset = 1.
    // sign_bias=0 -> row=1, col=1. Window: [-8, 16). Valid.
    {
        int r = kPoison, c = kPoison;
        const int ret = l16_rdo::getBlockPosition(64, 64, 0, 0, 64, 64, 0, &r, &c);
        CHECK(ret == 1);
        CHECK(r == 1);
        CHECK(c == 1);
    }

    // (3) blk 8,8 with mv (+64,+64), sign_bias=0: row = 8+1 = 9, col = 9.
    // Window: [8-0, 8+8+0) = [8, 16). Valid.
    {
        int r = kPoison, c = kPoison;
        const int ret = l16_rdo::getBlockPosition(64, 64, 8, 8, 64, 64, 0, &r, &c);
        CHECK(ret == 1);
        CHECK(r == 9);
        CHECK(c == 9);
    }

    // (4) blk 0,0 with mv (+1024,0): col_offset = 1024 >> 6 = 16.
    // sign_bias=0 -> col=16. Window: [-8, 16) -> col=16 is NOT < 16 -> invalid.
    {
        int r = kPoison, c = kPoison;
        const int ret = l16_rdo::getBlockPosition(64, 64, 0, 0, 1024, 0, 0, &r, &c);
        CHECK(ret == 0);
        CHECK(c == kPoison);
    }

    // (5) row out of bounds: blk 0,0 with mv (0, -1024): row_offset = -(1024 >> 6) = -16.
    // sign_bias=0 -> row = 0 + -16 = -16 < 0 -> invalid.
    {
        int r = kPoison, c = kPoison;
        const int ret = l16_rdo::getBlockPosition(64, 64, 0, 0, 0, -1024, 0, &r, &c);
        CHECK(ret == 0);
    }

    // (6) row >= (mi_rows >> 1): blk 0,0 with mv (0, +2048): row_offset = 32.
    // sign_bias=0 -> row = 32; mi_rows>>1 = 32 -> 32 >= 32 -> invalid.
    {
        int r = kPoison, c = kPoison;
        const int ret = l16_rdo::getBlockPosition(64, 64, 0, 0, 0, 2048, 0, &r, &c);
        CHECK(ret == 0);
    }

    // (7) sign_bias=1 with negative mv: blk 0,0, mv (-64,-64):
    // row_offset = -(64 >> 6) = -1; row = 0 - (-1) = 1.
    // Window: [0-0, 0+8+0) = [0, 8). col = 1. Window: [-8, 16). Valid.
    {
        int r = kPoison, c = kPoison;
        const int ret = l16_rdo::getBlockPosition(64, 64, 0, 0, -64, -64, 1, &r, &c);
        CHECK(ret == 1);
        CHECK(r == 1);
        CHECK(c == 1);
    }

    // (8) negative mv with sign_bias=1: blk 8,8, mv (-64,-64): row_offset = -(64 >> 6) = -1.
    // row = 8 - (-1) = 9. col = 9. Window: [0, 24). Valid.
    {
        int r = kPoison, c = kPoison;
        const int ret = l16_rdo::getBlockPosition(64, 64, 8, 8, -64, -64, 1, &r, &c);
        CHECK(ret == 1);
        CHECK(r == 9);
        CHECK(c == 9);
    }
}

TEST_CASE("l16_rdo motionFieldProjection: the window/offset orchestration") {
    // motion_field_projection (md_config_process.c:432-502): projects the
    // start frame's MV into the current frame; returns 1 on success, 0 on
    // NULL/KEY/INTRA_ONLY/size-mismatch.
    // 8x8 grid: mvs_rows = mvs_cols = 4; mi_stride = 8; tpl_mvs index = mi_r *
    // (mi_stride >> 1) + mi_c.

    // orderHintInfo: enable_order_hint, bits = 5. start_frame_order_hint = 4,
    // cur_order_hint = 0, ref_order_hint[*] = 0 -> ref_offset[i] = 4 for
    // i = LAST_FRAME..ALTREF_FRAME, start_to_current_frame_offset = 4.
    l16_rdo::OrderHintInfoMd oh{};
    oh.enableOrderHint = 1;
    oh.orderHintBits = 5;

    l16_rdo::MvRefMd mvs[16];
    for (int i = 0; i < 16; ++i) {
        mvs[i].mvX = 0;
        mvs[i].mvY = 0;
        mvs[i].refFrame = l16_rdo::kIntraFrame;   // 0: skipped by the gate
    }
    mvs[0].refFrame = l16_rdo::kLastFrame;        // LAST_FRAME = 1
    mvs[0].mvX = 64;
    mvs[5].refFrame = l16_rdo::kLastFrame;

    l16_rdo::RefObjectMd refBuf{};
    refBuf.frameType = 1;                          // INTER_FRAME (not KEY/INTRA_ONLY)
    refBuf.miRows = 8;
    refBuf.miCols = 8;
    refBuf.orderHint = 4;
    for (int i = 0; i < 7; ++i) refBuf.refOrderHint[i] = 0;
    refBuf.mvs = mvs;

    l16_rdo::TplMvRefMd tplMvs[32];
    for (int i = 0; i < 32; ++i) {
        tplMvs[i].mfmv0AsInt = 0xAAAAAAAA;
        tplMvs[i].refFrameOffset = 0xAA;
    }

    // dir = 0: start_to_current_frame_offset = 4 (not negated).
    const int ret = l16_rdo::motionFieldProjection(8, 8, 8, &refBuf, &oh, 0, 0, tplMvs);
    CHECK(ret == 1);

    // (0,0) block: ref_frame = LAST_FRAME, fwd_mv = (64,0). Projected this_mv
    // = (64,0); get_block_position -> mi_r = 0, mi_c = 1. mi_offset = 1.
    CHECK(tplMvs[1].refFrameOffset == 4);
    CHECK(tplMvs[1].mfmv0AsInt == (std::uint32_t)(64 & 0xffff));

    // (1,1) block: ref_frame = LAST_FRAME, fwd_mv = (0,0). mi_offset = 1*4+1 = 5.
    CHECK(tplMvs[5].refFrameOffset == 4);
    CHECK(tplMvs[5].mfmv0AsInt == 0);

    // The INTRA_FRAME-gated blocks and the rest are untouched.
    CHECK(tplMvs[0].refFrameOffset == 0xAA);
    CHECK(tplMvs[6].refFrameOffset == 0xAA);
    CHECK(tplMvs[10].refFrameOffset == 0xAA);

    // Gate: KEY_FRAME -> 0.
    refBuf.frameType = l16_rdo::kFrameTypeKey;
    CHECK(l16_rdo::motionFieldProjection(8, 8, 8, &refBuf, &oh, 0, 0, tplMvs) == 0);

    // Gate: mi_rows mismatch -> 0.
    refBuf.frameType = 1;
    refBuf.miRows = 16;
    CHECK(l16_rdo::motionFieldProjection(8, 8, 8, &refBuf, &oh, 0, 0, tplMvs) == 0);

    // Gate: NULL start_frame_buf -> 0.
    CHECK(l16_rdo::motionFieldProjection(8, 8, 8, nullptr, &oh, 0, 0, tplMvs) == 0);
}

TEST_CASE("l16_rdo motionFieldProjection dir=2: the projection sign is negated (unmutated)") {
    // The dir==2 arm: start_to_current_frame_offset is negated (:465-:467)
    // and the sign_bias flips (dir >> 1 = 1). A fwd_mv=(128,0) at block (0,0):
    // unmutated -> this_mv = (-128,0), col_offset = -2, col = 0 - (-2) = 2,
    // mi_offset = 0*4+2 = 2; the mutant (no negation) -> this_mv = (128,0),
    // col = 0 - 2 = -2 -> invalid, no write.
    l16_rdo::OrderHintInfoMd oh{};
    oh.enableOrderHint = 1;
    oh.orderHintBits = 5;

    l16_rdo::MvRefMd mvs[16];
    for (int i = 0; i < 16; ++i) {
        mvs[i].mvX = 0;
        mvs[i].mvY = 0;
        mvs[i].refFrame = l16_rdo::kIntraFrame;
    }
    mvs[0].refFrame = l16_rdo::kLastFrame;
    mvs[0].mvX = 128;

    l16_rdo::RefObjectMd refBuf{};
    refBuf.frameType = 1;
    refBuf.miRows = 8;
    refBuf.miCols = 8;
    refBuf.orderHint = 4;
    for (int i = 0; i < 7; ++i) refBuf.refOrderHint[i] = 0;
    refBuf.mvs = mvs;

    l16_rdo::TplMvRefMd tplMvs[32];
    for (int i = 0; i < 32; ++i) {
        tplMvs[i].mfmv0AsInt = 0xAAAAAAAA;
        tplMvs[i].refFrameOffset = 0xAA;
    }

    const int ret = l16_rdo::motionFieldProjection(8, 8, 8, &refBuf, &oh, 0, 2, tplMvs);
    CHECK(ret == 1);
    CHECK(tplMvs[2].refFrameOffset == 4);
    CHECK(tplMvs[2].mfmv0AsInt == 128);
}

TEST_CASE("l16_rdo av1SetupMotionField: the ref_frame_side orchestration + projection chain") {
    // av1_setup_motion_field (md_config_process.c:504-584): the
    // ref_frame_side derivation + tpl_mvs null-init + the LAST/BWDREF/ALTREF2/
    // ALTREF/LAST2 projection chain.
    // miRows = 8 -> mvs_rows = 4; size = ((8 + 32) >> 1) * 4 = 80.

    l16_rdo::OrderHintInfoMd oh{};
    oh.enableOrderHint = 1;
    oh.orderHintBits = 5;

    l16_rdo::MvRefMd lastFrameMvs[16];
    for (int i = 0; i < 16; ++i) {
        lastFrameMvs[i].mvX = 0;
        lastFrameMvs[i].mvY = 0;
        lastFrameMvs[i].refFrame = l16_rdo::kIntraFrame;
    }
    lastFrameMvs[0].refFrame = l16_rdo::kLastFrame;
    lastFrameMvs[0].mvX = 64;

    l16_rdo::MvRefMd altrefMvs[16];
    for (int i = 0; i < 16; ++i) {
        altrefMvs[i].mvX = 0;
        altrefMvs[i].mvY = 0;
        altrefMvs[i].refFrame = l16_rdo::kIntraFrame;
    }

    l16_rdo::RefObjectMd lastFrameBuf{};
    lastFrameBuf.frameType = 1;
    lastFrameBuf.miRows = 8;
    lastFrameBuf.miCols = 8;
    lastFrameBuf.orderHint = 4;
    for (int i = 0; i < 7; ++i) lastFrameBuf.refOrderHint[i] = 0;
    lastFrameBuf.refOrderHint[6] = 4;   // alt_of_lst_order_hint
    lastFrameBuf.mvs = lastFrameMvs;

    l16_rdo::RefObjectMd last2Buf{};
    last2Buf.frameType = 1;
    last2Buf.miRows = 8;
    last2Buf.miCols = 8;
    last2Buf.orderHint = 0;
    last2Buf.mvs = altrefMvs;

    l16_rdo::RefObjectMd last3Buf{};
    last3Buf.frameType = 1;
    last3Buf.miRows = 8;
    last3Buf.miCols = 8;
    last3Buf.orderHint = 4;
    last3Buf.mvs = altrefMvs;

    l16_rdo::RefObjectMd altrefBuf{};
    altrefBuf.frameType = 1;
    altrefBuf.miRows = 8;
    altrefBuf.miCols = 8;
    altrefBuf.orderHint = 8;
    altrefBuf.mvs = altrefMvs;

    const l16_rdo::RefObjectMd* refBufs[l16_rdo::kInterRefsPerFrame] = {
        &lastFrameBuf, &last2Buf, &last3Buf, nullptr, nullptr, nullptr, &altrefBuf};

    std::int8_t refFrameSide[l16_rdo::kRefFrames];
    for (int i = 0; i < l16_rdo::kRefFrames; ++i) refFrameSide[i] = 0x7F;

    l16_rdo::TplMvRefMd tplMvs[80];
    for (int i = 0; i < 80; ++i) {
        tplMvs[i].mfmv0AsInt = 0xAAAAAAAA;
        tplMvs[i].refFrameOffset = 0xAA;
    }

    l16_rdo::av1SetupMotionField(8, 8, 8, 0, true, &oh, refBufs, refFrameSide, tplMvs);

    // ref_frame_side derivation.
    CHECK(refFrameSide[1] == 1);    // LAST (orderHint 4 > 0)
    CHECK(refFrameSide[2] == -1);   // LAST2 (orderHint 0 == cur)
    CHECK(refFrameSide[3] == 1);    // LAST3 (orderHint 4 > 0)
    CHECK(refFrameSide[4] == -1);   // GOLDEN (NULL buf -> 0 == cur)
    CHECK(refFrameSide[5] == -1);   // BWDREF (NULL buf -> 0 == cur)
    CHECK(refFrameSide[6] == -1);   // ALTREF2 (NULL buf -> 0 == cur)
    CHECK(refFrameSide[7] == 1);    // ALTREF (orderHint 8 > 0)

    // tpl_mvs null-init: the LAST_FRAME projection (dir=2) wrote block (0,0)
    // at mi_offset = 1 (mi_r = 0, mi_c = 1); the other entries keep
    // INVALID_MV.
    CHECK(tplMvs[1].mfmv0AsInt == 64);
    CHECK(tplMvs[1].refFrameOffset == 4);
    for (int i = 16; i < 80; ++i) {
        CHECK(tplMvs[i].mfmv0AsInt == l16_rdo::kInvalidMv);
        CHECK(tplMvs[i].refFrameOffset == 0);
    }
}

TEST_CASE("l16_rdo buildQuantizer: the full quantizer table build") {
    // svt_av1_build_quantizer (md_config_process.c:101-179): the QINDEX_RANGE
    // loop over qzbin/qrounding/deltas/sharpness, the dc/ac rows, the chroma
    // rows and the SIMD-width row copy. Independent oracle: the l3 landed
    // helpers (dcQuantQtxBd/acQuantQtxBd/qzbinFactorBd/invertQuant - the
    // reference tables, golden-tested) for the lookups, with the reference
    // arithmetic transcribed in the test.
    // bit_depth = 8 (the pinned default).

    // static buffers: the ~100 KB carrier does not belong on the stack
    // (the A4 suite runs this binary in file order, and the ~100 KB stack
    // frame here is a stack-overflow risk for the test's own frame).
    static l16_rdo::QuantsMd quants;
    static l16_rdo::DequantsMd deq;
    std::memset(&quants, 0xAA, sizeof(quants));
    std::memset(&deq, 0xAA, sizeof(deq));

    // Case A: no sharpness, no deltas, q = 100.
    l16_rdo::buildQuantizer(128, 0, 8, 0, 0, 0, 0, 0, quants, deq);
    {
        const std::int32_t q = 100;
        const std::int32_t qzbin = transforms::qzbinFactorBd(q, 8);
        const std::int32_t qrounding = 48;  // :108, q != 0

        // y row: dc (i=0), ac (i=1)
        for (int i = 0; i < 2; ++i) {
            const std::int32_t quantQtx = i == 0 ? transforms::dcQuantQtxBd(q, 8) : transforms::acQuantQtxBd(q, 8);
            std::int16_t quant, shift;
            transforms::invertQuant(&quant, &shift, quantQtx);
            CHECK(quants.yQuant[q][i] == quant);
            CHECK(quants.yQuantShift[q][i] == shift);
            CHECK(quants.yQuantFp[q][i] == (std::int16_t)((1 << 16) / quantQtx));
            CHECK(quants.yRoundFp[q][i] == (std::int16_t)((64 * quantQtx) >> 7));
            CHECK(quants.yZbin[q][i] == (std::int16_t)l16_rdo::roundPowerOfTwo(qzbin * quantQtx, 7));
            CHECK(quants.yRound[q][i] == (std::int16_t)((qrounding * quantQtx) >> 7));
            CHECK(deq.yDequantQtx[q][i] == (std::int16_t)quantQtx);

            const std::int32_t uQtx = i == 0 ? transforms::dcQuantQtxBd(q, 8) : transforms::acQuantQtxBd(q, 8);
            std::int16_t uQuant, uShift;
            transforms::invertQuant(&uQuant, &uShift, uQtx);
            CHECK(quants.uQuant[q][i] == uQuant);
            CHECK(quants.uQuantShift[q][i] == uShift);
            CHECK(quants.uQuantFp[q][i] == (std::int16_t)((1 << 16) / uQtx));
            CHECK(quants.uRoundFp[q][i] == (std::int16_t)((64 * uQtx) >> 7));
            CHECK(quants.uZbin[q][i] == (std::int16_t)l16_rdo::roundPowerOfTwo(qzbin * uQtx, 7));
            CHECK(quants.uRound[q][i] == (std::int16_t)((qrounding * uQtx) >> 7));
            CHECK(deq.uDequantQtx[q][i] == (std::int16_t)uQtx);

            const std::int32_t vQtx = i == 0 ? transforms::dcQuantQtxBd(q, 8) : transforms::acQuantQtxBd(q, 8);
            std::int16_t vQuant, vShift;
            transforms::invertQuant(&vQuant, &vShift, vQtx);
            CHECK(quants.vQuant[q][i] == vQuant);
            CHECK(quants.vQuantShift[q][i] == vShift);
            CHECK(quants.vQuantFp[q][i] == (std::int16_t)((1 << 16) / vQtx));
            CHECK(quants.vRoundFp[q][i] == (std::int16_t)((64 * vQtx) >> 7));
            CHECK(quants.vZbin[q][i] == (std::int16_t)l16_rdo::roundPowerOfTwo(qzbin * vQtx, 7));
            CHECK(quants.vRound[q][i] == (std::int16_t)((qrounding * vQtx) >> 7));
            CHECK(deq.vDequantQtx[q][i] == (std::int16_t)vQtx);
        }

        // SIMD rows 2-7: copy row 1, with the v_quant quirk (:170).
        for (int i = 2; i < 8; ++i) {
            CHECK(quants.yQuant[q][i] == quants.yQuant[q][1]);
            CHECK(quants.yQuantShift[q][i] == quants.yQuantShift[q][1]);
            CHECK(quants.yQuantFp[q][i] == quants.yQuantFp[q][1]);
            CHECK(quants.yRoundFp[q][i] == quants.yRoundFp[q][1]);
            CHECK(quants.yZbin[q][i] == quants.yZbin[q][1]);
            CHECK(quants.yRound[q][i] == quants.yRound[q][1]);
            CHECK(deq.yDequantQtx[q][i] == deq.yDequantQtx[q][1]);

            CHECK(quants.uQuant[q][i] == quants.uQuant[q][1]);
            CHECK(quants.uQuantShift[q][i] == quants.uQuantShift[q][1]);
            CHECK(quants.uQuantFp[q][i] == quants.uQuantFp[q][1]);
            CHECK(quants.uRoundFp[q][i] == quants.uRoundFp[q][1]);
            CHECK(quants.uZbin[q][i] == quants.uZbin[q][1]);
            CHECK(quants.uRound[q][i] == quants.uRound[q][1]);
            CHECK(deq.uDequantQtx[q][i] == deq.uDequantQtx[q][1]);

            CHECK(quants.vQuant[q][i] == quants.uQuant[q][1]);   // the :170 quirk
            CHECK(quants.vQuantShift[q][i] == quants.vQuantShift[q][1]);
            CHECK(quants.vQuantFp[q][i] == quants.vQuantFp[q][1]);
            CHECK(quants.vRoundFp[q][i] == quants.vRoundFp[q][1]);
            CHECK(quants.vZbin[q][i] == quants.vZbin[q][1]);
            CHECK(quants.vRound[q][i] == quants.vRound[q][1]);
            CHECK(deq.vDequantQtx[q][i] == deq.vDequantQtx[q][1]);
        }
    }
}

TEST_CASE("l16_rdo buildQuantizer: sharpness fold + u/v deltas") {
    // The sharpness fold (:117-:124) and the chroma-row deltas (:136-:151).
    // Case B: sharpness = 1, base_q_idx = 128, q = 100 (diff = -28).
    //   sharpness > 0 && diff < 0 -> fold: offset = MAX(1 << 1, 28) = 28.
    //   qzbin_factor = CLIP3(1, 256, qzbin - 28). qrounding_factor = 48 + 28 = 76.
    //   deltas: y_dc = 0, u_dc = 5, u_ac = -3, v_dc = 2, v_ac = 7.
    static l16_rdo::QuantsMd quants;
    static l16_rdo::DequantsMd deq;
    std::memset(&quants, 0xAA, sizeof(quants));
    std::memset(&deq, 0xAA, sizeof(deq));

    l16_rdo::buildQuantizer(128, 1, 8, 0, 5, -3, 2, 7, quants, deq);
    {
        const std::int32_t q = 100;
        const std::int32_t qzbinRaw = transforms::qzbinFactorBd(q, 8);
        const std::int32_t offset = (1 << 1) > 28 ? (1 << 1) : 28;  // MAX(2, 28)
        const std::int32_t qzbin = l16_rdo::clip3(1, 256, qzbinRaw - offset);
        const std::int32_t qrounding = 48 + offset;               // :121

        const std::int32_t uQtx = transforms::dcQuantQtxBd(q + 5, 8);   // :136 (u_dc)
        std::int16_t uQuant, uShift;
        transforms::invertQuant(&uQuant, &uShift, uQtx);
        CHECK(quants.uQuant[q][0] == uQuant);
        CHECK(quants.uQuantShift[q][0] == uShift);
        CHECK(quants.uQuantFp[q][0] == (std::int16_t)((1 << 16) / uQtx));
        CHECK(quants.uZbin[q][0] == (std::int16_t)l16_rdo::roundPowerOfTwo(qzbin * uQtx, 7));
        CHECK(quants.uRound[q][0] == (std::int16_t)((qrounding * uQtx) >> 7));
        CHECK(deq.uDequantQtx[q][0] == (std::int16_t)uQtx);

        const std::int32_t vQtxDc = transforms::dcQuantQtxBd(q + 2, 8);
        std::int16_t vQuant, vShift;
        transforms::invertQuant(&vQuant, &vShift, vQtxDc);
        CHECK(quants.vQuant[q][0] == vQuant);
        CHECK(quants.vQuantShift[q][0] == vShift);
        CHECK(quants.vQuantFp[q][0] == (std::int16_t)((1 << 16) / vQtxDc));
        CHECK(quants.vZbin[q][0] == (std::int16_t)l16_rdo::roundPowerOfTwo(qzbin * vQtxDc, 7));
        CHECK(quants.vRound[q][0] == (std::int16_t)((qrounding * vQtxDc) >> 7));
        CHECK(deq.vDequantQtx[q][0] == (std::int16_t)vQtxDc);

        // u_ac row (delta -3): ac with q + (-3)
        const std::int32_t uAcQtx = transforms::acQuantQtxBd(q - 3, 8);
        std::int16_t uAcQuant, uAcShift;
        transforms::invertQuant(&uAcQuant, &uAcShift, uAcQtx);
        CHECK(quants.uQuant[q][1] == uAcQuant);
        CHECK(quants.uQuantFp[q][1] == (std::int16_t)((1 << 16) / uAcQtx));

        // SIMD rows: v_quant copies u's row 1 (the :170 quirk), which is the
        // delta-(-3) ac row, NOT v's own row.
        for (int i = 2; i < 8; ++i) {
            CHECK(quants.vQuant[q][i] == quants.uQuant[q][1]);
            CHECK(quants.vQuant[q][i] == uAcQuant);   // the quirk is visible here
        }

        // y row (delta 0, the dc/ac with q+0)
        const std::int32_t yQtx = transforms::dcQuantQtxBd(q, 8);
        std::int16_t yQuant, yShift;
        transforms::invertQuant(&yQuant, &yShift, yQtx);
        CHECK(quants.yQuant[q][0] == yQuant);
        CHECK(quants.yRound[q][0] == (std::int16_t)((qrounding * yQtx) >> 7));
    }

    // Case C: negative sharpness, q = 140 (diff = +12). sharpness = -2.
    //   sharpness < 0 && diff > 0 -> fold: offset = MIN(2 << 1, 12) = 4.
    //   qzbin_factor = CLIP3(1, 256, qzbin + 4). qrounding_factor = 48 - 4 = 44.
    l16_rdo::buildQuantizer(128, -2, 8, 0, 0, 0, 0, 0, quants, deq);
    {
        const std::int32_t q = 140;
        const std::int32_t qzbinRaw = transforms::qzbinFactorBd(q, 8);
        const std::int32_t offset = (2 << 1) < 12 ? (2 << 1) : 12;
        const std::int32_t qzbin = l16_rdo::clip3(1, 256, qzbinRaw + offset);
        const std::int32_t qrounding = 48 - offset;

        const std::int32_t yQtx = transforms::dcQuantQtxBd(q, 8);
        CHECK(quants.yZbin[q][0] == (std::int16_t)l16_rdo::roundPowerOfTwo(qzbin * yQtx, 7));
        CHECK(quants.yRound[q][0] == (std::int16_t)((qrounding * yQtx) >> 7));
    }

    // Case D: q = 0 (the qrounding_factor = 64 arm).
    l16_rdo::buildQuantizer(128, 0, 8, 0, 0, 0, 0, 0, quants, deq);
    {
        const std::int32_t q = 0;
        const std::int32_t qzbin = transforms::qzbinFactorBd(q, 8);
        const std::int32_t yQtx = transforms::dcQuantQtxBd(q, 8);
        CHECK(quants.yRound[q][0] == (std::int16_t)((64 * yQtx) >> 7));
        // qrounding_factor_fp stays 64 (the fixed :127)
        CHECK(quants.yRoundFp[q][0] == (std::int16_t)((64 * yQtx) >> 7));
        (void)qzbin;
    }
}

TEST_CASE("l16_rdo qmInit: the gqmatrix/giqmatrix table build + the qm-level assignment") {
    // svt_av1_qm_init (md_config_process.c:215-294).
    // The CONFIG=1 path: the gqmatrix/giqmatrix reuse the qm_tx_size row
    // for the 64x64-family shapes (:229-231), the last level is NULL (:226),
    // and the qm-level assignment follows the using_qmatrix gate and the
    // tune switch (:252-:284).

    const int kNumQmLevels = l16_rdo::kNumQmLevels;

    // Case A: CONFIG=1, using_qmatrix = true, tune = TUNE_VQ (default arm),
    // base_q_idx = 128, delta_q_ac = 0, min/max = 4/8 (Y), 2/6 (chroma).
    // static buffer: the ~15 KB carrier does not belong on the stack
    // (the suite runs this binary in file order, and the test's own frame
    // is a stack-overflow risk).
    static l16_rdo::QmInitOut out{};
    l16_rdo::qmInit(true, true, 0, 4, 8, 2, 6, 128, 0, 0, out);

    // The last level is NULL.
    for (int c = 0; c < 3; ++c) {
        for (int t = 0; t < l16_rdo::kTxSizesAll; ++t) {
            CHECK(out.gqmatrix[kNumQmLevels - 1][c][t] == nullptr);
            CHECK(out.giqmatrix[kNumQmLevels - 1][c][t] == nullptr);
        }
    }

    // The luma row: t=0 -> &wt_matrix_ref[0][0][0].
    CHECK(out.gqmatrix[0][0][0] == &transforms::qm::wtMatrixRef[0][0][0]);
    CHECK(out.giqmatrix[0][0][0] == &transforms::qm::iwtMatrixRef[0][0][0]);

    // The reuse rows: t=4 (TX_64X64 -> adjusted TX_32X32 = 3) reuses row 3.
    CHECK(out.gqmatrix[0][0][4] == out.gqmatrix[0][0][3]);
    CHECK(out.giqmatrix[0][0][4] == out.giqmatrix[0][0][3]);

    // t=11 (TX_32X64 -> adjusted 3) reuses row 3.
    CHECK(out.gqmatrix[0][0][11] == out.gqmatrix[0][0][3]);

    // t=17 (TX_16X64 -> adjusted 9) reuses row 9.
    CHECK(out.gqmatrix[0][0][17] == out.gqmatrix[0][0][9]);

    // The chroma plane (c = 1, 2) reads wt_matrix_ref[q][1] (the chroma face).
    CHECK(out.gqmatrix[0][1][0] == &transforms::qm::wtMatrixRef[0][1][0]);
    CHECK(out.giqmatrix[0][2][0] == &transforms::qm::iwtMatrixRef[0][1][0]);

    // The qm-level assignment: default arm (TUNE_VQ) -> aom_get_qmlevel.
    // base_q_idx = 128 -> qm[Y] = 4 + 128 * (8 - 4) / 256 = 4 + 2 = 6.
    CHECK(out.qm[0] == 6);
    // delta_q_ac[U] = 0 -> qm[U] = 2 + 128 * (6 - 2) / 256 = 2 + 2 = 4.
    CHECK(out.qm[1] == 4);
    // delta_q_ac[V] = 0 -> qm[V] = 2 + 128 * (6 - 2) / 256 = 4.
    CHECK(out.qm[2] == 4);

    // Case B: TUNE_IQ -> still_get_qmlevel (the polynomial).
    static l16_rdo::QmInitOut out2{};
    l16_rdo::qmInit(true, true, 3, 4, 8, 2, 6, 128, 0, 0, out2);
    CHECK(out2.qm[0] == l16_rdo::stillGetQmlevel(128, 4, 8));
    CHECK(out2.qm[1] == l16_rdo::stillGetQmlevel(128, 2, 6));
    CHECK(out2.qm[2] == l16_rdo::stillGetQmlevel(128, 2, 6));

    // Case C: using_qmatrix = false -> qm levels untouched (the gate).
    static l16_rdo::QmInitOut out3{};
    for (int i = 0; i < 3; ++i) out3.qm[i] = 0x7F;
    l16_rdo::qmInit(true, false, 0, 4, 8, 2, 6, 128, 0, 0, out3);
    CHECK(out3.qm[0] == 0x7F);
    CHECK(out3.qm[1] == 0x7F);
    CHECK(out3.qm[2] == 0x7F);

    // Case D: CONFIG=0 -> all gqmatrix/giqmatrix NULL.
    static l16_rdo::QmInitOut out4{};
    l16_rdo::qmInit(false, true, 0, 4, 8, 2, 6, 128, 0, 0, out4);
    for (int q = 0; q < kNumQmLevels; ++q) {
        for (int c = 0; c < 3; ++c) {
            for (int t = 0; t < l16_rdo::kTxSizesAll; ++t) {
                CHECK(out4.gqmatrix[q][c][t] == nullptr);
                CHECK(out4.giqmatrix[q][c][t] == nullptr);
            }
        }
    }
}

TEST_CASE("l16_rdo updateCdefFiltersOnRefInfo: the use_reference_cdef_fs and search_best_ref_fs arms") {
    // update_cdef_filters_on_ref_info (md_config_process.c:685-777).

    auto poisonCtrls = []() {
        l16_rdo::CdefSearchCtrlsMd ctrls{};
        for (int i = 0; i < l16_rdo::kCdefTotalStrengths; ++i) {
            ctrls.defaultFirstPassFs[i] = 0xAA;
            ctrls.defaultSecondPassFs[i] = 0xAA;
            ctrls.defaultFirstPassFsUv[i] = -0x55;
            ctrls.defaultSecondPassFsUv[i] = -0x55;
        }
        ctrls.firstPassFsNum = 0xAA;
        ctrls.defaultSecondPassFsNum = 0xAA;
        ctrls.useReferenceCdefFs = 0;
        ctrls.predYF = -0x55;
        ctrls.predUvF = -0x55;
        ctrls.searchBestRefFs = 0;
        ctrls.skipTh = 0;
        return ctrls;
    };

    // Arm 1: use_reference_cdef_fs = 1, B_SLICE, ref_list1_count_try = true.
    {
        l16_rdo::CdefSearchCtrlsMd ctrls = poisonCtrls();
        ctrls.useReferenceCdefFs = 1;

        l16_rdo::RefObjectMd l0{};
        l0.refCdefStrengthsNum = 2;
        l0.refCdefStrengths[0][0] = 10;
        l0.refCdefStrengths[0][1] = 20;
        l0.refCdefStrengths[1][0] = 5;

        l16_rdo::RefObjectMd l1{};
        l1.refCdefStrengthsNum = 2;
        l1.refCdefStrengths[0][0] = 30;
        l1.refCdefStrengths[0][1] = 40;
        l1.refCdefStrengths[1][0] = 7;

        int cdefLevel = 5;
        l16_rdo::updateCdefFiltersOnRefInfo(ctrls, 0 /* B_SLICE */, true, &l0, &l1, cdefLevel);

        // lowest = 10, highest = 40 -> mid = 25.
        CHECK(ctrls.predYF == 25);
        CHECK(ctrls.predUvF == 0);
        CHECK(ctrls.firstPassFsNum == 0);
        CHECK(ctrls.defaultSecondPassFsNum == 0);
        CHECK(cdefLevel == 5);   // pred_y_f != 0 -> no zeroing
    }

    // Arm 1b: use_reference_cdef_fs, I_SLICE -> nothing written.
    {
        l16_rdo::CdefSearchCtrlsMd ctrls = poisonCtrls();
        ctrls.useReferenceCdefFs = 1;

        l16_rdo::RefObjectMd l0{};
        l0.refCdefStrengthsNum = 1;
        l0.refCdefStrengths[0][0] = 10;

        int cdefLevel = 5;
        l16_rdo::updateCdefFiltersOnRefInfo(ctrls, 1 /* I_SLICE */, true, &l0, &l0, cdefLevel);
        CHECK(ctrls.predYF == -0x55);
        CHECK(cdefLevel == 5);
    }

    // Arm 1c: all strengths 0 -> mid = 0 -> cdef_level = 0.
    {
        l16_rdo::CdefSearchCtrlsMd ctrls = poisonCtrls();
        ctrls.useReferenceCdefFs = 1;

        l16_rdo::RefObjectMd l0{};
        l0.refCdefStrengthsNum = 1;
        l0.refCdefStrengths[0][0] = 0;

        int cdefLevel = 5;
        l16_rdo::updateCdefFiltersOnRefInfo(ctrls, 0 /* B_SLICE */, false, &l0, &l0, cdefLevel);
        CHECK(ctrls.predYF == 0);
        CHECK(cdefLevel == 0);
    }

    // Arm 2: search_best_ref_fs = 1, B_SLICE, ref_list1_count_try = false.
    // list0 strength (5) differs from default (10) -> default_first_pass_fs[1] = 5,
    // first_pass_fs_num = 2. Chroma: l0 chroma (3) == default_uv[0] (3) -> -1s.
    {
        l16_rdo::CdefSearchCtrlsMd ctrls = poisonCtrls();
        ctrls.searchBestRefFs = 1;
        ctrls.defaultFirstPassFs[0] = 10;
        ctrls.defaultFirstPassFsUv[0] = 3;

        l16_rdo::RefObjectMd l0{};
        l0.refCdefStrengthsNum = 1;
        l0.refCdefStrengths[0][0] = 5;
        l0.refCdefStrengths[1][0] = 3;

        int cdefLevel = 5;
        l16_rdo::updateCdefFiltersOnRefInfo(ctrls, 0 /* B_SLICE */, false, &l0, &l0, cdefLevel);

        CHECK(ctrls.firstPassFsNum == 2);
        CHECK(ctrls.defaultFirstPassFs[1] == 5);
        CHECK(ctrls.defaultFirstPassFsUv[0] == -1);
        CHECK(ctrls.defaultFirstPassFsUv[1] == -1);
        CHECK(cdefLevel == 5);   // first_pass_fs_num != 1 -> no zeroing
    }

    // Arm 2b: search_best_ref_fs, list0 == default -> first_pass_fs_num stays 1
    // -> cdef_level = 0.
    {
        l16_rdo::CdefSearchCtrlsMd ctrls = poisonCtrls();
        ctrls.searchBestRefFs = 1;
        ctrls.defaultFirstPassFs[0] = 5;

        l16_rdo::RefObjectMd l0{};
        l0.refCdefStrengthsNum = 1;
        l0.refCdefStrengths[0][0] = 5;   // same as the default
        l0.refCdefStrengths[1][0] = 0xAA;

        int cdefLevel = 5;
        l16_rdo::updateCdefFiltersOnRefInfo(ctrls, 0 /* B_SLICE */, false, &l0, &l0, cdefLevel);

        CHECK(ctrls.firstPassFsNum == 1);
        CHECK(cdefLevel == 0);
    }

    // Arm 2c: search_best_ref_fs, I_SLICE -> nothing written.
    {
        l16_rdo::CdefSearchCtrlsMd ctrls = poisonCtrls();
        ctrls.searchBestRefFs = 1;

        l16_rdo::RefObjectMd l0{};
        l0.refCdefStrengthsNum = 1;
        l0.refCdefStrengths[0][0] = 5;

        int cdefLevel = 5;
        l16_rdo::updateCdefFiltersOnRefInfo(ctrls, 1 /* I_SLICE */, true, &l0, &l0, cdefLevel);
        CHECK(ctrls.firstPassFsNum == 0xAA);
        CHECK(cdefLevel == 5);
    }
}

TEST_CASE("l16_rdo meBasedCdefSkip: the disable-threshold fold") {
    // me_based_cdef_skip (md_config_process.c:785-839).
    // in_res = 2 (INPUT_SIZE_480p_RANGE), zero_filter_strength_lvl = 1,
    // mult = 2 (not hierarchical, not boosted, not leaf):
    //   use_zero_strength_th = disable_cdef_th[1][2] * 2 = 500 * 2 = 1000.

    std::uint32_t rcMeDistortion[4] = {100, 200, 300, 400};
    std::int8_t refFrameTypeArr[2] = {1, 5};   // LAST_FRAME, BWDREF_FRAME

    static l16_rdo::RefObjectMd s_lastObj{};
    s_lastObj.cdefDistDev = 10;
    s_lastObj.tmpLayerIdx = 0;
    static l16_rdo::RefObjectMd s_bwdrefObj{};
    s_bwdrefObj.cdefDistDev = 20;
    s_bwdrefObj.tmpLayerIdx = 0;

    auto resolveRefObj = [](std::uint8_t listIdx, std::uint8_t refIdx) -> const l16_rdo::RefObjectMd* {
        if (listIdx == 0 && refIdx == 0) return &s_lastObj;
        if (listIdx == 1 && refIdx == 0) return &s_bwdrefObj;
        return nullptr;
    };

    // Case 1: I_SLICE -> false.
    CHECK(l16_rdo::meBasedCdefSkip(1 /* I_SLICE */, 2, false, 0, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 0}, rcMeDistortion, 4,
                                   2, refFrameTypeArr, resolveRefObj) == false);

    // Case 2: zero_filter_strength_lvl = 0 -> threshold 0 -> false.
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, false, 0, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 0, 0}, rcMeDistortion, 4,
                                   2, refFrameTypeArr, resolveRefObj) == false);

    // Case 3: no prev_cdef_dist_th; avg_me_sad = 250 < 1000 -> true.
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, false, 0, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 0}, rcMeDistortion, 4,
                                   2, refFrameTypeArr, resolveRefObj) == true);

    // Case 4: avg_me_sad too high -> false.
    std::uint32_t highDist[4] = {2000, 2000, 2000, 2000};
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, false, 0, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 0}, highDist, 4,
                                   2, refFrameTypeArr, resolveRefObj) == false);

    // Case 5: hierarchical_levels = true -> mult = 2 (temporal_layer_index = 1).
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, true, 1, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 0}, rcMeDistortion, 4,
                                   2, refFrameTypeArr, resolveRefObj) == true);

    // Case 6: is_boosted -> mult = 1. threshold = 500. avg = 250 < 500 -> true.
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, false, 0, true, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 0}, rcMeDistortion, 4,
                                   2, refFrameTypeArr, resolveRefObj) == true);

    // Case 7: is_leaf -> mult = 3. threshold = 1500. avg = 250 < 1500 -> true.
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, false, 0, false, true,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 0}, rcMeDistortion, 4,
                                   2, refFrameTypeArr, resolveRefObj) == true);

    // Case 8: prev_cdef_dist_th = 5. refs: LAST_FRAME (10) + BWDREF (20) = 30 / 2 = 15.
    // 15 < 5 * 2 = 10? No -> outer false -> false.
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, false, 0, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 5}, rcMeDistortion, 4,
                                   2, refFrameTypeArr, resolveRefObj) == false);

    // Case 9: prev_cdef_dist_th = 5, single ref with cdef_dist_dev = 5.
    // 5 < 5 * 2 = 10 -> outer true -> avg 250 < 1000 -> true.
    static l16_rdo::RefObjectMd s_lowObj{};
    s_lowObj.cdefDistDev = 5;
    s_lowObj.tmpLayerIdx = 0;
    auto resolveLow = [](std::uint8_t listIdx, std::uint8_t refIdx) -> const l16_rdo::RefObjectMd* {
        (void)listIdx; (void)refIdx;
        return &s_lowObj;
    };
    std::int8_t oneRefArr[1] = {1};
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, false, 0, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 5}, rcMeDistortion, 4,
                                   1, oneRefArr, resolveLow) == true);

    // Case 10: prev_cdef_dist_th = 5, the ref's cdef_dist_dev = 10 but its
    // tmp_layer_idx = 5 > temporal_layer_index = 0 -> excluded -> tot_refs = 0
    // -> prev_cdef_dist = 0 < 10 -> true.
    static l16_rdo::RefObjectMd s_excludedObj{};
    s_excludedObj.cdefDistDev = 10;
    s_excludedObj.tmpLayerIdx = 5;
    auto resolveExcluded = [](std::uint8_t listIdx, std::uint8_t refIdx) -> const l16_rdo::RefObjectMd* {
        (void)listIdx; (void)refIdx;
        return &s_excludedObj;
    };
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, false, 0, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 5}, rcMeDistortion, 4,
                                   1, oneRefArr, resolveExcluded) == true);
}

TEST_CASE("l16_rdo meBasedCdefSkip: the hierarchical mult gate") {
    // The mult fold (:792-:795) is load-bearing: with hierarchical_levels and
    // temporal_layer_index = 1, mult = 2 (unmutated) vs 1 (mutant). avg_me_sad
    // = 700 sits between the two thresholds (500 vs 1000).
    std::uint32_t rcMeDistortion[4] = {700, 700, 700, 700};

    static l16_rdo::RefObjectMd s_lastObj{};
    s_lastObj.cdefDistDev = 10;
    s_lastObj.tmpLayerIdx = 0;

    auto resolveRefObj = [](std::uint8_t listIdx, std::uint8_t refIdx) -> const l16_rdo::RefObjectMd* {
        (void)listIdx; (void)refIdx;
        return &s_lastObj;
    };

    std::int8_t refFrameTypeArr[1] = {1};
    CHECK(l16_rdo::meBasedCdefSkip(0 /* B_SLICE */, 2, true, 1, false, false,
                                   l16_rdo::CdefReconCtrlsMd{0, 1, 0}, rcMeDistortion, 4,
                                   1, refFrameTypeArr, resolveRefObj) == true);
}

TEST_CASE("l16_rdo generateIbcData: the 2x2 hash + the hierarchical insert") {
    // generate_ibc_data (md_config_process.c:589-621).
    // A 4x4 luma plane, max_block_size_hash = 4 (so only the size-4 pass).
    // pic_disallow_4x4 = false (so the 4x4 insert runs).
    // The l5 generateBlock2x2HashValue/generateBlockHashValue/hashWalkAddToHashMap
    // carry the Yv12BufferConfig struct as the picture (named deviation: raw pic).

    std::uint8_t pic[4 * 4] = {
        10, 20, 30, 40,
        50, 60, 70, 80,
        90, 100, 110, 120,
        130, 140, 150, 160};

    std::uint32_t buf0[4 * 4], buf1[4 * 4];
    for (int j = 0; j < 4 * 4; ++j) { buf0[j] = 0xAAAAAAAA; buf1[j] = 0xAAAAAAAA; }
    std::uint32_t* blockHashValues[2] = {buf0, buf1};

    motion::HashTable table{};
    l16_rdo::generateIbcData(pic, 4, 4, 4, 4, false, 10, blockHashValues, &table);

    // The 2x2 pass wrote the first buffer (0xAA..AA -> real hash values).
    // A 4x4 plane: the 2x2 grid is (4-1)x(4-1) = 3x3 = 9 entries at
    // pos = y*picWidth + x for y,x in [0,3).
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            CHECK(buf0[y * 4 + x] != 0xAAAAAAAA);
        }
    }

    // The hierarchical pass (size = 4) wrote the second buffer and the
    // insert ran: the table has some buckets with entries.
    bool sawEntries = false;
    for (const auto& bucket : table.buckets) {
        if (!bucket.empty()) sawEntries = true;
    }
    CHECK(sawEntries);

    // pic_disallow_4x4 = true -> the 4x4 insert is skipped (only the 2x2 + the
    // hierarchical pass with dst = buffer 1; the 4x4 insert is skipped).
    std::uint32_t buf2[4 * 4], buf3[4 * 4];
    for (int j = 0; j < 4 * 4; ++j) { buf2[j] = 0xAAAAAAAA; buf3[j] = 0xAAAAAAAA; }
    std::uint32_t* blockHashValues2[2] = {buf2, buf3};
    motion::HashTable table2{};
    l16_rdo::generateIbcData(pic, 4, 4, 4, 4, true, 10, blockHashValues2, &table2);
    bool sawEntries2 = false;
    for (const auto& bucket : table2.buckets) {
        if (!bucket.empty()) sawEntries2 = true;
    }
    CHECK(!sawEntries2);
}

TEST_CASE("l16_rdo mdcInitQpUpdate: the 4 resets + the wall order + the qm_init") {
    // mdc_init_qp_update (md_config_process.c:334-346).
    int intraCodedArea = 100;
    int skipCodedArea  = 200;
    int hpCodedArea    = 300;
    int avgCntZeromv   = 400;

    static int setGlobalMotionFieldCalls = 0;
    static int initFrameRateTablesCalls = 0;
    setGlobalMotionFieldCalls = 0;
    initFrameRateTablesCalls = 0;

    static l16_rdo::QmInitOut qmOut{};
    l16_rdo::mdcInitQpUpdate(intraCodedArea, skipCodedArea, hpCodedArea, avgCntZeromv,
                             true, true, 0, 4, 8, 2, 6, 128, 0, 0,
                             qmOut,
                             []() { setGlobalMotionFieldCalls++; },
                             []() { initFrameRateTablesCalls++; });

    CHECK(intraCodedArea == 0);
    CHECK(skipCodedArea == 0);
    CHECK(hpCodedArea == 0);
    CHECK(avgCntZeromv == 0);
    CHECK(setGlobalMotionFieldCalls == 1);
    CHECK(initFrameRateTablesCalls == 1);

    // qmInit ran: the qm-level assignment wrote qm[0..2].
    CHECK(qmOut.qm[0] == 6);   // default arm: 4 + 128 * (8 - 4) / 256 = 6
    CHECK(qmOut.qm[1] == 4);
    CHECK(qmOut.qm[2] == 4);
}
