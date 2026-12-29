// Direct compiled-oracle generator for svt_av1_fdct32_new_N2.
// Includes the pinned vendored transforms.c, not an extracted transcription.
// Build target: golden_fdct32_n2 (MSVC; see CMakeLists.txt).
#include <stdio.h>
#include <stdint.h>
#include "../../third_party/SVT-AV1/Source/Lib/Codec/transforms.c"

int main(void) {
    static const int32_t input[64] = {
        -244,-207,-170,-133,-96,-59,-22,15,52,89,126,163,200,237,
        -237,-200,-163,-126,-89,-52,-15,22,59,96,133,170,207,244,
        -230,-193,-156,-119,-82,-45,-8,29,66,103,140,177,214,251,
        -223,-186,-149,-112,-75,-38,-1,36,73,110,147,184,221,
        -253,-216,-179,-142,-105,-68,-31,6,43
    };
    static const int cosBits[] = {11, 12, 13};
    int32_t output[64];
    puts("fdct32_n2_vendor_v1");
    printf("input");
    for (int i = 0; i < 64; ++i) printf(" %d", input[i]);
    printf("\n");
    for (size_t c = 0; c < sizeof(cosBits) / sizeof(cosBits[0]); ++c) {
        for (int i = 0; i < 64; ++i) output[i] = 0x12345678;
        svt_av1_fdct32_new_N2(input, output, (int8_t)cosBits[c], NULL);
        printf("cos_bit %d\noutput", cosBits[c]);
        for (int i = 0; i < 32; ++i) printf(" %d", output[i]);
        printf("\n");
    }
    return 0;
}
