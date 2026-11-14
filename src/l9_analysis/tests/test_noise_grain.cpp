#include <doctest.h>
#include <analysis.h>

#include <cmath>
#include <fstream>
#include <string>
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

// ---------------------------------------------------------------------------
// T2 (A11F N2): svt_aom_noise_model_get_grain_parameters
// (noise_model.c:1159-:1291). The oracle is an independent transcription of
// the reference derivation run over a POISONED carrier: a real
// noiseModelInit model whose combined-state equation systems and strength
// solvers are overwritten with hand-chosen values, so every output below is
// a closed-form consequence of the reference formula, never port output.
//
// Fixture (8-bit, lag 1 diamond -> n_coeff = 2, chroma n = 3):
//   luma   AR x   = {0.25, -0.125}
//   cb     AR x   = {0.1, -0.2, 0.0625}
//   cr     AR x   = {0.05, -0.1, 0.03125}
//   luma   strength x[i] = 2i, A = I  -> avg = sum(2i)/20 = 19
//   cb     strength x[i] = i,  A = I  -> avg = 9.5
//   cr     strength x[i] = 2i, A = I  -> avg = 19
// The linear strength profiles are collinear, so the piecewise fit reduces
// every channel to its two endpoints (greedy removal of zero-residual
// interior points; noise_model.c:353-:397).
//   max_scaling_value = max(1e-4, 38, 19, 38) = 38
//   scaling_shift     = 5 + (8 - clamp(floor(log2(38)+1), 2, 5)) = 5 + 3 = 8
//   scale_factor      = 8
//   ar_coeff_shift    = clamp(7 - max(1+floor(log2(.25)), ceil(log2(.2))), 6, 9)
//                     = clamp(7 - max(-1, -2), 6, 9) = 8
//   y_corr[0] = 19 * 0.0625 / 9.5 = 0.125; y_corr[1] = 19 * 0.03125 / 19
// ---------------------------------------------------------------------------
TEST_CASE("getGrainParameters rejects lag above 3") {
    analysis::AomNoiseModel model;
    // lag 4 passes noiseModelInit (kMaxLag = 4, noise_model.c:27) but the
    // grain-parameter derivation rejects lag > 3 - the reference's own
    // inconsistency, pinned here.
    analysis::AomNoiseModelParams params{analysis::AomNoiseShape::Square, 4, 8, 0};
    analysis::AomFilmGrain grain{};
    grain.random_seed = 7;
    REQUIRE(analysis::noiseModelInit(&model, params) == 1);
    CHECK(analysis::getGrainParameters(&model, &grain) == 0);
    analysis::noiseModelFree(&model);
}

TEST_CASE("getGrainParameters preserves the random seed and writes the constant fields") {
    analysis::AomNoiseModel model;
    analysis::AomNoiseModelParams params{analysis::AomNoiseShape::Diamond, 1, 8, 0};
    REQUIRE(analysis::noiseModelInit(&model, params) == 1);
    analysis::AomFilmGrain grain{};
    grain.random_seed = 0xBEEF;
    REQUIRE(analysis::getGrainParameters(&model, &grain) == 1);
    CHECK(grain.random_seed == 0xBEEF);
    CHECK(grain.apply_grain == 1);
    CHECK(grain.update_parameters == 1);
    CHECK(grain.ignore_ref == 0);
    CHECK(grain.cb_mult == 128);
    CHECK(grain.cb_luma_mult == 192);
    CHECK(grain.cb_offset == 256);
    CHECK(grain.cr_mult == 128);
    CHECK(grain.cr_luma_mult == 192);
    CHECK(grain.cr_offset == 256);
    CHECK(grain.chroma_scaling_from_luma == 0);
    CHECK(grain.grain_scale_shift == 0);
    CHECK(grain.overlap_flag == 1);
    analysis::noiseModelFree(&model);
}

