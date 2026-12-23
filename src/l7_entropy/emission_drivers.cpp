#include "emission_drivers.h"

// A5 emission-driver token-chain drivers (entropy_coding.c:546-914). The
// composed TS2/TS3 helpers (getTxbCtx / writeTxbCoeffs / writeBlockCoeffs)
// are reused per txb; the atomic span is the per-txb loop + cursor + NA
// framing + has_uv gate + tx_depth dispatch, ported here.

namespace entropy {

namespace {

// ROUND_UV (definitions.h:327): floor to a multiple of 8.
inline std::uint32_t roundUv(std::uint32_t x) { return x & ~7u; }

// mi_size_wide/high (common_utils.c:292-293, verbatim).
const std::uint8_t miSizeWide[22] = {1, 1, 2, 2, 2, 4, 4, 4, 8, 8, 8, 16, 16, 16, 32, 32, 1, 4, 2, 8, 4, 16};
const std::uint8_t miSizeHigh[22] = {1, 2, 1, 2, 4, 2, 4, 8, 4, 8, 16, 8, 16, 32, 16, 32, 4, 1, 8, 2, 16, 4};

// is_chroma_reference (common_utils.h:315-320, verbatim).
inline bool isChromaReference(std::int32_t mi_row, std::int32_t mi_col, BlockSize bsize,
                              std::int32_t ss_x, std::int32_t ss_y) {
    const int bw = miSizeWide[bsize];
    const int bh = miSizeHigh[bsize];
    return ((mi_row & 0x01) || !(bh & 0x01) || !ss_y) &&
           ((mi_col & 0x01) || !(bw & 0x01) || !ss_x);
}

// svt_aom_ss_size_lookup (common_utils.c:239-263, verbatim): the
// (subsampling_x, subsampling_y) plane-bsize lookup. INDEX: [bsize][subsampling_x][subsampling_y].
const BlockSize ssSizeLookup[22][2][2] = {
    /* BLOCK_4X4 */    {{BLOCK_4X4, BLOCK_4X4}, {BLOCK_4X4, BLOCK_4X4}},
    /* BLOCK_4X8 */    {{BLOCK_4X8, BLOCK_4X4}, {BLOCK_INVALID, BLOCK_4X4}},
    /* BLOCK_8X4 */    {{BLOCK_8X4, BLOCK_INVALID}, {BLOCK_4X4, BLOCK_4X4}},
    /* BLOCK_8X8 */    {{BLOCK_8X8, BLOCK_8X4}, {BLOCK_4X8, BLOCK_4X4}},
    /* BLOCK_8X16 */   {{BLOCK_8X16, BLOCK_8X8}, {BLOCK_INVALID, BLOCK_4X8}},
    /* BLOCK_16X8 */   {{BLOCK_16X8, BLOCK_INVALID}, {BLOCK_8X8, BLOCK_8X4}},
    /* BLOCK_16X16 */  {{BLOCK_16X16, BLOCK_16X8}, {BLOCK_8X16, BLOCK_8X8}},
    /* BLOCK_16X32 */  {{BLOCK_16X32, BLOCK_16X16}, {BLOCK_INVALID, BLOCK_8X16}},
    /* BLOCK_32X16 */  {{BLOCK_32X16, BLOCK_INVALID}, {BLOCK_16X16, BLOCK_16X8}},
    /* BLOCK_32X32 */  {{BLOCK_32X32, BLOCK_32X16}, {BLOCK_16X32, BLOCK_16X16}},
    /* BLOCK_32X64 */  {{BLOCK_32X64, BLOCK_32X32}, {BLOCK_INVALID, BLOCK_16X32}},
    /* BLOCK_64X32 */  {{BLOCK_64X32, BLOCK_INVALID}, {BLOCK_32X32, BLOCK_32X16}},
    /* BLOCK_64X64 */  {{BLOCK_64X64, BLOCK_64X32}, {BLOCK_32X64, BLOCK_32X32}},
    /* BLOCK_64X128 */ {{BLOCK_64X128, BLOCK_64X64}, {BLOCK_INVALID, BLOCK_32X64}},
    /* BLOCK_128X64 */ {{BLOCK_128X64, BLOCK_INVALID}, {BLOCK_64X64, BLOCK_64X32}},
    /* BLOCK_128X128 */{{BLOCK_128X128, BLOCK_128X64}, {BLOCK_64X128, BLOCK_64X64}},
    /* BLOCK_4X16 */   {{BLOCK_4X16, BLOCK_4X8}, {BLOCK_INVALID, BLOCK_4X8}},
    /* BLOCK_16X4 */   {{BLOCK_16X4, BLOCK_INVALID}, {BLOCK_8X4, BLOCK_8X4}},
    /* BLOCK_8X32 */   {{BLOCK_8X32, BLOCK_8X16}, {BLOCK_INVALID, BLOCK_4X16}},
    /* BLOCK_32X8 */   {{BLOCK_32X8, BLOCK_INVALID}, {BLOCK_16X8, BLOCK_16X4}},
    /* BLOCK_16X64 */  {{BLOCK_16X64, BLOCK_16X32}, {BLOCK_INVALID, BLOCK_8X32}},
    /* BLOCK_64X16 */  {{BLOCK_64X16, BLOCK_INVALID}, {BLOCK_32X16, BLOCK_32X8}},
};

// get_plane_block_size (common_utils.h:135-140, verbatim).
inline BlockSize getPlaneBlockSize(BlockSize bsize, std::int32_t subsampling_x,
                                   std::int32_t subsampling_y) {
    if (bsize == BLOCK_INVALID) {
        return BLOCK_INVALID;
    }
    return ssSizeLookup[bsize][subsampling_x][subsampling_y];
}

// blocksize_to_txsize (common_utils.c:214-237, verbatim).
constexpr TxSize blocksizeToTxsize[22] = {
    TX_4X4, TX_4X8, TX_8X4, TX_8X8, TX_8X16, TX_16X8, TX_16X16, TX_16X32,
    TX_32X16, TX_32X32, TX_32X64, TX_64X32, TX_64X64, TX_64X64, TX_64X64,
    TX_64X64, TX_4X16, TX_16X4, TX_8X32, TX_32X8, TX_16X64, TX_64X16,
};

// av1_get_adjusted_tx_size (common_utils.h:100-113, verbatim).
inline TxSize adjustedTxSize(TxSize tx_size) {
    switch (tx_size) {
    case TX_64X64:
    case TX_64X32:
    case TX_32X64:
        return TX_32X32;
    case TX_64X16:
        return TX_32X16;
    case TX_16X64:
        return TX_16X32;
    default:
        return tx_size;
    }
}

// av1_get_max_uv_txsize (common_utils.h:142-149, verbatim).
inline TxSize maxUvTxsize(BlockSize bsize, std::int32_t subsampling_x,
                          std::int32_t subsampling_y) {
    const BlockSize plane_bsize = getPlaneBlockSize(bsize, subsampling_x, subsampling_y);
    TxSize uv_tx = TX_INVALID;
    if (plane_bsize < BLOCK_SIZES_ALL) {
        uv_tx = blocksizeToTxsize[plane_bsize];
    }
    return adjustedTxSize(uv_tx);
}

}  // namespace

// av1_encode_tx_coef_y (entropy_coding.c:546-609).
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
                   int* coded_area_sb) {
    const TxSize tx_size = txDepthToTxSize[tx_depth][bsize];
    const int tx_width = txSizeWide[tx_size];
    const int tx_height = txSizeHigh[tx_size];
    for (int txb_itr = 0; txb_itr < txb_count; ++txb_itr) {
        const TxOrgEntry org = tx_org[txb_itr];
        const std::uint32_t tx_x = blk_org_x + org.x;
        const std::uint32_t tx_y = blk_org_y + org.y;
        const std::int32_t* coeff_buffer = coeff_y + *coded_area_sb;
        writeBlockCoeffs(w, fc, na, coeff_buffer, scan_y, tx_size, plane_bsize,
                         eob_y[txb_itr], tx_y >> 2, tx_x >> 2,
                         reduced_tx_set, static_cast<PredictionMode>(intraLumaDir),
                         COMPONENT_LUMA, luma_tx_type[txb_itr], base_q_idx,
                         is_inter ? 1 : 0);
        *coded_area_sb += tx_width * tx_height;
    }
}

