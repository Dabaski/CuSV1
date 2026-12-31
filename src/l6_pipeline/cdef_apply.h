// P5 CDEF-1: the CDEF-application glue for the keyframe recon. Mirrors
// deblock_apply (the l10 CDEF driver - pickCdefFromQp / cdefFrame - is
// oracle-tested in l10; this file is the encode-loop wiring the reference
// runs at enc_cdef.c:300-697). The mi-grid is the forced keyframe partition
// tree (64x64 roots plus 16x16 partial-edge leaves), so the CDEF driver
// computes per-block filter lists and clamps filter blocks at the frame edge
// for partial-edge geometries too; full 64-aligned frames keep the uniform
// 64x64 mi-grid. 8-bit and 10-bit, 4:2:0, monochrome, 4:4:4 and 4:2:2.
#pragma once

#include <cstdint>

namespace pipeline {

// The reference CDEF damping derivation (CDEF_DAMPING_FROM_QP,
// enc_cdef.c:895: 3 + (base_q_idx >> 6)): qindex 0..63 -> 3, 64..127 -> 4,
// 128..191 -> 5, 192..255 -> 6. The apply and the frame header must use the
// same value (both derive it from the frame qindex).
int cdefDampingForQp(int qindex);

// Apply CDEF in place to a reconstructed 4:2:0 frame (8-bit, 64-aligned).
//
// Strength: the reference's use_qp_strength path (enc_mode_config.c:1186-1191
// case 10) - pickCdefFromQp over q = acQuantQtx(qindex, 0, 8); the picked
// (y, uv) packed strength pair is written to strengthOut for the frame header
// (encodeCdef writes cdef_y_strength[0] / cdef_uv_strength[0]). The CDEF
// direction is NOT signalled: the landed cdefFindDir8bitList derives it from
// the recon (useQpStrength -> dirinit false, cdef_driver.cpp:535), so encoder
// and decoder re-derive the same direction from the same pre-CDEF recon.
//
// The recon is copied into a padded buffer (the CDEF top halo reads rows -1..-3
// above the content origin, enc_cdef.c:226-232), filtered in place, and the
// content region copied back. Returns false on a null / out-of-range /
// non-64-aligned argument. 4:2:0 or monochrome (filters only plane 0) by
// default; trailing chroma444 = true selects full-size 4:4:4 U/V planes
// (cStride >= width, chroma subsampling 0/0 in the CDEF driver); trailing
// chroma422 = true selects half-width/full-height 4:2:2 U/V planes (cStride
// >= width/2, chroma subsampling 1/0 in the CDEF driver).
//
// isKeyFrame selects the strength formulas of svt_pick_cdef_from_qp
// (enc_cdef.c:835): the keyframe path (default true) is the KEY_FRAME /
// INTRA_ONLY branch; a low-delay P frame passes false for the inter branch.
//
// blockSkip, when non-null, is the per-64x64-block skip flag in tile order
// (fbr * nhfb + fbc, 1 = every block in that 64x64 area was coded as skip).
// AV1 CDEF excludes 8x8 units whose four mi cells are all skip
// (computeCdefList / svt_sb_compute_cdef_list), so a skipped block must be
// left unfiltered here as well: the frame header carries the skip bits the
// decoder uses to build the same list. nullptr means every block is coded
// (the forced keyframe tree default).
bool applyCdefToRecon8(std::uint8_t* y, std::uint8_t* u, std::uint8_t* v, int width,
                       int height, int yStride, int cStride, int qindex,
                       std::int32_t strengthOut[2], bool monochrome = false,
                       bool chroma444 = false, bool chroma422 = false,
                       bool isKeyFrame = true, const std::uint8_t* blockSkip = nullptr);

// 10-bit twin of applyCdefToRecon8 (uint16_t planes, strides in samples).
// isKeyFrame selects the strength formulas as above; blockSkip has the same
// per-64x64-block meaning as in applyCdefToRecon8 (the HBD low-delay P
// 4:2:0/mono leaf emits skip=1 blocks once the HBD skip decision selects
// them, and decoders exclude those blocks from the CDEF list).
bool applyCdefToRecon10(std::uint16_t* y, std::uint16_t* u, std::uint16_t* v, int width,
                        int height, int yStride, int cStride, int qindex,
                        std::int32_t strengthOut[2], bool monochrome = false,
                        bool chroma444 = false, bool chroma422 = false,
                        int bitDepth = 10, bool isKeyFrame = true,
                        const std::uint8_t* blockSkip = nullptr);

}  // namespace pipeline
