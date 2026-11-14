// RC5: speed_buffer_control (resource_coordination_process.c:153-:307).
// The test oracle is a SECOND INDEPENDENT TRANSCRIPTION of the whole
// function (the A3M precedent), run over an enumerated scenario grid;
// targeted pins cover the 60>>16 == 0 quirk (target_fps 0, threshold3 0,
// sc_buffer = -sc_frame_in), the SC_FRAMES_TO_IGNORE gating and the
// cur_speed windows.
#include <doctest.h>

#include <cstdint>

#include "rccoord.h"

namespace {

// The oracle: a differently-factored transcription of :153-:307.
struct OCtx {
    std::int8_t prevEncModeDelta = 0;
    std::uint8_t prevChangeCond = 0;
    std::int64_t prevModeChangeBuf = 0;
    std::int64_t prevModeChangeFrameIn = 0;
    std::int64_t prevBufCheck1 = 0;
    std::int64_t prevCheck1 = 0;
    std::int64_t prevCheck2 = 0;
    std::int64_t prevCheck3 = 0;
    std::uint64_t curSpeed = 0;
    std::uint64_t prevTs = 0;
    std::uint64_t prevTu = 0;
    std::int64_t prevFrameOut = 0;
    std::uint64_t firstTs = 0;
    std::uint64_t firstTu = 0;
    bool startFlag = false;
    std::uint64_t avgEncMod = 0;
    std::uint8_t prevEncMod = 0;
};
struct OEnc {
    std::int64_t frameIn = 0;
    std::int64_t frameOut = 0;
    std::int64_t scBuffer = 0;
    std::int8_t mode = 8;
};

double oElapsed(std::uint64_t s1, std::uint64_t u1, std::uint64_t s2, std::uint64_t u2) {
    // svt_time.c:31-:36, re-derived.
    return (double)((std::int64_t)s2 - (std::int64_t)s1) * 1000.0 +
           (double)((std::int64_t)u2 - (std::int64_t)u1) / 1000.0 + 0.5;
}

int64_t oClip(int64_t lo, int64_t hi, int64_t v) {
    return v < lo ? lo : (v > hi ? hi : v);
}

void oracle(OCtx& c, OEnc& e, std::uint8_t& pcsMode, std::uint64_t nowS, std::uint64_t nowU) {
    const int64_t kT1 = 60, kT2 = 180, kT3 = 120, kIgnore = 1000, kSpeed = 60;
    const int64_t targetFps = 60 >> 16; // 0
    const int64_t t3Local = targetFps * 3 < kT3 ? targetFps * 3 : kT3;

    if (e.frameIn == 0) {
        c.firstTs = nowS;
        c.firstTu = nowU;
    } else if (e.frameIn == kIgnore) {
        c.startFlag = true;
    }

    double overall = oElapsed(c.firstTs, c.firstTu, nowS, nowU);
    double inst = oElapsed(c.prevTs, c.prevTu, nowS, nowU);
    int64_t frames = (int64_t)overall * (60 >> 16) / 1000; // == 0
    e.scBuffer = frames - e.frameIn;

    int8_t delta = 0, cond = 0;

    if (e.frameIn > c.prevCheck1 + kT1 && e.frameIn >= kIgnore) {
        if (e.scBuffer < targetFps &&
            (c.prevEncModeDelta > -1 || e.frameIn > c.prevModeChangeFrameIn + targetFps * 2)) {
            if (c.prevBufCheck1 > e.scBuffer + kT1) {
                delta -= 1;
                cond = 2;
            } else if (c.prevModeChangeBuf > kT1 + e.scBuffer && e.scBuffer < kT1) {
                delta -= 1;
                cond = 4;
            }
        }
        if (e.scBuffer > kT1 + c.prevBufCheck1) {
            delta += 1;
            cond = 1;
        } else if (e.scBuffer > kT1 + c.prevModeChangeBuf) {
            delta += 1;
            cond = 3;
        }
        if (e.scBuffer > t3Local && (c.prevChangeCond != 7 || e.frameIn > c.prevModeChangeFrameIn + kT2 * 2) &&
            e.scBuffer > c.prevModeChangeBuf) {
            delta += 1;
            cond = 7;
        }
        delta = (int8_t)oClip(-1, 1, delta);
        e.mode = (int8_t)oClip(1, 13, (int8_t)(e.mode + delta));
        c.prevCheck1 = e.frameIn;
        c.prevBufCheck1 = e.scBuffer;
        if (delta) {
            c.prevModeChangeBuf = e.scBuffer;
            c.prevModeChangeFrameIn = e.frameIn;
            c.prevEncModeDelta = delta;
        }
    }

    if (e.frameIn > c.prevCheck2 + kT2 && e.frameIn >= kIgnore) {
        delta = 0;
        if (e.frameIn > c.prevModeChangeFrameIn + kT2 &&
            (c.prevChangeCond != 8 || e.frameIn > c.prevModeChangeFrameIn + kT2 * 2) &&
            (e.scBuffer - c.prevModeChangeBuf < (targetFps / 3) || c.prevModeChangeBuf == 0) &&
            e.scBuffer < t3Local) {
            delta = -1;
            cond = 8;
        }
        delta = (int8_t)oClip(-1, 1, delta);
        e.mode = (int8_t)oClip(1, 13, (int8_t)(e.mode + delta));
        c.prevCheck2 = e.frameIn;
        if (delta) {
            c.prevModeChangeBuf = e.scBuffer;
            c.prevModeChangeFrameIn = e.frameIn;
            c.prevEncModeDelta = delta;
        }
    }

    if (c.startFlag || (e.frameIn > c.prevCheck3 + kSpeed && e.frameIn >= kIgnore)) {
        if (c.startFlag) {
            c.curSpeed = (uint64_t)(e.frameOut - 0) * 1000 / (uint64_t)overall;
        } else {
            if (inst != 0) {
                c.curSpeed = (uint64_t)(e.frameOut - c.prevFrameOut) * 1000 / (uint64_t)inst;
            }
        }
        c.startFlag = false;
        c.prevCheck3 = e.frameIn;
        c.prevTs = nowS;
        c.prevTu = nowU;
        c.prevFrameOut = e.frameOut;
    } else if (e.frameIn < kIgnore && overall != 0) {
        c.curSpeed = (uint64_t)(e.frameOut - 0) * 1000 / (uint64_t)overall;
    }
    if (cond) {
        c.prevChangeCond = (uint8_t)cond;
    }
    e.frameIn++;
    if (e.frameIn >= kIgnore) {
        c.avgEncMod += e.mode;
    } else {
        c.avgEncMod = 0;
    }
    pcsMode = (uint8_t)e.mode;
    c.prevEncMod = (uint8_t)e.mode;
}

l18_picmgmt::RcSpeedCtx fromOracle(const OCtx& o) {
    l18_picmgmt::RcSpeedCtx c{};
    c.prevEncModeDelta = o.prevEncModeDelta;
    c.prevChangeCond = o.prevChangeCond;
    c.previousModeChangeBuffer = o.prevModeChangeBuf;
    c.previousModeChangeFrameIn = o.prevModeChangeFrameIn;
    c.previousBufferCheck1 = o.prevBufCheck1;
    c.previousFrameInCheck1 = o.prevCheck1;
    c.previousFrameInCheck2 = o.prevCheck2;
    c.previousFrameInCheck3 = o.prevCheck3;
    c.curSpeed = o.curSpeed;
    c.prevsTimeSeconds = o.prevTs;
    c.prevsTimeUseconds = o.prevTu;
    c.prevFrameOut = o.prevFrameOut;
    c.firstInPicArrivedTimeSeconds = o.firstTs;
    c.firstInPicArrivedTimeUseconds = o.firstTu;
    c.startFlag = o.startFlag;
    c.averageEncMod = o.avgEncMod;
    c.prevEncMod = o.prevEncMod;
    return c;
}

// One scenario: run both, compare everything. Scenarios inside the
// reference's own divide-by-zero window are SKIPPED (named deviation): at
// frame_in < IGNORE with a sub-millisecond overall duration the reference
// computes cur_speed / (uint64_t)(0.5 ms) == /0 - a dormant upstream bug
// (speed_control_flag defaults off), which the port replicates 1:1 and
// the tests refuse to execute.
bool runScenario(const OCtx& oInit, const OEnc& eInit, std::uint64_t nowS, std::uint64_t nowU) {
    std::uint64_t firstTs = (eInit.frameIn == 0) ? nowS : oInit.firstTs;
    std::uint64_t firstTu = (eInit.frameIn == 0) ? nowU : oInit.firstTu;
    if (eInit.frameIn < 1000 && (std::uint64_t)oElapsed(firstTs, firstTu, nowS, nowU) == 0) {
        return true; // inside the reference's own div-by-zero window
    }
    OCtx o = oInit;
    OEnc e = eInit;
    std::uint8_t oPcs = 0;
    oracle(o, e, oPcs, nowS, nowU);

    l18_picmgmt::RcSpeedCtx c = fromOracle(oInit);
    l18_picmgmt::RcEncCtxCarrier ec{};
    ec.scFrameIn = eInit.frameIn;
    ec.scFrameOut = eInit.frameOut;
    ec.scBuffer = eInit.scBuffer;
    ec.encMode = eInit.mode;
    std::uint8_t pcs = 0;
    l18_picmgmt::speedBufferControl(&c, &ec, &pcs, nowS, nowU);

    bool ok = true;
    ok = ok && c.previousFrameInCheck1 == o.prevCheck1 && c.previousBufferCheck1 == o.prevBufCheck1;
    ok = ok && c.previousFrameInCheck2 == o.prevCheck2 && c.previousFrameInCheck3 == o.prevCheck3;
    ok = ok && c.previousModeChangeBuffer == o.prevModeChangeBuf &&
        c.previousModeChangeFrameIn == o.prevModeChangeFrameIn;
    ok = ok && c.prevEncModeDelta == o.prevEncModeDelta && c.prevChangeCond == o.prevChangeCond;
    ok = ok && c.curSpeed == o.curSpeed && c.averageEncMod == o.avgEncMod && c.prevEncMod == o.prevEncMod;
    ok = ok && c.startFlag == o.startFlag && c.prevsTimeSeconds == o.prevTs && c.prevsTimeUseconds == o.prevTu &&
        c.prevFrameOut == o.prevFrameOut;
    ok = ok && ec.scBuffer == e.scBuffer && ec.encMode == e.mode && ec.scFrameIn == e.frameIn;
    ok = ok && pcs == oPcs;
    return ok;
}

} // namespace

