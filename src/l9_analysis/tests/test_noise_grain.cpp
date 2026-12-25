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
#ifdef NDEBUG
    // get_half_cos_window's default arm is assert(0) + return NULL; the
    // NULL return is observable only under NDEBUG. Debug aborts on the
    // reference's own assert.
    CHECK(analysis::getHalfCosWindow(3) == nullptr);
    CHECK(analysis::getHalfCosWindow(128) == nullptr);
#endif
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

TEST_CASE("ditherAndQuantizeHighbd walks the Floyd-Steinberg diffusion at 10-bit range") {
    // 1:1 target: DITHER_AND_QUANTIZE(uint16_t, highbd) (noise_model.c:2002).
    // Same 2x2 fixture as the lowbd diffusion walk, but at the 10-bit
    // normalization the reference's wiener branch passes (k_block_normalization
    // = (1 << bit_depth) - 1 = 1023.0f, noise_model.c:2032); the denoised
    // values 1021 and 1019 exceed the 8-bit range, so a uint8 buffer would
    // wrap instead.
    const int32_t stride = 8;
    std::vector<float> result(8 * 8, 0.0f);
    result[4 * 8 + 4] = 0.998f;
    result[4 * 8 + 5] = 0.005f;
    result[5 * 8 + 4] = 0.996f;
    result[5 * 8 + 5] = 0.001f;
    std::vector<std::uint16_t> denoised(4, 0xA5A5);
    analysis::ditherAndQuantizeHighbd(result.data(), stride, denoised.data(), 2, 2, 2, 0, 0, 4, 1023.0f);
    REQUIRE(denoised.size() == 4);
    // Hand-trace (commentary, not the oracle): cell (4,4): 0.998*1023+0.5 =
    // 1021.454 -> 1021, err = -0.00004497 diffuses 7/16 into (4,5);
    // (4,5): 0.00498034*1023+0.5 = 5.595 -> 5, err = +0.00009275 diffuses
    // 3/16 into (5,4) and 5/16 into (5,5); (5,4): 0.99601739*1023+0.5 =
    // 1019.426 -> 1019, err = -0.00007254 diffuses 7/16 into (5,5);
    // (5,5): 0.00099724*1023+0.5 = 1.520 -> 1.
    CHECK(denoised[0] == 1021);
    CHECK(denoised[1] == 5);
    CHECK(denoised[2] == 1019);
    CHECK(denoised[3] == 1);
}

