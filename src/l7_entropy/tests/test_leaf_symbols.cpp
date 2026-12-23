#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <cstring>

#include "leaf_symbols.h"

// A5 emission-driver leaf slice: the four self-contained leaves of
// third_party/SVT-AV1/Source/Lib/Codec/entropy_coding.c ported into
// src/l7_entropy/. Structural assertions (counters, round-trips, stream
// byte-equality) with a deliberate independent oracle where the exact
// bit stream is compared byte-for-byte.

namespace {

// Independent test-side floor-log2 for n >= 1 (definitions.h:596-644
// get_msb; the port mirrors the reference's get_msb, so this loop is the
// deliberately independent oracle).
int floorLog2(std::uint32_t n) {
    int r = 0;
    while ((n >>= 1) != 0) {
        ++r;
    }
    return r;
}

// Independent test-side filler for the CDF rows the NmvContext fixture
// needs (the port carries no default tables for the inter nmv context).
// Any monotonically non-increasing row with icdf[n-1] == 0 is valid.
void fillNmvRow(entropy::AomCdfProb* row, int nsyms) {
    for (int i = 0; i < nsyms - 1; ++i) {
        row[i] = 24000;
    }
    row[nsyms - 1] = 0;
    row[nsyms] = 0;  // counter slot
}

entropy::NmvContext makeNmvContext() {
    entropy::NmvContext ctx{};
    fillNmvRow(ctx.joints_cdf, 4);  // CDF_SIZE(4) = 5 words: 0..3 symbols, 4 counter
    for (int c = 0; c < 2; ++c) {
        fillNmvRow(ctx.comps[c].classes_cdf, 11);
        for (int i = 0; i < 2; ++i) {
            fillNmvRow(ctx.comps[c].class0_fp_cdf[i], 4);
        }
        fillNmvRow(ctx.comps[c].fp_cdf, 4);
        fillNmvRow(ctx.comps[c].sign_cdf, 2);
        fillNmvRow(ctx.comps[c].class0_hp_cdf, 2);
        fillNmvRow(ctx.comps[c].hp_cdf, 2);
        fillNmvRow(ctx.comps[c].class0_cdf, 2);
        for (int i = 0; i < 10; ++i) {
            fillNmvRow(ctx.comps[c].bits_cdf[i], 2);
        }
    }
    return ctx;
}

}  // namespace