// The enumerated scenario grid: frame-in windows x frame-out x prior
// states x clocks.
TEST_CASE("speedBufferControl mirrors the independent transcription over the grid") {
    const std::int64_t frameIns[] = {0, 1, 999, 1000, 1001, 1060, 1061, 1240, 1241, 2000};
    const std::int64_t frameOuts[] = {0, 40, 200};
    const int prevConds[] = {0, 1, 7, 8};
    const int64_t priorBufs[] = {0, 100, 500};
    const uint64_t nows[] = {0, 2000000, 5000000}; // seconds

    bool ok = true;
    for (std::int64_t fi : frameIns) {
        for (std::int64_t fo : frameOuts) {
            for (int pc : prevConds) {
                for (std::int64_t pb : priorBufs) {
                    for (std::uint64_t ns : nows) {
                        OCtx oInit;
                        oInit.prevChangeCond = (std::uint8_t)pc;
                        oInit.prevModeChangeBuf = pb;
                        oInit.prevBufCheck1 = pb / 2;
                        oInit.prevCheck1 = fi > 120 ? fi - 100 : 0;
                        oInit.prevCheck2 = fi > 400 ? fi - 200 : 0;
                        oInit.prevCheck3 = fi > 80 ? fi - 40 : 0;
                        oInit.prevModeChangeFrameIn = fi > 300 ? fi - 250 : 0;
                        oInit.prevEncModeDelta = pc % 2 ? 1 : -1;
                        oInit.startFlag = (pc == 7);
                        oInit.firstTs = 0;
                        oInit.firstTu = 0;
                        OEnc eInit;
                        eInit.frameIn = fi;
                        eInit.frameOut = fo;
                        eInit.mode = 8;
                        if (!runScenario(oInit, eInit, ns, ns + 1234)) {
                            ok = false;
                        }
                    }
                }
            }
        }
    }
    CHECK(ok);
}

