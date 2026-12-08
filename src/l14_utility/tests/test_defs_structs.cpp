// W20/A13 S3 - the definitions.h data-carrier structs that grep-verified as
// genuinely NOT-yet-landed. Reference:
// third_party/SVT-AV1/Source/Lib/Codec/definitions.h.
// Plain-struct ports follow the l14 CodedBlockStats/MiniGopStats precedent
// (utility.h:142-162). Coverage-only (W20/A13).
#include <array>
#include <doctest.h>
#include <defs.h>

using namespace l14_utility;

// definitions.h:97-105 - the seven VQ sharpness control fields, in order.
TEST_CASE("S3 SharpnessCtrls field layout") {
    SharpnessCtrls c{};
    c.scene_transition = 1;
    c.tf = 2;
    c.unipred_bias = 3;
    c.ifs = 4;
    c.cdef = 5;
    c.restoration = 6;
    c.rdoq = 7;
    CHECK(c.scene_transition == 1);
    CHECK(c.tf == 2);
    CHECK(c.unipred_bias == 3);
    CHECK(c.ifs == 4);
    CHECK(c.cdef == 5);
    CHECK(c.restoration == 6);
    CHECK(c.rdoq == 7);
}

// definitions.h:107-109 - VqCtrls wraps a single SharpnessCtrls.
TEST_CASE("S3 VqCtrls wraps SharpnessCtrls") {
    VqCtrls v{};
    v.sharpness_ctrls.cdef = 9;
    CHECK(v.sharpness_ctrls.cdef == 9);
    CHECK(sizeof(VqCtrls) == sizeof(SharpnessCtrls));
}

// definitions.h:1655-1672 - the LoopFilter deblock carrier. Dependency
// constants: REF_FRAMES = 8 (definitions.h:1367, S1), MAX_MODE_LF_DELTAS = 2
// (definitions.h:389, landed l10 deblock_driver.h:47).
TEST_CASE("S3 LoopFilter field layout") {
    LoopFilter lf{};
    lf.filter_level[0] = 10;
    lf.filter_level[1] = 20;
    lf.filter_level_u = 5;
    lf.filter_level_v = 6;
    lf.sharpness_level = 3;
    lf.mode_ref_delta_enabled = 1;
    lf.mode_ref_delta_update = 0;
    lf.ref_deltas[0] = -1;
    lf.ref_deltas[7] = 2;
    lf.mode_deltas[0] = 1;
    lf.mode_deltas[1] = -1;
    lf.combine_vert_horz_lf = 1;
    CHECK(lf.filter_level[0] == 10);
    CHECK(lf.filter_level[1] == 20);
    CHECK(lf.filter_level_u == 5);
    CHECK(lf.filter_level_v == 6);
    CHECK(lf.sharpness_level == 3);
    CHECK(lf.mode_ref_delta_enabled == 1);
    CHECK(lf.mode_ref_delta_update == 0);
    CHECK(lf.ref_deltas[0] == -1);
    CHECK(lf.ref_deltas[7] == 2);
    CHECK(lf.mode_deltas[0] == 1);
    CHECK(lf.mode_deltas[1] == -1);
    CHECK(lf.combine_vert_horz_lf == 1);
    // array extents pinned to the reference
    CHECK(std::extent<decltype(lf.ref_deltas)>::value == 8);
    CHECK(std::extent<decltype(lf.mode_deltas)>::value == 2);
}

// definitions.h:1678-1682 - the SIMD-aligned LoopFilterThresh. The three
// 16-byte arrays are DECLARE_ALIGNED(SIMD_WIDTH=16) in the reference; the
// port carries 16-byte alignment.
TEST_CASE("S3 LoopFilterThresh aligned arrays") {
    LoopFilterThresh t{};
    t.mblim[0] = 7;
    t.lim[15] = 8;
    t.hev_thr[3] = 9;
    CHECK(t.mblim[0] == 7);
    CHECK(t.lim[15] == 8);
    CHECK(t.hev_thr[3] == 9);
    CHECK(alignof(LoopFilterThresh) >= 16);
    CHECK(sizeof(t.mblim) == 16);
    CHECK(sizeof(t.lim) == 16);
    CHECK(sizeof(t.hev_thr) == 16);
}

// definitions.h:1684-1687 - LoopFilterInfoN. Extents: lfthr[MAX_LOOP_FILTER+1
// = 64], lvl[MAX_PLANES=3][MAX_SEGMENTS=8][2][REF_FRAMES=8][MAX_MODE_LF_DELTAS
// = 2]. MAX_PLANES = 3 from the Plane enum (definitions.h:683, landed D1c);
// MAX_LOOP_FILTER = 63 (S1).
TEST_CASE("S3 LoopFilterInfoN extents") {
    LoopFilterInfoN info{};
    info.lfthr[0].mblim[0] = 1;
    info.lvl[0][0][0][0][0] = 2;
    info.lvl[2][7][1][7][1] = 3;
    CHECK(info.lfthr[0].mblim[0] == 1);
    CHECK(info.lvl[0][0][0][0][0] == 2);
    CHECK(info.lvl[2][7][1][7][1] == 3);
    CHECK(std::extent<decltype(info.lfthr)>::value == 64);
    CHECK(std::extent<decltype(info.lvl), 0>::value == 3);
    CHECK(std::extent<decltype(info.lvl), 1>::value == 8);
    CHECK(std::extent<decltype(info.lvl), 4>::value == 2);
}

// definitions.h:2155-2161 - the StatStruct statistics carrier.
TEST_CASE("S3 StatStruct field layout") {
    StatStruct s{};
    s.poc = 123456789ULL;
    s.total_num_bits = 987654321ULL;
    s.qindex = 100;
    s.worst_qindex = 200;
    s.temporal_layer_index = 5;
    CHECK(s.poc == 123456789ULL);
    CHECK(s.total_num_bits == 987654321ULL);
    CHECK(s.qindex == 100);
    CHECK(s.worst_qindex == 200);
    CHECK(s.temporal_layer_index == 5);
}