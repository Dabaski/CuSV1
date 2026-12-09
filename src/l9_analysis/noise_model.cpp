// AN16: the noise strength solver - the 1:1 port of the SVT-AV1 noise-model
// solver span (third_party/SVT-AV1/Source/Lib/Codec/noise_model.c:104-397)
// plus the private linsolve dependency (Codec/mathutils.h:22-65) this span
// cannot be ported without. Host only, no GPU twin (parked, named - the
// solver is a 20-bin double-precision least-squares solve, a poor GPU fit
// and out of the slice's scope).

#include <analysis.h>
#include <packunpack.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <vector>

namespace analysis {

// Private copy of linsolve (mathutils.h:22-65). The reference keeps it
// static INLINE in a header so every includer carries its own copy; the
// port carries this one copy in the l9 TU and exposes it in the analysis
// namespace for the tests (named deviation). Verbatim: forward elimination
// with partial pivoting (largest magnitude to the diagonal), the
// tiny_near_zero = 1e-16 singularity guards, backward substitution.
int32_t linsolve(int32_t n, double* a, int32_t stride, double* b, double* x) {
    const double tinyNearZero = 1.0E-16;
    int32_t i, j, k;
    double c;
    // Forward elimination
    for (k = 0; k < n - 1; k++) {
        // Bring the largest magnitude to the diagonal position
        for (i = n - 1; i > k; i--) {
            if (fabs(a[(i - 1) * stride + k]) < fabs(a[i * stride + k])) {
                for (j = 0; j < n; j++) {
                    c                     = a[i * stride + j];
                    a[i * stride + j]     = a[(i - 1) * stride + j];
                    a[(i - 1) * stride + j] = c;
                }
                c        = b[i];
                b[i]     = b[i - 1];
                b[i - 1] = c;
            }
        }
        for (i = k; i < n - 1; i++) {
            if (fabs(a[k * stride + k]) < tinyNearZero) {
                return 0;
            }
            c = a[(i + 1) * stride + k] / a[k * stride + k];
            for (j = 0; j < n; j++) {
                a[(i + 1) * stride + j] -= c * a[k * stride + j];
            }
            b[i + 1] -= c * b[k];
        }
    }
    // Backward substitution
    for (i = n - 1; i >= 0; i--) {
        if (fabs(a[i * stride + i]) < tinyNearZero) {
            return 0;
        }
        c = 0;
        for (j = i + 1; j <= n - 1; j++) {
            c += a[i * stride + j] * x[j];
        }
        x[i] = (b[i] - c) / a[i * stride + i];
    }

    return 1;
}

// 1:1 port of num_coeffs (noise_model.c:181-190). The (n*n)/2 SQUARE branch
// is integer division in the reference and stays integer here.
int32_t numCoeffs(const AomNoiseModelParams params) {
    const int32_t n = 2 * params.lag + 1;
    switch (params.shape) {
    case AomNoiseShape::Diamond:
        return params.lag * (params.lag + 1);
    case AomNoiseShape::Square:
        return (n * n) / 2;
    }
    return 0;
}

// 1:1 port of equation_system_init (noise_model.c:131-143). The reference
// mallocs A/b/x and clears them; the port sizes the vectors (zero-filled)
// - allocation cannot fail, so the SVT_ERROR branch is dead (named
// deviation). Returns 1 as the reference does on success.
int32_t equationSystemInit(AomEquationSystem* eqns, int32_t n) {
    eqns->a.assign(static_cast<std::size_t>(n) * n, 0.0);
    eqns->b.assign(n, 0.0);
    eqns->x.assign(n, 0.0);
    eqns->n = n;
    return 1;
}

// 1:1 port of svt_aom_noise_strength_solver_init (noise_model.c:305-316).
int32_t noiseStrengthSolverInit(AomNoiseStrengthSolver* solver, int32_t numBins,
                                int32_t bitDepth) {
    if (!solver) {
        return 0;
    }
    *solver = AomNoiseStrengthSolver{};
    solver->numBins = numBins;
    solver->minIntensity = 0;
    solver->maxIntensity = (1 << bitDepth) - 1;
    solver->total = 0;
    solver->numEquations = 0;
    return equationSystemInit(&solver->eqns, numBins);
}

// 1:1 port of svt_aom_noise_strength_solver_get_center (noise_model.c:
// 318-322).
double noiseStrengthSolverGetCenter(const AomNoiseStrengthSolver* solver, int32_t i) {
    const double range = solver->maxIntensity - solver->minIntensity;
    const int32_t n = solver->numBins;
    return ((double)i) / (n - 1) * range + solver->minIntensity;
}

// fclamp (definitions.h:696-698), private in the reference's Codec surface.
namespace {
double fclamp(double value, double low, double high) {
    return value < low ? low : (value > high ? high : value);
}
}  // namespace

// 1:1 port of noise_strength_solver_get_bin_index (noise_model.c:236-240).
double noiseStrengthSolverGetBinIndex(const AomNoiseStrengthSolver* solver, double value) {
    const double val = fclamp(value, solver->minIntensity, solver->maxIntensity);
    const double range = solver->maxIntensity - solver->minIntensity;
    return (solver->numBins - 1) * (val - solver->minIntensity) / range;
}

// 1:1 port of noise_strength_solver_get_value (noise_model.c:242-248).
double noiseStrengthSolverGetValue(const AomNoiseStrengthSolver* solver, double x) {
    const double bin = noiseStrengthSolverGetBinIndex(solver, x);
    const int32_t binI0 = static_cast<int32_t>(floor(bin));
    const int32_t binI1 = std::min(solver->numBins - 1, binI0 + 1);
    const double a = bin - binI0;
    return (1.0 - a) * solver->eqns.x[binI0] + a * solver->eqns.x[binI1];
}

// 1:1 port of svt_aom_noise_strength_solver_add_measurement (noise_model.c:
// 250-265). AOMMIN/AOMMAX fold to std::min (identical semantics on int32).
void noiseStrengthSolverAddMeasurement(AomNoiseStrengthSolver* solver, double blockMean,
                                       double noiseStd) {
    const double bin = noiseStrengthSolverGetBinIndex(solver, blockMean);
    const int32_t binI0 = static_cast<int32_t>(floor(bin));
    const int32_t binI1 = std::min(solver->numBins - 1, binI0 + 1);
    const double a = bin - binI0;
    const int32_t n = solver->numBins;
    solver->eqns.a[binI0 * n + binI0] += (1.0 - a) * (1.0 - a);
    solver->eqns.a[binI1 * n + binI0] += a * (1.0 - a);
    solver->eqns.a[binI1 * n + binI1] += a * a;
    solver->eqns.a[binI0 * n + binI1] += a * (1.0 - a);
    solver->eqns.b[binI0] += (1.0 - a) * noiseStd;
    solver->eqns.b[binI1] += a * noiseStd;
    solver->total += noiseStd;
    solver->numEquations++;
}

// 1:1 port of equation_system_solve (noise_model.c:145-166).
int32_t equationSystemSolve(AomEquationSystem* eqns) {
    const int32_t n = eqns->n;
    std::vector<double> b(eqns->b);
    std::vector<double> a(eqns->a);
    const int32_t ret = linsolve(n, a.data(), eqns->n, b.data(), eqns->x.data());
    if (ret == 0) {
        return 0;
    }
    return 1;
}

// 1:1 port of svt_aom_noise_strength_solver_solve (noise_model.c:267-303).
int32_t noiseStrengthSolverSolve(AomNoiseStrengthSolver* solver) {
    // Add regularization proportional to the number of constraints
    const int32_t n = solver->numBins;
    const double kAlpha = 2.0 * (double)(solver->numEquations) / n;
    int32_t result = 0;
    double mean = 0;

    // Do this in a non-destructive manner so it is not confusing to the
    // caller. The reference mallocs a copy of A and swaps the eqns.A pointer
    // for the duration of the solve; the port holds the copy in a local
    // vector and assigns it (named deviation, same semantics).
    std::vector<double> oldA = solver->eqns.a;
    std::vector<double> regA = oldA;

    for (int32_t i = 0; i < n; ++i) {
        const int32_t iLo = std::max(0, i - 1);
        const int32_t iHi = std::min(n - 1, i + 1);
        regA[i * n + iLo] -= kAlpha;
        regA[i * n + i] += 2 * kAlpha;
        regA[i * n + iHi] -= kAlpha;
    }

    // Small regularization to give average noise strength
    mean = solver->total / solver->numEquations;
    for (int32_t i = 0; i < n; ++i) {
        regA[i * n + i] += 1.0 / 8192.;
        solver->eqns.b[i] += mean / 8192.;
    }
    solver->eqns.a = regA;
    result = equationSystemSolve(&solver->eqns);
    solver->eqns.a = oldA;

    return result;
}

// 1:1 port of svt_aom_noise_strength_lut_init (noise_model.c:214-225).
int32_t noiseStrengthLutInit(AomNoiseStrengthLut* lut, int32_t numPoints) {
    if (!lut) {
        return 0;
    }
    lut->points.assign(numPoints, {0.0, 0.0});
    lut->numPoints = numPoints;
    return 1;
}

// 1:1 port of svt_aom_noise_strength_lut_free (noise_model.c:227-234).
void noiseStrengthLutFree(AomNoiseStrengthLut* lut) {
    if (!lut) {
        return;
    }
    lut->points.clear();
    lut->numPoints = 0;
}

// 1:1 ports of the equation-system family (noise_model.c:104-129).
void equationSystemFree(AomEquationSystem* eqns) {
    if (!eqns) {
        return;
    }
    eqns->a.clear();
    eqns->b.clear();
    eqns->x.clear();
    eqns->n = 0;
}

void equationSystemClear(AomEquationSystem* eqns) {
    const int32_t n = eqns->n;
    std::fill(eqns->a.begin(), eqns->a.end(), 0.0);
    std::fill(eqns->x.begin(), eqns->x.end(), 0.0);
    std::fill(eqns->b.begin(), eqns->b.end(), 0.0);
    (void)n;
}

void equationSystemCopy(AomEquationSystem* dst, const AomEquationSystem* src) {
    const int32_t n = dst->n;
    std::copy(src->a.begin(), src->a.begin() + static_cast<std::ptrdiff_t>(n) * n, dst->a.begin());
    std::copy(src->x.begin(), src->x.begin() + n, dst->x.begin());
    std::copy(src->b.begin(), src->b.begin() + n, dst->b.begin());
    (void)n;
}

// 1:1 ports of noise_strength_solver_clear/copy (noise_model.c:168-178).
void noiseStrengthSolverClear(AomNoiseStrengthSolver* solver) {
    equationSystemClear(&solver->eqns);
    solver->numEquations = 0;
    solver->total = 0;
}

void noiseStrengthSolverCopy(AomNoiseStrengthSolver* dest, const AomNoiseStrengthSolver* src) {
    equationSystemCopy(&dest->eqns, &src->eqns);
    dest->numEquations = src->numEquations;
    dest->total = src->total;
}

// 1:1 port of noise_state_init (noise_model.c:192-201).
int32_t noiseStateInit(AomNoiseState* state, int32_t n, int32_t bitDepth) {
    const int32_t kNumBins = 20;
    if (!equationSystemInit(&state->eqns, n)) {
        return 0;
    }
    state->arGain = 1.0;
    state->numObservations = 0;
    return noiseStrengthSolverInit(&state->strengthSolver, kNumBins, bitDepth);
}

// 1:1 port of set_chroma_coefficient_fallback_soln (noise_model.c:203-212).
void setChromaCoefficientFallbackSoln(AomEquationSystem* eqns) {
    const double kTolerance = 1e-6;
    const int32_t last = eqns->n - 1;
    // Set all of the AR coefficients to zero, but try to solve for
    // correlation with the luma channel
    std::fill(eqns->x.begin(), eqns->x.end(), 0.0);
    if (fabs(eqns->a[last * eqns->n + last]) > kTolerance) {
        eqns->x[last] = eqns->b[last] / eqns->a[last * eqns->n + last];
    }
}

// ---------------------------------------------------------------------------
// AN17: the flat-block finder + the noise model init/update
// (noise_model.c:27-:102 helper span, :399-:634 finder, :636-:1157 model).
// The highbd (uint16) instantiations of the GET_BLOCK_MEAN / GET_NOISE_VAR
// macro families are PARKED (8-bit discipline, named); the use_highbd
// dispatcher branches collapse with them. The EXTRACT_AR_ROW highbd
// instantiation (:757) landed as extractArRowHighbd (W22/A11 NM3).
// ---------------------------------------------------------------------------

// 1:1 port of update_piecewise_linear_residual (noise_model.c:327-351).
// The dx = 255. denominator is HARDCODED in the reference - it is NOT
// max_intensity (a 10-bit solver still divides by 255); ported as-is.
static void updatePiecewiseLinearResidual(const AomNoiseStrengthSolver* solver,
                                          const AomNoiseStrengthLut* lut, double* residual,
                                          int32_t start, int32_t end) {
    const double dx = 255. / solver->numBins;
    for (int32_t i = std::max(start, 1); i < std::min(end, lut->numPoints - 1); ++i) {
        const int32_t lower = std::max(
            0, static_cast<int32_t>(floor(noiseStrengthSolverGetBinIndex(solver, lut->points[i - 1][0]))));
        const int32_t upper =
            std::min(solver->numBins - 1,
                     static_cast<int32_t>(ceil(noiseStrengthSolverGetBinIndex(solver, lut->points[i + 1][0]))));
        double r = 0;
        for (int32_t j = lower; j <= upper; ++j) {
            const double x = noiseStrengthSolverGetCenter(solver, j);
            if (x < lut->points[i - 1][0]) {
                continue;
            }
            if (x >= lut->points[i + 1][0]) {
                continue;
            }
            const double y = solver->eqns.x[j];
            const double a = (x - lut->points[i - 1][0]) / (lut->points[i + 1][0] - lut->points[i - 1][0]);
            const double estimateY = lut->points[i - 1][1] * (1.0 - a) + lut->points[i + 1][1] * a;
            r += fabs(y - estimateY);
        }
        residual[i] = r * dx;
    }
}

// 1:1 port of svt_aom_noise_strength_solver_fit_piecewise (noise_model.c:
// 353-397). The reference's memmove becomes vector::erase (named
// deviation, same effect).
int32_t noiseStrengthSolverFitPiecewise(const AomNoiseStrengthSolver* solver,
                                        int32_t maxOutputPoints, AomNoiseStrengthLut* lut) {
    // The tolerance is normalized to be give consistent results between
    // different bit-depths.
    const double kTolerance = solver->maxIntensity * 0.00625 / 255.0;
    if (!noiseStrengthLutInit(lut, solver->numBins)) {
        return 0;
    }
    for (int32_t i = 0; i < solver->numBins; ++i) {
        lut->points[i][0] = noiseStrengthSolverGetCenter(solver, i);
        lut->points[i][1] = solver->eqns.x[i];
    }
    if (maxOutputPoints < 0) {
        maxOutputPoints = solver->numBins;
    }
    std::vector<double> residual(solver->numBins, 0.0);

    updatePiecewiseLinearResidual(solver, lut, residual.data(), 0, solver->numBins);

    // Greedily remove points if there are too many or if it doesn't hurt
    // local approximation (never remove the end points)
    while (lut->numPoints > 2) {
        int32_t minIndex = 1;
        for (int32_t j = 1; j < lut->numPoints - 1; ++j) {
            if (residual[j] < residual[minIndex]) {
                minIndex = j;
            }
        }
        const double dx = lut->points[minIndex + 1][0] - lut->points[minIndex - 1][0];
        const double avgResidual = residual[minIndex] / dx;
        if (lut->numPoints <= maxOutputPoints && avgResidual > kTolerance) {
            break;
        }
        lut->points.erase(lut->points.begin() + minIndex);
        lut->numPoints--;

        updatePiecewiseLinearResidual(solver, lut, residual.data(), minIndex - 1, minIndex + 1);
    }
    return 1;
}

// Static twins mirroring the GET_BLOCK_MEAN macro instantiations (ref :53-54:
// GET_BLOCK_MEAN(uint8_t, lowbd) + GET_BLOCK_MEAN(uint16_t, highbd)); each
// walk is the macro body (:39-52) at its width. File-local like the
// reference's static instantiations. (NM5.)
static double getBlockMeanLowbd(const uint8_t* data, int32_t w, int32_t h, int32_t stride,
                                int32_t x_o, int32_t y_o, int32_t block_size) {
    const int32_t max_h = std::min(h - y_o, block_size);
    const int32_t max_w = std::min(w - x_o, block_size);
    double block_mean = 0;
    for (int32_t y = 0; y < max_h; ++y) {
        for (int32_t x = 0; x < max_w; ++x) {
            block_mean += data[(y_o + y) * stride + x_o + x];
        }
    }
    return block_mean / (max_w * max_h);
}

static double getBlockMeanHighbd(const uint16_t* data, int32_t w, int32_t h, int32_t stride,
                                 int32_t x_o, int32_t y_o, int32_t block_size) {
    const int32_t max_h = std::min(h - y_o, block_size);
    const int32_t max_w = std::min(w - x_o, block_size);
    double block_mean = 0;
    for (int32_t y = 0; y < max_h; ++y) {
        for (int32_t x = 0; x < max_w; ++x) {
            block_mean += data[(y_o + y) * stride + x_o + x];
        }
    }
    return block_mean / (max_w * max_h);
}

// 1:1 port of get_block_mean (noise_model.c:39-62): the dispatcher keeps the
// public signature uint8*-typed and casts internally for the highbd arm
// (:57-60 - the same cast pattern as addBlockObservations' ternary). The
// divisor is the CLAMPED area max_w * max_h. NM5 retired the former
// 8-bit-discipline PARK: the highbd instantiation + dispatch arm now land.
double getBlockMean(const uint8_t* data, int32_t w, int32_t h, int32_t stride,
                    int32_t x_o, int32_t y_o, int32_t block_size, int32_t useHighbd) {
    if (useHighbd) {
        return getBlockMeanHighbd((const uint16_t*)data, w, h, stride, x_o, y_o, block_size);
    }
    return getBlockMeanLowbd(data, w, h, stride, x_o, y_o, block_size);
}

// Static twins mirroring the GET_NOISE_VAR macro instantiations (ref :91-92;
// each walk is the macro body :66-89 at its width). File-local like the
// reference's static instantiations. (NM5.)
static double getNoiseVarLowbd(const uint8_t* data, const uint8_t* denoised, int32_t stride,
                               int32_t w, int32_t h, int32_t x_o, int32_t y_o,
                               int32_t block_size_x, int32_t block_size_y) {
    const int32_t max_h = std::min(h - y_o, block_size_y);
    const int32_t max_w = std::min(w - x_o, block_size_x);
    double noise_var = 0;
    double noise_mean = 0;
    for (int32_t y = 0; y < max_h; ++y) {
        for (int32_t x = 0; x < max_w; ++x) {
            double noise = (double)data[(y_o + y) * stride + x_o + x] - denoised[(y_o + y) * stride + x_o + x];
            noise_mean += noise;
            noise_var += noise * noise;
        }
    }
    noise_mean /= (max_w * max_h);
    return noise_var / (max_w * max_h) - noise_mean * noise_mean;
}

static double getNoiseVarHighbd(const uint16_t* data, const uint16_t* denoised, int32_t stride,
                                int32_t w, int32_t h, int32_t x_o, int32_t y_o,
                                int32_t block_size_x, int32_t block_size_y) {
    const int32_t max_h = std::min(h - y_o, block_size_y);
    const int32_t max_w = std::min(w - x_o, block_size_x);
    double noise_var = 0;
    double noise_mean = 0;
    for (int32_t y = 0; y < max_h; ++y) {
        for (int32_t x = 0; x < max_w; ++x) {
            double noise = (double)data[(y_o + y) * stride + x_o + x] - denoised[(y_o + y) * stride + x_o + x];
            noise_mean += noise;
            noise_var += noise * noise;
        }
    }
    noise_mean /= (max_w * max_h);
    return noise_var / (max_w * max_h) - noise_mean * noise_mean;
}

// 1:1 port of get_noise_var (noise_model.c:66-102): the dispatcher casts BOTH
// pointers for the highbd arm (:97-101). POSITIONAL NOTE: the reference's
// dispatcher names its parameters (w, h, stride) at :94-96 while its callers
// pass (stride, w, h) at :925 and the macro bodies name them (stride, w, h)
// at :69-71 - the forwarding is positional-identity, so the net semantics are
// the callers' order; this port keeps the macro-body order end-to-end (the
// landed shape). NM5 retired the former 8-bit-discipline PARK.
double getNoiseVar(const uint8_t* data, const uint8_t* denoised, int32_t stride,
                   int32_t w, int32_t h, int32_t x_o, int32_t y_o,
                   int32_t block_size_x, int32_t block_size_y, int32_t useHighbd) {
    if (useHighbd) {
        return getNoiseVarHighbd((const uint16_t*)data, (const uint16_t*)denoised, stride, w, h,
                                 x_o, y_o, block_size_x, block_size_y);
    }
    return getNoiseVarLowbd(data, denoised, stride, w, h, x_o, y_o, block_size_x, block_size_y);
}

// 1:1 port of svt_aom_flat_block_finder_init (noise_model.c:399-454). The
// malloc'd at_a_inv/A become vectors (named deviation).
int32_t flatBlockFinderInit(AomFlatBlockFinder* block_finder, int32_t block_size,
                            int32_t bit_depth, int32_t use_highbd) {
    const int32_t n = block_size * block_size;
    AomEquationSystem eqns;
    equationSystemInit(&eqns, kLowPolyNumParams);

    block_finder->atAInv.assign(kLowPolyNumParams * kLowPolyNumParams, 0.0);
    block_finder->a.assign(kLowPolyNumParams * n, 0.0);
    block_finder->blockSize = block_size;
    block_finder->numParams = kLowPolyNumParams;
    block_finder->normalization = (1 << bit_depth) - 1;
    block_finder->useHighbd = use_highbd;

    for (int32_t y = 0; y < block_size; ++y) {
        const double yd = ((double)y - block_size / 2.) / (block_size / 2.);
        for (int32_t x = 0; x < block_size; ++x) {
            const double xd = ((double)x - block_size / 2.) / (block_size / 2.);
            const double coords[3] = {yd, xd, 1};
            const int32_t row = y * block_size + x;
            block_finder->a[kLowPolyNumParams * row + 0] = yd;
            block_finder->a[kLowPolyNumParams * row + 1] = xd;
            block_finder->a[kLowPolyNumParams * row + 2] = 1;

            for (int i = 0; i < kLowPolyNumParams; ++i) {
                for (int j = 0; j < kLowPolyNumParams; ++j) {
                    eqns.a[kLowPolyNumParams * i + j] += coords[i] * coords[j];
                }
            }
        }
    }

    // Lazy inverse using existing equation solver.
    for (int i = 0; i < kLowPolyNumParams; ++i) {
        std::fill(eqns.b.begin(), eqns.b.end(), 0.0);
        eqns.b[i] = 1;
        equationSystemSolve(&eqns);

        for (int j = 0; j < kLowPolyNumParams; ++j) {
            block_finder->atAInv[j * kLowPolyNumParams + i] = eqns.x[j];
        }
    }
    equationSystemFree(&eqns);
    return 1;
}

// 1:1 port of svt_aom_flat_block_finder_free (noise_model.c:456-463).
void flatBlockFinderFree(AomFlatBlockFinder* block_finder) {
    if (!block_finder) {
        return;
    }
    block_finder->a.clear();
    block_finder->atAInv.clear();
    *block_finder = AomFlatBlockFinder{};
}

// multiply_mat_1_n_3 / multiply_mat_3_3_1 / multiply_mat_n_3_1
// (noise_model.h:322-:366), private helpers of the extract path.
static void multiplyMat1N3(const double* m1, const double* m2, double* res, const int32_t inner_dim) {
    double sum0 = 0, sum1 = 0, sum2 = 0;
    int32_t inner_m3 = 0;

    for (int32_t inner = 0; inner < inner_dim; ++inner, inner_m3 += 3) {
        const double m1_inner = m1[inner];
        sum0 += m1_inner * m2[inner_m3 + 0];
        sum1 += m1_inner * m2[inner_m3 + 1];
        sum2 += m1_inner * m2[inner_m3 + 2];
    }

    *(res++) = sum0;
    *(res++) = sum1;
    *(res++) = sum2;
}

static void multiplyMat331(const double* m1, const double* m2, double* res) {
    double sum0, sum1, sum2;

    sum0 = m1[0 * 3 + 0] * m2[0 * 1 + 0];
    sum0 += m1[0 * 3 + 1] * m2[1 * 1 + 0];
    sum0 += m1[0 * 3 + 2] * m2[2 * 1 + 0];
    *(res++) = sum0;

    sum1 = m1[1 * 3 + 0] * m2[0 * 1 + 0];
    sum1 += m1[1 * 3 + 1] * m2[1 * 1 + 0];
    sum1 += m1[1 * 3 + 2] * m2[2 * 1 + 0];
    *(res++) = sum1;

    sum2 = m1[2 * 3 + 0] * m2[0 * 1 + 0];
    sum2 += m1[2 * 3 + 1] * m2[1 * 1 + 0];
    sum2 += m1[2 * 3 + 2] * m2[2 * 1 + 0];
    *(res++) = sum2;
}

static void multiplyMatN31(const double* m1, const double* m2, double* res, const int32_t m1_rows) {
    int32_t row_m3 = 0;

    for (int32_t row = 0; row < m1_rows; ++row, row_m3 += 3) {
        double sum = m1[row_m3 + 0] * m2[0 * 1 + 0];
        sum += m1[row_m3 + 1] * m2[1 * 1 + 0];
        sum += m1[row_m3 + 2] * m2[2 * 1 + 0];
        *(res++) = sum;
    }
}

// clamp (definitions.h), private in the reference's Codec surface.
namespace {
int32_t clampi(int32_t value, int32_t low, int32_t high) {
    return value < low ? low : (value > high ? high : value);
}
}  // namespace

// 1:1 port of svt_aom_flat_block_finder_extract_block_c (noise_model.c:
// 465-:508). The use_highbd branch (:477-:485) is PARKED with the highbd
// macro family - named deviation; the lowbd path is verbatim. kLowPolyNumParams
// is 3, so the #if (kLowPolyNumParams == 3) specialized matrix path (:495-
// :498) is the live one.
void flatBlockFinderExtractBlock(const AomFlatBlockFinder* block_finder, const uint8_t* const data,
                                 int32_t w, int32_t h, int32_t stride, int32_t offsx, int32_t offsy,
                                 double* plane, double* block) {
    const int32_t block_size = block_finder->blockSize;
    const int32_t n = block_size * block_size;
    const double* A = block_finder->a.data();
    const double* at_a_inv = block_finder->atAInv.data();
    const double recp_norm = 1 / block_finder->normalization;
    double plane_coords[kLowPolyNumParams];
    double at_a_inv__b[kLowPolyNumParams];

    for (int32_t yi = 0; yi < block_size; ++yi) {
        const int32_t y = clampi(offsy + yi, 0, h - 1);
        for (int32_t xi = 0; xi < block_size; ++xi) {
            const int32_t x = clampi(offsx + xi, 0, w - 1);
            block[yi * block_size + xi] = ((double)data[y * stride + x]) * recp_norm;
        }
    }
    multiplyMat1N3(block, A, at_a_inv__b, n);
    multiplyMat331(at_a_inv, at_a_inv__b, plane_coords);
    multiplyMatN31(A, plane_coords, plane, n);

    for (int32_t i = 0; i < n; ++i) {
        block[i] -= plane[i];
    }
}

// IndexAndscore + compare_scores (noise_model.c:510-:518). File-local in
// the reference (the struct is anonymous); kept file-local here - the tests
// pin the run() output map, not the sort itself.
namespace {
struct IndexAndscore {
    int32_t index;
    float score;
};

int compareScores(const void* a, const void* b) {
    const float diff = ((IndexAndscore*)a)->score - ((IndexAndscore*)b)->score;
    return diff < 0 ? -1 : diff > 0;
}
}  // namespace

// 1:1 port of svt_aom_flat_block_finder_run (noise_model.c:520-:634).
int32_t flatBlockFinderRun(const AomFlatBlockFinder* block_finder, const uint8_t* const data, int32_t w,
                           int32_t h, int32_t stride, uint8_t* flat_blocks) {
    const int32_t block_size = block_finder->blockSize;
    const int32_t n = block_size * block_size;
    const double k_trace_threshold = 0.15 / (32 * 32);
    const double k_ratio_threshold = 1.25;
    const double k_norm_threshold = 0.08 / (32 * 32);
    const double k_var_threshold = 0.005 / (double)n;
    const int32_t num_blocks_w = (w + block_size - 1) / block_size;
    const int32_t num_blocks_h = (h + block_size - 1) / block_size;
    int32_t num_flat = 0;
    std::vector<double> plane(n);
    std::vector<double> block(n);
    std::vector<IndexAndscore> scores(num_blocks_w * num_blocks_h);

    for (int32_t by = 0; by < num_blocks_h; ++by) {
        for (int32_t bx = 0; bx < num_blocks_w; ++bx) {
            // Compute gradient covariance matrix.
            double g_xx = 0, g_xy = 0, g_yy = 0;
            double var = 0;
            double mean = 0;
            flatBlockFinderExtractBlock(
                block_finder, data, w, h, stride, bx * block_size, by * block_size, plane.data(), block.data());

            for (int32_t yi = 1; yi < block_size - 1; ++yi) {
                for (int32_t xi = 1; xi < block_size - 1; ++xi) {
                    const double gx = (block[yi * block_size + xi + 1] - block[yi * block_size + xi - 1]) / 2;
                    const double gy = (block[yi * block_size + xi + block_size] -
                                       block[yi * block_size + xi - block_size]) /
                        2;
                    g_xx += gx * gx;
                    g_xy += gx * gy;
                    g_yy += gy * gy;

                    mean += block[yi * block_size + xi];
                    var += block[yi * block_size + xi] * block[yi * block_size + xi];
                }
            }
            mean /= (block_size - 2) * (block_size - 2);

            // Normalize gradients by BlockSize.
            g_xx /= ((block_size - 2) * (block_size - 2));
            g_xy /= ((block_size - 2) * (block_size - 2));
            g_yy /= ((block_size - 2) * (block_size - 2));
            var = var / ((block_size - 2) * (block_size - 2)) - mean * mean;

            {
                const double trace = g_xx + g_yy;
                const double det = g_xx * g_yy - g_xy * g_xy;
                const double e1 = (trace + sqrt(trace * trace - 4 * det)) / 2.;
                const double e2 = (trace - sqrt(trace * trace - 4 * det)) / 2.;
                const double norm = e1;  // Spectral norm
                const double ratio = (e1 / std::max(e2, 1e-6));
                const int32_t is_flat = (trace < k_trace_threshold) && (ratio < k_ratio_threshold) &&
                    (norm < k_norm_threshold) && (var > k_var_threshold);
                // The weights combine the features into a sigmoid score for
                // flatness, in the order [{var}, {ratio}, {trace}, {norm},
                // offset] (noise_model.c:590-:597).
                const double weights[5] = {-6682, -0.2056, 13087, -12434, 2.5694};
                const float score = (float)(1.0 /
                                            (1 +
                                             exp(-(weights[0] * var + weights[1] * ratio + weights[2] * trace +
                                                   weights[3] * norm + weights[4]))));
                flat_blocks[by * num_blocks_w + bx] = is_flat ? 255 : 0;
                scores[by * num_blocks_w + bx].score = var > k_var_threshold ? score : 0;
                scores[by * num_blocks_w + bx].index = by * num_blocks_w + bx;
                num_flat += is_flat;
            }
        }
    }
    // Find the top-scored blocks (most likely to be flat) and set the flat
    // blocks be the union of the thresholded results and the top 10th
    // percentile of the scored results.
    qsort(scores.data(), num_blocks_w * num_blocks_h, sizeof(*scores.data()), &compareScores);
    const int32_t top_nth_percentile = num_blocks_w * num_blocks_h * 90 / 100;
    const float score_threshold = scores[top_nth_percentile].score;
    for (int32_t i = 0; i < num_blocks_w * num_blocks_h; ++i) {
        if (scores[i].score >= score_threshold) {
            num_flat += flat_blocks[scores[i].index] == 0;
            flat_blocks[scores[i].index] |= 1;
        }
    }
    return num_flat;
}

namespace {
constexpr int32_t kMaxLag = 4;  // noise_model.c:27
}  // namespace

// 1:1 port of svt_aom_noise_model_init (noise_model.c:636-:697). The
// malloc'd coords become a vector (named deviation).
int32_t noiseModelInit(AomNoiseModel* model, const AomNoiseModelParams params) {
    const int32_t n = numCoeffs(params);
    const int32_t lag = params.lag;
    const int32_t bit_depth = params.bitDepth;

    *model = AomNoiseModel{};
    if (params.lag < 1) {
        return 0;
    }
    if (params.lag > kMaxLag) {
        return 0;
    }
    model->params = params;

    for (int32_t c = 0; c < 3; ++c) {
        if (!noiseStateInit(&model->combinedState[c], n + (c > 0), bit_depth)) {
            noiseModelFree(model);
            return 0;
        }
        if (!noiseStateInit(&model->latestState[c], n + (c > 0), bit_depth)) {
            noiseModelFree(model);
            return 0;
        }
    }
    model->n = n;
    model->coords.resize(n);
    int32_t i = 0;
    for (int32_t y = -lag; y <= 0; ++y) {
        const int32_t max_x = y == 0 ? -1 : lag;
        for (int32_t x = -lag; x <= max_x; ++x) {
            switch (params.shape) {
            case AomNoiseShape::Diamond:
                if (abs(x) <= y + lag) {
                    model->coords[i][0] = x;
                    model->coords[i][1] = y;
                    ++i;
                }
                break;
            case AomNoiseShape::Square:
                model->coords[i][0] = x;
                model->coords[i][1] = y;
                ++i;
                break;
            }
        }
    }
    assert(i == n);
    return 1;
}

// 1:1 port of svt_aom_noise_model_free (noise_model.c:699-:714).
void noiseModelFree(AomNoiseModel* model) {
    if (!model) {
        return;
    }
    model->coords.clear();
    for (int32_t c = 0; c < 3; ++c) {
        equationSystemFree(&model->latestState[c].eqns);
        equationSystemFree(&model->combinedState[c].eqns);

        equationSystemFree(&model->latestState[c].strengthSolver.eqns);
        equationSystemFree(&model->combinedState[c].strengthSolver.eqns);
    }
    *model = AomNoiseModel{};
}

// 1:1 port of the EXTRACT_AR_ROW macro's lowbd instantiation
// (noise_model.c:719-:756). The highbd instantiation (:757) landed as
// extractArRowHighbd (W22/A11 NM3, resolving the named park).
double extractArRow(const std::array<int32_t, 2>* coords,
                    int32_t numCoords,
                    const uint8_t* data, const uint8_t* denoised,
                    int32_t stride, const int32_t* sub_log2,
                    const uint8_t* altData, const uint8_t* altDenoised,
                    int32_t altStride, int32_t x, int32_t y,
                    double* buffer) {
    for (int32_t i = 0; i < numCoords; ++i) {
        const int32_t x_i = x + coords[i][0], y_i = y + coords[i][1];
        buffer[i] = (double)data[y_i * stride + x_i] - denoised[y_i * stride + x_i];
    }
    const double val = (double)data[y * stride + x] - denoised[y * stride + x];

    if (altData && altDenoised) {
        double avg_data = 0, avg_denoised = 0;
        int32_t num_samples = 0;
        for (int32_t dy_i = 0; dy_i < (1 << sub_log2[1]); dy_i++) {
            const int32_t y_up = (y << sub_log2[1]) + dy_i;
            for (int32_t dx_i = 0; dx_i < (1 << sub_log2[0]); dx_i++) {
                const int32_t x_up = (x << sub_log2[0]) + dx_i;
                avg_data += altData[y_up * altStride + x_up];
                avg_denoised += altDenoised[y_up * altStride + x_up];
                num_samples++;
            }
        }
        assert(num_samples > 0);
        buffer[numCoords] = (avg_data - avg_denoised) / num_samples;
    }
    return val;
}

// noise_model.c:757: EXTRACT_AR_ROW(uint16_t, highbd) - the standalone twin
// of the lowbd instantiation above. The reference generates two separate
// static functions from the macro; the (double) casts are exact for both
// sample types, so the body is identical modulo the pointer types.
double extractArRowHighbd(const std::array<int32_t, 2>* coords,
                          int32_t numCoords,
                          const uint16_t* data, const uint16_t* denoised,
                          int32_t stride, const int32_t* sub_log2,
                          const uint16_t* altData, const uint16_t* altDenoised,
                          int32_t altStride, int32_t x, int32_t y,
                          double* buffer) {
    for (int32_t i = 0; i < numCoords; ++i) {
        const int32_t x_i = x + coords[i][0], y_i = y + coords[i][1];
        buffer[i] = (double)data[y_i * stride + x_i] - denoised[y_i * stride + x_i];
    }
    const double val = (double)data[y * stride + x] - denoised[y * stride + x];

    if (altData && altDenoised) {
        double avg_data = 0, avg_denoised = 0;
        int32_t num_samples = 0;
        for (int32_t dy_i = 0; dy_i < (1 << sub_log2[1]); dy_i++) {
            const int32_t y_up = (y << sub_log2[1]) + dy_i;
            for (int32_t dx_i = 0; dx_i < (1 << sub_log2[0]); dx_i++) {
                const int32_t x_up = (x << sub_log2[0]) + dx_i;
                avg_data += altData[y_up * altStride + x_up];
                avg_denoised += altDenoised[y_up * altStride + x_up];
                num_samples++;
            }
        }
        assert(num_samples > 0);
        buffer[numCoords] = (avg_data - avg_denoised) / num_samples;
    }
    return val;
}

// 1:1 port of svt_av1_add_block_observations_internal_c (noise_model.c:
// 759-:803).
void addBlockObservationsInternal(uint32_t n, const double val, const double recp_sqr_norm, const double* buffer,
                                  double* buffer_norm, double* b, double* A) {
    uint32_t i;
    for (i = 0; i + 8 - 1 < n; i += 8) {
        buffer_norm[i + 0] = buffer[i + 0] * recp_sqr_norm;
        buffer_norm[i + 1] = buffer[i + 1] * recp_sqr_norm;
        buffer_norm[i + 2] = buffer[i + 2] * recp_sqr_norm;
        buffer_norm[i + 3] = buffer[i + 3] * recp_sqr_norm;
        buffer_norm[i + 4] = buffer[i + 4] * recp_sqr_norm;
        buffer_norm[i + 5] = buffer[i + 5] * recp_sqr_norm;
        buffer_norm[i + 6] = buffer[i + 6] * recp_sqr_norm;
        buffer_norm[i + 7] = buffer[i + 7] * recp_sqr_norm;
        b[i + 0] += buffer_norm[i + 0] * val;
        b[i + 1] += buffer_norm[i + 1] * val;
        b[i + 2] += buffer_norm[i + 2] * val;
        b[i + 3] += buffer_norm[i + 3] * val;
        b[i + 4] += buffer_norm[i + 4] * val;
        b[i + 5] += buffer_norm[i + 5] * val;
        b[i + 6] += buffer_norm[i + 6] * val;
        b[i + 7] += buffer_norm[i + 7] * val;
    }
    for (; i < n; ++i) {
        buffer_norm[i] = buffer[i] * recp_sqr_norm;
        b[i] += buffer_norm[i] * val;
    }

    for (i = 0; i < n; ++i) {
        uint32_t j = 0;
        const double buffer_norm_i = buffer_norm[i];

        for (j = 0; j + 8 - 1 < n; j += 8) {
            A[i * n + j + 0] += (buffer_norm_i * buffer[j + 0]);
            A[i * n + j + 1] += (buffer_norm_i * buffer[j + 1]);
            A[i * n + j + 2] += (buffer_norm_i * buffer[j + 2]);
            A[i * n + j + 3] += (buffer_norm_i * buffer[j + 3]);
            A[i * n + j + 4] += (buffer_norm_i * buffer[j + 4]);
            A[i * n + j + 5] += (buffer_norm_i * buffer[j + 5]);
            A[i * n + j + 6] += (buffer_norm_i * buffer[j + 6]);
            A[i * n + j + 7] += (buffer_norm_i * buffer[j + 7]);
        }
        for (; j < n; ++j) {
            A[i * n + j] += (buffer_norm_i * buffer[j]);
        }
    }
}

// 1:1 port of add_block_observations (noise_model.c:805-:890). The
// EB_MALLOC_ALIGNED buffers become vectors and their failure branches are
// dead (named deviation); the use_highbd ternary (:852-:876) landed with
// the highbd macro family (W22/A11 NM3) - the highbd branch reads the same
// uint8-typed buffers as uint16 samples via the reference's own casts.
int32_t addBlockObservations(AomNoiseModel* noise_model, int32_t c, const uint8_t* const data,
                             const uint8_t* const denoised, int32_t w, int32_t h, int32_t stride,
                             const int32_t* sub_log2, const uint8_t* const alt_data,
                             const uint8_t* const alt_denoised, int32_t alt_stride,
                             const uint8_t* const flat_blocks, int32_t block_size, int32_t num_blocks_w,
                             int32_t num_blocks_h) {
    const int32_t lag = noise_model->params.lag;
    const int32_t num_coords = noise_model->n;
    const double normalization = (1 << noise_model->params.bitDepth) - 1;
    const double recp_sqr_norm = 1 / (normalization * normalization);
    double* A = noise_model->latestState[c].eqns.a.data();
    double* b = noise_model->latestState[c].eqns.b.data();
    const int32_t n = noise_model->latestState[c].eqns.n;
    std::vector<double> buffer(num_coords + 1, 0.0);
    std::vector<double> buffer_norm(n, 0.0);

    for (int32_t by = 0; by < num_blocks_h; ++by) {
        const int32_t y_o = by * (block_size >> sub_log2[1]);
        for (int32_t bx = 0; bx < num_blocks_w; ++bx) {
            const int32_t x_o = bx * (block_size >> sub_log2[0]);
            if (!flat_blocks[by * num_blocks_w + bx]) {
                continue;
            }
            int32_t y_start = (by > 0 && flat_blocks[(by - 1) * num_blocks_w + bx]) ? 0 : lag;
            int32_t x_start = (bx > 0 && flat_blocks[by * num_blocks_w + bx - 1]) ? 0 : lag;
            int32_t y_end = std::min((h >> sub_log2[1]) - by * (block_size >> sub_log2[1]), block_size >> sub_log2[1]);
            int32_t x_end = std::min((w >> sub_log2[0]) - bx * (block_size >> sub_log2[0]) - lag,
                                     (bx + 1 < num_blocks_w && flat_blocks[by * num_blocks_w + bx + 1])
                                         ? (block_size >> sub_log2[0])
                                         : ((block_size >> sub_log2[0]) - lag));
            for (int32_t y = y_start; y < y_end; ++y) {
                for (int32_t x = x_start; x < x_end; ++x) {
                    const double val = noise_model->params.useHighbd
                        ? extractArRowHighbd(noise_model->coords.data(),
                                             num_coords,
                                             (const uint16_t* const)data,
                                             (const uint16_t* const)denoised,
                                             stride,
                                             sub_log2,
                                             (const uint16_t* const)alt_data,
                                             (const uint16_t* const)alt_denoised,
                                             alt_stride,
                                             x + x_o,
                                             y + y_o,
                                             buffer.data())
                        : extractArRow(noise_model->coords.data(),
                                       num_coords,
                                       data,
                                       denoised,
                                       stride,
                                       sub_log2,
                                       alt_data,
                                       alt_denoised,
                                       alt_stride,
                                       x + x_o,
                                       y + y_o,
                                       buffer.data());

                    addBlockObservationsInternal(n, val, recp_sqr_norm, buffer.data(), buffer_norm.data(), b, A);
                }
            }
            // There is situation when x_start is greater than x_end,
            // use max() to cap negative result and do not increment
            // num_observations
            noise_model->latestState[c].numObservations += std::max((y_end - y_start), 0) *
                std::max((x_end - x_start), 0);
        }
    }
    return 1;
}

// 1:1 port of add_noise_std_observations (noise_model.c:892-:956). The
// use_highbd arguments forward to the landed highbd arms (ref :917/:925 pass
// noise_model->params.use_highbd to get_block_mean/get_noise_var); NM5
// retired the former 8-bit-discipline PARK.
void addNoiseStdObservations(AomNoiseModel* noise_model, int32_t c, const double* coeffs,
                             const uint8_t* const data, const uint8_t* const denoised, int32_t w, int32_t h,
                             int32_t stride, const int32_t* sub_log2, const uint8_t* const alt_data,
                             int32_t alt_stride, const uint8_t* const flat_blocks, int32_t block_size,
                             int32_t num_blocks_w, int32_t num_blocks_h) {
    const int32_t num_coords = noise_model->n;
    AomNoiseStrengthSolver* noise_strength_solver = &noise_model->latestState[c].strengthSolver;

    const AomNoiseStrengthSolver* noise_strength_luma = &noise_model->latestState[0].strengthSolver;
    const double luma_gain = noise_model->latestState[0].arGain;
    const double noise_gain = noise_model->latestState[c].arGain;
    for (int32_t by = 0; by < num_blocks_h; ++by) {
        const int32_t y_o = by * (block_size >> sub_log2[1]);
        for (int32_t bx = 0; bx < num_blocks_w; ++bx) {
            const int32_t x_o = bx * (block_size >> sub_log2[0]);
            if (!flat_blocks[by * num_blocks_w + bx]) {
                continue;
            }
            const int32_t num_samples_h = std::min((h >> sub_log2[1]) - by * (block_size >> sub_log2[1]),
                                                   block_size >> sub_log2[1]);
            const int32_t num_samples_w = std::min((w >> sub_log2[0]) - bx * (block_size >> sub_log2[0]),
                                                   (block_size >> sub_log2[0]));
            // Make sure that we have a reasonable amount of samples to consider the
            // block
            if (num_samples_w * num_samples_h > block_size) {
                const double block_mean = getBlockMean(alt_data ? alt_data : data,
                                                       w,
                                                       h,
                                                       alt_data ? alt_stride : stride,
                                                       x_o << sub_log2[0],
                                                       y_o << sub_log2[1],
                                                       block_size,
                                                       noise_model->params.useHighbd);
                const double noise_var = getNoiseVar(data,
                                                     denoised,
                                                     stride,
                                                     w >> sub_log2[0],
                                                     h >> sub_log2[1],
                                                     x_o,
                                                     y_o,
                                                     block_size >> sub_log2[0],
                                                     block_size >> sub_log2[1],
                                                     noise_model->params.useHighbd);
                // We want to remove the part of the noise that came from being
                // correlated with luma. Note that the noise solver for luma must
                // have already been run.
                const double luma_strength = c > 0
                    ? luma_gain * noiseStrengthSolverGetValue(noise_strength_luma, block_mean)
                    : 0;
                const double corr = c > 0 ? coeffs[num_coords] : 0;
                // Chroma noise:
                //    N(0, noise_var) = N(0, uncorr_var) + corr * N(0, luma_strength^2)
                // The uncorrelated component:
                //   uncorr_var = noise_var - (corr * luma_strength)^2
                // But don't allow fully correlated noise (hence the max), since the
                // synthesis cannot model it.
                const double uncorr_std = sqrt(std::max(noise_var / 16, noise_var - pow(corr * luma_strength, 2)));
                // After we've removed correlation with luma, undo the gain that will
                // come from running the IIR filter.
                const double adjusted_strength = uncorr_std / noise_gain;
                noiseStrengthSolverAddMeasurement(noise_strength_solver, block_mean, adjusted_strength);
            }
        }
    }
}

// 1:1 port of ar_equation_system_solve (noise_model.c:958-:996).
int32_t arEquationSystemSolve(AomNoiseState* state, int32_t is_chroma) {
    const int32_t ret = equationSystemSolve(&state->eqns);
    state->arGain = 1.0;
    if (!ret) {
        return ret;
    }

    // Update the AR gain from the equation system as it will be used to fit
    // the noise strength as a function of intensity.  In the Yule-Walker
    // equations, the diagonal should be the variance of the correlated noise.
    // In the case of the least squares estimate, there will be some variability
    // in the diagonal. So use the mean of the diagonal as the estimate of
    // overall variance (this works for least squares or Yule-Walker formulation).
    double var = 0;
    const int32_t n = state->eqns.n;
    for (int32_t i = 0; i < (state->eqns.n - is_chroma); ++i) {
        var += state->eqns.a[i * n + i] / state->numObservations;
    }
    var /= (n - is_chroma);

    // Keep track of E(Y^2) = <b, x> + E(X^2)
    // In the case that we are using chroma and have an estimate of correlation
    // with luma we adjust that estimate slightly to remove the correlated bits by
    // subtracting out the last column of a scaled by our correlation estimate
    // from b. E(y^2) = <b - A(:, end)*x(end), x>
    double sum_covar = 0;
    for (int32_t i = 0; i < state->eqns.n - is_chroma; ++i) {
        double bi = state->eqns.b[i];
        if (is_chroma) {
            bi -= state->eqns.a[i * n + (n - 1)] * state->eqns.x[n - 1];
        }
        sum_covar += (bi * state->eqns.x[i]) / state->numObservations;
    }
    // Now, get an estimate of the variance of uncorrelated noise signal and use
    // it to determine the gain of the AR filter.
    const double noise_var = std::max(var - sum_covar, 1e-6);
    state->arGain = std::max(1.0, sqrt(std::max(var / noise_var, 1e-6)));
    return ret;
}

// 1:1 port of noise_model_update (noise_model.c:1019-:1145). The SVT_ERROR
// logging is dropped; the status branches are kept verbatim.
AomNoiseStatus noiseModelUpdate(AomNoiseModel* const noise_model, const uint8_t* const data[3],
                                const uint8_t* const denoised[3], int32_t w, int32_t h,
                                const int32_t* stride, const int32_t* chroma_sub_log2,
                                const uint8_t* const flat_blocks, int32_t block_size) {
    const int32_t num_blocks_w = (w + block_size - 1) / block_size;
    const int32_t num_blocks_h = (h + block_size - 1) / block_size;
    int32_t num_blocks = 0;
    int32_t i = 0, channel = 0;

    if (block_size <= 1) {
        return AomNoiseStatus::InvalidArgument;
    }

    if (block_size < noise_model->params.lag * 2 + 1) {
        return AomNoiseStatus::InvalidArgument;
    }

    // Clear the latest equation system
    for (i = 0; i < 3; ++i) {
        equationSystemClear(&noise_model->latestState[i].eqns);
        noise_model->latestState[i].numObservations = 0;
        noiseStrengthSolverClear(&noise_model->latestState[i].strengthSolver);
    }

    // Check that we have enough flat blocks
    for (i = 0; i < num_blocks_h * num_blocks_w; ++i) {
        if (flat_blocks[i]) {
            num_blocks++;
        }
    }

    if (num_blocks <= 1) {
        return AomNoiseStatus::InsufficientFlatBlocks;
    }

    for (channel = 0; channel < 3; ++channel) {
        const int32_t no_subsampling[2] = {0, 0};
        const uint8_t* alt_data = channel > 0 ? data[0] : 0;
        const uint8_t* alt_denoised = channel > 0 ? denoised[0] : 0;
        const int32_t* sub = channel > 0 ? chroma_sub_log2 : no_subsampling;
        const int32_t is_chroma = channel != 0;
        if (!data[channel] || !denoised[channel]) {
            break;
        }
        if (!addBlockObservations(noise_model,
                                  channel,
                                  data[channel],
                                  denoised[channel],
                                  w,
                                  h,
                                  stride[channel],
                                  sub,
                                  alt_data,
                                  alt_denoised,
                                  stride[0],
                                  flat_blocks,
                                  block_size,
                                  num_blocks_w,
                                  num_blocks_h)) {
            return AomNoiseStatus::InternalError;
        }

        if (!arEquationSystemSolve(&noise_model->latestState[channel], is_chroma)) {
            if (is_chroma) {
                setChromaCoefficientFallbackSoln(&noise_model->latestState[channel].eqns);
            } else {
                return AomNoiseStatus::InsufficientNoisePixels;
            }
        }

        addNoiseStdObservations(noise_model,
                                channel,
                                noise_model->latestState[channel].eqns.x.data(),
                                data[channel],
                                denoised[channel],
                                w,
                                h,
                                stride[channel],
                                sub,
                                alt_data,
                                stride[0],
                                flat_blocks,
                                block_size,
                                num_blocks_w,
                                num_blocks_h);

        if (!noiseStrengthSolverSolve(&noise_model->latestState[channel].strengthSolver)) {
            return AomNoiseStatus::InternalError;
        }

        // Check noise characteristics and return if error.
        //    if (channel == 0 &&
        //        noise_model->combined_state[channel].strength_solver.num_equations >
        //            0 &&
        //        is_noise_model_different(noise_model)) {
        //      y_model_different = 1;
        //    }

        noise_model->combinedState[channel].numObservations = noise_model->latestState[channel].numObservations;
        equationSystemCopy(&noise_model->combinedState[channel].eqns, &noise_model->latestState[channel].eqns);
        if (!arEquationSystemSolve(&noise_model->combinedState[channel], is_chroma)) {
            if (is_chroma) {
                setChromaCoefficientFallbackSoln(&noise_model->combinedState[channel].eqns);
            } else {
                return AomNoiseStatus::InternalError;
            }
        }

        noiseStrengthSolverCopy(&noise_model->combinedState[channel].strengthSolver,
                                &noise_model->latestState[channel].strengthSolver);

        if (!noiseStrengthSolverSolve(&noise_model->combinedState[channel].strengthSolver)) {
            return AomNoiseStatus::InternalError;
        }
    }

    return AomNoiseStatus::Ok;
}

// 1:1 port of svt_av1_pointwise_multiply_c (noise_model.c:1293-:1298). The
// (float) narrowing of the double domains happens BEFORE the product - the
// cast is load-bearing (A11F N1).
void pointwiseMultiplyC(const float* a, float* b, float* c, const double* bD,
                        const double* cD, int32_t n) {
    for (int32_t i = 0; i < n; i++) {
        b[i] = a[i] * (float)bD[i];
        c[i] = a[i] * (float)cD[i];
    }
}

// 1:1 port of svt_aom_noise_model_get_grain_parameters (noise_model.c:
// 1159-:1291). The SVT_ERROR print is dropped; the memset of the film-grain
// struct becomes a value-clear (named deviation, same effect - random_seed
// is saved and restored around it exactly as the reference does).
int32_t getGrainParameters(AomNoiseModel* const noiseModel, AomFilmGrain* filmGrain) {
    if (noiseModel->params.lag > 3) {
        return 0;
    }
    const uint16_t random_seed = filmGrain->random_seed;
    *filmGrain = AomFilmGrain{};
    filmGrain->random_seed = random_seed;

    filmGrain->apply_grain = 1;
    filmGrain->update_parameters = 1;
    filmGrain->ignore_ref = 0;

    filmGrain->ar_coeff_lag = noiseModel->params.lag;

    // Convert the scaling functions to 8 bit values
    AomNoiseStrengthLut scaling_points[3];
    noiseStrengthSolverFitPiecewise(&noiseModel->combinedState[0].strengthSolver, 14, &scaling_points[0]);
    noiseStrengthSolverFitPiecewise(&noiseModel->combinedState[1].strengthSolver, 10, &scaling_points[1]);
    noiseStrengthSolverFitPiecewise(&noiseModel->combinedState[2].strengthSolver, 10, &scaling_points[2]);

    // Both the domain and the range of the scaling functions in the film_grain
    // are normalized to 8-bit (e.g., they are implicitly scaled during grain
    // synthesis).
    const double strength_divisor = 1 << (noiseModel->params.bitDepth - 8);
    double max_scaling_value = 1e-4;
    for (int32_t c = 0; c < 3; ++c) {
        for (int32_t i = 0; i < scaling_points[c].numPoints; ++i) {
            scaling_points[c].points[i][0] =
                std::min(255.0, scaling_points[c].points[i][0] / strength_divisor);
            scaling_points[c].points[i][1] =
                std::min(255.0, scaling_points[c].points[i][1] / strength_divisor);
            max_scaling_value = std::max(scaling_points[c].points[i][1], max_scaling_value);
        }
    }

    // Scaling_shift values are in the range [8,11]
    const int32_t max_scaling_value_log2 =
        clampi((int32_t)floor(log2(max_scaling_value) + 1), 2, 5);
    filmGrain->scaling_shift = 5 + (8 - max_scaling_value_log2);

    const double scale_factor = 1 << (8 - max_scaling_value_log2);
    filmGrain->num_y_points = scaling_points[0].numPoints;
    filmGrain->num_cb_points = scaling_points[1].numPoints;
    filmGrain->num_cr_points = scaling_points[2].numPoints;

    int32_t (*film_grain_scaling[3])[2] = {
        filmGrain->scaling_points_y,
        filmGrain->scaling_points_cb,
        filmGrain->scaling_points_cr,
    };
    for (int32_t c = 0; c < 3; c++) {
        for (int32_t i = 0; i < scaling_points[c].numPoints; ++i) {
            film_grain_scaling[c][i][0] = (int32_t)(scaling_points[c].points[i][0] + 0.5);
            film_grain_scaling[c][i][1] =
                clampi((int32_t)(scale_factor * scaling_points[c].points[i][1] + 0.5), 0, 255);
        }
    }
    noiseStrengthLutFree(&scaling_points[0]);
    noiseStrengthLutFree(&scaling_points[1]);
    noiseStrengthLutFree(&scaling_points[2]);

    // Convert the ar_coeffs into 8-bit values
    const int32_t n_coeff = noiseModel->combinedState[0].eqns.n;
    double max_coeff = 1e-4, min_coeff = -1e-4;
    double y_corr[2] = {0, 0};
    double avg_luma_strength = 0;
    for (int32_t c = 0; c < 3; c++) {
        AomEquationSystem* eqns = &noiseModel->combinedState[c].eqns;
        for (int32_t i = 0; i < n_coeff; ++i) {
            max_coeff = std::max(max_coeff, eqns->x[i]);
            min_coeff = std::min(min_coeff, eqns->x[i]);
        }
        // Since the correlation between luma/chroma was computed in an already
        // scaled space, we adjust it in the un-scaled space.
        AomNoiseStrengthSolver* solver = &noiseModel->combinedState[c].strengthSolver;
        // Compute a weighted average of the strength for the channel.
        double average_strength = 0, total_weight = 0;
        for (int32_t i = 0; i < solver->eqns.n; ++i) {
            double w = 0;
            for (int32_t j = 0; j < solver->eqns.n; ++j) {
                w += solver->eqns.a[i * solver->eqns.n + j];
            }
            w = sqrt(w);
            average_strength += solver->eqns.x[i] * w;
            total_weight += w;
        }
        if (total_weight == 0) {
            average_strength = 1;
        } else {
            average_strength /= total_weight;
        }
        if (c == 0) {
            avg_luma_strength = average_strength;
        } else {
            y_corr[c - 1] = avg_luma_strength * eqns->x[n_coeff] / average_strength;
            max_coeff = std::max(max_coeff, y_corr[c - 1]);
            min_coeff = std::min(min_coeff, y_corr[c - 1]);
        }
    }
    // Shift value: AR coeffs range (values 6-9)
    // 6: [-2, 2),  7: [-1, 1), 8: [-0.5, 0.5), 9: [-0.25, 0.25)
    filmGrain->ar_coeff_shift =
        clampi(7 - (int32_t)std::max(1 + floor(log2(max_coeff)), ceil(log2(-min_coeff))), 6, 9);
    const double scale_ar_coeff = 1 << filmGrain->ar_coeff_shift;
    int32_t* ar_coeffs[3] = {
        filmGrain->ar_coeffs_y,
        filmGrain->ar_coeffs_cb,
        filmGrain->ar_coeffs_cr,
    };
    for (int32_t c = 0; c < 3; ++c) {
        AomEquationSystem* eqns = &noiseModel->combinedState[c].eqns;
        for (int32_t i = 0; i < n_coeff; ++i) {
            ar_coeffs[c][i] = clampi((int32_t)round(scale_ar_coeff * eqns->x[i]), -128, 127);
        }
        if (c > 0) {
            ar_coeffs[c][n_coeff] = clampi((int32_t)round(scale_ar_coeff * y_corr[c - 1]), -128, 127);
        }
    }

    // At the moment, the noise modeling code assumes that the chroma scaling
    // functions are a function of luma.
    filmGrain->cb_mult = 128;      // 8 bits
    filmGrain->cb_luma_mult = 192; // 8 bits
    filmGrain->cb_offset = 256;    // 9 bits

    filmGrain->cr_mult = 128;      // 8 bits
    filmGrain->cr_luma_mult = 192; // 8 bits
    filmGrain->cr_offset = 256;    // 9 bits

    filmGrain->chroma_scaling_from_luma = 0;
    filmGrain->grain_scale_shift = 0;
    filmGrain->overlap_flag = 1;
    return 1;
}

// A11F N4: the DITHER_AND_QUANTIZE macro (noise_model.c:1966-:1999) as a
// template over INT_TYPE; the lowbd instantiation is ditherAndQuantizeLowbd.
// The highbd instantiation (noise_model.c:2002) landed as
// ditherAndQuantizeHighbd (W22/A11 NM2, resolving the named park).
template <typename IntType>
void ditherAndQuantize(float* result, int32_t result_stride, IntType* denoised, int32_t w, int32_t h,
                       int32_t stride, int32_t chroma_sub_w, int32_t chroma_sub_h,
                       int32_t block_size, float block_normalization) {
    for (int32_t y = 0; y < (h >> chroma_sub_h); ++y) {
        for (int32_t x = 0; x < (w >> chroma_sub_w); ++x) {
            const int32_t result_idx = (y + (block_size >> chroma_sub_h)) * result_stride + x +
                (block_size >> chroma_sub_w);
            IntType new_val = (IntType)std::min(
                std::max(result[result_idx] * block_normalization + 0.5f, 0.f), block_normalization);
            const float err = -(((float)new_val) / block_normalization - result[result_idx]);
            denoised[y * stride + x] = new_val;
            if (x + 1 < (w >> chroma_sub_w)) {
                result[result_idx + 1] += err * 7.0f / 16.0f;
            }
            if (y + 1 < (h >> chroma_sub_h)) {
                if (x > 0) {
                    result[result_idx + result_stride - 1] += err * 3.0f / 16.0f;
                }
                result[result_idx + result_stride] += err * 5.0f / 16.0f;
                if (x + 1 < (w >> chroma_sub_w)) {
                    result[result_idx + result_stride + 1] += err * 1.0f / 16.0f;
                }
            }
        }
    }
}

void ditherAndQuantizeLowbd(float* result, int32_t resultStride, uint8_t* denoised, int32_t w,
                            int32_t h, int32_t stride, int32_t chroma_sub_w, int32_t chroma_sub_h,
                            int32_t block_size, float block_normalization) {
    ditherAndQuantize(result, resultStride, denoised, w, h, stride, chroma_sub_w, chroma_sub_h,
                      block_size, block_normalization);
}

// noise_model.c:2002: DITHER_AND_QUANTIZE(uint16_t, highbd) - the same
// template instantiation at the 16-bit sample type. The clamp cast
// (IntType)min(max(result * block_normalization + 0.5f, 0),
// block_normalization) is float-domain, so the template body is
// instantiation-agnostic.
void ditherAndQuantizeHighbd(float* result, int32_t resultStride, uint16_t* denoised, int32_t w,
                             int32_t h, int32_t stride, int32_t chroma_sub_w, int32_t chroma_sub_h,
                             int32_t block_size, float block_normalization) {
    ditherAndQuantize(result, resultStride, denoised, w, h, stride, chroma_sub_w, chroma_sub_h,
                      block_size, block_normalization);
}

// 1:1 port of svt_av1_apply_window_function_to_plane_c (noise_model.c:
// 2004-:2012).
void applyWindowFunctionToPlaneC(int32_t y_size, int32_t x_size, float* result_ptr,
                                 uint32_t result_stride, float* block, float* plane,
                                 const float* window_function) {
    for (int32_t y = 0; y < y_size; ++y) {
        for (int32_t x = 0; x < x_size; ++x) {
            result_ptr[y * result_stride + x] +=
                (block[y * x_size + x] + plane[y * x_size + x]) * window_function[y * x_size + x];
        }
    }
}

// 1:1 port of svt_aom_wiener_denoise_2d (noise_model.c:2014-:2147). The
// malloc/free working set becomes vectors and the DECLARE_ALIGNED(32) block
// buffer loses its alignment guarantee (the landed scalar fft path reads
// floats pointwise); the use_highbd dither branch (noise_model.c:2109-:2131)
// landed with NM4 (W22/A11 slice D) - the highbd branch writes uint16
// denoised through the reference's own cast; the two rtcd
// dispatch wrappers resolve as direct calls to the _c twins.
int32_t wienerDenoise2d(const uint8_t* const* data, uint8_t** denoised, int32_t w, int32_t h,
                        int32_t* stride, int32_t* chroma_sub, float* noise_psd, int32_t block_size,
                        int32_t bit_depth, int32_t use_highbd) {
    const float* window_full = nullptr;
    const float* window_chroma = nullptr;
    std::vector<float> plane;
    std::vector<float> block;
    std::vector<double> block_d;
    std::vector<double> plane_d;
    NoiseTx* tx_full = nullptr;
    NoiseTx* tx_chroma = nullptr;
    const int32_t num_blocks_w = (w + block_size - 1) / block_size;
    const int32_t num_blocks_h = (h + block_size - 1) / block_size;
    const int32_t result_stride = (num_blocks_w + 2) * block_size;
    const int32_t result_height = (num_blocks_h + 2) * block_size;
    std::vector<float> result;
    int32_t init_success = 1;
    AomFlatBlockFinder block_finder_full;
    AomFlatBlockFinder block_finder_chroma;
    const float k_block_normalization = (float)((1 << bit_depth) - 1);
    if (chroma_sub[0] != chroma_sub[1]) {
        return 0;
    }
    init_success &= flatBlockFinderInit(&block_finder_full, block_size, bit_depth, use_highbd);
    result.assign((std::size_t)result_stride * result_height, 0.0f);
    plane.assign((std::size_t)block_size * block_size, 0.0f);
    block.assign((std::size_t)2 * block_size * block_size, 0.0f);
    block_d.assign((std::size_t)block_size * block_size, 0.0);
    plane_d.assign((std::size_t)block_size * block_size, 0.0);
    window_full = getHalfCosWindow(block_size);
    tx_full = noiseTxMalloc(block_size);

    if (chroma_sub[0] != 0) {
        init_success &= flatBlockFinderInit(&block_finder_chroma, block_size >> chroma_sub[0],
                                            bit_depth, use_highbd);
        window_chroma = getHalfCosWindow(block_size >> chroma_sub[0]);
        tx_chroma = noiseTxMalloc(block_size >> chroma_sub[0]);
    } else {
        window_chroma = window_full;
        tx_chroma = tx_full;
    }

    init_success &= (int32_t)((tx_full != nullptr) && (tx_chroma != nullptr) && !plane.empty() &&
                              !plane_d.empty() && !block.empty() && !block_d.empty() &&
                              (window_full != nullptr) && (window_chroma != nullptr) &&
                              !result.empty());
    for (int32_t c = init_success ? 0 : 3; c < 3; ++c) {
        const float* window_function = c == 0 ? window_full : window_chroma;
        AomFlatBlockFinder* block_finder = &block_finder_full;
        const int32_t chroma_sub_h = c > 0 ? chroma_sub[1] : 0;
        const int32_t chroma_sub_w = c > 0 ? chroma_sub[0] : 0;
        NoiseTx* tx = (c > 0 && chroma_sub[0] > 0) ? tx_chroma : tx_full;
        if (!data[c] || !denoised[c]) {
            continue;
        }
        if (c > 0 && chroma_sub[0] != 0) {
            block_finder = &block_finder_chroma;
        }
        std::fill(result.begin(), result.end(), 0.0f);
        // Do overlapped block processing (half overlapped). The block rows can
        // easily be done in parallel
        for (int32_t offsy = 0; offsy < (block_size >> chroma_sub_h); offsy += (block_size >> chroma_sub_h) / 2) {
            for (int32_t offsx = 0; offsx < (block_size >> chroma_sub_w); offsx += (block_size >> chroma_sub_w) / 2) {
                // Pad the boundary when processing each block-set.
                for (int32_t by = -1; by < num_blocks_h; ++by) {
                    for (int32_t bx = -1; bx < num_blocks_w; ++bx) {
                        const int32_t pixels_per_block = (block_size >> chroma_sub_w) * (block_size >> chroma_sub_h);
                        flatBlockFinderExtractBlock(block_finder,
                                                    data[c],
                                                    w >> chroma_sub_w,
                                                    h >> chroma_sub_h,
                                                    stride[c],
                                                    bx * (block_size >> chroma_sub_w) + offsx,
                                                    by * (block_size >> chroma_sub_h) + offsy,
                                                    plane_d.data(),
                                                    block_d.data());
                        pointwiseMultiplyC(window_function, plane.data(), block.data(), plane_d.data(),
                                           block_d.data(), pixels_per_block);
                        noiseTxForward(tx, block.data());
                        noiseTxFilterC(tx->block_size, tx->tx_block, noise_psd[c]);
                        noiseTxInverse(tx, block.data());

                        // Apply window function to the plane approximation (we will apply
                        // it to the sum of plane + block when composing the results).

                        const int y_size = (block_size >> chroma_sub_h);
                        const int x_size = (block_size >> chroma_sub_w);
                        float* result_ptr = result.data() + ((by + 1) * y_size + offsy) * result_stride +
                            (bx + 1) * x_size + offsx;
                        applyWindowFunctionToPlaneC(
                            y_size, x_size, result_ptr, result_stride, block.data(), plane.data(),
                            window_function);
                    }
                }
            }
        }
        // noise_model.c:2109-:2131: the use_highbd dither branch - the
        // highbd instantiation writes denoised as uint16 samples through the
        // reference's own (uint16_t*)denoised[c] pun (W22/A11 NM4, slice D).
        if (use_highbd) {
            ditherAndQuantizeHighbd(result.data(),
                                    result_stride,
                                    (uint16_t*)denoised[c],
                                    w,
                                    h,
                                    stride[c],
                                    chroma_sub_w,
                                    chroma_sub_h,
                                    block_size,
                                    k_block_normalization);
        } else {
            ditherAndQuantizeLowbd(result.data(),
                                   result_stride,
                                   denoised[c],
                                   w,
                                   h,
                                   stride[c],
                                   chroma_sub_w,
                                   chroma_sub_h,
                                   block_size,
                                   k_block_normalization);
        }
    }

    noiseTxFree(tx_full);

    flatBlockFinderFree(&block_finder_full);
    if (chroma_sub[0] != 0) {
        flatBlockFinderFree(&block_finder_chroma);
        noiseTxFree(tx_chroma);
    }
    return init_success;
}

// 1:1 port of svt_aom_noise_model_save_latest (noise_model.c:1147-:1157).
void noiseModelSaveLatest(AomNoiseModel* noise_model) {
    for (int32_t c = 0; c < 3; c++) {
        equationSystemCopy(&noise_model->combinedState[c].eqns, &noise_model->latestState[c].eqns);
        equationSystemCopy(&noise_model->combinedState[c].strengthSolver.eqns,
                           &noise_model->latestState[c].strengthSolver.eqns);
        noise_model->combinedState[c].strengthSolver.numEquations =
            noise_model->latestState[c].strengthSolver.numEquations;
        noise_model->combinedState[c].numObservations = noise_model->latestState[c].numObservations;
        noise_model->combinedState[c].arGain = noise_model->latestState[c].arGain;
    }
}

// 1:1 port of svt_aom_denoise_and_model_ctor (noise_model.c:2161-2211).
// use_highbd = SVT_EFFECTIVE_BIT_DEPTH(encoder_bit_depth) > EB_EIGHT_BIT
// (:2164) - the identity with CONFIG_ENABLE_HIGH_BIT_DEPTH (EbConfigMacros.h
// :292-293), so (encoder_bit_depth > 8). chroma_sub_log2 (:2167-2169). The
// denoise_block_size ladder (:2176-2183). bit_depth (:2187), noise_level/10.0
// (:2186). width/height/y_stride/uv_stride=u_stride (:2189-2192). denoised
// [0..2] (:2196-2200) + packed[0..2] when highbd (:2202-2206); the EB_CALLOC
// zeroing is the vector value-init. The EB_CHECK_MEM early-return branch
// (svt_malloc.h:147-151) is unreachable - always returns 0 (the resizePlaneC
// named deviation).
std::int32_t denoiseAndModelCtor(AomDenoiseAndModel* objectPtr,
                                 const DenoiseAndModelInitData* initDataPtr) {
    const std::uint32_t useHighbd = initDataPtr->encoderBitDepth > 8 ? 1 : 0;  // :2164

    // :2167-2169 chroma_sub_log2 (EB_YUV444 = 3, EB_YUV422 = 2)
    const std::uint32_t fmt = initDataPtr->encoderColorFormat;
    std::int32_t chromaSubLog2[2] = {1, 1};
    chromaSubLog2[0] = (fmt == static_cast<std::uint32_t>(ColorFormat::Yuv444)) ? 0 : 1;
    chromaSubLog2[1] = (fmt >= static_cast<std::uint32_t>(ColorFormat::Yuv422)) ? 0 : 1;

    objectPtr->dctor = denoiseAndModelDctor;  // :2171

    // :2173-2174 input_resolution
    const std::uint32_t inputSize = initDataPtr->width * initDataPtr->height;
    ResolutionRange inputResolution;
    deriveInputResolution(&inputResolution, inputSize);

    // :2176-2183 denoise_block_size ladder
    std::int32_t denoiseBlockSize = 32;
    if (initDataPtr->adaptiveFilmGrain) {
        if (inputResolution <= INPUT_SIZE_1080p_RANGE) {
            denoiseBlockSize = 8;
        } else if (inputResolution <= INPUT_SIZE_4K_RANGE) {
            denoiseBlockSize = 16;
        }
    }

    objectPtr->blockSize = denoiseBlockSize;  // :2185
    objectPtr->noiseLevel =
        static_cast<float>(initDataPtr->noiseLevel / 10.0);  // :2186
    objectPtr->bitDepth = useHighbd ? 10 : 8;  // :2187

    objectPtr->width    = initDataPtr->width;   // :2189
    objectPtr->height   = initDataPtr->height;  // :2190
    objectPtr->yStride  = initDataPtr->yStride;  // :2191
    objectPtr->uvStride = initDataPtr->uStride;  // :2192

    // :2196-2200 denoised (EB_CALLOC zeroing == vector value-init)
    objectPtr->denoised[0].resize(
        (static_cast<std::size_t>(objectPtr->yStride) * objectPtr->height) << useHighbd);
    const std::size_t chromaPixels =
        static_cast<std::size_t>(objectPtr->uvStride) *
        (objectPtr->height >> chromaSubLog2[0]);
    objectPtr->denoised[1].resize(chromaPixels << useHighbd);
    objectPtr->denoised[2].resize(chromaPixels << useHighbd);

    // :2202-2206 packed ONLY when use_highbd
    if (useHighbd) {
        objectPtr->packed[0].resize(
            static_cast<std::size_t>(objectPtr->yStride) * objectPtr->height);
        objectPtr->packed[1].resize(chromaPixels);
        objectPtr->packed[2].resize(chromaPixels);
    }

    objectPtr->denoiseApply = initDataPtr->denoiseApply;  // :2208
    return 0;  // EB_ErrorNone (:2210; the EB_CHECK_MEM branch is unreachable)
}

// 1:1 port of denoise_and_model_dctor (noise_model.c:2149-2159): frees
// flat_blocks + denoised[3] + packed[3] (vector clears here), then the landed
// null-safe noise_model_free + flat_block_finder_free. The EbPtr signature is
// preserved (void*) so the dctor field assigns directly.
void denoiseAndModelDctor(void* objectPtr) {
    AomDenoiseAndModel* obj = static_cast<AomDenoiseAndModel*>(objectPtr);
    obj->flatBlocks.clear();  // :2152 free(obj->flat_blocks)
    for (std::int32_t i = 0; i < 3; ++i) {  // :2153-2156
        obj->denoised[i].clear();
        obj->packed[i].clear();
    }
    noiseModelFree(&obj->noiseModel);            // :2157
    flatBlockFinderFree(&obj->flatBlockFinder);  // :2158
}

// 1:1 port of denoise_and_model_realloc_if_necessary (noise_model.c:2213-2245).
// The EbPictureBufferDesc wall is threaded as the two fields it consumes
// (width, height). chroma_sub_log2 is the hardcoded {1,1} (:2215, todo: send
// chroma subsampling); only [1] is consumed (:2240) -> uv block = block_size
// >> 1 REGARDLESS of color format (field-exact quirk). flat_blocks: the
// reference mallocs uninitialized; the port vector zero-inits (benign -
// flatBlockFinderRun writes every block before any read). The init-failure
// branches are kept field-exact (the port inits always return 1 under the
// throwing vectors).
std::int32_t denoiseAndModelReallocIfNecessary(AomDenoiseAndModel* ctx, std::int32_t width,
                                               std::int32_t height, std::int32_t useHighbd) {
    const std::int32_t chromaSubLog2[2] = {1, 1};  // :2215

    ctx->flatBlocks.clear();  // :2217-2218 free + NULL
    ctx->numBlocksW = (width + ctx->blockSize - 1) / ctx->blockSize;   // :2220
    ctx->numBlocksH = (height + ctx->blockSize - 1) / ctx->blockSize;  // :2221
    ctx->flatBlocks.resize(static_cast<std::size_t>(ctx->numBlocksW) * ctx->numBlocksH);  // :2222

    flatBlockFinderFree(&ctx->flatBlockFinder);  // :2224
    if (!flatBlockFinderInit(&ctx->flatBlockFinder, ctx->blockSize, ctx->bitDepth, useHighbd)) {  // :2225
        return 0;  // :2227 (dead: the port init always returns 1)
    }

    const AomNoiseModelParams params = {AomNoiseShape::Square, 3, ctx->bitDepth, useHighbd};  // :2230
    if (!noiseModelInit(&ctx->noiseModel, params)) {  // :2232
        return 0;  // :2234 (dead: the port init always returns 1)
    }

    // :2239-2243 flat PSD
    const float yNoiseLevel = noisePsdGetDefaultValue(ctx->blockSize, ctx->noiseLevel);
    const float uvNoiseLevel =
        noisePsdGetDefaultValue(ctx->blockSize >> chromaSubLog2[1], ctx->noiseLevel);
    ctx->noisePsd[0] = yNoiseLevel;
    ctx->noisePsd[1] = ctx->noisePsd[2] = uvNoiseLevel;
    return 1;  // :2244
}

// 1:1 port of unpack_2d_pic (noise_model.c:2247-2279). The packed[3] wall is
// the u8 denoised storage reinterpret-cast to uint16 (the reference's
// (uint16_t*)(packed[i])); the three unpack_and_2bcompress calls route to the
// landed packunpack::unpackAnd2bCompress (itself the 1:1 port of
// svt_unpack_and_2bcompress_c, packunpack.h:37). Chroma dims are luma >>1.
void unpack2dPic(const std::uint8_t* const packed[3], const DenoisePicDesc& out) {
    const std::uint16_t lumaWidth = static_cast<std::uint16_t>(out.width);
    const std::uint16_t chromaWidth = static_cast<std::uint16_t>(lumaWidth >> 1);
    const std::uint16_t lumaHeight = static_cast<std::uint16_t>(out.height);
    const std::uint16_t chromaHeight = static_cast<std::uint16_t>(lumaHeight >> 1);

    packunpack::unpackAnd2bCompress(reinterpret_cast<const std::uint16_t*>(packed[0]), out.yStride,
                                    out.yBuffer, out.yStride, out.yBufferBitInc, out.yStrideBitInc >> 2,
                                    lumaWidth, lumaHeight);  // :2253-2260
    packunpack::unpackAnd2bCompress(reinterpret_cast<const std::uint16_t*>(packed[1]), out.uStride,
                                    out.uBuffer, out.uStride, out.uBufferBitInc, out.uStrideBitInc >> 2,
                                    chromaWidth, chromaHeight);  // :2262-2269
    packunpack::unpackAnd2bCompress(reinterpret_cast<const std::uint16_t*>(packed[2]), out.vStride,
                                    out.vBuffer, out.vStride, out.vBufferBitInc, out.vStrideBitInc >> 2,
                                    chromaWidth, chromaHeight);  // :2271-2278
}

// 1:1 port of svt_aom_denoise_and_model_run (noise_model.c:2281-2366). The
// EbPictureBufferDesc wall is the DenoisePicDesc carrier (NM1c). The realloc
// callee threads (width, height) as NM1b does (:2288). The highbd pack call
// (:2298 svt_aom_pack_2d_pic(sd, ctx->packed)) routes through the ctx->
// pack2dPic seam - the reference calls unconditionally, so a null seam at the
// highbd branch is a caller-contract violation (lead NM1d ruling condition v).
// The ctx->denoised wall (uint8_t* [3]) becomes the denoisedPtrs (mutable, for
// wiener which writes) + denoisedConst (read-only view) pair below; the
// reference's (const uint8_t* const*) cast (:2326) is the denoisedConst view.
// The three SVT_ERROR log branches (:2289, :2320, :2343) are DROPPED (named
// deviation, the getGrainParameters precedent). free(ctx->flat_blocks) + NULL
// (:2362-2363) becomes the vector clear (the dctor precedent).
std::int32_t denoiseAndModelRun(AomDenoiseAndModel* ctx, const DenoisePicDesc& sd,
                                AomFilmGrain* filmGrain, std::int32_t useHighbd) {
    const std::int32_t blockSize = ctx->blockSize;              // :2283
    std::uint8_t* rawData[3];                                   // :2284
    std::int32_t chromaSubLog2[2] = {1, 1};                     // :2285
    std::int32_t strides[3] = {sd.yStride, sd.uStride, sd.vStride};  // :2286

    if (!denoiseAndModelReallocIfNecessary(ctx, sd.width, sd.height, useHighbd)) {  // :2288-2291
        return 0;  // SVT_ERROR dropped (named deviation)
    }

    if (!useHighbd) {  // :2293 8-bit input
        rawData[0] = sd.yBuffer;  // :2294
        rawData[1] = sd.uBuffer;  // :2295
        rawData[2] = sd.vBuffer;  // :2296
    } else {  // :2297 10-bit input
        std::uint16_t* packedPtrs[3] = {ctx->packed[0].data(), ctx->packed[1].data(),
                                        ctx->packed[2].data()};
        ctx->pack2dPic(sd, packedPtrs);  // :2298 seam; unconditional (null = contract violation)
        rawData[0] = reinterpret_cast<std::uint8_t*>(packedPtrs[0]);  // :2300
        rawData[1] = reinterpret_cast<std::uint8_t*>(packedPtrs[1]);  // :2301
        rawData[2] = reinterpret_cast<std::uint8_t*>(packedPtrs[2]);  // :2302
    }

    const std::uint8_t* const data[3] = {rawData[0], rawData[1], rawData[2]};  // :2305

    flatBlockFinderRun(&ctx->flatBlockFinder, data[0], sd.width, sd.height, strides[0],
                       ctx->flatBlocks.data());  // :2307-2308

    std::uint8_t* denoisedPtrs[3] = {ctx->denoised[0].data(), ctx->denoised[1].data(),
                                     ctx->denoised[2].data()};
    if (!wienerDenoise2d(data, denoisedPtrs, sd.width, sd.height, strides, chromaSubLog2,
                         ctx->noisePsd, blockSize, ctx->bitDepth, useHighbd)) {  // :2310-2319
        return 0;  // SVT_ERROR dropped (named deviation)
    }
    const std::uint8_t* const denoisedConst[3] = {denoisedPtrs[0], denoisedPtrs[1], denoisedPtrs[2]};

    const AomNoiseStatus status = noiseModelUpdate(&ctx->noiseModel, data, denoisedConst, sd.width,
                                                   sd.height, strides, chromaSubLog2,
                                                   ctx->flatBlocks.data(), blockSize);  // :2324-2332

    std::int32_t haveNoiseEstimate = 0;  // :2334
    if (status == AomNoiseStatus::Ok || status == AomNoiseStatus::DifferentNoiseType) {  // :2335
        noiseModelSaveLatest(&ctx->noiseModel);  // :2336
        haveNoiseEstimate = 1;                   // :2337
    }

    filmGrain->apply_grain = 0;  // :2340
    if (haveNoiseEstimate) {     // :2341
        if (!getGrainParameters(&ctx->noiseModel, filmGrain)) {  // :2342-2345
            return 0;  // SVT_ERROR dropped (named deviation)
        }
        filmGrain->apply_grain = 1;  // :2346

        if (ctx->denoiseApply) {  // :2348
            if (!useHighbd) {     // :2349
                std::memcpy(rawData[0], ctx->denoised[0].data(),
                            (strides[0] * sd.height) << useHighbd);  // :2350
                std::memcpy(rawData[1], ctx->denoised[1].data(),
                            (strides[1] * (sd.height >> chromaSubLog2[0])) << useHighbd);  // :2351-2352
                std::memcpy(rawData[2], ctx->denoised[2].data(),
                            (strides[2] * (sd.height >> chromaSubLog2[0])) << useHighbd);  // :2353-2354
            } else {
                unpack2dPic(denoisedConst, sd);  // :2355-2357 (reference: unpack_2d_pic(ctx->denoised, sd))
            }
        }
    }
    flatBlockFinderFree(&ctx->flatBlockFinder);  // :2360
    noiseModelFree(&ctx->noiseModel);            // :2361
    ctx->flatBlocks.clear();                     // :2362-2363 free + NULL (vector clear)

    return 1;  // :2365
}

}  // namespace analysis