// The 60>>16 == 0 quirk pins: target_fps 0, threshold3 0, and
// sc_buffer = -sc_frame_in regardless of the clock.
TEST_CASE("speedBufferControl pins the 60>>16 quirk") {
    l18_picmgmt::RcSpeedCtx ctx{};
    l18_picmgmt::RcEncCtxCarrier ec{};
    ec.scFrameIn = 1500; // past the gates
    ec.encMode = 8;
    std::uint8_t pcs = 0;
    l18_picmgmt::speedBufferControl(&ctx, &ec, &pcs, 100, 0);
    // sc_buffer = 0*duration/1000 - 1500 = -1500.
    CHECK(ec.scBuffer == -1500);
}

// The first-arrival snapshot is only safely observable past the
// divide-by-zero window: at frame_in == 0 the elapsed duration is 0.5 ms
// and the else-branch cur_speed divides by (uint64_t)(0.5) == 0 - the
// reference's own dormant bug (see runScenario). So the capture is pinned
// at frame_in == 1 (the capture does not fire, firstTs stays 0) and the
// window itself is skipped by the grid.
TEST_CASE("speedBufferControl first-arrival snapshot") {
    l18_picmgmt::RcSpeedCtx ctx{};
    ctx.curSpeed = 777; // overwritten by the else-branch: overall is 2000.5 ms
    l18_picmgmt::RcEncCtxCarrier ec{};
    ec.scFrameIn = 1;
    ec.scFrameOut = 100;
    ec.encMode = 8;
    std::uint8_t pcs = 0;
    l18_picmgmt::speedBufferControl(&ctx, &ec, &pcs, 2, 0);
    CHECK(ctx.firstInPicArrivedTimeSeconds == 0); // capture only at frame_in == 0
    CHECK(ec.scBuffer == -1);                     // 0 - 1
    CHECK(ctx.curSpeed == 100 * 1000 / 2000);     // 50: the else-branch speed
    CHECK(ec.scFrameIn == 2);                     // the increment
    CHECK(ctx.averageEncMod == 0);                // below IGNORE -> reset to 0
    CHECK(pcs == 8);
}

