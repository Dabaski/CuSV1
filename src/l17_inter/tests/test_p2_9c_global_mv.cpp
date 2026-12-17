// P2-9c: is_global_mv_block, inter_prediction.h:382-:388 (the
// CONFIG_ENABLE_GLOBAL_MOTION guard is live at 1 in the pinned build).
//
// Reference:
//   static inline int is_global_mv_block(const PredictionMode mode,
//                                        int bsize, TransformationType type) {
//     return (mode == GLOBALMV || mode == GLOBAL_GLOBALMV) &&
//            type > TRANSLATION && is_motion_variation_allowed_bsize(bsize);
//   }
// PredictionMode (definitions.h:1168-:1192): GLOBALMV = 15,
// GLOBAL_GLOBALMV = 23, NEW_NEWMV = 24. TransformationType
// (definitions.h:1742): IDENTITY = 0, TRANSLATION = 1, ROTZOOM = 2,
// AFFINE = 3. is_motion_variation_allowed_bsize (inter_prediction.h:378-:380):
// block width >= 8 && block height >= 8.
//
// The port carried kPredGlobalGlobalMv = 24 (NEW_NEWMV), so isGlobalMvBlock
// treated NEW_NEWMV as a global-motion block and did not treat
// GLOBAL_GLOBALMV as one. This pins the predicate at modes 15/23/24 across
// the wmtype space and the block-size gate.
#include <doctest.h>

#include "enc_prediction.h"

TEST_CASE("isGlobalMvBlock: GLOBAL_GLOBALMV (23) is global, NEW_NEWMV (24) is not") {
    constexpr int kIdentity = 0;    // TRANSFORMATION_IDENTITY
    constexpr int kTranslation = 1; // TRANSFORMATION_TRANSLATION
    constexpr int kRotzoom = 2;     // TRANSFORMATION_ROTZOOM
    constexpr int kAffine = 3;      // TRANSFORMATION_AFFINE

    constexpr int b8x8 = 3;   // BLOCK_8X8
    constexpr int b16x16 = 6; // BLOCK_16X16
    constexpr int b64x64 = 12; // BLOCK_64X64

    CHECK(inter::kPredGlobalMv == 15);
    CHECK(inter::kPredGlobalGlobalMv == 23);

    // GLOBALMV (15): global only for a non-translational wmtype on a block
    // that permits motion variation.
    CHECK_FALSE(inter::isGlobalMvBlock(15, b16x16, kIdentity));
    CHECK_FALSE(inter::isGlobalMvBlock(15, b16x16, kTranslation));
    CHECK(inter::isGlobalMvBlock(15, b16x16, kRotzoom));
    CHECK(inter::isGlobalMvBlock(15, b16x16, kAffine));

    // GLOBAL_GLOBALMV (23): same rule. Before the fix the port compared
    // against 24, so the non-translational GLOBAL_GLOBALMV rows were false.
    CHECK_FALSE(inter::isGlobalMvBlock(23, b16x16, kIdentity));
    CHECK_FALSE(inter::isGlobalMvBlock(23, b16x16, kTranslation));
    CHECK(inter::isGlobalMvBlock(23, b16x16, kRotzoom));
    CHECK(inter::isGlobalMvBlock(23, b16x16, kAffine));

    // NEW_NEWMV (24): never a global-motion block. Before the fix the port's
    // 24 constant made these rows true for non-translational wmtypes.
    CHECK_FALSE(inter::isGlobalMvBlock(24, b16x16, kIdentity));
    CHECK_FALSE(inter::isGlobalMvBlock(24, b16x16, kTranslation));
    CHECK_FALSE(inter::isGlobalMvBlock(24, b16x16, kRotzoom));
    CHECK_FALSE(inter::isGlobalMvBlock(24, b16x16, kAffine));

    // Ordinary single-ref modes are not global-motion blocks.
    CHECK_FALSE(inter::isGlobalMvBlock(13 /*NEARESTMV*/, b16x16, kRotzoom));
    CHECK_FALSE(inter::isGlobalMvBlock(14 /*NEARMV*/, b16x16, kAffine));
    CHECK_FALSE(inter::isGlobalMvBlock(16 /*NEWMV*/, b16x16, kRotzoom));

    // Block-size gate (is_motion_variation_allowed_bsize): width >= 8 and
    // height >= 8. 4x4, 4x8, 8x4, 4x16 and 16x4 are all rejected; 8x8 and
    // 64x64 are admitted.
    CHECK_FALSE(inter::isGlobalMvBlock(15, 0 /*4x4*/, kRotzoom));
    CHECK_FALSE(inter::isGlobalMvBlock(23, 0 /*4x4*/, kRotzoom));
    CHECK_FALSE(inter::isGlobalMvBlock(15, 1 /*4x8*/, kRotzoom));
    CHECK_FALSE(inter::isGlobalMvBlock(23, 2 /*8x4*/, kAffine));
    CHECK_FALSE(inter::isGlobalMvBlock(15, 16 /*4x16*/, kRotzoom));
    CHECK_FALSE(inter::isGlobalMvBlock(23, 17 /*16x4*/, kAffine));
    CHECK(inter::isGlobalMvBlock(15, b8x8, kRotzoom));
    CHECK(inter::isGlobalMvBlock(23, b8x8, kAffine));
    CHECK(inter::isGlobalMvBlock(15, b64x64, kRotzoom));
    CHECK(inter::isGlobalMvBlock(23, b64x64, kAffine));
}
