// l15_rc - the rate-control table surface (A9, RC1).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/rc_tables.h.
// LANDED (RC1, 2026-11-05): the 18 qindex-mapping tables (QINDEX_RANGE =
// MAXQ - MINQ + 1 = 256, definitions.h:1643), mechanically extracted -
// see rc_tables.cpp; the paired-metric caveat is stated there and in the
// register. findTable is the registry lookup the diff-verify test walks.
#pragma once

#include <cstdint>

namespace l15_rc {

struct RcTable {
    const char* name;
    const std::int32_t* data;
    std::int32_t len;
};

extern const RcTable rcTables[];

const std::int32_t* findTable(const char* name, std::int32_t& len);

// av1_lambda_mode_decision8_bit_sad (lambda_rate_tables.h:23-39): the 8-bit
// SAD lambda table (256 entries, mechanically extracted; see rc_tables.cpp).
extern const std::uint32_t kLambdaModeDecision8BitSad[256];

// av1lambda_mode_decision10_bit_sad / av1lambda_mode_decision12_bit_sad
// (lambda_rate_tables.h:42-58 / :60-76): the 10/12-bit SAD lambda tables
// under CONFIG_ENABLE_HIGH_BIT_DEPTH (256 entries each, mechanically
// extracted; see rc_tables.cpp). The reference uses the 10-bit table for
// both 10-bit and 12-bit fast lambda (rc_process.c:457-458); the 12-bit
// table is consumed by svt_aom_lambda_assign's 12-bit branch (:485).
extern const std::uint32_t kLambdaModeDecision10BitSad[256];
extern const std::uint32_t kLambdaModeDecision12BitSad[256];

}
