// l19_encoder - transform-estimation wall backend (M1 a2a).
// Thin production adapter satisfying cl::EstimateTransformFn: bridges the coding-loop
// transform-estimation wall (coding_loop_driver.h:574, the parked svt_aom_estimate_transform
// callable) to l3's transforms::estimateTransformN2 (transform.h:536). Downward seam:
// uses the l6 contract + the l3 primitive; l6/l3 never include this.
// a2a scope: field-map EstimateTransformArgs onto the landed N2 primitive. The
// quantizeInvQuantize wall (a2b) is tracked separately (carrier-state wall).
#pragma once

#include "coding_loop_driver.h"  // pipeline::cl::{ClPcs, ClEdCtx, EstimateTransformArgs}

namespace l19_encoder {

// Signature mirrors cl::EstimateTransformFn exactly (pointer-assignable; the test
// asserts that assignment).
void estimateTransformAdapter(const pipeline::cl::ClPcs& pcs, const pipeline::cl::ClEdCtx& ed,
                              const pipeline::cl::EstimateTransformArgs& a);

}  // namespace l19_encoder