TEST_CASE("ditherAndQuantizeHighbd single-cell frame keeps 512 past the 8-bit range") {
    // 0.5*1023 + 0.5 = 512.0 exactly; the uint16 buffer holds it (a uint8
    // buffer would wrap). Mirrors the lowbd single-cell test at 1023.0f.
    std::vector<float> result(4 * 4, 0.0f);
    result[2 * 4 + 2] = 0.5f;
    std::vector<std::uint16_t> denoised(1, 0xA5A5);
    analysis::ditherAndQuantizeHighbd(result.data(), 4, denoised.data(), 1, 1, 1, 0, 0, 2, 1023.0f);
    CHECK(denoised[0] == 512);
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

// ---------------------------------------------------------------------------
// T5 (A11F N5): svt_aom_wiener_denoise_2d (noise_model.c:2014-:2147). The
// driver composes only LANDED primitives (flat finder, window tables,
// pointwise multiply, noise tx, apply window, dither). ORACLE: a test-side
// recomposition of the reference algorithm over the same landed primitives
// with its own buffer bookkeeping - byte-for-byte equality of the denoised
// planes. A bookkeeping slip in the driver (offsets, strides, overlay
// passes, channel routing) cannot agree with the recomposition.
// ---------------------------------------------------------------------------
namespace {

// Test-side recomposition of noise_model.c:2061-:2131 (the per-channel body
// plus the initialization routing :2017-:2060, malloc/free -> vectors).
void wienerRecompose(const std::uint8_t* const data[3], std::uint8_t* denoised[3], int32_t w, int32_t h,
                     const int32_t* stride, const int32_t* chromaSub, const float* noisePsd,
                     int32_t blockSize, int32_t bitDepth, int32_t useHighbd) {
    const int32_t numBlocksW = (w + blockSize - 1) / blockSize;
    const int32_t numBlocksH = (h + blockSize - 1) / blockSize;
    const int32_t resultStride = (numBlocksW + 2) * blockSize;
    const int32_t resultHeight = (numBlocksH + 2) * blockSize;
    const float kBlockNormalization = (float)((1 << bitDepth) - 1);

    analysis::AomFlatBlockFinder finderFull;
    analysis::flatBlockFinderInit(&finderFull, blockSize, bitDepth, useHighbd);
    analysis::AomFlatBlockFinder finderChroma;
    const bool haveChroma = chromaSub[0] != 0;
    if (haveChroma) {
        analysis::flatBlockFinderInit(&finderChroma, blockSize >> chromaSub[0], bitDepth, useHighbd);
    }
    const float* windowFull = analysis::getHalfCosWindow(blockSize);
    const float* windowChroma = haveChroma ? analysis::getHalfCosWindow(blockSize >> chromaSub[0])
                                           : windowFull;
    analysis::NoiseTx* txFull = analysis::noiseTxMalloc(blockSize);
    analysis::NoiseTx* txChroma = haveChroma ? analysis::noiseTxMalloc(blockSize >> chromaSub[0]) : txFull;

    std::vector<float> result((std::size_t)resultStride * resultHeight, 0.0f);
    std::vector<float> plane((std::size_t)blockSize * blockSize, 0.0f);
    std::vector<float> block((std::size_t)2 * blockSize * blockSize, 0.0f);
    std::vector<double> blockD((std::size_t)blockSize * blockSize, 0.0);
    std::vector<double> planeD((std::size_t)blockSize * blockSize, 0.0);

    for (int32_t c = 0; c < 3; ++c) {
        if (!data[c] || !denoised[c]) {
            continue;
        }
        const float* windowFunction = c == 0 ? windowFull : windowChroma;
        analysis::AomFlatBlockFinder* blockFinder = &finderFull;
        const int32_t chromaSubH = c > 0 ? chromaSub[1] : 0;
        const int32_t chromaSubW = c > 0 ? chromaSub[0] : 0;
        analysis::NoiseTx* tx = (c > 0 && chromaSub[0] > 0) ? txChroma : txFull;
        if (c > 0 && chromaSub[0] != 0) {
            blockFinder = &finderChroma;
        }
        std::fill(result.begin(), result.end(), 0.0f);
        for (int32_t offsy = 0; offsy < (blockSize >> chromaSubH); offsy += (blockSize >> chromaSubH) / 2) {
            for (int32_t offsx = 0; offsx < (blockSize >> chromaSubW); offsx += (blockSize >> chromaSubW) / 2) {
                for (int32_t by = -1; by < numBlocksH; ++by) {
                    for (int32_t bx = -1; bx < numBlocksW; ++bx) {
                        const int32_t pixelsPerBlock = (blockSize >> chromaSubW) * (blockSize >> chromaSubH);
                        analysis::flatBlockFinderExtractBlock(blockFinder, data[c], w >> chromaSubW,
                                                              h >> chromaSubH, stride[c],
                                                              bx * (blockSize >> chromaSubW) + offsx,
                                                              by * (blockSize >> chromaSubH) + offsy,
                                                              planeD.data(), blockD.data());
                        analysis::pointwiseMultiplyC(windowFunction, plane.data(), block.data(),
                                                     planeD.data(), blockD.data(), pixelsPerBlock);
                        analysis::noiseTxForward(tx, block.data());
                        analysis::noiseTxFilterC(tx->block_size, tx->tx_block, noisePsd[c]);
                        analysis::noiseTxInverse(tx, block.data());
                        const int32_t ySize = blockSize >> chromaSubH;
                        const int32_t xSize = blockSize >> chromaSubW;
                        float* resultPtr = result.data() +
                            ((by + 1) * ySize + offsy) * resultStride + (bx + 1) * xSize + offsx;
                        analysis::applyWindowFunctionToPlaneC(ySize, xSize, resultPtr, resultStride,
                                                              block.data(), plane.data(), windowFunction);
                    }
                }
            }
        }
        if (useHighbd) {
            analysis::ditherAndQuantizeHighbd(result.data(), resultStride, (std::uint16_t*)denoised[c], w, h,
                                              stride[c], chromaSubW, chromaSubH, blockSize, kBlockNormalization);
        } else {
            analysis::ditherAndQuantizeLowbd(result.data(), resultStride, denoised[c], w, h, stride[c],
                                             chromaSubW, chromaSubH, blockSize, kBlockNormalization);
        }
    }
    analysis::noiseTxFree(txFull);
    if (haveChroma) {
        analysis::noiseTxFree(txChroma);
    }
}

}  // namespace

TEST_CASE("wienerDenoise2d matches the recomposition oracle on a noisy 16x16 luma frame") {
    const int32_t w = 16, h = 16, blockSize = 8;
    std::vector<std::uint8_t> src(w * h);
    std::vector<std::uint8_t> dst(w * h, 0xAA);
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            src[y * w + x] = (std::uint8_t)(128 + 20 * ((x * 7 + y * 11) % 5) - 40 + ((x * 13 + y * 3) % 7));
        }
    }
    const std::uint8_t* data[3] = {src.data(), nullptr, nullptr};
    std::uint8_t* denoised[3] = {dst.data(), nullptr, nullptr};
    int32_t stride[3] = {w, 0, 0};
    int32_t chromaSub[2] = {0, 0};
    const float psdBase = analysis::noisePsdGetDefaultValue(blockSize, 2.5f);
    float noisePsd[3] = {psdBase, psdBase, psdBase};
    REQUIRE(analysis::wienerDenoise2d(data, denoised, w, h, stride, chromaSub, noisePsd, blockSize, 8, 0) == 1);

    std::vector<std::uint8_t> expect(w * h, 0xAA);
    std::uint8_t* expectPtr[3] = {expect.data(), nullptr, nullptr};
    wienerRecompose(data, expectPtr, w, h, stride, chromaSub, noisePsd, blockSize, 8, 0);
    bool allEqual = true;
    for (std::size_t i = 0; i < expect.size(); ++i) {
        if (dst[i] != expect[i]) {
            allEqual = false;
            break;
        }
    }
    CHECK_MESSAGE(allEqual, "wiener denoiser bookkeeping diverges from the recomposition");

    // Denoising property: the noisy flat-ish image moves toward its mean.
    double sum = 0;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            sum += dst[y * w + x];
        }
    }
    const double mean = sum / (w * h);
    double errIn = 0, errOut = 0;
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            errIn += ((double)src[y * w + x] - mean) * ((double)src[y * w + x] - mean);
            errOut += ((double)dst[y * w + x] - mean) * ((double)dst[y * w + x] - mean);
        }
    }
    CHECK(errOut < errIn);
}

