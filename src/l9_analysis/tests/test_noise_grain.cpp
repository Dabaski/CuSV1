#include <doctest.h>
#include <analysis.h>

#include <cmath>
#include <vector>

// A11F: the remaining noise_model.c surface not in AN14-17 - the film-grain
// parameter derivation, the window/dither internals and the Wiener denoiser
// driver. The AN16 tolerance discipline carries over: float outputs are
// asserted with exact float equality against an expression that transcribes
// the reference's own operation order (never copied from the port output).

// ---------------------------------------------------------------------------
// T1 (A11F N1): svt_av1_pointwise_multiply_c (noise_model.c:1293-:1298).
// The reference narrows the double domains to float BEFORE the product:
// b[i] = a[i] * (float)b_d[i]. The narrowing is observable: with
// b_d = 1e-46 the float cast underflows to exactly 0.0f while a double
// product would round to the subnormal 9.949e-45f.
// ---------------------------------------------------------------------------
TEST_CASE("pointwiseMultiplyC narrows the double domains to float before the product") {
    const float a[2] = {100.0f, 2.0f};
    float b[2] = {999.0f, 999.0f};
    float c[2] = {999.0f, 999.0f};
    const double b_d[2] = {0.3333333333333333, 1e-46};
    const double c_d[2] = {-2.0, 0.5};
    analysis::pointwiseMultiplyC(a, b, c, b_d, c_d, 2);
    CHECK_EQ(b[0], 100.0f * (float)0.3333333333333333);
    CHECK_EQ(b[1], 0.0f);
    CHECK_EQ(c[0], -200.0f);
    CHECK_EQ(c[1], 1.0f);
}
