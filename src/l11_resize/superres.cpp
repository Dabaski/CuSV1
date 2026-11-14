// l11_resize - A11F: the resize.c superres decision surface.
// The 1:1 reference is third_party/SVT-AV1
// (commit fd116158a00986d923db8a1fdddd0dbd5fd0e240).

#include <superres.h>

#include <cospi_tables.inc>

namespace resize {

namespace {

// round_shift (inv_transforms.h:265-:268), verbatim minus the assert.
// half_btf (inv_transforms.h:270-:291), verbatim minus the
// CONFIG_COEFFICIENT_RANGE_CHECKING assert (dead in this build).

}  // namespace

// 1:1 port of svt_aom_get_denom_idx (resize.c:1444-:1447).
std::uint8_t getDenomIdx(std::uint8_t scale_denom) {
    std::uint8_t denom_idx = (std::uint8_t)(scale_denom - kScaleNumerator);
    return denom_idx;
}

// 1:1 port of coded_to_superres_mi (resize.h:71-73).
std::int32_t codedToSuperresMi(std::int32_t mi_col, std::int32_t denom) {
    return (mi_col * denom + kScaleNumerator / 2) / kScaleNumerator;
}

// 1:1 port of round_shift (inv_transforms.h:265-:268); the assert(bit >= 1)
// is dead under NDEBUG.
std::int32_t roundShift(std::int64_t value, std::int32_t bit) {
    return (std::int32_t)((value + (1ll << (bit - 1))) >> bit);
}

// 1:1 port of half_btf (inv_transforms.h:270-:291); the
// CONFIG_COEFFICIENT_RANGE_CHECKING assert is dead in this build.
std::int32_t halfBtf(std::int32_t w0, std::int32_t in0, std::int32_t w1, std::int32_t in1,
                     std::int32_t bit) {
    std::int64_t result_64 = (std::int64_t)(w0 * in0) + (std::int64_t)(w1 * in1);
    std::int64_t intermediate = result_64 + (1LL << (bit - 1));
    return (std::int32_t)(intermediate >> bit);
}

// 1:1 port of svt_av1_round_shift_array_c (inv_transforms.c:2449-:2464).
void roundShiftArray(std::int32_t* arr, std::int32_t size, std::int32_t bit) {
    if (bit == 0) {
        return;
    }
    if (bit > 0) {
        for (std::int32_t i = 0; i < size; i++) {
            arr[i] = roundShift(arr[i], bit);
        }
    } else {
        for (std::int32_t i = 0; i < size; i++) {
            arr[i] = arr[i] * (1 << (-bit));
        }
    }
}

// cospi_arr (inv_transforms.h:245-:246) restricted to the two bits the 16x4
// DCT-only path consumes: 12 and 13.
const std::int32_t* cospiRow(std::int32_t bit) {
    return bit == 12 ? kCospiBit12 : kCospiBit13;
}

void fdct4(const std::int32_t* input, std::int32_t* output, std::int8_t cos_bit, const std::int8_t* stage_range) {
    (void)stage_range;
    const std::int32_t* cospi;

    std::int32_t *bf0, *bf1;
    std::int32_t step[4];

    // stage 0;

    // stage 1;
    bf1    = output;
    bf1[0] = input[0] + input[3];
    bf1[1] = input[1] + input[2];
    bf1[2] = -input[2] + input[1];
    bf1[3] = -input[3] + input[0];

    // stage 2
    cospi  = cospiRow(cos_bit);
    bf0    = output;
    bf1    = step;
    bf1[0] = halfBtf(cospi[32], bf0[0], cospi[32], bf0[1], cos_bit);
    bf1[1] = halfBtf(-cospi[32], bf0[1], cospi[32], bf0[0], cos_bit);
    bf1[2] = halfBtf(cospi[48], bf0[2], cospi[16], bf0[3], cos_bit);
    bf1[3] = halfBtf(cospi[48], bf0[3], -cospi[16], bf0[2], cos_bit);

    // stage 3
    bf0    = step;
    bf1    = output;
    bf1[0] = bf0[0];
    bf1[1] = bf0[2];
    bf1[2] = bf0[1];
    bf1[3] = bf0[3];
}

void fdct16(const std::int32_t* input, std::int32_t* output, std::int8_t cos_bit, const std::int8_t* stage_range) {
    (void)stage_range;
    const std::int32_t* cospi;

    std::int32_t *bf0, *bf1;
    std::int32_t step[16];

    // stage 0;

    // stage 1;
    bf1     = output;
    bf1[0]  = input[0] + input[15];
    bf1[1]  = input[1] + input[14];
    bf1[2]  = input[2] + input[13];
    bf1[3]  = input[3] + input[12];
    bf1[4]  = input[4] + input[11];
    bf1[5]  = input[5] + input[10];
    bf1[6]  = input[6] + input[9];
    bf1[7]  = input[7] + input[8];
    bf1[8]  = -input[8] + input[7];
    bf1[9]  = -input[9] + input[6];
    bf1[10] = -input[10] + input[5];
    bf1[11] = -input[11] + input[4];
    bf1[12] = -input[12] + input[3];
    bf1[13] = -input[13] + input[2];
    bf1[14] = -input[14] + input[1];
    bf1[15] = -input[15] + input[0];

    // stage 2
    cospi   = cospiRow(cos_bit);
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0] + bf0[7];
    bf1[1]  = bf0[1] + bf0[6];
    bf1[2]  = bf0[2] + bf0[5];
    bf1[3]  = bf0[3] + bf0[4];
    bf1[4]  = -bf0[4] + bf0[3];
    bf1[5]  = -bf0[5] + bf0[2];
    bf1[6]  = -bf0[6] + bf0[1];
    bf1[7]  = -bf0[7] + bf0[0];
    bf1[8]  = bf0[8];
    bf1[9]  = bf0[9];
    bf1[10] = halfBtf(-cospi[32], bf0[10], cospi[32], bf0[13], cos_bit);
    bf1[11] = halfBtf(-cospi[32], bf0[11], cospi[32], bf0[12], cos_bit);
    bf1[12] = halfBtf(cospi[32], bf0[12], cospi[32], bf0[11], cos_bit);
    bf1[13] = halfBtf(cospi[32], bf0[13], cospi[32], bf0[10], cos_bit);
    bf1[14] = bf0[14];
    bf1[15] = bf0[15];