// av1_encode_tx_coef_uv (entropy_coding.c:611-717).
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
                    int* coded_area_sb_uv) {
    // the early return (entropy_coding.c:618-620): no chroma chain at all.
    if (!isChromaReference(blk_org_y >> 2, blk_org_x >> 2, bsize, 1, 1)) {
        return;
    }
    const BlockSize bsize_uv = getPlaneBlockSize(bsize, 1, 1);
    const TxSize chroma_tx_size = maxUvTxsize(bsize, 1, 1);
    const int tx_width_uv = txSizeWide[chroma_tx_size];
    const int tx_height_uv = txSizeHigh[chroma_tx_size];
    for (int txb_itr = 0; txb_itr < txb_count; ++txb_itr) {
        const TxOrgEntry org = tx_org[txb_itr];
        const std::uint32_t uv_x = roundUv(blk_org_x + org.x) >> 1;
        const std::uint32_t uv_y = roundUv(blk_org_y + org.y) >> 1;
        // cb
        {
            const std::int32_t* coeff_buffer = coeff_u + *coded_area_sb_uv;
            writeBlockCoeffs(w, fc, cb_na, coeff_buffer, scan_uv, chroma_tx_size,
                             bsize_uv, eob_u[txb_itr], uv_y >> 2, uv_x >> 2,
                             reduced_tx_set, static_cast<PredictionMode>(intraLumaDir),
                             COMPONENT_CHROMA, uv_tx_type, base_q_idx, 0);
        }
        // cr
        {
            const std::int32_t* coeff_buffer = coeff_v + *coded_area_sb_uv;
            writeBlockCoeffs(w, fc, cr_na, coeff_buffer, scan_uv, chroma_tx_size,
                             bsize_uv, eob_v[txb_itr], uv_y >> 2, uv_x >> 2,
                             reduced_tx_set, static_cast<PredictionMode>(intraLumaDir),
                             COMPONENT_CHROMA, uv_tx_type, base_q_idx, 0);
        }
        *coded_area_sb_uv += tx_width_uv * tx_height_uv;
    }
}

