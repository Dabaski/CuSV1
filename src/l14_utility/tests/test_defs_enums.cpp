// W20/A13 S2 (revised) - the definitions.h enums that grep-verified as
// genuinely NOT-yet-landed anywhere in the tree. The bulk of the S2 enum
// surface (TxClass/TxMode/TxType1D/CompReferenceType/MotionMode/
// InterIntraMode/CompoundType/MD_COMP_TYPE/DIFFWTD_MASK_TYPE/UniDirCompRef/
// SgrParamsType/Tune/SliceType/RefList/DistCalcType/DistType/TxCoeffShape/
// ChromaLevel/MultiPassPdLevel/FilterIntraMode/CONV_BUF_TYPE/MAX_WEDGE/
// WEDGE_WEIGHT_BITS/InterInterCompoundData/AOMMIN/AOMMAX/CONVERT_TO_SHORTPTR/
// TranLow/QmVal) is ALREADY LANDED in other layers - the per-span evidence
// lives in the wave manifest, not re-ported here (honesty mechanism).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/definitions.h.
// Coverage-only (W20/A13).
#include <doctest.h>
#include <defs.h>

using namespace l14_utility;

// definitions.h:2166-2171 - the intrabc motion-direction enum. Grep-verified
// 0 hits for IntrabcMotionDirection / IBC_MOTION_ABOVE before this slice.
TEST_CASE("S2 IntrabcMotionDirection enum") {
    CHECK(IBC_MOTION_ABOVE == 0);
    CHECK(IBC_MOTION_LEFT == 1);
    CHECK(IBC_MOTION_DIRECTIONS == 2);
}

// definitions.h:1888-1894 - the full PredDirection enum. FINDING: l16
// md_inject.h:72 carries only BI_PRED as the carrier constant
// BI_PRED_MD = 2; the other four members are NOT landed (grep-verified 0
// hits for UNI_PRED_LIST_0). The full enum lands here; the BI_PRED value is
// duplicated from the l16 carrier with citation (the AMVP1/SYM1 precedent).
TEST_CASE("S2 PredDirection enum") {
    CHECK(UNI_PRED_LIST_0 == 0);
    CHECK(UNI_PRED_LIST_1 == 1);
    CHECK(BI_PRED == 2);
    CHECK(EB_PREDDIRECTION_TOTAL == 3);
    CHECK(INVALID_PRED_DIRECTION == 0xFF);
}