namespace {

// Poison the combined state with the fixture values documented above.
void poisonCombinedState(analysis::AomNoiseModel* model) {
    const double arX[3][3] = {
        {0.25, -0.125, 0.0},
        {0.1, -0.2, 0.0625},
        {0.05, -0.1, 0.03125},
    };
    for (int32_t c = 0; c < 3; ++c) {
        analysis::AomNoiseState* state = &model->combinedState[c];
        const int32_t n = state->eqns.n;
        for (int32_t i = 0; i < n; ++i) {
            state->eqns.x[i] = arX[c][i];
        }
        analysis::AomNoiseStrengthSolver* solver = &state->strengthSolver;
        for (int32_t i = 0; i < solver->numBins; ++i) {
            solver->eqns.x[i] = (c == 1) ? (double)i : 2.0 * i;
            solver->eqns.a[i * solver->numBins + i] = 1.0;  // row sum 1 -> w = 1
        }
    }
}

}  // namespace

TEST_CASE("getGrainParameters derives the 8-bit grain params from a poisoned model") {
    analysis::AomNoiseModel model;
    analysis::AomNoiseModelParams params{analysis::AomNoiseShape::Diamond, 1, 8, 0};
    REQUIRE(analysis::noiseModelInit(&model, params) == 1);
    poisonCombinedState(&model);
    analysis::AomFilmGrain grain{};
    grain.random_seed = 3;
    REQUIRE(analysis::getGrainParameters(&model, &grain) == 1);
    CHECK(grain.ar_coeff_lag == 1);
    CHECK(grain.scaling_shift == 8);
    CHECK(grain.num_y_points == 2);
    CHECK(grain.scaling_points_y[0][0] == 0);
    CHECK(grain.scaling_points_y[0][1] == 0);
    CHECK(grain.scaling_points_y[1][0] == 255);
    CHECK(grain.scaling_points_y[1][1] == 255);
    CHECK(grain.num_cb_points == 2);
    CHECK(grain.scaling_points_cb[1][1] == 152);
    CHECK(grain.num_cr_points == 2);
    CHECK(grain.scaling_points_cr[1][1] == 255);
    CHECK(grain.ar_coeff_shift == 8);
    CHECK(grain.ar_coeffs_y[0] == 64);
    CHECK(grain.ar_coeffs_y[1] == -32);
    CHECK(grain.ar_coeffs_cb[0] == 26);
    CHECK(grain.ar_coeffs_cb[1] == -51);
    CHECK(grain.ar_coeffs_cb[2] == 32);
    CHECK(grain.ar_coeffs_cr[0] == 13);
    CHECK(grain.ar_coeffs_cr[1] == -26);
    CHECK(grain.ar_coeffs_cr[2] == 8);
    analysis::noiseModelFree(&model);
}

// 10-bit fixture: strength_divisor = 1 << (10 - 8) = 4 and the solver range
// is [0, 1023]. With luma strength x[i] = 4i the endpoint y is 76/4 = 19 ->
// 8*19 = 152; the cb/cr endpoint y is 38/4 = 9.5 -> 8*9.5 = 76. The
// x-coordinates saturate at 255 (center 1023/4 = 255.75).
TEST_CASE("getGrainParameters divides the scaling curve by the 10-bit strength divisor") {
    analysis::AomNoiseModel model;
    analysis::AomNoiseModelParams params{analysis::AomNoiseShape::Diamond, 1, 10, 0};
    REQUIRE(analysis::noiseModelInit(&model, params) == 1);
    for (int32_t c = 0; c < 3; ++c) {
        analysis::AomNoiseState* state = &model.combinedState[c];
        for (int32_t i = 0; i < state->eqns.n; ++i) {
            state->eqns.x[i] = 0.0;
        }
        analysis::AomNoiseStrengthSolver* solver = &state->strengthSolver;
        for (int32_t i = 0; i < solver->numBins; ++i) {
            solver->eqns.x[i] = (c == 0) ? 4.0 * i : 2.0 * i;
            solver->eqns.a[i * solver->numBins + i] = 1.0;
        }
    }
    analysis::AomFilmGrain grain{};
    REQUIRE(analysis::getGrainParameters(&model, &grain) == 1);
    CHECK(grain.scaling_shift == 8);
    CHECK(grain.num_y_points == 2);
    CHECK(grain.scaling_points_y[1][0] == 255);
    CHECK(grain.scaling_points_y[1][1] == 152);  // 8 * (76 / 4)
    CHECK(grain.scaling_points_cb[1][1] == 76);  // 8 * (38 / 4)
    analysis::noiseModelFree(&model);
}

