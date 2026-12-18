// P4-10: 10/12-bit qtx table diff-verify against the committed generator
// oracle (tools/golden_gen/expected_p4hbd.txt, produced by golden_p4hbd from
// the reference inv_transforms.c:3375-3464 CONFIG=1 tables). Every one of
// the 256 qindex values of all four tables is compared; no sampled subset.
#include <doctest.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "rc_arith.h"

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

std::vector<int> loadQtxRow(const std::string& rowName) {
    std::ifstream f(REPO_ROOT "/tools/golden_gen/expected_p4hbd.txt");
    REQUIRE(f.good());
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind(rowName, 0) != 0) continue;
        std::istringstream ss(line);
        std::string name;
        ss >> name;
        if (name != rowName) continue;
        std::vector<int> vals;
        int n = 0;
        while (ss >> n) vals.push_back(n);
        return vals;
    }
    return {};
}

}  // namespace

TEST_CASE("P4-10: 10/12-bit dc/ac qtx tables match the reference oracle (all 256 qindex values)") {
    const std::vector<int> dc10 = loadQtxRow("qtx10_dc");
    const std::vector<int> ac10 = loadQtxRow("qtx10_ac");
    const std::vector<int> dc12 = loadQtxRow("qtx12_dc");
    const std::vector<int> ac12 = loadQtxRow("qtx12_ac");
    REQUIRE(dc10.size() == 256u);
    REQUIRE(ac10.size() == 256u);
    REQUIRE(dc12.size() == 256u);
    REQUIRE(ac12.size() == 256u);
    int badDc10 = 0, badAc10 = 0, badDc12 = 0, badAc12 = 0;
    for (int q = 0; q < 256; ++q) {
        if (l15_rc::dcQuantQtx(q, 0, 10) != dc10[(std::size_t)q]) {
            ++badDc10;
            if (badDc10 == 1) MESSAGE("dc10 mismatch at q=" << q << " got "
                                      << l15_rc::dcQuantQtx(q, 0, 10) << " want " << dc10[(std::size_t)q]);
        }
        if (l15_rc::acQuantQtx(q, 0, 10) != ac10[(std::size_t)q]) ++badAc10;
        if (l15_rc::dcQuantQtx(q, 0, 12) != dc12[(std::size_t)q]) ++badDc12;
        if (l15_rc::acQuantQtx(q, 0, 12) != ac12[(std::size_t)q]) ++badAc12;
    }
    CHECK_EQ(badDc10, 0);
    CHECK_EQ(badAc10, 0);
    CHECK_EQ(badDc12, 0);
    CHECK_EQ(badAc12, 0);
    // Delta clamping (svt_aom_dc/ac_quant_qtx: clamp(qindex + delta, 0, 255)).
    CHECK_EQ(l15_rc::dcQuantQtx(10, -5, 10), dc10[5]);
    CHECK_EQ(l15_rc::acQuantQtx(250, 10, 10), ac10[255]);
    CHECK_EQ(l15_rc::dcQuantQtx(0, -10, 10), dc10[0]);
    CHECK_EQ(l15_rc::acQuantQtx(240, 30, 12), ac12[255]);
    // 8-bit arm unchanged.
    CHECK_EQ(l15_rc::dcQuantQtx(100, 0, 8), l15_rc::kDcQLookupQtx[100]);
    CHECK_EQ(l15_rc::acQuantQtx(100, 0, 8), l15_rc::kAcQLookupQtx[100]);
    // Context/weighted qindex->q helpers read the HBD tables too.
    CHECK_EQ(l15_rc::convertQindexToQ(100, 10), ac10[100] / 16.0);
    CHECK_EQ(l15_rc::convertQindexToQ(100, 12), ac12[100] / 64.0);
}

TEST_CASE("P4-10: qtx table boundaries and invalid bit depth") {
    CHECK_EQ(l15_rc::dcQuantQtx(0, 0, 10), 4);
    CHECK_EQ(l15_rc::acQuantQtx(0, 0, 10), 4);
    CHECK_EQ(l15_rc::dcQuantQtx(255, 0, 10), 5347);
    CHECK_EQ(l15_rc::acQuantQtx(255, 0, 10), 7312);
    CHECK_EQ(l15_rc::dcQuantQtx(0, 0, 12), 4);
    CHECK_EQ(l15_rc::acQuantQtx(0, 0, 12), 4);
    CHECK_EQ(l15_rc::dcQuantQtx(255, 0, 12), 21387);
    CHECK_EQ(l15_rc::acQuantQtx(255, 0, 12), 29247);
    // Out-of-range qindex clamps before the table lookup (all bit depths).
    CHECK_EQ(l15_rc::dcQuantQtx(-10, 0, 10), 4);
    CHECK_EQ(l15_rc::acQuantQtx(999, 0, 12), 29247);
    // Invalid bit depths keep the reference default arm (-1).
    CHECK_EQ(l15_rc::dcQuantQtx(100, 0, 9), -1);
    CHECK_EQ(l15_rc::acQuantQtx(100, 0, 9), -1);
}