// ---------------------------------------------------------------------------
// T5b (W22/A11 NM4, slice D): the use_highbd dither branch
// (noise_model.c:2109-:2119) - the highbd instantiation writes denoised as
// uint16 samples through the reference's own (uint16_t*)denoised[c] pun at
// k_block_normalization = 1023 for bitDepth 10. The oracle mirrors it: the
// finder init threads use_highbd (reference :2039/:2049) and the dither call
// swaps instantiation. dst is 2*w*h bytes; if the branch regressed to the
// lowbd path the port would write only w*h bytes with uint8-wrapped values
// and leave the tail at 0xAA - killed.
// ---------------------------------------------------------------------------
TEST_CASE("wienerDenoise2d highbd branch writes 16-bit denoised past the 8-bit range") {
    const int32_t w = 16, h = 16, blockSize = 8;
    std::vector<std::uint8_t> src(w * h);
    std::vector<std::uint8_t> dst(2 * w * h, 0xAA);
    for (int32_t y = 0; y < h; ++y) {
        for (int32_t x = 0; x < w; ++x) {
            src[y * w + x] = (std::uint8_t)(128 + 20 * ((x * 7 + y * 11) % 5) - 40 + ((x * 13 + y * 3) % 7));
        }
    }
    const std::uint8_t* data[3] = {src.data(), nullptr, nullptr};
    std::uint8_t* denoised[3] = {dst.data(), nullptr, nullptr};
    int32_t stride[3] = {w, 0, 0};
    int32_t chromaSub[2] = {0, 0};
    const float psdBase = analysis::noisePsdGetDefaultValue(blockSize, 2.5f);
    float noisePsd[3] = {psdBase, psdBase, psdBase};
    REQUIRE(analysis::wienerDenoise2d(data, denoised, w, h, stride, chromaSub, noisePsd, blockSize, 10, 1) == 1);

    std::vector<std::uint8_t> expect(2 * w * h, 0xAA);
    std::uint8_t* expectPtr[3] = {expect.data(), nullptr, nullptr};
    wienerRecompose(data, expectPtr, w, h, stride, chromaSub, noisePsd, blockSize, 10, 1);
    bool allEqual = true;
    for (std::size_t i = 0; i < expect.size(); ++i) {
        if (dst[i] != expect[i]) {
            allEqual = false;
            break;
        }
    }
    CHECK_MESSAGE(allEqual, "wiener highbd denoiser diverges from the recomposition");
}