// All-zero state: max_scaling_value stays at its 1e-4 seed -> floor(log2+
// 1) = -13 -> clamp 2 -> scaling_shift 11; the AR side clamps to shift 9.
TEST_CASE("getGrainParameters zero-state falls back to the clamp bounds") {
    analysis::AomNoiseModel model;
    analysis::AomNoiseModelParams params{analysis::AomNoiseShape::Diamond, 1, 8, 0};
    REQUIRE(analysis::noiseModelInit(&model, params) == 1);
    analysis::AomFilmGrain grain{};
    REQUIRE(analysis::getGrainParameters(&model, &grain) == 1);
    CHECK(grain.scaling_shift == 11);
    CHECK(grain.ar_coeff_shift == 9);
    for (int32_t i = 0; i < 24; ++i) {
        CHECK(grain.ar_coeffs_y[i] == 0);
    }
    analysis::noiseModelFree(&model);
}

// ---------------------------------------------------------------------------
// T3 (A11F N3): the half-cosine window tables (noise_model.c:1300-:1939)
// + get_half_cos_window (:1941-:1964). ORACLE: the reference tables are
// parsed from noise_model.c at runtime (the RC1 mechanical pattern) and
// diffed entry-for-entry against getHalfCosWindow's memory at float
// equality - 5,460 entries across the six sizes. A float literal in the
// reference text is the correctly-rounded float of its decimal, so the
// oracle casts the parsed decimal to float before comparing.
// ---------------------------------------------------------------------------
namespace {

std::vector<float> refWindowTable(const std::string& text, int size, int expected) {
    const std::string decl = "window_function_half_cos_window_" + std::to_string(size) + "[";
    const std::size_t at = text.find(decl);
    REQUIRE_MESSAGE(at != std::string::npos, decl);
    const std::size_t start = text.find('{', at) + 1;
    const std::size_t end = text.find("};", start);
    REQUIRE(end != std::string::npos);
    const std::string body = text.substr(start, end - start);
    std::vector<float> ref;
    std::string num;
    for (const char c : body) {
        if ((c >= '0' && c <= '9') || c == '.' || c == 'e' || c == '-' || c == '+') {
            num += c;
        } else if (!num.empty()) {
            ref.push_back((float)std::stod(num));
            num.clear();
        }
    }
    if (!num.empty()) ref.push_back((float)std::stod(num));
    REQUIRE((int)ref.size() == expected);
    return ref;
}

}  // namespace

TEST_CASE("half-cos window tables match the reference entry for entry") {
    const std::string text = [] {
        std::ifstream f(std::string(REPO_ROOT) +
                        "/third_party/SVT-AV1/Source/Lib/Codec/noise_model.c", std::ios::binary);
        REQUIRE_MESSAGE(f.good(), "noise_model.c");
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }();
    const int sizes[6] = {2, 4, 8, 16, 32, 64};
    const int lens[6] = {4, 16, 64, 256, 1024, 4096};
    for (int s = 0; s < 6; ++s) {
        const std::vector<float> ref = refWindowTable(text, sizes[s], lens[s]);
        const float* port = analysis::getHalfCosWindow(sizes[s]);
        REQUIRE(port != nullptr);
        bool allEqual = true;
        for (int i = 0; i < lens[s]; ++i) {
            if (port[i] != ref[i]) {
                allEqual = false;
                break;
            }
        }
        CHECK_MESSAGE(allEqual, "window table size differs from reference");
    }
}

