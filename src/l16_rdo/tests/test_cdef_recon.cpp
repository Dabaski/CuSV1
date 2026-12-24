// l16_rdo A4 slice 9 - set_cdef_recon_controls (enc_mode_config.c:1208-1238, 33 nb).
// Independent oracle: the reference's scalar constants transcribed on the
// four arms + OFF, never shared with the port.
#include <doctest.h>
#include <cstdint>

#include "md_config.h"

TEST_CASE("l16_rdo setCdefReconCtrls: OFF arm (level 0) zeroes all three fields") {
    l16_rdo::CdefReconCtrlsMd ctrls{};
    ctrls.zeroFsCostBias = 999;
    ctrls.zeroFilterStrengthLvl = 9;
    ctrls.prevCdefDistTh = 999;
    l16_rdo::setCdefReconCtrls(ctrls, 0);
    CHECK(ctrls.zeroFsCostBias == 0);
    CHECK(ctrls.zeroFilterStrengthLvl == 0);
    CHECK(ctrls.prevCdefDistTh == 0);
}

TEST_CASE("l16_rdo setCdefReconCtrls: levels 1-4 arm scalars (off the reference table)") {
    struct Case { int lvl; int bias, lvl2, th; };
    const std::vector<Case> cases = {
        {1, 61, 2, 10},
        {2, 61, 3, 10},
        {3, 60, 3, 10},
        {4, 58, 3, 10},
    };
    for (const auto& c : cases) {
        l16_rdo::CdefReconCtrlsMd ctrls{};
        ctrls.zeroFsCostBias = 999;
        ctrls.zeroFilterStrengthLvl = 9;
        ctrls.prevCdefDistTh = 999;
        l16_rdo::setCdefReconCtrls(ctrls, (std::uint8_t)c.lvl);
        CHECK(ctrls.zeroFsCostBias == (std::uint16_t)c.bias);
        CHECK(ctrls.zeroFilterStrengthLvl == (std::uint8_t)c.lvl2);
        CHECK(ctrls.prevCdefDistTh == (std::uint16_t)c.th);
    }
}