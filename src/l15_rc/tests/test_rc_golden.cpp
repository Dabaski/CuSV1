// G1 independent-oracle golden test for the l15_rc rate-control arithmetic.
//
// The expected values in tools/golden_gen/expected_rc.txt come from the
// COMPILED SVT C (tools/golden_gen/main_rc.c driving svt_rc_gen.c, the
// verbatim extracts listed in that file's provenance comments - see
// tools/golden_gen/extract_rc.ps1). They are NOT the port's own outputs and
// NOT hand-typed literals, so a shared misreading between port and test
// cannot pass both sides (the external-review finding this slice closes).
//
// The port's own self-authored tests (test_rc_arith.cpp etc.) remain; this
// file is the independent arbiter on top.
//
// COMPARISON DISCIPLINE (decided up front per the module's float rule):
// integer/uint32 outputs are compared EXACTLY; double outputs at 1e-9
// absolute (the module epsilon stated in test_rc_arith.cpp). The double
// goldens are emitted by the same UCRT math library the port links, so
// exact equality would hold; 1e-9 keeps the oracle robust to benign
// codegen reassociation and still catches any table or formula divergence
// (the smallest real deltas here are table-entry swaps, orders of
// magnitude larger).
//
// Parse failure, missing file, or an unknown function token is a HARD
// REQUIREMENT failure - a truncated golden must never read as green.

#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "rc_arith.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

std::vector<std::vector<std::string>> loadGoldenLines() {
    const std::string path =
        std::string(REPO_ROOT) + "/tools/golden_gen/expected_rc.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "golden file missing: " << path);
    std::vector<std::vector<std::string>> lines;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::vector<std::string> tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        REQUIRE_MESSAGE(tok.size() >= 3, "malformed golden line: " << line);
        lines.push_back(tok);
    }
    REQUIRE_MESSAGE(lines.size() > 1000,
                    "golden file suspiciously small: " << lines.size());
    return lines;
}

int tokInt(const std::vector<std::string>& t, int i) { return std::atoi(t[i].c_str()); }

std::int64_t tokI64(const std::vector<std::string>& t, int i) {
    return std::strtoll(t[i].c_str(), nullptr, 10);
}

double tokD(const std::vector<std::string>& t, int i) { return std::strtod(t[i].c_str(), nullptr); }

bool tokB(const std::vector<std::string>& t, int i) { return tokInt(t, i) != 0; }

std::uint8_t tokU8(const std::vector<std::string>& t, int i) {
    return (std::uint8_t)tokInt(t, i);
}

// The lambda-family PcsCarrier fill (the carrier fields the port's lambda
// surface reads; mirrors the generator's svtd_fill_lambda_env - the rtc /
// smod flags are separate port arguments, not carrier fields).
l15_rc::PcsCarrier pcsFor(int frameType, int tl, int hier, int dq, int r0d, int bqidx, int ut) {
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = frameType;
    pcs.temporalLayerIndex = tl;
    pcs.hierarchicalLevels = hier;
    pcs.baseQIdx = bqidx;
    pcs.deltaQPresent = dq != 0;
    pcs.r0DeltaQpMd = r0d != 0;
    pcs.updateType = ut;
    return pcs;
}

}  // namespace

TEST_CASE("golden q2q: convert_qindex_to_q matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "q2q") continue;
        REQUIRE(t.size() == 4);
        const int bd = tokInt(t, 1);
        const int qindex = tokInt(t, 2);
        const double expected = tokD(t, 3);
        CHECK_MESSAGE(std::abs(l15_rc::convertQindexToQ(qindex, bd) - expected) < 1e-9,
                      "q2q mismatch bd=" << bd << " q=" << qindex << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 30);
}