// av1_encode_coeff_1d (entropy_coding.c:722-914).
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
                   int* coded_area_sb, int* coded_area_sb_uv) {
    if (tx_depth) {
        // tx_depth > 0: the two ported drivers (entropy_coding.c:733-752).
        encodeTxCoefY(w, fc, luma_bsize, tx_depth, is_inter, blk_org_x, blk_org_y,
                      intraLumaDir, luma_bsize /*plane_bsize = luma plane bsize*/,
                      coeff_y, scan_y, eob_y, luma_tx_type, tx_org, txb_count,
                      luma_na, reduced_tx_set, base_q_idx, coded_area_sb);
        encodeTxCoefUv(w, fc, luma_bsize, blk_org_x, blk_org_y, intraLumaDir,
                       coeff_u, coeff_v, scan_uv, eob_u, eob_v, uv_tx_type,
                       tx_org, 1 /*one chroma TU per luma block*/, cb_na, cr_na,
                       reduced_tx_set, base_q_idx, coded_area_sb_uv);
        return;
    }
    // tx_depth == 0 (the free path, entropy_coding.c:758-911).
    const bool has_uv = isChromaReference(blk_org_y >> 2, blk_org_x >> 2, luma_bsize, 1, 1);
    const TxSize tx_size = txDepthToTxSize[0][luma_bsize];
    const int tx_width = txSizeWide[tx_size];
    const int tx_height = txSizeHigh[tx_size];
    const TxSize tx_size_uv = maxUvTxsize(luma_bsize, 1, 1);
    const int tx_width_uv = txSizeWide[tx_size_uv];
    const int tx_height_uv = txSizeHigh[tx_size_uv];
    // bsize_uv is only consumed under has_uv (entropy_coding.c:772); the
    // reference hoists 0 (= BLOCK_4X4) unconditionally for the same
    // cheaper-than-branching reason.
    const BlockSize bsize_uv = has_uv ? getPlaneBlockSize(luma_bsize, 1, 1) : BLOCK_4X4;
    for (int txb_itr = 0; txb_itr < txb_count; ++txb_itr) {
        const TxOrgEntry org = tx_org[txb_itr];
        const std::uint32_t tx_x = blk_org_x + org.x;
        const std::uint32_t tx_y = blk_org_y + org.y;
        const std::uint32_t uv_x = roundUv(tx_x) >> 1;
        const std::uint32_t uv_y = roundUv(tx_y) >> 1;
        // luma
        {
            const std::int32_t* coeff_buffer = coeff_y + *coded_area_sb;
            writeBlockCoeffs(w, fc, luma_na, coeff_buffer, scan_y, tx_size, luma_bsize,
                             eob_y[txb_itr], tx_y >> 2, tx_x >> 2,
                             reduced_tx_set, static_cast<PredictionMode>(intraLumaDir),
                             COMPONENT_LUMA, luma_tx_type[txb_itr], base_q_idx,
                             is_inter ? 1 : 0);
        }
        if (has_uv) {
            // cb
            {
                const std::int32_t* coeff_buffer = coeff_u + *coded_area_sb_uv;
                writeBlockCoeffs(w, fc, cb_na, coeff_buffer, scan_uv, tx_size_uv, bsize_uv,
                                 eob_u[txb_itr], uv_y >> 2, uv_x >> 2,
                                 reduced_tx_set, static_cast<PredictionMode>(intraLumaDir),
                                 COMPONENT_CHROMA, uv_tx_type, base_q_idx, 0);
            }
            // cr
            {
                const std::int32_t* coeff_buffer = coeff_v + *coded_area_sb_uv;
                writeBlockCoeffs(w, fc, cr_na, coeff_buffer, scan_uv, tx_size_uv, bsize_uv,
                                 eob_v[txb_itr], uv_y >> 2, uv_x >> 2,
                                 reduced_tx_set, static_cast<PredictionMode>(intraLumaDir),
                                 COMPONENT_CHROMA, uv_tx_type, base_q_idx, 0);
            }
            *coded_area_sb_uv += tx_width_uv * tx_height_uv;
        }
        *coded_area_sb += tx_width * tx_height;
    }
}