TEST_CASE("wienerDenoise2d matches the recomposition oracle with 4:2:0 chroma") {
    const int32_t w = 16, h = 16, blockSize = 8;
    std::vector<std::uint8_t> y(w * h), u((w / 2) * (h / 2)), v((w / 2) * (h / 2));
    std::vector<std::uint8_t> yd(w * h, 0xAA), ud(u.size(), 0xAA), vd(v.size(), 0xAA);
    for (int32_t r = 0; r < h; ++r) {
        for (int32_t c0 = 0; c0 < w; ++c0) {
            y[r * w + c0] = (std::uint8_t)(100 + ((r * 5 + c0 * 3) % 9));
        }
    }
    for (int32_t r = 0; r < h / 2; ++r) {
        for (int32_t c0 = 0; c0 < w / 2; ++c0) {
            u[r * (w / 2) + c0] = (std::uint8_t)(120 + ((r * 3 + c0) % 5));
            v[r * (w / 2) + c0] = (std::uint8_t)(130 + ((r + c0 * 5) % 5));
        }
    }
    const std::uint8_t* data[3] = {y.data(), u.data(), v.data()};
    std::uint8_t* denoised[3] = {yd.data(), ud.data(), vd.data()};
    int32_t stride[3] = {w, w / 2, w / 2};
    int32_t chromaSub[2] = {1, 1};
    const float psdBase = analysis::noisePsdGetDefaultValue(blockSize, 2.5f);
    float noisePsd[3] = {psdBase, psdBase, psdBase};
    REQUIRE(analysis::wienerDenoise2d(data, denoised, w, h, stride, chromaSub, noisePsd, blockSize, 8, 0) == 1);

    std::vector<std::uint8_t> ey(w * h, 0xAA), eu(u.size(), 0xAA), ev(v.size(), 0xAA);
    std::uint8_t* expectPtr[3] = {ey.data(), eu.data(), ev.data()};
    wienerRecompose(data, expectPtr, w, h, stride, chromaSub, noisePsd, blockSize, 8, 0);
    CHECK(std::equal(yd.begin(), yd.end(), ey.begin()));
    CHECK(std::equal(ud.begin(), ud.end(), eu.begin()));
    CHECK(std::equal(vd.begin(), vd.end(), ev.begin()));
}

TEST_CASE("wienerDenoise2d rejects mismatched chroma subsampling and unsupported block sizes") {
    std::vector<std::uint8_t> src(64, 128), dst(64, 0);
    const std::uint8_t* data[3] = {src.data(), nullptr, nullptr};
    std::uint8_t* denoised[3] = {dst.data(), nullptr, nullptr};
    int32_t stride[3] = {8, 0, 0};
    float noisePsd[3] = {1.0f, 1.0f, 1.0f};
    int32_t chromaBad[2] = {1, 2};
    CHECK(analysis::wienerDenoise2d(data, denoised, 8, 8, stride, chromaBad, noisePsd, 8, 8, 0) == 0);
    int32_t chromaOk[2] = {0, 0};
#ifdef NDEBUG
    // block_size 3 reaches get_half_cos_window(3), whose default arm is
    // assert(0) + return NULL -> init failure return 0. That graceful
    // return exists only under NDEBUG; Debug aborts on the reference assert.
    CHECK(analysis::wienerDenoise2d(data, denoised, 8, 8, stride, chromaOk, noisePsd, 3, 8, 0) == 0);
#endif
}


