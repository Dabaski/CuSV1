// RC1: the resource_coordination_process.c film-grain seed + delta-q-res
// arithmetic port.
// 1:1 targets: assign_film_grain_random_seed (:310-:317) and
// get_delta_q_res (:319-:342) with the quantizer_to_qindex table
// (md_process.c:20-23) duplicated from l15 (l18 cannot link l15; the SYM1
// precedent). The seed walk is exhaustive over its 65536-entry state
// space; the qindex ladder is enumerated over the whole qp domain.
#include <doctest.h>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "rccoord.h"

namespace {

std::vector<int> parseReferenceQindexTable() {
    // The RC1/AN14 precedent: the runtime oracle parses the reference file
    // itself and diff-verifies the transcription.
    std::ifstream f(REPO_ROOT "/third_party/SVT-AV1/Source/Lib/Codec/md_process.c");
    std::vector<int> table;
    std::string line;
    bool inTable = false;
    while (std::getline(f, line)) {
        if (line.find("quantizer_to_qindex[64]") != std::string::npos) {
            inTable = true;
            continue;
        }
        if (!inTable) {
            continue;
        }
        std::string digits;
        for (char c : line) {
            if (isdigit((unsigned char)c)) {
                digits += c;
            } else if (c == ',') {
                if (!digits.empty()) {
                    table.push_back(std::stoi(digits));
                    digits.clear();
                }
            } else if (c == '}') {
                if (!digits.empty()) {
                    table.push_back(std::stoi(digits));
                }
                return table;
            }
        }
    }
    return table;
}

} // namespace

// assign_film_grain_random_seed (resource_coordination_process.c:310-:317):
// the seed is consumed, advanced by 3381, and 7391 is added on a zero wrap
// so the seed never becomes 0.
TEST_CASE("filmGrainSeed advances by 3381 and never lands on zero") {
    l18_picmgmt::RcCoordCarrier pcs;
    pcs.scsFilmGrainRandomSeed = 0;

    // Exhaustive: walk the whole 16-bit state space and check every
    // property.
    std::uint32_t seedChecked = 0;
    for (unsigned start = 0; start < 65536; ++start) {
        ++seedChecked;
        pcs.scsFilmGrainRandomSeed = (std::uint16_t)start;
        l18_picmgmt::assignFilmGrainRandomSeed(&pcs);
        std::uint16_t consumed = (std::uint16_t)start;
        if (pcs.frameHdrRandomSeed != consumed) {
            CHECK_MESSAGE(false, "consumed seed mismatch at start=" << start);
            return;
        }
        std::uint16_t next = (std::uint16_t)(start + 3381);
        if (next == 0) {
            next = (std::uint16_t)(next + 7391);
        }
        if (pcs.scsFilmGrainRandomSeed != next) {
            CHECK_MESSAGE(false, "next seed mismatch at start=" << start << " got=" << pcs.scsFilmGrainRandomSeed
                                                                << " expected=" << next);
            return;
        }
        if (pcs.scsFilmGrainRandomSeed == 0) {
            CHECK_MESSAGE(false, "seed hit zero at start=" << start);
            return;
        }
    }
    CHECK_EQ(seedChecked, 65536u);
}

// The wrap boundary: 65536 - 3381 = 62155 is the last seed whose +3381
// wraps to 0 and takes the +7391 bump; 62156 lands on 1 directly.
TEST_CASE("filmGrainSeed wrap boundary pins") {
    l18_picmgmt::RcCoordCarrier pcs;
    pcs.scsFilmGrainRandomSeed = 62155;
    l18_picmgmt::assignFilmGrainRandomSeed(&pcs);
    CHECK(pcs.frameHdrRandomSeed == 62155);
    CHECK(pcs.scsFilmGrainRandomSeed == 7391); // (62155+3381)=0 -> +7391

    pcs.scsFilmGrainRandomSeed = 62156;
    l18_picmgmt::assignFilmGrainRandomSeed(&pcs);
    CHECK(pcs.frameHdrRandomSeed == 62156);
    CHECK(pcs.scsFilmGrainRandomSeed == 1); // 62156+3381 = 65537 -> 1
}

// get_delta_q_res (resource_coordination_process.c:319-:342): the qindex
// ladder 160/120/80 against the quantizer_to_qindex table, gated on
// enable_variance_boost.
TEST_CASE("deltaQRes ladder matches the reference table over the whole qp domain") {
    std::vector<int> ref = parseReferenceQindexTable();
    REQUIRE(ref.size() == 64);

    std::uint32_t qpChecked = 0;
    for (int qp = 0; qp < 64; ++qp) {
        ++qpChecked;
        // Boost off: DEFAULT_DELTA_Q_RES (1) regardless of qp.
        CHECK(l18_picmgmt::deltaQRes((std::uint8_t)qp, false) == 1);

        // Boost on: the qindex ladder.
        int qindex = ref[qp];
        int expected;
        if (qindex >= 160) {
            expected = 8;
        } else if (qindex >= 120) {
            expected = 4;
        } else if (qindex >= 80) {
            expected = 2;
        } else {
            expected = 1;
        }
        int got = l18_picmgmt::deltaQRes((std::uint8_t)qp, true);
        if (got != expected) {
            CHECK_MESSAGE(false, "deltaQRes mismatch at qp=" << qp << " qindex=" << qindex << " got=" << got
                                                             << " expected=" << expected);
            return;
        }
    }
    CHECK_EQ(qpChecked, 64u);
}

// The ladder's band edges in qp terms (quantizer_to_qindex[qp] = 4*qp for
// qp <= 60): qindex >= 160 first at qp 40, >= 120 at qp 30, >= 80 at qp 20.
TEST_CASE("deltaQRes ladder band edges") {
    CHECK(l18_picmgmt::deltaQRes(19, true) == 1);  // qindex 76
    CHECK(l18_picmgmt::deltaQRes(20, true) == 2);  // qindex 80: >= 80 band
    CHECK(l18_picmgmt::deltaQRes(29, true) == 2);  // qindex 116
    CHECK(l18_picmgmt::deltaQRes(30, true) == 4);  // qindex 120: >= 120 band
    CHECK(l18_picmgmt::deltaQRes(39, true) == 4);  // qindex 156
    CHECK(l18_picmgmt::deltaQRes(40, true) == 8);  // qindex 160: >= 160 band
    CHECK(l18_picmgmt::deltaQRes(63, true) == 8);  // qindex 255
}
