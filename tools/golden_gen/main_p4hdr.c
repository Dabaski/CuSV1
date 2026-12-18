// tools/golden_gen/main_p4hdr.c
// G-P4HDR: the P4-1 header-parameterization oracle. #includes composition.c
// (whose svtd_p4_* walk is the independent spec-order header writer for the
// new cells); stdout = expected_p4hdr.txt, replayed against the generic
// bitstream::assembleStream writer by
// src/l8_bitstream/tests/test_p4_1_header_config.cpp.
//
// Rows: <cellId> <nbytes> <hex bytes...> - the complete TD + SPS OBU +
// OBU_FRAME(s) stream for each cell. The 12 cells cover the header surface
// the 21 committed artifacts do not: 128x64 / 192x128 / 176x144 geometry
// (incl. non-power-of-two SPS max dims), render-size != frame, superres
// denominators 9..16 and 8-with-enable_superres, mono at a new geometry, q0
// color (coded_lossless header), a 2-frame all-intra stream (still_picture
// 0), and non-pow2 mono.
//
// Deliberately separate from the main GATE (expected_primitives.txt stays
// 920,805 B / 442 lines): this oracle pins the new generic writer only and
// does not move any committed artifact or existing gate line.
#include "composition.c"

int main(void) {
    return svtd_p4_drive();
}