TEST_CASE("getHalfCosWindow returns distinct tables and rejects other sizes") {
    const float* w2 = analysis::getHalfCosWindow(2);
    const float* w4 = analysis::getHalfCosWindow(4);
    const float* w8 = analysis::getHalfCosWindow(8);
    const float* w16 = analysis::getHalfCosWindow(16);
    const float* w32 = analysis::getHalfCosWindow(32);
    const float* w64 = analysis::getHalfCosWindow(64);
    REQUIRE(w2 != nullptr);
    CHECK(w2 != w4);
    CHECK(w4 != w8);
    CHECK(w8 != w16);
    CHECK(w16 != w32);
    CHECK(w32 != w64);
    CHECK(analysis::getHalfCosWindow(3) == nullptr);
    CHECK(analysis::getHalfCosWindow(128) == nullptr);
}

// ---------------------------------------------------------------------------
// T4 (A11F N4): the DITHER_AND_QUANTIZE macro body (noise_model.c:1966-:1999,
// the lowbd uint8_t instantiation :2001; the highbd instantiation :2002 is
// PARKED with the 8-bit discipline) and
// svt_av1_apply_window_function_to_plane_c (:2004-:2012).
//
// The dither oracle is a test-side transcription of the reference loop
// (float ops, same order) PLUS hand-derived endpoint values: for the 2x2
// fixture {0.998, 0.005; 0.996, 0.001} with normalization 255 the Floyd-
// Steinberg walk yields denoised {254, 1, 254, 1} - the 254s pin the
// truncate-toward-zero semantics (round-to-nearest would give 255).
// ---------------------------------------------------------------------------
namespace {

std::vector<float> ditherOracle(const std::vector<float> resultIn, int32_t resultStride, int32_t w, int32_t h,
                                int32_t stride, int32_t chromaSubW, int32_t chromaSubH, int32_t blockSize,
                                float blockNormalization) {
    std::vector<float> result = resultIn;
    std::vector<std::uint8_t> denoised((std::size_t)stride * (h >> chromaSubH), 0xAA);
    for (int32_t y = 0; y < (h >> chromaSubH); ++y) {
        for (int32_t x = 0; x < (w >> chromaSubW); ++x) {
            const int32_t result_idx = (y + (blockSize >> chromaSubH)) * resultStride + x +
                (blockSize >> chromaSubW);
            std::uint8_t new_val = (std::uint8_t)std::min(
                std::max(result[result_idx] * blockNormalization + 0.5f, 0.0f), blockNormalization);
            const float err = -(((float)new_val) / blockNormalization - result[result_idx]);
            denoised[y * stride + x] = new_val;
            if (x + 1 < (w >> chromaSubW)) {
                result[result_idx + 1] += err * 7.0f / 16.0f;
            }
            if (y + 1 < (h >> chromaSubH)) {
                if (x > 0) {
                    result[result_idx + resultStride - 1] += err * 3.0f / 16.0f;
                }
                result[result_idx + resultStride] += err * 5.0f / 16.0f;
                if (x + 1 < (w >> chromaSubW)) {
                    result[result_idx + resultStride + 1] += err * 1.0f / 16.0f;
                }
            }
        }
    }
    return std::vector<float>(denoised.begin(), denoised.end());
}

}  // namespace