    // stage 3
    cospi   = cospiRow(cos_bit);
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0] + bf0[3];
    bf1[1]  = bf0[1] + bf0[2];
    bf1[2]  = -bf0[2] + bf0[1];
    bf1[3]  = -bf0[3] + bf0[0];
    bf1[4]  = bf0[4];
    bf1[5]  = halfBtf(-cospi[32], bf0[5], cospi[32], bf0[6], cos_bit);
    bf1[6]  = halfBtf(cospi[32], bf0[6], cospi[32], bf0[5], cos_bit);
    bf1[7]  = bf0[7];
    bf1[8]  = bf0[8] + bf0[11];
    bf1[9]  = bf0[9] + bf0[10];
    bf1[10] = -bf0[10] + bf0[9];
    bf1[11] = -bf0[11] + bf0[8];
    bf1[12] = -bf0[12] + bf0[15];
    bf1[13] = -bf0[13] + bf0[14];
    bf1[14] = bf0[14] + bf0[13];
    bf1[15] = bf0[15] + bf0[12];

    // stage 4
    cospi   = cospiRow(cos_bit);
    bf0     = output;
    bf1     = step;
    bf1[0]  = halfBtf(cospi[32], bf0[0], cospi[32], bf0[1], cos_bit);
    bf1[1]  = halfBtf(-cospi[32], bf0[1], cospi[32], bf0[0], cos_bit);
    bf1[2]  = halfBtf(cospi[48], bf0[2], cospi[16], bf0[3], cos_bit);
    bf1[3]  = halfBtf(cospi[48], bf0[3], -cospi[16], bf0[2], cos_bit);
    bf1[4]  = bf0[4] + bf0[5];
    bf1[5]  = -bf0[5] + bf0[4];
    bf1[6]  = -bf0[6] + bf0[7];
    bf1[7]  = bf0[7] + bf0[6];
    bf1[8]  = bf0[8];
    bf1[9]  = halfBtf(-cospi[16], bf0[9], cospi[48], bf0[14], cos_bit);
    bf1[10] = halfBtf(-cospi[48], bf0[10], -cospi[16], bf0[13], cos_bit);
    bf1[11] = bf0[11];
    bf1[12] = bf0[12];
    bf1[13] = halfBtf(cospi[48], bf0[13], -cospi[16], bf0[10], cos_bit);
    bf1[14] = halfBtf(cospi[16], bf0[14], cospi[48], bf0[9], cos_bit);
    bf1[15] = bf0[15];

    // stage 5
    cospi   = cospiRow(cos_bit);
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[1];
    bf1[2]  = bf0[2];
    bf1[3]  = bf0[3];
    bf1[4]  = halfBtf(cospi[56], bf0[4], cospi[8], bf0[7], cos_bit);
    bf1[5]  = halfBtf(cospi[24], bf0[5], cospi[40], bf0[6], cos_bit);
    bf1[6]  = halfBtf(cospi[24], bf0[6], -cospi[40], bf0[5], cos_bit);
    bf1[7]  = halfBtf(cospi[56], bf0[7], -cospi[8], bf0[4], cos_bit);
    bf1[8]  = bf0[8] + bf0[9];
    bf1[9]  = -bf0[9] + bf0[8];
    bf1[10] = -bf0[10] + bf0[11];
    bf1[11] = bf0[11] + bf0[10];
    bf1[12] = bf0[12] + bf0[13];
    bf1[13] = -bf0[13] + bf0[12];
    bf1[14] = -bf0[14] + bf0[15];
    bf1[15] = bf0[15] + bf0[14];

    // stage 6
    cospi   = cospiRow(cos_bit);
    bf0     = output;
    bf1     = step;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[1];
    bf1[2]  = bf0[2];
    bf1[3]  = bf0[3];
    bf1[4]  = bf0[4];
    bf1[5]  = bf0[5];
    bf1[6]  = bf0[6];
    bf1[7]  = bf0[7];
    bf1[8]  = halfBtf(cospi[60], bf0[8], cospi[4], bf0[15], cos_bit);
    bf1[9]  = halfBtf(cospi[28], bf0[9], cospi[36], bf0[14], cos_bit);
    bf1[10] = halfBtf(cospi[44], bf0[10], cospi[20], bf0[13], cos_bit);
    bf1[11] = halfBtf(cospi[12], bf0[11], cospi[52], bf0[12], cos_bit);
    bf1[12] = halfBtf(cospi[12], bf0[12], -cospi[52], bf0[11], cos_bit);
    bf1[13] = halfBtf(cospi[44], bf0[13], -cospi[20], bf0[10], cos_bit);
    bf1[14] = halfBtf(cospi[28], bf0[14], -cospi[36], bf0[9], cos_bit);
    bf1[15] = halfBtf(cospi[60], bf0[15], -cospi[4], bf0[8], cos_bit);

    // stage 7
    bf0     = step;
    bf1     = output;
    bf1[0]  = bf0[0];
    bf1[1]  = bf0[8];
    bf1[2]  = bf0[4];
    bf1[3]  = bf0[12];
    bf1[4]  = bf0[2];
    bf1[5]  = bf0[10];
    bf1[6]  = bf0[6];
    bf1[7]  = bf0[14];
    bf1[8]  = bf0[1];
    bf1[9]  = bf0[9];
    bf1[10] = bf0[5];
    bf1[11] = bf0[13];
    bf1[12] = bf0[3];
    bf1[13] = bf0[11];
    bf1[14] = bf0[7];
    bf1[15] = bf0[15];
}

} // namespace resize