// ---------------------------------------------------------------------------
// T6 (A11F F1): the firstpass.c stats-out machinery - realloc_stats_out
// (firstpass.c:50-:81), output_stats (:83-:131), svt_av1_end_first_pass
// (:148-:161), update_firstpass_stats (:173-:210) and
// first_pass_frame_end_one_pass (:212-:233) over the writeBase+index
// carriers. Two buffer regimes, both pinned: two-pass mode addresses a
// SEPARATE frame_stats_buffer (encode_context.c:22-:36); LAP mode aliases
// out->stat (firstpass.c:65-:73 takes the offsets from out->stat).
// ENC_FIRST_PASS = 1 (sequence_control_set.h:26-:30).
// ---------------------------------------------------------------------------
TEST_CASE("reallocStatsOut grows to the INIT capability and then the GROW formula") {
    analysis::FirstPassStatsOut out;
    analysis::FirstpassStatsBuffer buf;
    // frame 0 on an empty out: 0 >= capability-1 (-1) -> grow; 0 < INIT-1 ->
    // capability = STATS_CAPABILITY_INIT = 100; size = 1.
    CHECK(analysis::reallocStatsOut(&out, &buf, 0) == 0);
    CHECK(out.capability == 100);
    CHECK(out.size == 1);
    CHECK(out.stat.size() == 100);
    // frame_number < size: early return, nothing moves.
    CHECK(analysis::reallocStatsOut(&out, &buf, 0) == 0);
    CHECK(out.size == 1);
    // Below the grow threshold: capability holds, size extends.
    CHECK(analysis::reallocStatsOut(&out, &buf, 98) == 0);
    CHECK(out.capability == 100);
    CHECK(out.size == 99);
    // frame 99 hits capability-1 == 99 and 99 >= INIT-1 -> GROW(99) = 148.
    CHECK(analysis::reallocStatsOut(&out, &buf, 99) == 0);
    CHECK(out.capability == 148);
    CHECK(out.size == 100);
}

TEST_CASE("outputStats stores the stats at the frame index after the implicit realloc") {
    analysis::FirstPassStatsOut out;
    analysis::FirstpassStatsBuffer buf;
    analysis::FirstpassStats stats{};
    stats.frame = 42.0;
    stats.codedError = 0.5;
    analysis::outputStats(&out, &buf, &stats, 7);
    REQUIRE(out.stat.size() == 100);
    CHECK(out.stat[7].frame == 42.0);
    CHECK(out.stat[7].codedError == 0.5);
    CHECK(out.size == 8);
}

TEST_CASE("updateFirstpassStats builds the fps, writes both targets and accumulates the total") {
    analysis::FirstPassStatsOut out;
    // 8 entries: the pass-2 sharpened case advances statsInEndWrite past the
    // bufEnd 3 without wrapping (the reference's linear-buffer regime), so
    // writeBase[2] stays the deepest write.
    std::vector<analysis::FirstpassStats> statsBuf(8);
    analysis::FirstpassStatsBuffer buf;
    buf.writeBase = statsBuf.data();  // two-pass: the separate frame_stats_buffer
    buf.statsInBufEnd = 3;
    analysis::FirstpassStats total{};
    buf.totalStats = &total;
    analysis::FirstpassStatStruct ss{};
    ss.poc = 11;
    ss.qindex = 22;
    ss.totalNumBits = 33;
    ss.temporalLayerIndex = 4;
    ss.worstQindex = 55;
    // pass = ENC_FIRST_PASS (1): accumulates into total, wraps.
    analysis::updateFirstpassStats(&out, &buf, 1, 100, 0, 0.25, &ss);
    CHECK(statsBuf[0].frame == 0.0);  // the direct stats_in_end_write slot
    CHECK(statsBuf[0].statStruct.poc == 11);
    CHECK(statsBuf[0].statStruct.qindex == 22);
    CHECK(statsBuf[0].statStruct.totalNumBits == 33);
    CHECK(statsBuf[0].statStruct.temporalLayerIndex == 4);
    CHECK(statsBuf[0].statStruct.worstQindex == 55);
    CHECK(statsBuf[0].duration == 0.25);
    CHECK(statsBuf[0].codedError == 0.0);
    CHECK(out.stat[100].frame == 0.0);   // output_stats slot (picture_number)
    CHECK(out.stat[100].count == 1.0);
    CHECK(buf.statsInEndWrite == 1);
    CHECK(total.count == 1.0);
    CHECK(total.duration == 0.25);
    // wrap: two more writes reach bufEnd 3 -> back to statsInStart 0.
    analysis::updateFirstpassStats(&out, &buf, 1, 101, 1, 0.5, &ss);
    analysis::updateFirstpassStats(&out, &buf, 1, 102, 2, 0.5, &ss);
    CHECK(buf.statsInEndWrite == 0);
    CHECK(total.count == 3.0);
    // pass != ENC_FIRST_PASS: no accumulate, and the advance does NOT wrap
    // even at the bufEnd boundary (the LAP linear-buffer asymmetry).
    analysis::FirstpassStats total2{};
    buf.totalStats = &total2;
    buf.statsInEndWrite = 2;
    analysis::updateFirstpassStats(&out, &buf, 2, 103, 3, 1.0, &ss);
    CHECK(total2.count == 0.0);
    CHECK(buf.statsInEndWrite == 3);
}

