// RE5: svt_aom_get_me_qindex (md_rate_estimation.c:1075-:1102, 25 nb).
// Independent oracle: the reference arithmetic transcribed on issue-side
// constants, never shared with the port.
#include <doctest.h>
#include <cstdint>

#include "rate_est.h"

namespace {

std::uint8_t oracleGetMeQindex(const std::uint16_t* b64MeQindex, std::uint32_t alignedWidth,
                             std::uint32_t alignedHeight, std::uint32_t sbIndex, std::uint32_t sbOrgX,
                             std::uint32_t sbOrgY, bool isSb128) {
    if (!isSb128) {
        return (std::uint8_t)b64MeQindex[sbIndex];
    }
    const std::uint32_t picWidthInB64 = (alignedWidth + 63) / 64;
    const std::uint32_t picHeightInB64 = (alignedHeight + 63) / 64;
    const std::uint32_t xB64Index = sbOrgX / 64;
    const std::uint32_t yB64Index = sbOrgY / 64;
    const std::uint32_t b64Index = xB64Index + yB64Index * picWidthInB64;
    std::uint8_t validB64Cnt = 1;
    std::uint16_t sumMeQindex = b64MeQindex[b64Index];
    if ((xB64Index + 1) < picWidthInB64) {
        sumMeQindex += b64MeQindex[b64Index + 1];
        validB64Cnt++;
    }
    if ((yB64Index + 1) < picHeightInB64) {
        sumMeQindex += b64MeQindex[b64Index + picWidthInB64];
        validB64Cnt++;
    }
    if (validB64Cnt == 3) {
        sumMeQindex += b64MeQindex[b64Index + 1 + picWidthInB64];
        validB64Cnt++;
    }
    return (std::uint8_t)(sumMeQindex / validB64Cnt);
}

}  // namespace

TEST_CASE("RE5 getMeQindex: the non-sb128 arm is a direct index") {
    const std::uint16_t b64[4] = { 17, 34, 51, 68 };
    const l16_rdo::MeQindexCtx ctx{ b64, 128, 128 };
    const l16_rdo::MeSb sb{ 2, 100, 300 };
    CHECK(l16_rdo::getMeQindex(ctx, sb, false) == 51);
    CHECK(l16_rdo::getMeQindex(ctx, sb, false) == oracleGetMeQindex(b64, 128, 128, 2, 100, 300, false));
}

TEST_CASE("RE5 getMeQindex: the sb128 corner arm (single cell)") {
    const std::uint16_t b64[4] = { 10, 20, 30, 40 };
    const l16_rdo::MeQindexCtx ctx{ b64, 128, 128 };
    const l16_rdo::MeSb sb{ 3, 64, 64 };  // bottom-right cell of the 2x2 grid
    CHECK(l16_rdo::getMeQindex(ctx, sb, true) == 40);
    CHECK(l16_rdo::getMeQindex(ctx, sb, true) == oracleGetMeQindex(b64, 128, 128, 3, 64, 64, true));
}

TEST_CASE("RE5 getMeQindex: the sb128 interior arm with the cnt==3 4th-cell (2x2 grid, top-left)") {
    const std::uint16_t b64[4] = { 10, 20, 30, 40 };
    const l16_rdo::MeQindexCtx ctx{ b64, 128, 128 };
    const l16_rdo::MeSb sb{ 0, 0, 0 };  // top-left cell
    CHECK(l16_rdo::getMeQindex(ctx, sb, true) == 25);  // (10+20+30+40)/4 = 25
    CHECK(l16_rdo::getMeQindex(ctx, sb, true) == oracleGetMeQindex(b64, 128, 128, 0, 0, 0, true));
}

TEST_CASE("RE5 getMeQindex: the sb128 interior arm (1-wide strip, cnt==2)") {
    const std::uint16_t b64[6] = { 10, 20, 30, 40, 50, 60 };
    const l16_rdo::MeQindexCtx ctx{ b64, 192, 64 };  // 3 wide, 1 tall
    const l16_rdo::MeSb sb{ 1, 64, 0 };  // middle-top cell
    // cnt starts 1 (q[1]); x+1=2 < 3 -> add q[2] -> cnt 2; y+1=1 !< 1 -> no; cnt==2 != 3 -> no 4th cell
    CHECK(l16_rdo::getMeQindex(ctx, sb, true) == 25);  // (20+30)/2 = 25
    CHECK(l16_rdo::getMeQindex(ctx, sb, true) == oracleGetMeQindex(b64, 192, 64, 1, 64, 0, true));
}

TEST_CASE("RE5 getMeQindex: the sb128 cnt==3 arm (3-wide x 2-high grid, top-left)") {
    const std::uint16_t b64[6] = { 10, 20, 30, 40, 50, 60 };
    const l16_rdo::MeQindexCtx ctx{ b64, 192, 128 };  // 3 wide, 2 tall
    const l16_rdo::MeSb sb{ 0, 0, 0 };  // top-left cell
    // cnt=1; x+1=1 < 3 -> add q[1] -> cnt 2; y+1=1 < 2 -> add q[3] -> cnt 3; cnt==3 -> add q[1+3=4] -> cnt 4
    CHECK(l16_rdo::getMeQindex(ctx, sb, true) == 30);  // (10+20+40+50)/4 = 30
    CHECK(l16_rdo::getMeQindex(ctx, sb, true) == oracleGetMeQindex(b64, 192, 128, 0, 0, 0, true));
}
