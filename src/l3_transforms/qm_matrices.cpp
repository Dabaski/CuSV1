// W28 COVERAGE-TABLE: wt_matrix_ref (q_matrices.h:24-6644), mechanically
// split by src/l3_transforms/gen_qm_tables.ps1 from the pinned vendored
// reference. Body is the reference's own initializer lines, verbatim -
// no hand-transcribed values. The iwt_matrix_ref twin lands in a later
// slice of this wave.
#include "qm_matrices.h"

namespace transforms {
namespace qm {

const QmVal wtMatrixRef[kNumQmLevels][2][kQmTotalSize] = {
#include "qm_wt_matrix_ref.inc"
};

}  // namespace qm
}  // namespace transforms