TEST_CASE("av1_write_delta_q_index: stream + adaptation + round-trip (entropy_coding.c:3962-3979)") {
    // Independent oracle transcription of the reference body, using a
    // separately computed floor-log2 and the min() symbol bound. Fresh
    // oracle context per fixture so the cdf state matches the port's.
    auto oracleWrite = [](entropy::AomWriter& w, entropy::EcFrameContext& fc, std::int32_t delta_qindex) {
        const std::int32_t sign = delta_qindex < 0;
        const std::int32_t abs = sign ? -delta_qindex : delta_qindex;
        const std::int32_t smallval = abs < 3 ? 1 : 0;
        // AOMMIN(abs, DELTA_Q_SMALL) with DELTA_Q_SMALL = 3
        entropy::odEcWriteSymbol(&w, abs < 3 ? abs : 3, fc.delta_q_cdf, 4);
        if (!smallval) {
            const std::int32_t rem_bits = floorLog2(static_cast<std::uint32_t>(abs - 1));
            const std::int32_t thr = (1 << rem_bits) + 1;
            entropy::odEcWriteLiteralBits(&w, static_cast<unsigned>(rem_bits - 1), 3);
            entropy::odEcWriteLiteralBits(&w, static_cast<unsigned>(abs - thr), rem_bits);
        }
        if (abs > 0) {
            entropy::odEcWriteLiteralBit(&w, sign, 0);
        }
    };

    // delta_qindex = 0: symbol only, no literals, no sign bit.
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeDeltaQIndex(&w, &fc, 0);
        entropy::odEcStopEncode(&w);

        entropy::EcFrameContext fcO;
        entropy::initDefaultEcFrameContext(&fcO, 100);
        entropy::AomWriter wO{};
        unsigned char bufO[64] = {0};
        wO.ec.buf = bufO;
        entropy::odEcEncReset(&wO.ec);
        wO.allow_update_cdf = 1;
        wO.pos = 0;
        oracleWrite(wO, fcO, 0);
        entropy::odEcStopEncode(&wO);

        CHECK(fc.delta_q_cdf[4] == 1);  // one symbol written, counter slot 4
        REQUIRE(w.pos == wO.pos);
        CHECK(std::memcmp(buf, bufO, w.pos) == 0);
    }

    // delta_qindex = -1: symbol 1, no literals, sign bit = 1.
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeDeltaQIndex(&w, &fc, -1);
        entropy::odEcStopEncode(&w);

        entropy::EcFrameContext fcO;
        entropy::initDefaultEcFrameContext(&fcO, 100);
        entropy::AomWriter wO{};
        unsigned char bufO[64] = {0};
        wO.ec.buf = bufO;
        entropy::odEcEncReset(&wO.ec);
        wO.allow_update_cdf = 1;
        wO.pos = 0;
        oracleWrite(wO, fcO, -1);
        entropy::odEcStopEncode(&wO);

        CHECK(fc.delta_q_cdf[4] == 1);
        REQUIRE(w.pos == wO.pos);
        CHECK(std::memcmp(buf, bufO, w.pos) == 0);

        // reader round-trip: symbol = AOMMIN(1, 3) = 1
        entropy::EcFrameContext fcR;
        entropy::initDefaultEcFrameContext(&fcR, 100);
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.delta_q_cdf, 4) == 1);
    }

    // delta_qindex = +8: abs = 8 >= 3 (large); symbol 3; rem_bits =
    // floorLog2(7) = 2; thr = 5; 3-bit literal 1; 2-bit literal 3; sign bit 0.
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeDeltaQIndex(&w, &fc, 8);
        entropy::odEcStopEncode(&w);

        entropy::EcFrameContext fcO;
        entropy::initDefaultEcFrameContext(&fcO, 100);
        entropy::AomWriter wO{};
        unsigned char bufO[64] = {0};
        wO.ec.buf = bufO;
        entropy::odEcEncReset(&wO.ec);
        wO.allow_update_cdf = 1;
        wO.pos = 0;
        oracleWrite(wO, fcO, 8);
        entropy::odEcStopEncode(&wO);

        CHECK(fc.delta_q_cdf[4] == 1);
        REQUIRE(w.pos == wO.pos);
        CHECK(std::memcmp(buf, bufO, w.pos) == 0);

        // reader round-trip: symbol = AOMMIN(8, 3) = 3
        entropy::EcFrameContext fcR;
        entropy::initDefaultEcFrameContext(&fcR, 100);
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.delta_q_cdf, 4) == 3);
    }

    // delta_qindex = +3: abs = 3, the boundary value - NOT small (the
    // reference uses strict <): symbol 3, rem_bits = floorLog2(2) = 1,
    // thr = 3, 3-bit literal 0, 1-bit literal 0, sign bit 0.
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeDeltaQIndex(&w, &fc, 3);
        entropy::odEcStopEncode(&w);

        entropy::EcFrameContext fcO;
        entropy::initDefaultEcFrameContext(&fcO, 100);
        entropy::AomWriter wO{};
        unsigned char bufO[64] = {0};
        wO.ec.buf = bufO;
        entropy::odEcEncReset(&wO.ec);
        wO.allow_update_cdf = 1;
        wO.pos = 0;
        oracleWrite(wO, fcO, 3);
        entropy::odEcStopEncode(&wO);

        CHECK(fc.delta_q_cdf[4] == 1);
        REQUIRE(w.pos == wO.pos);
        CHECK(std::memcmp(buf, bufO, w.pos) == 0);

        // reader round-trip: symbol = AOMMIN(3, 3) = 3
        entropy::EcFrameContext fcR;
        entropy::initDefaultEcFrameContext(&fcR, 100);
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.delta_q_cdf, 4) == 3);
    }

    // delta_qindex = +4: abs = 4 (the just-above-boundary value).
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeDeltaQIndex(&w, &fc, 4);
        entropy::odEcStopEncode(&w);

        entropy::EcFrameContext fcO;
        entropy::initDefaultEcFrameContext(&fcO, 100);
        entropy::AomWriter wO{};
        unsigned char bufO[64] = {0};
        wO.ec.buf = bufO;
        entropy::odEcEncReset(&wO.ec);
        wO.allow_update_cdf = 1;
        wO.pos = 0;
        oracleWrite(wO, fcO, 4);
        entropy::odEcStopEncode(&wO);

        CHECK(fc.delta_q_cdf[4] == 1);
        REQUIRE(w.pos == wO.pos);
        CHECK(std::memcmp(buf, bufO, w.pos) == 0);
    }

    // delta_qindex = -8: sign bit = 1 (same magnitude, different stream).
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeDeltaQIndex(&w, &fc, -8);
        entropy::odEcStopEncode(&w);

        entropy::EcFrameContext fcO;
        entropy::initDefaultEcFrameContext(&fcO, 100);
        entropy::AomWriter wO{};
        unsigned char bufO[64] = {0};
        wO.ec.buf = bufO;
        entropy::odEcEncReset(&wO.ec);
        wO.allow_update_cdf = 1;
        wO.pos = 0;
        oracleWrite(wO, fcO, -8);
        entropy::odEcStopEncode(&wO);

        CHECK(fc.delta_q_cdf[4] == 1);
        REQUIRE(w.pos == wO.pos);
        CHECK(std::memcmp(buf, bufO, w.pos) == 0);
    }
}