TEST_CASE("firstPassFrameEndOnePass stores a zeroed fps and advances without wrap") {
    analysis::FirstPassStatsOut out;
    std::vector<analysis::FirstpassStats> statsBuf(8);
    analysis::FirstpassStatsBuffer buf;
    buf.writeBase = statsBuf.data();
    buf.statsInBufEnd = 2;
    buf.statsInEndWrite = 5;
    analysis::firstPassFrameEndOnePass(&out, &buf, 9, 0.75);
    CHECK(statsBuf[5].frame == 9.0);
    CHECK(statsBuf[5].count == 1.0);
    CHECK(statsBuf[5].duration == 0.75);
    CHECK(statsBuf[5].codedError == 0.0);
    CHECK(statsBuf[5].statStruct.poc == 0);
    CHECK(out.stat[9].frame == 9.0);
    CHECK(buf.statsInEndWrite == 6);  // no wrap even past bufEnd
}

TEST_CASE("reallocStatsOut LAP branch re-points writeBase at the resized out->stat") {
    analysis::FirstPassStatsOut out;
    analysis::FirstpassStatsBuffer buf;
    buf.lapRc = 1;
    buf.statsInStart = 2;
    buf.statsIn = 3;
    buf.statsInEndWrite = 4;
    CHECK(analysis::reallocStatsOut(&out, &buf, 0) == 0);
    // The realloc happened (capability 100) and the reference's pointer
    // restore re-points the stats_in_* at the NEW out->stat: writeBase must
    // alias it, and at frame 0 the offsets reset to zero (the reference's
    // own if (frame_number) guard leaves them 0).
    REQUIRE(out.stat.size() == 100);
    CHECK(buf.writeBase == out.stat.data());
    CHECK(buf.statsInStart == 0);
    CHECK(buf.statsIn == 0);
    CHECK(buf.statsInEndWrite == 0);
    // Non-zero frame: the saved offsets survive the realloc.
    buf.statsInStart = 5;
    buf.statsIn = 6;
    buf.statsInEndWrite = 7;
    CHECK(analysis::reallocStatsOut(&out, &buf, 99) == 0);
    CHECK(out.capability == 148);
    CHECK(buf.writeBase == out.stat.data());
    CHECK(buf.statsInStart == 5);
    CHECK(buf.statsIn == 6);
    CHECK(buf.statsInEndWrite == 7);
    // A write through the refreshed writeBase lands in out->stat.
    analysis::FirstpassStats fps{};
    fps.frame = 1234.0;
    buf.writeBase[7] = fps;
    CHECK(out.stat[7].frame == 1234.0);
}

TEST_CASE("endFirstPass appends the total at pictureNumber + 1 only when it exists") {
    analysis::FirstPassStatsOut out;
    analysis::FirstpassStatsBuffer buf;
    analysis::FirstpassStats total{};
    total.frame = 77.0;
    buf.totalStats = &total;
    analysis::endFirstPass(&out, &buf, 20);
    CHECK(out.stat[21].frame == 77.0);
    buf.totalStats = nullptr;
    analysis::FirstPassStatsOut out2;
    analysis::endFirstPass(&out2, &buf, 5);
    CHECK(out2.stat.empty());
}
