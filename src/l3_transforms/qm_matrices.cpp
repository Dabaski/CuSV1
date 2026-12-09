// W28 COVERAGE-TABLE: wt_matrix_ref (q_matrices.h:24-6644) and
// iwt_matrix_ref (q_matrices.h:6657-13423), mechanically split by
// src/l3_transforms/gen_qm_tables.ps1 from the pinned vendored reference.
// Bodies are the reference's own initializer lines, verbatim - no
// hand-transcribed values.
#include "qm_matrices.h"

namespace transforms {
namespace qm {

const QmVal wtMatrixRef[kNumQmLevels][2][kQmTotalSize] = {
#include "qm_wt_matrix_ref.inc"
};

const QmVal iwtMatrixRef[kNumQmLevels][2][kQmTotalSize] = {
#include "qm_iwt_matrix_ref.inc"
};

}  // namespace qm
}  // namespace transforms