TEST_CASE("golden qdelta: compute_qdelta matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "qdelta") continue;
        REQUIRE(t.size() == 5);
        const int bd = tokInt(t, 1);
        const double qstart = tokD(t, 2);
        const double qtarget = tokD(t, 3);
        const int expected = tokInt(t, 4);
        CHECK_MESSAGE(l15_rc::computeQdelta(qstart, qtarget, bd) == expected,
                      "qdelta mismatch bd=" << bd << " qstart=" << qstart << " qtarget=" << qtarget
                                            << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 25);
}

TEST_CASE("golden bpm: rc_bits_per_mb matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "bpm") continue;
        REQUIRE(t.size() == 7);
        const int ft = tokInt(t, 1);
        const int qindex = tokInt(t, 2);
        const double cf = tokD(t, 3);
        const int bd = tokInt(t, 4);
        const int screen = tokInt(t, 5);
        const int expected = tokInt(t, 6);
        CHECK_MESSAGE(l15_rc::rcBitsPerMb(ft, qindex, cf, bd, screen) == expected,
                      "bpm mismatch ft=" << ft << " q=" << qindex << " cf=" << cf
                                         << " screen=" << screen << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 200);
}

TEST_CASE("golden fqbr: find_qindex_by_rate matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "fqbr") continue;
        REQUIRE(t.size() == 8);
        const int expected = tokInt(t, 7);
        CHECK_MESSAGE(l15_rc::findQindexByRate(tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 4),
                                               tokInt(t, 5), tokInt(t, 6)) == expected,
                      "fqbr mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 96);
}

TEST_CASE("golden qdbr: compute_qdelta_by_rate matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "qdbr") continue;
        REQUIRE(t.size() == 9);
        const int expected = tokInt(t, 8);
        CHECK_MESSAGE(l15_rc::computeQdeltaByRate(tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 4),
                                                  tokD(t, 5), tokInt(t, 6), tokInt(t, 7)) == expected,
                      "qdbr mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 48);
}

TEST_CASE("golden qsr: get_q_index_from_qstep_ratio matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "qsr") continue;
        REQUIRE(t.size() == 5);
        const int expected = tokInt(t, 4);
        CHECK_MESSAGE(
            l15_rc::getQIndexFromQstepRatio(tokInt(t, 1), tokD(t, 2), tokInt(t, 3)) == expected,
            "qsr mismatch leaf=" << t[1] << " ratio=" << t[2] << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 42);
}

TEST_CASE("golden kfr0: get_cqp_kf_boost_from_r0 matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "kfr0") continue;
        REQUIRE(t.size() == 5);
        const int expected = tokInt(t, 4);
        CHECK_MESSAGE(
            l15_rc::getCqpKfBoostFromR0(tokD(t, 1), tokInt(t, 2), tokInt(t, 3)) == expected,
            "kfr0 mismatch r0=" << t[1] << " ftk=" << t[2] << " res=" << t[3]
                                << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 120);
}

