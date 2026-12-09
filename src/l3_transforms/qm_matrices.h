// W28 COVERAGE-TABLE: the A1 q_matrices.h quantization-matrix data surface
// (third_party/SVT-AV1/Source/Lib/Codec/q_matrices.h). The tables are
// mechanically split by src/l3_transforms/gen_qm_tables.ps1 from the pinned
// vendored reference - zero hand-transcribed values (the SY1/RC1 pattern;
// tests re-parse the reference and diff entry-for-entry).
// Reference types/constants: QmVal = uint8_t (definitions.h:987);
// QM_TOTAL_SIZE = 3344 (q_matrices.h:22); NUM_QM_LEVELS = 16
// (definitions.h:1649-1650, QM_LEVEL_BITS 4).
#pragma once

#include <cstdint>

namespace transforms {
namespace qm {

using QmVal = std::uint8_t;

inline constexpr std::int32_t kQmTotalSize = 3344;  // QM_TOTAL_SIZE q_matrices.h:22
inline constexpr std::int32_t kNumQmLevels = 16;    // 1 << QM_LEVEL_BITS definitions.h:1649-1650

// wt_matrix_ref (q_matrices.h:24-6644): [level][plane][offset]. Plane 0 =
// Luma, plane 1 = Chroma (the `c >= 1` face of svt_av1_qm_init,
// md_config_process.c:234-235). Within each plane the 14 tx-size blocks
// follow the reference's own marker order and sum to kQmTotalSize; the
// 64x64-family sizes reuse blocks via av1_get_adjusted_tx_size
// (common_utils.h:100-113, svt_av1_qm_init md_config_process.c:229-231).
extern const QmVal wtMatrixRef[kNumQmLevels][2][kQmTotalSize];

// iwt_matrix_ref (q_matrices.h:6657-13423): same shape as wt_matrix_ref;
// the dequant weights consumed by the iwt arm of the quantizer cores.
extern const QmVal iwtMatrixRef[kNumQmLevels][2][kQmTotalSize];

}  // namespace qm
}  // namespace transforms
