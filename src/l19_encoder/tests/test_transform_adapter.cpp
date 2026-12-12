// a2a (M1): estimateTransformAdapter bridges EstimateTransformArgs -> l3
// transforms::estimateTransformN2. Identity per Mr. K's a2 gate (a): zero residual ->
// zero coefficients + zero three_quad_energy. Non-circular (the M3 lesson): the expected
// zeros are hand-derived (DCT(0)=0, energy(0)=0), NOT computed by calling
// estimateTransformN2.
//
// Size choice (measured, not assumed): estimateTransformN2 writes *threeQuadEnergy only
// for the large/rectangular sizes (TX_64X32/32X64/64X16/16X64/64X64 - transform.cpp:
// 5463/5474/5485/5496/5560); the small squares (4x4/8x8/16x16/32x32) run the fwd
// transform but leave energy untouched. So the identity test uses TX_64X64 to exercise
// BOTH output wirings (coeff buffer + energy pointer). Non-identity (exact DCT values)
// is deferred to a3/a4 golden-backed oracles - the forward integer DCT is not cleanly
// hand-derivable the way a1's recon==ref copy identity was.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "transform_adapter.h"
#include <coding_loop_driver.h>   // pipeline::cl types + entropy::TxSize/TxType

namespace cl = pipeline::cl;

TEST_CASE("estimateTransformAdapter maps zero residual to zero energy + zero coeffs (TX_64X64)") {
    // contract compatibility: assignable to the driver's transform-estimation wall type
    cl::EstimateTransformFn wall = &l19_encoder::estimateTransformAdapter;

    const int dim = 64, stride = 64;
    std::vector<std::int16_t> residual((size_t)stride * dim, 0);             // all-zero 64x64 residual
    std::vector<std::int32_t> coeff(8192, (std::int32_t)0x5A5A5A5A);         // sentinel + headroom
    std::uint64_t energy = 0xDEADBEEFCAFEBABEull;                            // sentinel

    cl::ClPcs pcs{};
    cl::ClEdCtx ed{};
    cl::EstimateTransformArgs ea{};
    ea.residual = residual.data();
    ea.residual_stride = static_cast<std::uint32_t>(stride);
    ea.coeff_buffer = coeff.data();
    ea.tx_size = entropy::TX_64X64;
    ea.three_quad_energy = &energy;
    ea.bit_depth = 8;
    ea.tx_type = entropy::DCT_DCT;
    ea.component_type = 0;  // PLANE_TYPE_Y

    wall(pcs, ed, ea);

    // zero residual -> zero energy (hand-derived) + zero leading coefficients. The
    // sentinels becoming zero proves the adapter ran estimateTransformN2 with both the
    // coeff buffer and the energy pointer wired (a no-op adapter leaves both sentineled).
    CHECK_EQ(energy, (std::uint64_t)0);
    for (int i = 0; i < 64; ++i) CHECK_EQ(coeff[i], 0);
}