TEST_CASE("svt_av1_encode_dv: joints + component routing (entropy_coding.c:4377-4395)") {
    // x-only: HNZVZ - horizontal component only.
    {
        entropy::NmvContext ctx = makeNmvContext();
        entropy::AomWriter w{};
        unsigned char buf[256] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        const entropy::Mv mv{16, 0}, ref{0, 0};
        entropy::encodeDv(&w, &mv, &ref, &ctx);
        entropy::odEcStopEncode(&w);

        CHECK((std::int32_t)w.pos > 0);
        // exactly one joint symbol; the horizontal components (comps[1])
        // take sign + class + class0-d; the vertical comps stay untouched.
        CHECK(ctx.joints_cdf[4] == 1);
        CHECK(ctx.comps[0].sign_cdf[2] == 0);
        CHECK(ctx.comps[0].classes_cdf[11] == 0);
        CHECK(ctx.comps[1].sign_cdf[2] == 1);
        CHECK(ctx.comps[1].classes_cdf[11] == 1);
        CHECK(ctx.comps[1].class0_cdf[2] == 1);

        entropy::NmvContext fcR = makeNmvContext();
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.joints_cdf, 4) == 1);  // HNZVZ
    }

    // y-only negative: HZVNZ - vertical component only.
    {
        entropy::NmvContext ctx = makeNmvContext();
        entropy::AomWriter w{};
        unsigned char buf[256] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        const entropy::Mv mv{0, -16}, ref{0, 0};
        entropy::encodeDv(&w, &mv, &ref, &ctx);
        entropy::odEcStopEncode(&w);

        CHECK(ctx.joints_cdf[4] == 1);
        CHECK(ctx.comps[0].sign_cdf[2] == 1);
        CHECK(ctx.comps[0].classes_cdf[11] == 1);
        CHECK(ctx.comps[0].class0_cdf[2] == 1);
        CHECK(ctx.comps[1].sign_cdf[2] == 0);
        CHECK(ctx.comps[1].classes_cdf[11] == 0);

        entropy::NmvContext fcR = makeNmvContext();
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.joints_cdf, 4) == 2);  // HZVNZ
    }

    // both components: HNZVNZ - both routing paths.
    {
        entropy::NmvContext ctx = makeNmvContext();
        entropy::AomWriter w{};
        unsigned char buf[256] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        const entropy::Mv mv{16, 16}, ref{0, 0};
        entropy::encodeDv(&w, &mv, &ref, &ctx);
        entropy::odEcStopEncode(&w);

        CHECK(ctx.joints_cdf[4] == 1);
        CHECK(ctx.comps[0].sign_cdf[2] == 1);  // vertical component (diff.y)
        CHECK(ctx.comps[1].sign_cdf[2] == 1);  // horizontal component (diff.x)

        entropy::NmvContext fcR = makeNmvContext();
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.joints_cdf, 4) == 3);  // HNZVNZ
    }

    // zero joint: ZERO (joint 0) - no components at all.
    {
        entropy::NmvContext ctx = makeNmvContext();
        entropy::AomWriter w{};
        unsigned char buf[256] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        const entropy::Mv mv{0, 0}, ref{0, 0};
        entropy::encodeDv(&w, &mv, &ref, &ctx);
        entropy::odEcStopEncode(&w);

        CHECK(ctx.joints_cdf[4] == 1);
        CHECK(ctx.comps[0].sign_cdf[2] == 0);
        CHECK(ctx.comps[1].sign_cdf[2] == 0);

        entropy::NmvContext fcR = makeNmvContext();
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.joints_cdf, 4) == 0);  // ZERO
    }
}

TEST_CASE("write_intrabc_info: flag symbol + dv routing (entropy_coding.c:4401-4412)") {
    // use_intrabc = 0: the flag symbol only, no dv.
    {
        entropy::NmvContext ndvc = makeNmvContext();
        entropy::AomCdfProb intrabc_cdf[3] = {24000, 0, 0};
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        const entropy::Mv dv_ref{0, 0}, mv{0, 0};
        entropy::writeIntrabcInfo(&w, intrabc_cdf, &ndvc, 0, &dv_ref, &mv);
        entropy::odEcStopEncode(&w);

        CHECK(intrabc_cdf[2] == 1);                 // one symbol, counter slot 2
        CHECK(ndvc.joints_cdf[4] == 0);             // dv untouched

        // reader round-trip of the flag (fresh row for the reader)
        entropy::AomCdfProb rw[3] = {24000, 0, 0};
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, rw, 2) == 0);
    }

    // use_intrabc = 1: flag symbol 1, then the dv pair (y first, x second).
    {
        entropy::NmvContext ndvc = makeNmvContext();
        entropy::AomCdfProb intrabc_cdf[3] = {24000, 0, 0};
        entropy::AomWriter w{};
        unsigned char buf[256] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        const entropy::Mv dv_ref{0, 0}, mv{8, 8};
        entropy::writeIntrabcInfo(&w, intrabc_cdf, &ndvc, 1, &dv_ref, &mv);
        entropy::odEcStopEncode(&w);

        CHECK(intrabc_cdf[2] == 1);
        CHECK(ndvc.joints_cdf[4] == 1);             // the dv pair wrote its joint
        CHECK(ndvc.comps[0].sign_cdf[2] == 1);      // vertical component (diff.y)
        CHECK(ndvc.comps[1].sign_cdf[2] == 1);      // horizontal component (diff.x)

        entropy::AomCdfProb rw[3] = {24000, 0, 0};
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, rw, 2) == 1);
    }
}

