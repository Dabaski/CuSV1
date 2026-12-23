#pragma once

#include <cstddef>
#include <cstdint>

#include "entropy.h"

// A5 emission-driver token-chain drivers (third_party/SVT-AV1/Source/Lib/
// Codec/entropy_coding.c). The composed l7 equivalent (writeBlockCoeffs /
// writeTxbCoeffs, TS2/TS3) is NOT re-ported: each driver composes the
// per-txb chain through it and walks the 1D coefficient block through the
// writer (the per-txb loop, the in/out cursor, the NA writes, the tx_depth
// dispatch, and the has_uv gate).
//
// Deviations (named):
//  - tx_org is l6_pipeline's ported init-time table (coding_loop_helpers.h,
//    do-not-touch); the driver threads the (bsize, is_inter, tx_depth) row of
//    TxOrgEntry in explicitly, like the NA/other walls.
//  - get_txb_ctx's frame-edge clamp is delegated to the composed
//    writeBlockCoeffs (plane_mi_cols/plane_mi_rows = 0, unclamped - the
//    existing whole-frame-cell behavior), not re-derived against a frame
//    size the port does not thread.
//  - is_chroma_reference / get_plane_block_size / av1_get_max_uv_txsize /
//    ROUND_UV are carried as module-local duplicates (the l7-l13 duplication
//    precedent, mirroring leaf_symbols.cpp); l14/l16's copies are not linkable
//    from l7.

namespace entropy {

// The reference tx_org[bsize][is_inter][tx_depth][txb_itr] entry (transforms.c:52-90):
// one transform block's (x, y) origin in the block's pixel space.
struct TxOrgEntry {
    std::uint32_t x;
    std::uint32_t y;
};

// av1_encode_tx_coef_y (entropy_coding.c:546-609) - the LUMA per-txb driver.
//   for txb_itr in [0, txb_count):
//     org   = tx_org[txb_itr]; tx_x = blk_org_x + org.x; tx_y = blk_org_y + org.y
//     coeff = coeff_y + *coded_area_sb
//     writeBlockCoeffs(COMPONENT_LUMA, plane_bsize, tx_size, scan_y, txb eob,
//                      per-txb luma tx_type, mi (tx_y>>2, tx_x>>2), is_inter)
//     *coded_area_sb += tx_width * tx_height
// plane_bsize is the luma plane bsize (the reference's plane_bsize arg); the
// tx_size/tx_width/tx_height come from tx_depth_to_tx_size[tx_depth][bsize].
template <std::size_t N>
void encodeTxCoefY(AomWriter* w, EcFrameContext* fc,
                   BlockSize bsize, int tx_depth, bool is_inter,
                   std::uint32_t blk_org_x, std::uint32_t blk_org_y,
                   std::uint32_t intraLumaDir,
                   BlockSize plane_bsize,
                   const std::int32_t* coeff_y,
                   const std::int16_t* scan_y,
                   const std::int16_t* eob_y,
                   const TxType* luma_tx_type,
                   const TxOrgEntry* tx_org,
                   int txb_count,
                   DcSignLevelCoeffNaT<N>* na,
                   int reduced_tx_set, int base_q_idx,
                   int* coded_area_sb);

// av1_encode_tx_coef_uv (entropy_coding.c:611-717) - the CHROMA per-txb driver.
//   has_uv = is_chroma_reference(blk_org_y>>2, blk_org_x>>2, bsize, 1, 1);
//   with !has_uv: return (no chain, no NA write, no cursor advance).
//   per txb (txb_count is 1 in the reference - one chroma TU per luma block):
//     uv_x = ROUND_UV(blk_org_x + org.x) >> 1; uv_y = ROUND_UV(blk_org_y + org.y) >> 1
//     cb chain (coeff_u + coded_area_sb_uv) and cr chain (coeff_v + ...), each
//     getTxbCtx+writeTxbCoeffs+NA over the chroma TU extent
//     *coded_area_sb_uv += tx_width_uv * tx_height_uv
// chroma_tx_size = av1_get_max_uv_txsize(bsize, 1, 1); bsize_uv = get_plane_block_size(bsize, 1, 1).
template <std::size_t N>
void encodeTxCoefUv(AomWriter* w, EcFrameContext* fc,
                    BlockSize bsize,
                    std::uint32_t blk_org_x, std::uint32_t blk_org_y,
                    std::uint32_t intraLumaDir,
                    const std::int32_t* coeff_u, const std::int32_t* coeff_v,
                    const std::int16_t* scan_uv,
                    const std::int16_t* eob_u, const std::int16_t* eob_v,
                    TxType uv_tx_type,
                    const TxOrgEntry* tx_org,
                    int txb_count,
                    DcSignLevelCoeffNaT<N>* cb_na, DcSignLevelCoeffNaT<N>* cr_na,
                    int reduced_tx_set, int base_q_idx,
                    int* coded_area_sb_uv);

// av1_encode_coeff_1d (entropy_coding.c:722-914) - the whole-TU driver.
//   tx_depth > 0: encodeTxCoefY + encodeTxCoefUv (the two ported drivers).
//   tx_depth == 0 (the free path): per txb, the luma chain (tx_size =
//   tx_depth_to_tx_size[0][luma_bsize], txb_count full depth-0 row), the cb/cr
//   chains (only under has_uv; bsize_uv = get_plane_block_size(luma_bsize, 1, 1)),
//   the NA updates (luma + cb/cr under has_uv), and the cursor advances.
template <std::size_t N>
void encodeCoeff1d(AomWriter* w, EcFrameContext* fc,
                   BlockSize luma_bsize, int tx_depth, bool is_inter,
                   std::uint32_t blk_org_x, std::uint32_t blk_org_y,
                   std::uint32_t intraLumaDir,
                   const std::int32_t* coeff_y, const std::int32_t* coeff_u,
                   const std::int32_t* coeff_v,
                   const std::int16_t* scan_y, const std::int16_t* scan_uv,
                   const std::int16_t* eob_y, const std::int16_t* eob_u,
                   const std::int16_t* eob_v,
                   const TxType* luma_tx_type, TxType uv_tx_type,
                   const TxOrgEntry* tx_org,
                   int txb_count,
                   DcSignLevelCoeffNaT<N>* luma_na, DcSignLevelCoeffNaT<N>* cb_na,
                   DcSignLevelCoeffNaT<N>* cr_na,
                   int reduced_tx_set, int base_q_idx,
                   int* coded_area_sb, int* coded_area_sb_uv);

}  // namespace entropy
