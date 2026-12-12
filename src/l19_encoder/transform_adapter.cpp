// l19_encoder - transform-estimation wall backend (M1 a2a). GREEN.
// Thin bridge satisfying cl::EstimateTransformFn: field-maps EstimateTransformArgs onto
// l3's transforms::estimateTransformN2 (the landed fwd-transform-dispatch primitive,
// GATE-validated in isolation). Downward seam: uses the l6 contract + the l3 primitive;
// neither l6 nor l3 includes this.
//
// Include note: l3 transform.h is standalone (cstdint/string only - it does not pull
// convolve.h), so the l6<->l12 TU-order constraint that shaped a1's prediction adapter
// does not arise here.
#include "transform.h"            // l3: transforms::estimateTransformN2, TxSize, TxType
#include "transform_adapter.h"    // l6 contract types (coding_loop_driver.h) + this declaration
#include <cstdint>

namespace l19_encoder {

void estimateTransformAdapter(const pipeline::cl::ClPcs& pcs, const pipeline::cl::ClEdCtx& ed,
                              const pipeline::cl::EstimateTransformArgs& a) {
    (void)pcs; (void)ed;  // estimateTransformN2 consumes only the args fields

    // entropy::TxSize/TxType (entropy.h:515/:477) mirror the definitions.h ordering
    // identically to l3's transforms::TxSize/TxType (transform.h:250/:217, both cited
    // "verbatim order"), so the static_cast is value-preserving, not a re-encoding.
    // coeffStride: estimateTransformN2 ignores it ((void)coeffStride, transform.cpp:5452)
    // and EstimateTransformArgs carries no coeff_stride field (coding_loop_driver.h:563
    // NOT_USED), so 0 is passed. estimateTransformN2 always returns EB_ErrorNone
    // (transform.h:530-531); the wall is void.
    transforms::estimateTransformN2(
        a.residual,                                   // residual
        a.residual_stride,                             // residualStride
        a.coeff_buffer,                                // coeff
        /*coeffStride=*/0,                             // ignored by the primitive
        static_cast<transforms::TxSize>(a.tx_size),    // size
        a.three_quad_energy,                           // threeQuadEnergy
        static_cast<int>(a.bit_depth),                 // bitDepth
        static_cast<transforms::TxType>(a.tx_type),    // type
        a.component_type);                             // componentType
}

}  // namespace l19_encoder