TEST_CASE("ditherAndQuantize walks the Floyd-Steinberg diffusion exactly") {
    const int32_t stride = 8;
    std::vector<float> result(8 * 8, 0.0f);
    result[4 * 8 + 4] = 0.998f;
    result[4 * 8 + 5] = 0.005f;
    result[5 * 8 + 4] = 0.996f;
    result[5 * 8 + 5] = 0.001f;
    std::vector<std::uint8_t> denoised(4, 0xAA);
    analysis::ditherAndQuantizeLowbd(result.data(), stride, denoised.data(), 2, 2, 2, 0, 0, 4, 255.0f);
    REQUIRE(denoised.size() == 4);
    CHECK(denoised[0] == 254);
    CHECK(denoised[1] == 1);
    CHECK(denoised[2] == 254);
    CHECK(denoised[3] == 1);
}

TEST_CASE("ditherAndQuantize matches the transcribed oracle over a 6x4 band") {
    const int32_t w = 6, h = 4, chromaSubW = 1, chromaSubH = 1, blockSize = 8;
    const int32_t resultStride = 8;
    // The reference's diffusion writes one row below and one column right of
    // the last active cell; the reference's own buffer shape
    // ((num_blocks + 2) * block_size rows) bounds those writes. 8 rows x 8
    // cols bounds the fixture's writes (max row 6, max col 7).
    std::vector<float> result(resultStride * 8, 0.0f);
    // normalized plane values in [0, 1]
    for (int32_t y = 0; y < (h >> chromaSubH); ++y) {
        for (int32_t x = 0; x < (w >> chromaSubW); ++x) {
            result[(y + (blockSize >> chromaSubH)) * resultStride + x + (blockSize >> chromaSubW)] =
                0.25f * (float)((x * 3 + y * 7) % 5) / 4.0f + 0.002f * (float)(x + y);
        }
    }
    std::vector<std::uint8_t> denoised((std::size_t)w * (h >> chromaSubH), 0xAA);
    const std::vector<float> resultBefore = result;  // the port mutates in place
    analysis::ditherAndQuantizeLowbd(result.data(), resultStride, denoised.data(), w, h, w, chromaSubW,
                                     chromaSubH, blockSize, 255.0f);
    const std::vector<float> expect = ditherOracle(resultBefore, resultStride, w, h, w, chromaSubW,
                                                   chromaSubH, blockSize, 255.0f);
    REQUIRE(expect.size() == denoised.size());
    for (std::size_t i = 0; i < expect.size(); ++i) {
        CHECK(denoised[i] == (std::uint8_t)expect[i]);
    }
}

TEST_CASE("ditherAndQuantize single-cell frame diffuses nothing") {
    std::vector<float> result(4 * 4, 0.0f);
    result[2 * 4 + 2] = 0.5f;
    std::vector<std::uint8_t> denoised(1, 0xAA);
    analysis::ditherAndQuantizeLowbd(result.data(), 4, denoised.data(), 1, 1, 1, 0, 0, 2, 255.0f);
    CHECK(denoised[0] == 128);  // 0.5*255 + 0.5 = 128.0 exactly -> 128
}

TEST_CASE("applyWindowFunctionToPlane accumulates the windowed plane sum") {
    float block[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    float plane[4] = {10.0f, 20.0f, 30.0f, 40.0f};
    const float window[4] = {0.5f, 0.25f, 0.25f, 0.5f};
    std::vector<float> result(6 * 3, -7.0f);  // poisoned
    float* ptr = result.data() + 1 * 6 + 2;   // one row down, two cols right
    analysis::applyWindowFunctionToPlaneC(2, 2, ptr, 6, block, plane, window);
    CHECK(result[0] == -7.0f);
    CHECK(result[1 * 6 + 2 + 0] == -7.0f + (1.0f + 10.0f) * 0.5f);
    CHECK(result[1 * 6 + 2 + 1] == -7.0f + (2.0f + 20.0f) * 0.25f);
    CHECK(result[2 * 6 + 2 + 0] == -7.0f + (3.0f + 30.0f) * 0.25f);
    CHECK(result[2 * 6 + 2 + 1] == -7.0f + (4.0f + 40.0f) * 0.5f);
}