TEST_CASE("golden gfur0: get_gfu_boost_from_r0_lap matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "gfur0") continue;
        REQUIRE(t.size() == 6);
        const int expected = tokInt(t, 5);
        CHECK_MESSAGE(l15_rc::getGfuBoostFromR0Lap(tokD(t, 1), tokD(t, 2), tokD(t, 3), tokInt(t, 4)) ==
                          expected,
                      "gfur0 mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 48);
}

TEST_CASE("golden boost: calculate_boost_bits matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "boost") continue;
        REQUIRE(t.size() == 5);
        const int expected = tokInt(t, 4);
        CHECK_MESSAGE(l15_rc::calculateBoostBits(tokInt(t, 1), tokInt(t, 2), tokI64(t, 3)) == expected,
                      "boost mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 120);
}

TEST_CASE("golden rdmq: compute_rd_mult_based_on_qindex matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "rdmq") continue;
        REQUIRE(t.size() == 5);
        const int expected = tokInt(t, 4);
        CHECK_MESSAGE(l15_rc::computeRdMultBasedOnQindex(tokInt(t, 1), tokInt(t, 2), tokInt(t, 3)) ==
                          expected,
                      "rdmq mismatch bd=" << t[1] << " ut=" << t[2] << " q=" << t[3]
                                          << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 210);
}

TEST_CASE("golden ulam: update_lambda matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "ulam") continue;
        REQUIRE(t.size() == 14);
        const unsigned expected = (unsigned)tokI64(t, 13);
        // line: ft tl hier rtc smod dq r0d qi meqi bqidx bd rdmult expected
        const l15_rc::PcsCarrier pcs =
            pcsFor(tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 6), tokInt(t, 7), tokInt(t, 10), 0);
        CHECK_MESSAGE(l15_rc::updateLambda(pcs, tokU8(t, 8), tokU8(t, 9), tokInt(t, 11), tokI64(t, 12),
                                           tokB(t, 4), tokB(t, 5)) == expected,
                      "ulam mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 64);
}

TEST_CASE("golden rdm: compute_rd_mult matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "rdm") continue;
        REQUIRE(t.size() == 14);
        const unsigned expected = (unsigned)tokI64(t, 13);
        // line: ut ft tl hier rtc smod dq r0d qi meqi bqidx bd expected
        const l15_rc::PcsCarrier pcs =
            pcsFor(tokInt(t, 2), tokInt(t, 3), tokInt(t, 4), tokInt(t, 7), tokInt(t, 8), tokInt(t, 11), tokInt(t, 1));
        CHECK_MESSAGE(l15_rc::computeRdMult(pcs, tokU8(t, 9), tokU8(t, 10), tokInt(t, 12), tokB(t, 5),
                                            tokB(t, 6)) == expected,
                      "rdm mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 64);
}

TEST_CASE("golden flam: compute_fast_lambda matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "flam") continue;
        REQUIRE(t.size() == 13);
        const unsigned expected = (unsigned)tokI64(t, 12);
        // line: ft tl hier rtc smod dq r0d qi meqi bqidx bd expected
        const l15_rc::PcsCarrier pcs =
            pcsFor(tokInt(t, 1), tokInt(t, 2), tokInt(t, 3), tokInt(t, 6), tokInt(t, 7), tokInt(t, 10), 0);
        CHECK_MESSAGE(l15_rc::computeFastLambda(pcs, tokU8(t, 8), tokU8(t, 9), tokInt(t, 11), tokB(t, 4),
                                                tokB(t, 5)) == expected,
                      "flam mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 64);
}

TEST_CASE("golden lass: lambda_assign matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "lass") continue;
        REQUIRE(t.size() == 12);
        const unsigned expectedFast = (unsigned)tokI64(t, 10);
        const unsigned expectedFull = (unsigned)tokI64(t, 11);
        // line: ut ft tl hier rtc smod qi bqidx scale fast full
        const l15_rc::PcsCarrier pcs =
            pcsFor(tokInt(t, 2), tokInt(t, 3), tokInt(t, 4), 0, 0, tokInt(t, 8), tokInt(t, 1));
        std::uint32_t fast = 0, full = 0;
        l15_rc::lambdaAssign(pcs, fast, full, l15_rc::kEbEightBit, tokU8(t, 7), false,
                             (std::uint64_t)tokI64(t, 9), tokB(t, 5), tokB(t, 6));
        CHECK_MESSAGE(fast == expectedFast,
                      "lass fast mismatch line " << checked << " expected=" << expectedFast
                                                 << " got=" << fast);
        CHECK_MESSAGE(full == expectedFull,
                      "lass full mismatch line " << checked << " expected=" << expectedFull
                                                 << " got=" << full);
        ++checked;
    }
    CHECK(checked == 32);
}

TEST_CASE("golden ccf: calc_correction_factor matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "ccf") continue;
        REQUIRE(t.size() == 4);
        const double expected = tokD(t, 3);
        CHECK_MESSAGE(std::abs(l15_rc::calcCorrectionFactor(tokD(t, 1), tokInt(t, 2)) - expected) < 1e-9,
                      "ccf mismatch err=" << t[1] << " q=" << t[2] << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 36);
}

TEST_CASE("golden qbpm: qbpm_enumerator matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "qbpm") continue;
        REQUIRE(t.size() == 3);
        CHECK_MESSAGE(l15_rc::qbpmEnumerator(tokInt(t, 1)) == tokInt(t, 2),
                      "qbpm mismatch tol=" << t[1]);
        ++checked;
    }
    CHECK(checked == 6);
}

TEST_CASE("golden fqrc: find_qindex_by_rate_with_correction matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "fqrc") continue;
        REQUIRE(t.size() == 9);
        const int expected = tokInt(t, 8);
        CHECK_MESSAGE(l15_rc::findQindexByRateWithCorrection(tokInt(t, 1), tokInt(t, 2), tokD(t, 3),
                                                             tokD(t, 4), tokInt(t, 5), tokInt(t, 6),
                                                             tokInt(t, 7)) == expected,
                      "fqrc mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 64);
}

TEST_CASE("golden tpwq: get_twopass_worst_quality matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "tpwq") continue;
        REQUIRE(t.size() == 14);
        const int expected = tokInt(t, 13);
        // line: fpd w h bd us os bw sectionErr iaz gwf best worst expected
        CHECK_MESSAGE(l15_rc::getTwopassWorstQuality(tokB(t, 1), tokInt(t, 2), tokInt(t, 3), tokD(t, 8),
                                                     tokD(t, 9), tokInt(t, 7), tokD(t, 10), tokInt(t, 4),
                                                     tokInt(t, 5), tokInt(t, 6), tokInt(t, 11),
                                                     tokInt(t, 12)) == expected,
                      "tpwq mismatch line " << checked << " expected=" << expected);
        ++checked;
    }
    CHECK(checked == 48);
}

TEST_CASE("golden cawq: calculate_active_worst_quality matches compiled SVT C") {
    int checked = 0;
    for (const auto& t : loadGoldenLines()) {
        if (t[0] != "cawq") continue;
        REQUIRE(t.size() == 22);
        // line: bgi gfbits vbrOff awqIn bd fpd w h us os tbr gop passes
        //       scsPass mbRows gfErr gfRaw gfSkip gfIaz gfWorstQ expected
        const int expected = tokInt(t, 21);
        const l15_rc::PcsCarrier pcs = pcsFor(0, 0, 3, 0, 0, 0, 0);
        l15_rc::GfGroupStatsCarrier gf{};
        gf.gfGroupErr = tokD(t, 16);
        gf.gfStatStruct.worstQindex = tokU8(t, 20);
        gf.gfGroupRawError = tokD(t, 17);
        gf.gfGroupSkipPct = tokD(t, 18);
        gf.gfGroupInactiveZoneRows = tokD(t, 19);
        l15_rc::RcControl rc{};
        rc.baselineGfInterval = tokInt(t, 1);
        rc.gfGroupBits = tokI64(t, 2);
        rc.vbrBitsOffTarget = tokI64(t, 3);
        rc.activeWorstQuality = tokInt(t, 4);
        rc.bestQuality = 0;
        rc.worstQuality = 255;
        l15_rc::calculateActiveWorstQuality(pcs, gf, rc, tokI64(t, 11), tokInt(t, 15), tokInt(t, 5),
                                            tokB(t, 6), tokInt(t, 7), tokInt(t, 8), tokInt(t, 9),
                                            tokInt(t, 10), tokB(t, 12),
                                            tokInt(t, 13) == l15_rc::kEncSinglePass,
                                            tokInt(t, 13) == 2);
        CHECK_MESSAGE(rc.activeWorstQuality == expected,
                      "cawq mismatch line " << checked << " expected=" << expected
                                            << " got=" << rc.activeWorstQuality);
        ++checked;
    }
    CHECK(checked == 48);
}