TEST_CASE("encode_intra_luma_mode_nonkey_av1: mode symbol + angle-delta gate (entropy_coding.c:1046-1058)") {
    // directional mode + bsize >= BLOCK_8X8: mode symbol + angle-delta symbol.
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeIntraLumaModeNonkey(&w, &fc, entropy::BLOCK_16X16, entropy::V_PRED, 0, entropy::V_PRED);
        entropy::odEcStopEncode(&w);

        CHECK(fc.y_mode_cdf[2][13] == 1);       // 16x16 -> group 2: symbol V_PRED
        CHECK(fc.angle_delta_cdf[0][7] == 1);   // V_PRED - V_PRED = 0: symbol 3

        entropy::EcFrameContext fcR;
        entropy::initDefaultEcFrameContext(&fcR, 100);
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.y_mode_cdf[2], 13) == 1);  // V_PRED
        CHECK(entropy::odEcReadSymbol(&r, fcR.angle_delta_cdf[0], 7) == 3);  // MAX_ANGLE_DELTA + 0
    }

    // gate false: DC_PRED (not directional) - mode symbol only.
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeIntraLumaModeNonkey(&w, &fc, entropy::BLOCK_16X16, entropy::DC_PRED, 0, entropy::DC_PRED);
        entropy::odEcStopEncode(&w);

        CHECK(fc.y_mode_cdf[2][13] == 1);
        CHECK(fc.angle_delta_cdf[0][7] == 0);   // nothing written
    }

    // gate false: 4x4 block (bsize < BLOCK_8X8) - mode symbol only.
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeIntraLumaModeNonkey(&w, &fc, entropy::BLOCK_4X4, entropy::V_PRED, 0, entropy::V_PRED);
        entropy::odEcStopEncode(&w);

        CHECK(fc.y_mode_cdf[0][13] == 1);  // 4x4 -> group 0
        CHECK(fc.angle_delta_cdf[0][7] == 0);
    }

    // the mode gate differs from the luma_mode symbol: the gate takes the
    // mbmi mode (not directional here) while the symbol still writes the
    // luma_mode - the reference keeps the two apart.
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeIntraLumaModeNonkey(&w, &fc, entropy::BLOCK_16X16, entropy::DC_PRED, 0, entropy::V_PRED);
        entropy::odEcStopEncode(&w);

        CHECK(fc.y_mode_cdf[2][13] == 1);
        CHECK(fc.angle_delta_cdf[0][7] == 0);
    }

    // directional mode with max delta: symbol 6 (3 + 3) at row
    // (D67_PRED - V_PRED) = 7 (8x8 -> group 1).
    {
        entropy::EcFrameContext fc;
        entropy::initDefaultEcFrameContext(&fc, 100);
        entropy::AomWriter w{};
        unsigned char buf[64] = {0};
        w.ec.buf = buf;
        entropy::odEcEncReset(&w.ec);
        w.allow_update_cdf = 1;
        w.pos = 0;
        entropy::writeIntraLumaModeNonkey(&w, &fc, entropy::BLOCK_8X8, entropy::D67_PRED, 3, entropy::D67_PRED);
        entropy::odEcStopEncode(&w);

        CHECK(fc.y_mode_cdf[1][13] == 1);       // 8x8 -> group 1: symbol D67_PRED
        CHECK(fc.angle_delta_cdf[7][7] == 1);   // D67_PRED - V_PRED = 7

        entropy::EcFrameContext fcR;
        entropy::initDefaultEcFrameContext(&fcR, 100);
        entropy::AomReader r;
        REQUIRE(entropy::odEcReaderInit(&r, buf, w.pos) == 0);
        r.allow_update_cdf = 1;
        CHECK(entropy::odEcReadSymbol(&r, fcR.y_mode_cdf[1], 13) == 8);  // D67_PRED
        CHECK(entropy::odEcReadSymbol(&r, fcR.angle_delta_cdf[7], 7) == 6);  // delta 3 + 3
    }
}