// The start-flag kSpeed window: at sc_frame_in == kIgnore the flag latches
// and the SAME call takes the start branch, computes cur_speed from the
// overall duration and clears the flag (the reference's one-shot window).
TEST_CASE("speedBufferControl start-flag kSpeed computation") {
    l18_picmgmt::RcSpeedCtx ctx{};
    l18_picmgmt::RcEncCtxCarrier ec{};
    ec.scFrameIn = 1000; // == kIgnore -> latch + consume in the same call
    ec.scFrameOut = 250;
    ec.encMode = 8;
    std::uint8_t pcs = 0;
    l18_picmgmt::speedBufferControl(&ctx, &ec, &pcs, 10, 0);
    // overall = elapsed(0,0 -> 10,0) = 10000.5 ms; cur_speed =
    // 250*1000/10000 = 25; the flag is consumed.
    CHECK(ctx.curSpeed == 25);
    CHECK(ctx.startFlag == false);
    CHECK(ctx.previousFrameInCheck3 == 1000);
    CHECK(ctx.prevsTimeSeconds == 10);
    CHECK(ctx.prevFrameOut == 250);

    // Next call: no window (1001 < 1000+60), the speed holds.
    ec.scFrameOut = 400;
    l18_picmgmt::speedBufferControl(&ctx, &ec, &pcs, 12, 0);
    CHECK(ctx.curSpeed == 25);
}
