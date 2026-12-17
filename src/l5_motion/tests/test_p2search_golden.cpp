// G4c/G4d independent-oracle golden test for the l5 subpel-search surface
// (mcomp.c subpel helpers + the two subpel trees, av1me.c OBMC subpel +
// search_step_table) and the l6 md_subpel_search rows.
//
// The expected values in tools/golden_gen/expected_p2search.txt come from the
// COMPILED SVT C (tools/golden_gen/main_p2search.c driving svt_p2search_gen.c,
// the verbatim extracts from extract_p2search.ps1). They are NOT the port's
// own outputs and NOT hand-typed literals, so a shared misreading between
// port and test cannot pass both sides.
//
// Every golden row carries ALL its scalar inputs; the replay test rebuilds
// the identical call from the line alone. The big fixtures (planes, mvcost
// tables, wsrc/mask arrays) and the variance / upsampled-pred shims are the
// shared scaffolding mirrored verbatim from main_p2search.c - INPUTS to the
// extracted searches, not expected values.
//
// COMPARISON DISCIPLINE: every golden output is an integer, compared
// EXACTLY. Parse failure, missing file, or an unknown function token is a
// HARD failure - a truncated golden must never read as green.

#include <doctest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

std::vector<std::vector<std::string>> loadGoldenLines() {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p2search.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "golden file missing: " << path);
    std::vector<std::vector<std::string>> lines;
    std::string line;
    while (std::getline(f, line)) {
        REQUIRE_MESSAGE(!line.empty(), "empty line in golden: " << path);
        REQUIRE_MESSAGE(line.back() != '\r', "CRLF line in golden: " << path);
        std::istringstream ss(line);
        std::vector<std::string> tok;
        std::string t;
        while (ss >> t) tok.push_back(t);
        REQUIRE_MESSAGE(tok.size() >= 2, "malformed golden line: " << line);
        lines.push_back(tok);
    }
    REQUIRE_MESSAGE(lines.size() > 200, "golden file suspiciously small: " << lines.size());
    return lines;
}

int tokInt(const std::vector<std::string>& t, int i) { return std::atoi(t[i].c_str()); }
unsigned tokU(const std::vector<std::string>& t, int i) { return (unsigned)std::strtoul(t[i].c_str(), nullptr, 10); }

}  // namespace

// P2-1 skeleton: the golden exists, is LF-only, carries every G4c/G4d row
// family, and every token is a known family. The per-family arithmetic replay
// is added by P2-2..P2-4.
TEST_CASE("golden g4c/g4d: expected_p2search.txt is present, LF-only and complete") {
    const auto lines = loadGoldenLines();
    int cnt_step = 0, cnt_uppred = 0, cnt_upsetup = 0, cnt_cbf = 0, cnt_cb = 0, cnt_flc = 0, cnt_slc2 = 0,
        cnt_flcf = 0, cnt_slcf = 0, cnt_tlcf = 0, cnt_treep = 0, cnt_tree = 0, cnt_mdc = 0, cnt_obmcpref = 0,
        cnt_obmcsetup = 0, cnt_obmc = 0;
    for (const auto& t : lines) {
        const std::string& k = t[0];
        if (k == "g4d_step") ++cnt_step;
        else if (k == "g4c_uppred") ++cnt_uppred;
        else if (k == "g4c_upsetup") ++cnt_upsetup;
        else if (k == "g4c_cbf") ++cnt_cbf;
        else if (k == "g4c_cb") ++cnt_cb;
        else if (k == "g4c_flc") ++cnt_flc;
        else if (k == "g4c_slc2") ++cnt_slc2;
        else if (k == "g4c_flcf") ++cnt_flcf;
        else if (k == "g4c_slcf") ++cnt_slcf;
        else if (k == "g4c_tlcf") ++cnt_tlcf;
        else if (k == "g4c_treep") ++cnt_treep;
        else if (k == "g4c_tree") ++cnt_tree;
        else if (k == "g4c_mdc") ++cnt_mdc;
        else if (k == "g4d_obmcpref") ++cnt_obmcpref;
        else if (k == "g4d_obmcsetup") ++cnt_obmcsetup;
        else if (k == "g4d_obmc") ++cnt_obmc;
        else FAIL("unknown golden token: " << k);
    }
    CHECK(cnt_step == 12);
    CHECK(cnt_uppred > 0);
    CHECK(cnt_upsetup > 0);
    CHECK(cnt_cbf > 0);
    CHECK(cnt_cb > 0);
    CHECK(cnt_flc > 0);
    CHECK(cnt_slc2 > 0);
    CHECK(cnt_flcf > 0);
    CHECK(cnt_slcf > 0);
    CHECK(cnt_tlcf > 0);
    CHECK(cnt_treep > 0);
    CHECK(cnt_tree > 0);
    CHECK(cnt_mdc > 0);
    CHECK(cnt_obmcpref > 0);
    CHECK(cnt_obmcsetup > 0);
    CHECK(cnt_obmc > 0);
}