// explicit instantiation (64-mi and 1024-mi surfaces, like entropy.cpp)
template void encodeTxCoefY<64>(AomWriter*, EcFrameContext*, BlockSize, int, bool,
                               std::uint32_t, std::uint32_t, std::uint32_t,
                               BlockSize, const std::int32_t*, const std::int16_t*,
                               const std::int16_t*, const TxType*, const TxOrgEntry*,
                               int, DcSignLevelCoeffNaT<64>*, int, int, int*);
template void encodeTxCoefY<1024>(AomWriter*, EcFrameContext*, BlockSize, int, bool,
                                 std::uint32_t, std::uint32_t, std::uint32_t,
                                 BlockSize, const std::int32_t*, const std::int16_t*,
                                 const std::int16_t*, const TxType*, const TxOrgEntry*,
                                 int, DcSignLevelCoeffNaT<1024>*, int, int, int*);
template void encodeTxCoefUv<64>(AomWriter*, EcFrameContext*, BlockSize,
                                std::uint32_t, std::uint32_t, std::uint32_t,
                                const std::int32_t*, const std::int32_t*,
                                const std::int16_t*, const std::int16_t*,
                                const std::int16_t*, TxType, const TxOrgEntry*, int,
                                DcSignLevelCoeffNaT<64>*, DcSignLevelCoeffNaT<64>*,
                                int, int, int*);
template void encodeTxCoefUv<1024>(AomWriter*, EcFrameContext*, BlockSize,
                                  std::uint32_t, std::uint32_t, std::uint32_t,
                                  const std::int32_t*, const std::int32_t*,
                                  const std::int16_t*, const std::int16_t*,
                                  const std::int16_t*, TxType, const TxOrgEntry*, int,
                                  DcSignLevelCoeffNaT<1024>*, DcSignLevelCoeffNaT<1024>*,
                                  int, int, int*);
template void encodeCoeff1d<64>(AomWriter*, EcFrameContext*, BlockSize, int, bool,
                               std::uint32_t, std::uint32_t, std::uint32_t,
                               const std::int32_t*, const std::int32_t*,
                               const std::int32_t*, const std::int16_t*,
                               const std::int16_t*, const std::int16_t*,
                               const std::int16_t*, const std::int16_t*,
                               const TxType*, TxType, const TxOrgEntry*, int,
                               DcSignLevelCoeffNaT<64>*, DcSignLevelCoeffNaT<64>*,
                               DcSignLevelCoeffNaT<64>*, int, int, int*, int*);
template void encodeCoeff1d<1024>(AomWriter*, EcFrameContext*, BlockSize, int, bool,
                                 std::uint32_t, std::uint32_t, std::uint32_t,
                                 const std::int32_t*, const std::int32_t*,
                                 const std::int32_t*, const std::int16_t*,
                                 const std::int16_t*, const std::int16_t*,
                                 const std::int16_t*, const std::int16_t*,
                                 const TxType*, TxType, const TxOrgEntry*, int,
                                 DcSignLevelCoeffNaT<1024>*, DcSignLevelCoeffNaT<1024>*,
                                 DcSignLevelCoeffNaT<1024>*, int, int, int*, int*);

}  // namespace entropy
