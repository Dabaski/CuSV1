// tools/golden_gen/main_p4lossless.c
// G-P4LOSSLESS: the P4-9 lossless oracle. #includes composition.c
// (svtd_p4lossless_drive): 6 lossless header cells (coded_lossless q0:
// 64x64/128x128 4:2:0 and mono, 176x144, superres 12 all_lossless=0) and 8
// independent 4x4 WHT/quant/reconstruction rows (zero residual, eob==1
// iwht4x4_1 arm, negative/full-range blocks). stdout = expected_p4lossless.txt,
// replayed by src/l8_bitstream/tests/test_p4_9_lossless.cpp (header rows)
// and src/l6_pipeline/tests/test_p4_9_lossless.cpp (WHT rows).
//
// Deliberately separate from the main GATE (expected_primitives.txt stays
// untouched) and from expected_p4hdr.txt (no prior golden row moves).
#include "composition.c"

int main(void) {
    return svtd_p4lossless_drive();
}
