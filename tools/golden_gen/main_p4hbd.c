// tools/golden_gen/main_p4hbd.c
// G-P4HBD: the P4-10 10-bit keyframe oracle. #includes composition.c
// (svtd_p4hbd_drive): 2 ten-bit 4:2:0 keyframe header cells (high_bitdepth 1,
// MAIN profile) and all 256 qindex values of the reference 10/12-bit dc/ac
// qtx tables (inv_transforms.c:3375-3464). stdout = expected_p4hbd.txt.
//
// Deliberately separate from the main GATE (expected_primitives.txt stays
// untouched) and from expected_p4lossless.txt / expected_p4hdr.txt.
#include "composition.c"

int main(void) {
    return svtd_p4hbd_drive();
}
