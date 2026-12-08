

// l9_analysis - the temporal_filtering.c DRIVER surface implementation
// (A11E). See temporal_driver.h for the carrier map.
#include "temporal_driver.h"

#include <climits>
#include <cmath>
#include <cstring>

#include "analysis.h"
#include "packunpack.h"

namespace analysis {
namespace temporal {

namespace {

// inv_transforms.c:3357-3373 CARRY (the 8-bit ac_qlookup_QTX row; the
// 10/12-bit rows are the CONFIG_ENABLE_HIGH_BIT_DEPTH=0 -1 branch, the
// RC2 pin; mechanically extracted, diff-verified by the runtime
// reference-parse test).
const std::int16_t kAcQLookupQtx[256] = {
        4,    8,    9,   10,   11,   12,   13,   14,   15,   16,   17,   18,   19,   20,   21,   22,
       23,   24,   25,   26,   27,   28,   29,   30,   31,   32,   33,   34,   35,   36,   37,   38,
       39,   40,   41,   42,   43,   44,   45,   46,   47,   48,   49,   50,   51,   52,   53,   54,
       55,   56,   57,   58,   59,   60,   61,   62,   63,   64,   65,   66,   67,   68,   69,   70,
       71,   72,   73,   74,   75,   76,   77,   78,   79,   80,   81,   82,   83,   84,   85,   86,
       87,   88,   89,   90,   91,   92,   93,   94,   95,   96,   97,   98,   99,  100,  101,  102,
      104,  106,  108,  110,  112,  114,  116,  118,  120,  122,  124,  126,  128,  130,  132,  134,
      136,  138,  140,  142,  144,  146,  148,  150,  152,  155,  158,  161,  164,  167,  170,  173,
      176,  179,  182,  185,  188,  191,  194,  197,  200,  203,  207,  211,  215,  219,  223,  227,
      231,  235,  239,  243,  247,  251,  255,  260,  265,  270,  275,  280,  285,  290,  295,  300,
      305,  311,  317,  323,  329,  335,  341,  347,  353,  359,  366,  373,  380,  387,  394,  401,
      408,  416,  424,  432,  440,  448,  456,  465,  474,  483,  492,  501,  510,  520,  530,  540,
      550,  560,  571,  582,  593,  604,  615,  627,  639,  651,  663,  676,  689,  702,  715,  729,
      743,  757,  771,  786,  801,  816,  832,  848,  864,  881,  898,  915,  933,  951,  969,  988,
     1007, 1026, 1046, 1066, 1087, 1108, 1129, 1151, 1173, 1196, 1219, 1243, 1267, 1292, 1317, 1343,
      1369, 1396, 1423, 1451, 1479, 1508, 1537, 1567, 1597, 1628, 1660, 1692, 1725, 1759, 1793, 1828
};

// md_process.c:20-23 CARRY: quantizer_to_qindex (mechanically extracted).
const std::uint8_t kQuantizerToQindex[64] = {
    0,  4,  8,  12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 60, 64, 68, 72, 76, 80, 84,
    88, 92, 96, 100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144, 148, 152, 156, 160, 164, 168, 172,
    176, 180, 184, 188, 192, 196, 200, 204, 208, 212, 216, 220, 224, 228, 232, 236, 240, 244, 249, 255};

// md_process.h:1320-1321 / md_process.c:25-27 CARRY: percents (the libaom
// offsets; FIXED_QP_OFFSET_COUNT = 6).
constexpr int kFixedQpOffsetCount = 6;
const int kPercents[2][kFixedQpOffsetCount] = {
    {75, 70, 60, 20, 15, 0}, {76, 60, 30, 15, 8, 4}};

// inv_transforms.c:3484-3499 svt_aom_ac_quant_qtx CARRY (8-bit row live,
// the 10/12-bit rows the CONFIG_ENABLE_HIGH_BIT_DEPTH=0 -1 branch - the
// RC2 pin).
std::int16_t tfAcQuantQtx(int qindex, int delta, int bitDepth) {
    const int qClamped = qindex + delta < 0 ? 0 : qindex + delta > 255 ? 255 : qindex + delta;
    switch (bitDepth) {
    case 8 /*EB_EIGHT_BIT*/: return kAcQLookupQtx[qClamped];
    default: return -1;
    }
}

// definitions.h:1878/:1880 AOMMIN/AOMMAX (int forms).
int tfAomMinInt(int a, int b) {
    return ((a) <= (b)) ? (a) : (b);
}
int tfAomMaxInt(int a, int b) {
    return ((a) >= (b)) ? (a) : (b);
}

// definitions.h:457 ROUND_POWER_OF_TWO(value, n): (value + (1 << (n-1))) >> n
// for n >= 1; n == 0 -> value. (The macro's n==0 degenerate form: the landed
// ports use a helper where n may be 0.)
int tfRoundPowerOfTwo(int value, int n) {
    return n > 0 ? (value + (1 << (n - 1))) >> n : value;
}

// svt_aom_mefn_ptr (av1me.h:69) folded to the checkPosition dispatch - the
// fn_ptr->vf dispatch as direct calls (the MC1 convention; l9 cannot link
// l6's mefnVf so the table is the landed analysis:: VAR instances plus the
// two-buffer 16x16/8x8 carries). Index order mirrors the bsize mapping in
// checkPosition.
using TfVarianceFn = std::uint32_t (*)(const std::uint8_t*, int, const std::uint8_t*, int, std::uint32_t*);
enum TfVarGeom { kVar64x64 = 0, kVar64x32, kVar32x32, kVar32x16, kVar16x16, kVar16x8, kVar8x8, kVar8x4 };

const TfVarianceFn kTfMefnVf[8] = {
    variance64x64,  variance64x32,  variance32x32,  variance32x16,
    variance16x16TwoBuf, variance16x8, variance8x8TwoBuf, variance8x4,
};

// svt_aom_mefn_ptr's vf_hbd_10 column: the landed svt_psnr.c HIGHBD_VAR
// instances.
using TfVarianceFn16 = std::uint32_t (*)(const std::uint16_t*, int, const std::uint16_t*, int, std::uint32_t*);
const TfVarianceFn16 kTfMefnVfHbd10[8] = {
    highbd10Var64x64, highbd10Var64x32, highbd10Var32x32, highbd10Var32x16,
    highbd10Var16x16, highbd10Var16x8,  highbd10Var8x8,   highbd10Var8x4,
};

// filter.h:64-68 av1_make_interp_filters CARRY (y low 16, x high 16) and
// the InterpFilter values (definitions.h:818-827) the drivers use.
enum TfInterpFilter { kTfEighttapRegular = 0, kTfMultitapSharp = 2, kTfBilinear = 3 };

std::uint32_t tfMakeInterpFilters(std::uint32_t yFilter, std::uint32_t xFilter) {
    const std::uint16_t y16 = static_cast<std::uint16_t>(yFilter & 0xFFFF);
    const std::uint16_t x16 = static_cast<std::uint16_t>(xFilter & 0xFFFF);
    return y16 | (static_cast<std::uint32_t>(x16) << 16);
}

// The shared subpel-driver scaffolding (temporal_filtering.c:1674-1750 and
// per-geometry twins): the prediction descriptor (border 0, y_stride
// TF_BW, chroma TF_BW>>ss_x) and, at hbd, the reference descriptor
// (altref_buffer_highbd + the pic_ptr_ref border offsets; border/strides/
// dims/bit_inc copied from pic_ptr_ref).
void tfBuildPredictionDesc(TfPicDesc& prediction, const std::uint8_t* const* pred,
                           const std::uint16_t* const* pred16bit, bool isHighbd, std::uint32_t ssX) {
    prediction.border = 0;
    prediction.yStride = kTfBw;
    prediction.uStride = static_cast<std::uint16_t>(kTfBw) >> ssX;
    prediction.vStride = static_cast<std::uint16_t>(kTfBw) >> ssX;
    if (!isHighbd) {
        prediction.yBuffer = const_cast<std::uint8_t*>(pred[0]);
        prediction.uBuffer = const_cast<std::uint8_t*>(pred[1]);
        prediction.vBuffer = const_cast<std::uint8_t*>(pred[2]);
    } else {
        prediction.yBuffer = reinterpret_cast<std::uint8_t*>(const_cast<std::uint16_t*>(pred16bit[0]));
        prediction.uBuffer = reinterpret_cast<std::uint8_t*>(const_cast<std::uint16_t*>(pred16bit[1]));
        prediction.vBuffer = reinterpret_cast<std::uint8_t*>(const_cast<std::uint16_t*>(pred16bit[2]));
    }
}

void tfBuildReferenceDescHbd(TfPicDesc& reference, TfPcs& pcsRef, const TfPicDesc& picRef, std::uint32_t ssX) {
    // ADD_OFFSET_OR_NULL(altref_buffer_highbd[P], border + stride*border)
    // (the reference's :1696-1704); the chroma offsets are >> ss_x with
    // the pic's u/v strides.
    reference.yBuffer = reinterpret_cast<std::uint8_t*>(pcsRef.altrefBufferHighbd[0] + picRef.border +
                                                        static_cast<std::uint32_t>(picRef.yStride) * picRef.border);
    reference.uBuffer = reinterpret_cast<std::uint8_t*>(pcsRef.altrefBufferHighbd[1] + (picRef.border >> ssX) +
                                                        static_cast<std::uint32_t>(picRef.uStride) *
                                                            (picRef.border >> ssX));
    reference.vBuffer = reinterpret_cast<std::uint8_t*>(pcsRef.altrefBufferHighbd[2] + (picRef.border >> ssX) +
                                                        static_cast<std::uint32_t>(picRef.vStride) *
                                                            (picRef.border >> ssX));
    reference.border = picRef.border;
    reference.yStride = picRef.yStride;
    reference.uStride = picRef.uStride;
    reference.vStride = picRef.vStride;
    reference.width = picRef.width;
    reference.height = picRef.height;
}

// The mb_to_*_edge carrier (motion_estimation.h:38-41): the reference's
// per-geometry form, mirow/micol from the pu origin.
TfBlkEdges tfBuildBlkEdges(const TfPcs& pcs, int mirow, int micol, int miSizeHigh, int miSizeWide) {
    TfBlkEdges e;
    e.mbToTopEdge = -static_cast<std::int32_t>((mirow * 4 /*MI_SIZE*/) * 8);
    e.mbToBottomEdge = ((pcs.miRows - miSizeHigh - mirow) * 4 /*MI_SIZE*/) * 8;
    e.mbToLeftEdge = -static_cast<std::int32_t>((micol * 4 /*MI_SIZE*/) * 8);
    e.mbToRightEdge = ((pcs.miCols - miSizeWide - micol) * 4 /*MI_SIZE*/) * 8;
    return e;
}

}  // namespace

// rc_aq.c:24-37 svt_av1_convert_qindex_to_q_fp8 CARRY (l9 cannot link l15
// - the SYM1 dup precedent; 8-bit row live, the 10/12-bit rows the
// CONFIG_ENABLE_HIGH_BIT_DEPTH=0 -1 branch, the RC2 pin).
std::int32_t tfConvertQindexToQFp8(int qindex, int bitDepth) {
    switch (bitDepth) {
    case 8 /*EB_EIGHT_BIT*/: return tfAcQuantQtx(qindex, 0, bitDepth) << 6;
    case 10 /*EB_TEN_BIT*/: return tfAcQuantQtx(qindex, 0, bitDepth) << 4;
    case 12 /*EB_TWELVE_BIT*/: return tfAcQuantQtx(qindex, 0, bitDepth) << 3;
    default: return -1;
    }
}

// rc_aq.c:39-61 svt_av1_compute_qdelta_fp CARRY. The loop bound is i < MAXQ
// so an unsatisfiable target leaves the index at its last assignment (the
// landed l15 computeQdeltaFp's measured semantics).
std::int32_t tfComputeQdeltaFp(std::int32_t qStartFp8, std::int32_t qTargetFp8, int bitDepth) {
    std::int32_t startIndex = 255 /*MAXQ*/;
    std::int32_t targetIndex = 255 /*MAXQ*/;
    for (int i = 0 /*MINQ*/; i < 255 /*MAXQ*/; ++i) {
        startIndex = i;
        if (tfConvertQindexToQFp8(i, bitDepth) >= qStartFp8) {
            break;
        }
    }
    for (int i = 0 /*MINQ*/; i < 255 /*MAXQ*/; ++i) {
        targetIndex = i;
        if (tfConvertQindexToQFp8(i, bitDepth) >= qTargetFp8) {
            break;
        }
    }
    return targetIndex - startIndex;
}

// temporal_filtering.c:1660-1768, 1:1.
void tf64x64SubPelSearch(TfCtx& meCtx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                         TfUnipredFn unipred, void* unipredCtx, const std::uint8_t* const* pred,
                         const std::uint16_t* const* pred16bit, const std::uint32_t* stridePred,
                         const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                         const std::uint32_t* strideSrc, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                         std::uint32_t ssX, int encoderBitDepth) {
    std::uint32_t interpFilters;
    if (meCtx.ctrls.use2tap) {
        interpFilters = tfMakeInterpFilters(kTfBilinear, kTfBilinear);
    } else {
        interpFilters = tfMakeInterpFilters(kTfEighttapRegular, kTfEighttapRegular);
    }

    const bool isHighbd = (((encoderBitDepth + 7) >> 3) != 1);  // SVT_EFFECTIVE_BIT_DEPTH != 8
    TfPicDesc prediction;
    tfBuildPredictionDesc(prediction, pred, pred16bit, isHighbd, ssX);
    TfPicDesc reference;
    if (isHighbd) {
        tfBuildReferenceDescHbd(reference, pcsRef, picRef, ssX);
    }
    std::uint32_t bsize = 64;

    std::uint16_t localOriginX = 0;
    std::uint16_t localOriginY = 0;
    std::uint16_t puOriginX = static_cast<std::uint16_t>(sbOriginX + localOriginX);
    std::uint16_t puOriginY = static_cast<std::uint16_t>(sbOriginY + localOriginY);
    const std::int32_t mirow = puOriginY >> 2 /*MI_SIZE_LOG2*/;
    const std::int32_t micol = puOriginX >> 2 /*MI_SIZE_LOG2*/;

    const TfBlkEdges blkEdges = tfBuildBlkEdges(pcs, mirow, micol, 16 /*mi_size_high[64X64]*/,
                                                16 /*mi_size_wide[64X64]*/);

    // Set the starting MV and distortion
    meCtx.tf64x64BlockError = 2147483647 /*INT_MAX*/;
    meCtx.tf64x64MvX = (meCtx.ctrls.usePred64x64OnlyTh == static_cast<std::uint8_t>(~0))
        ? static_cast<std::int16_t>(meCtx.hmeScX * 8)
        : static_cast<std::int16_t>(static_cast<std::int16_t>(meCtx.pBestMv64x64 & 0xFFFF) * 8);
    meCtx.tf64x64MvY = (meCtx.ctrls.usePred64x64OnlyTh == static_cast<std::uint8_t>(~0))
        ? static_cast<std::int16_t>(meCtx.hmeScY * 8)
        : static_cast<std::int16_t>(static_cast<std::int16_t>(meCtx.pBestMv64x64 >> 16) * 8);

    TfSubpelSearchParams tfSpParam;
    tfSpParam.subsamplingShift = meCtx.ctrls.subSamplingShift;
    tfSpParam.interpFilters = interpFilters;
    tfSpParam.puOriginX = puOriginX;
    tfSpParam.puOriginY = puOriginY;
    tfSpParam.localOriginX = localOriginX;
    tfSpParam.localOriginY = localOriginY;
    tfSpParam.bsize = bsize;
    tfSpParam.isHighbd = isHighbd ? 1 : 0;
    tfSpParam.encoderBitDepth = static_cast<std::uint8_t>(encoderBitDepth);
    tfSpParam.idxX = 0;
    tfSpParam.idxY = 0;

    // Check centre position
    tfSubpelSearch(meCtx, &tfSpParam, unipred, unipredCtx, blkEdges, !isHighbd ? &picRef : &reference, &prediction,
                   pred, pred16bit, stridePred, src, src16bit, strideSrc, &meCtx.tf64x64BlockError,
                   &meCtx.tf64x64MvX, &meCtx.tf64x64MvY);
}

// temporal_filtering.c:1770-1878, 1:1.
void tf32x32SubPelSearch(TfCtx& meCtx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                         TfUnipredFn unipred, void* unipredCtx, const std::uint8_t* const* pred,
                         const std::uint16_t* const* pred16bit, const std::uint32_t* stridePred,
                         const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                         const std::uint32_t* strideSrc, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                         std::uint32_t ssX, int encoderBitDepth) {
    std::uint32_t interpFilters;
    if (meCtx.ctrls.use2tap) {
        interpFilters = tfMakeInterpFilters(kTfBilinear, kTfBilinear);
    } else {
        interpFilters = tfMakeInterpFilters(kTfEighttapRegular, kTfEighttapRegular);
    }

    const bool isHighbd = (((encoderBitDepth + 7) >> 3) != 1);
    TfPicDesc prediction;
    tfBuildPredictionDesc(prediction, pred, pred16bit, isHighbd, ssX);
    TfPicDesc reference;
    if (isHighbd) {
        tfBuildReferenceDescHbd(reference, pcsRef, picRef, ssX);
    }
    std::uint32_t bsize = 32;
    std::uint32_t idx32x32 = meCtx.idx32x32;
    std::uint32_t idxX = idx32x32 & 0x1;
    std::uint32_t idxY = idx32x32 >> 1;
    std::uint16_t localOriginX = static_cast<std::uint16_t>(idxX * bsize);
    std::uint16_t localOriginY = static_cast<std::uint16_t>(idxY * bsize);
    std::uint16_t puOriginX = static_cast<std::uint16_t>(sbOriginX + localOriginX);
    std::uint16_t puOriginY = static_cast<std::uint16_t>(sbOriginY + localOriginY);
    const std::int32_t mirow = puOriginY >> 2;
    const std::int32_t micol = puOriginX >> 2;

    const TfBlkEdges blkEdges = tfBuildBlkEdges(pcs, mirow, micol, 8 /*mi_size_high[32X32]*/,
                                                8 /*mi_size_wide[32X32]*/);

    const std::uint32_t mvIndex = idx32x32;
    // Set starting MV and distortion
    // AV1 MVs are always in 1/8th pel precision.
    meCtx.tf32x32BlockError[idx32x32] = 2147483647;
    meCtx.tf32x32MvX[idx32x32] = static_cast<std::int16_t>(
        static_cast<std::int16_t>(meCtx.pBestMv32x32[mvIndex] & 0xFFFF) * 8);
    meCtx.tf32x32MvY[idx32x32] = static_cast<std::int16_t>(
        static_cast<std::int16_t>(meCtx.pBestMv32x32[mvIndex] >> 16) * 8);

    TfSubpelSearchParams tfSpParam;
    tfSpParam.subsamplingShift = meCtx.ctrls.subSamplingShift;
    tfSpParam.interpFilters = interpFilters;
    tfSpParam.puOriginX = puOriginX;
    tfSpParam.puOriginY = puOriginY;
    tfSpParam.localOriginX = localOriginX;
    tfSpParam.localOriginY = localOriginY;
    tfSpParam.bsize = bsize;
    tfSpParam.isHighbd = isHighbd ? 1 : 0;
    tfSpParam.encoderBitDepth = static_cast<std::uint8_t>(encoderBitDepth);
    tfSpParam.idxX = idxX;
    tfSpParam.idxY = idxY;

    // Perform subpel search for this block
    tfSubpelSearch(meCtx, &tfSpParam, unipred, unipredCtx, blkEdges, !isHighbd ? &picRef : &reference, &prediction,
                   pred, pred16bit, stridePred, src, src16bit, strideSrc, &meCtx.tf32x32BlockError[idx32x32],
                   &meCtx.tf32x32MvX[idx32x32], &meCtx.tf32x32MvY[idx32x32]);
}

// temporal_filtering.c:1880-1988, 1:1.
void tf16x16SubPelSearch(TfCtx& meCtx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                         TfUnipredFn unipred, void* unipredCtx, const std::uint8_t* const* pred,
                         const std::uint16_t* const* pred16bit, const std::uint32_t* stridePred,
                         const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                         const std::uint32_t* strideSrc, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                         std::uint32_t ssX, int encoderBitDepth) {
    // (the reference uses EIGHTTAP_REGULAR unconditionally here, :1884 -
    // no use_2tap check)
    const std::uint32_t interpFilters = tfMakeInterpFilters(kTfEighttapRegular, kTfEighttapRegular);

    const bool isHighbd = (((encoderBitDepth + 7) >> 3) != 1);
    TfPicDesc prediction;
    tfBuildPredictionDesc(prediction, pred, pred16bit, isHighbd, ssX);
    TfPicDesc reference;
    if (isHighbd) {
        tfBuildReferenceDescHbd(reference, pcsRef, picRef, ssX);
    }

    std::uint32_t bsize = 16;
    std::uint32_t idx32x32 = meCtx.idx32x32;
    for (std::uint32_t idx16x16 = 0; idx16x16 < 4; idx16x16++) {
        std::uint32_t puIndex = idx32x32ToIdx16x16[idx32x32][idx16x16];

        std::uint32_t idxY = subblockXy16x16[puIndex][0];
        std::uint32_t idxX = subblockXy16x16[puIndex][1];
        std::uint16_t localOriginX = static_cast<std::uint16_t>(idxX * bsize);
        std::uint16_t localOriginY = static_cast<std::uint16_t>(idxY * bsize);
        std::uint16_t puOriginX = static_cast<std::uint16_t>(sbOriginX + localOriginX);
        std::uint16_t puOriginY = static_cast<std::uint16_t>(sbOriginY + localOriginY);
        const std::int32_t mirow = puOriginY >> 2;
        const std::int32_t micol = puOriginX >> 2;

        const TfBlkEdges blkEdges = tfBuildBlkEdges(pcs, mirow, micol, 4 /*mi_size_high[16X16]*/,
                                                    4 /*mi_size_wide[16X16]*/);

        TfSubpelSearchParams tfSpParam;
        tfSpParam.subsamplingShift = meCtx.ctrls.subSamplingShift;
        tfSpParam.interpFilters = interpFilters;
        tfSpParam.puOriginX = puOriginX;
        tfSpParam.puOriginY = puOriginY;
        tfSpParam.localOriginX = localOriginX;
        tfSpParam.localOriginY = localOriginY;
        tfSpParam.bsize = bsize;
        tfSpParam.isHighbd = isHighbd ? 1 : 0;
        tfSpParam.encoderBitDepth = static_cast<std::uint8_t>(encoderBitDepth);
        tfSpParam.idxX = idxX;
        tfSpParam.idxY = idxY;

        const std::uint32_t mvIndex = tab16x16[puIndex];
        // Set starting MV and distortion
        meCtx.tf16x16BlockError[idx32x32 * 4 + idx16x16] = 2147483647;
        // AV1 MVs are always in 1/8th pel precision.
        meCtx.tf16x16MvX[idx32x32 * 4 + idx16x16] = static_cast<std::int16_t>(
            static_cast<std::int16_t>(meCtx.pBestMv16x16[mvIndex] & 0xFFFF) * 8);
        meCtx.tf16x16MvY[idx32x32 * 4 + idx16x16] = static_cast<std::int16_t>(
            static_cast<std::int16_t>(meCtx.pBestMv16x16[mvIndex] >> 16) * 8);

        // Perform subpel search for the block
        tfSubpelSearch(meCtx, &tfSpParam, unipred, unipredCtx, blkEdges, !isHighbd ? &picRef : &reference,
                       &prediction, pred, pred16bit, stridePred, src, src16bit, strideSrc,
                       &meCtx.tf16x16BlockError[idx32x32 * 4 + idx16x16],
                       &meCtx.tf16x16MvX[idx32x32 * 4 + idx16x16], &meCtx.tf16x16MvY[idx32x32 * 4 + idx16x16]);
    }
}

// temporal_filtering.c:1990-2100, 1:1.
void tf8x8SubPelSearch(TfCtx& meCtx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                       TfUnipredFn unipred, void* unipredCtx, const std::uint8_t* const* pred,
                       const std::uint16_t* const* pred16bit, const std::uint32_t* stridePred,
                       const std::uint8_t* const* src, const std::uint16_t* const* src16bit,
                       const std::uint32_t* strideSrc, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                       std::uint32_t ssX, int encoderBitDepth) {
    const std::uint32_t interpFilters = tfMakeInterpFilters(kTfEighttapRegular, kTfEighttapRegular);

    const bool isHighbd = (((encoderBitDepth + 7) >> 3) != 1);
    TfPicDesc prediction;
    tfBuildPredictionDesc(prediction, pred, pred16bit, isHighbd, ssX);
    TfPicDesc reference;
    if (isHighbd) {
        tfBuildReferenceDescHbd(reference, pcsRef, picRef, ssX);
    }

    std::uint32_t bsize = 8;
    std::uint32_t idx32x32 = meCtx.idx32x32;
    for (std::uint32_t idx16x16 = 0; idx16x16 < 4; idx16x16++) {
        for (std::uint32_t idx8x8 = 0; idx8x8 < 4; idx8x8++) {
            std::uint32_t puIndex = idx32x32ToIdx8x8[idx32x32][idx16x16][idx8x8];

            std::uint32_t idxY = subblockXy8x8[puIndex][0];
            std::uint32_t idxX = subblockXy8x8[puIndex][1];
            std::uint16_t localOriginX = static_cast<std::uint16_t>(idxX * bsize);
            std::uint16_t localOriginY = static_cast<std::uint16_t>(idxY * bsize);
            std::uint16_t puOriginX = static_cast<std::uint16_t>(sbOriginX + localOriginX);
            std::uint16_t puOriginY = static_cast<std::uint16_t>(sbOriginY + localOriginY);
            const std::int32_t mirow = puOriginY >> 2;
            const std::int32_t micol = puOriginX >> 2;

            const TfBlkEdges blkEdges = tfBuildBlkEdges(pcs, mirow, micol, 2 /*mi_size_high[8X8]*/,
                                                        2 /*mi_size_wide[8X8]*/);

            TfSubpelSearchParams tfSpParam;
            tfSpParam.subsamplingShift = meCtx.ctrls.subSamplingShift;
            tfSpParam.interpFilters = interpFilters;
            tfSpParam.puOriginX = puOriginX;
            tfSpParam.puOriginY = puOriginY;
            tfSpParam.localOriginX = localOriginX;
            tfSpParam.localOriginY = localOriginY;
            tfSpParam.bsize = bsize;
            tfSpParam.isHighbd = isHighbd ? 1 : 0;
            tfSpParam.encoderBitDepth = static_cast<std::uint8_t>(encoderBitDepth);
            tfSpParam.idxX = idxX;
            tfSpParam.idxY = idxY;

            const std::uint32_t mvIndex = tab8x8[puIndex];
            // Set starting MV and distortion
            meCtx.tf8x8BlockError[idx32x32 * 16 + 4 * idx16x16 + idx8x8] = 2147483647;
            // AV1 MVs are always in 1/8th pel precision.
            meCtx.tf8x8MvX[idx32x32 * 16 + 4 * idx16x16 + idx8x8] = static_cast<std::int16_t>(
                static_cast<std::int16_t>(meCtx.pBestMv8x8[mvIndex] & 0xFFFF) * 8);
            meCtx.tf8x8MvY[idx32x32 * 16 + 4 * idx16x16 + idx8x8] = static_cast<std::int16_t>(
                static_cast<std::int16_t>(meCtx.pBestMv8x8[mvIndex] >> 16) * 8);

            // Search subpel for this block
            tfSubpelSearch(meCtx, &tfSpParam, unipred, unipredCtx, blkEdges, !isHighbd ? &picRef : &reference,
                           &prediction, pred, pred16bit, stridePred, src, src16bit, strideSrc,
                           &meCtx.tf8x8BlockError[idx32x32 * 16 + 4 * idx16x16 + idx8x8],
                           &meCtx.tf8x8MvX[idx32x32 * 16 + 4 * idx16x16 + idx8x8],
                           &meCtx.tf8x8MvY[idx32x32 * 16 + 4 * idx16x16 + idx8x8]);
        }
    }
}

// C_DEFAULT/picture_operators_c.c:53-71, 1:1 (the SQR macro widened to the
// int64 product; the landed l6/l10 copies are unreachable from l9).
std::uint64_t spatialFullDistortionKernel(const std::uint8_t* input, std::uint32_t inputOffset,
                                          std::uint32_t inputStride, const std::uint8_t* recon,
                                          std::int32_t reconOffset, std::uint32_t reconStride,
                                          std::uint32_t areaWidth, std::uint32_t areaHeight) {
    std::uint64_t spatialDistortion = 0;
    input += inputOffset;
    recon += reconOffset;

    for (std::uint32_t rowIndex = 0; rowIndex < areaHeight; ++rowIndex) {
        std::uint32_t columnIndex = 0;
        while (columnIndex < areaWidth) {
            spatialDistortion +=
                static_cast<std::int64_t>(static_cast<std::int64_t>(input[columnIndex]) -
                                          static_cast<std::int64_t>(recon[columnIndex])) *
                static_cast<std::int64_t>(static_cast<std::int64_t>(input[columnIndex]) -
                                          static_cast<std::int64_t>(recon[columnIndex]));
            ++columnIndex;
        }

        input += inputStride;
        recon += reconStride;
    }
    return spatialDistortion;
}

// temporal_filtering.c:3908-3934, 1:1.
std::uint32_t filtUnfiltDist(const TfPcs& ppcs, const TfPicDesc& filt, const TfPicDesc& unfilt) {
    std::uint32_t picWidthInB64 = (ppcs.alignedWidth + ppcs.b64Size - 1) / ppcs.b64Size;
    std::uint32_t picHeightInB64 = (ppcs.alignedHeight + ppcs.b64Size - 1) / ppcs.b64Size;

    std::uint32_t dist = 0;
    for (std::uint32_t yB64Idx = 0; yB64Idx < picHeightInB64; ++yB64Idx) {
        for (std::uint32_t xB64Idx = 0; xB64Idx < picWidthInB64; ++xB64Idx) {
            std::uint32_t b64OriginX = xB64Idx * 64;
            std::uint32_t b64OriginY = yB64Idx * 64;

            std::uint32_t filtOffset = b64OriginY * filt.yStride + b64OriginX;
            std::uint32_t unfiltOffset = b64OriginY * unfilt.yStride + b64OriginX;

            std::uint32_t b64Width =
                ppcs.b64Size < static_cast<std::uint32_t>(ppcs.alignedWidth - b64OriginX)
                    ? ppcs.b64Size
                    : static_cast<std::uint32_t>(ppcs.alignedWidth - b64OriginX);
            std::uint32_t b64Height =
                ppcs.b64Size < static_cast<std::uint32_t>(ppcs.alignedHeight - b64OriginY)
                    ? ppcs.b64Size
                    : static_cast<std::uint32_t>(ppcs.alignedHeight - b64OriginY);
            dist += static_cast<std::uint32_t>(spatialFullDistortionKernel(
                filt.yBuffer, filtOffset, filt.yStride, unfilt.yBuffer, static_cast<std::int32_t>(unfiltOffset),
                unfilt.yStride, b64Width, b64Height));
        }
    }
    return (dist / (picWidthInB64 * picHeightInB64));
}

// temporal_filtering.c:3937-3967 + :4006-4014, the pure prelude.
TfInitPrelude initTemporalFilteringPrelude(TfCtx& meCtx, const TfPcs& centrePcs, int encoderBitDepth,
                                           TfPicDesc** listInputPicturePtr, const TfPcs* pcsList,
                                           std::uint32_t pcsListCount) {
    meCtx.ctrls = centrePcs.ctrls;  // :3941

    const bool highChromaNoiseLvl =
        (centrePcs.noiseLevelsLog1pFp16[0] < centrePcs.noiseLevelsLog1pFp16[1] ||
         centrePcs.noiseLevelsLog1pFp16[0] < centrePcs.noiseLevelsLog1pFp16[2])
        ? true
        : false;  // :3943-3946
    meCtx.tfChroma = centrePcs.ctrls.chromaLvl == 1 ? 1
        : centrePcs.ctrls.chromaLvl == 2 && highChromaNoiseLvl ? 1
                                                               : 0;  // :3947-3949

    meCtx.tfTotHorzBlks = 0;
    meCtx.tfTotVertBlks = 0;  // :3951
    // index of the central source frame
    const std::uint8_t indexCenter = centrePcs.pastAltrefNframes;  // :3953
    // (the reference's assert(pcs_list[index_center] == centre_pcs) is the
    // queue wall's invariant, carried by the caller's wiring)

    const bool isHighbd = (((encoderBitDepth + 7) >> 3) != 1);  // :3962

    // :4006-4007: tf_mv_dist_th = CLIP3(64, 450, (int)(MIN(h, w) - 150)).
    {
        const std::uint32_t minDim = centrePcs.alignedHeight < centrePcs.alignedWidth
            ? centrePcs.alignedHeight
            : centrePcs.alignedWidth;
        std::int32_t raw = static_cast<std::int32_t>(minDim) - 150;
        raw = raw < 64 ? 64 : raw > 450 ? 450 : raw;
        meCtx.tfMvDistTh = static_cast<std::uint16_t>(raw);
    }

    // :4011-4014: populate source frames picture buffer list over the
    // past + future + 1 window.
    const std::uint32_t window =
        static_cast<std::uint32_t>(centrePcs.pastAltrefNframes + centrePcs.futureAltrefNframes) + 1;
    for (std::uint32_t i = 0; i < pcsListCount && i < window; ++i) {
        listInputPicturePtr[i] = pcsList[i].enhancedUnscaledPic;
    }

    TfInitPrelude out;
    out.indexCenter = indexCenter;
    out.isHighbd = isHighbd;
    return out;
}

// temporal_filtering.c:3992-4003, the save-buffers dispatch decision.
int tfSaveBuffersDecision(bool computePsnr, bool computeSsim, int superresMode, int superresSearchType,
                          std::uint32_t frameUpdateType, int sliceType) {
    // SUPERRES_MODE: NONE=0, FIXED=1, RANDOM=2, QTHRESH=3, AUTO=4
    // (EbSvtAv1Enc.h:106-111). SUPERRES_AUTO_SEARCH_TYPE: ALL=0, DUAL=1,
    // SOLO=2 (:115-119). SvtAv1FrameUpdateType: KF=0, LF=1, GF=2, ARF=3
    // (:180-189). I_SLICE = 1 (definitions.h:1876).
    const bool superresRecodeEnabled = (superresMode == 4) &&
        ((superresSearchType == 1) || (superresSearchType == 0)) &&
        ((frameUpdateType == 0) || (frameUpdateType == 3));
    if (computePsnr || computeSsim || superresRecodeEnabled) {
        return 1;
    }
    if (sliceType == 1) {
        return 2;
    }
    return 0;
}

// temporal_filtering.c:4034-4040, the segment-accumulation tail.
bool tfSegAccStep(std::uint16_t& tempFiltSegAcc, std::int16_t tfSegmentsTotalCount, std::uint32_t& centreTotHorzBlks,
                  std::uint32_t& centreTotVertBlks, std::uint32_t meTotHorzBlks, std::uint32_t meTotVertBlks) {
    ++tempFiltSegAcc;
    centreTotHorzBlks += meTotHorzBlks;
    centreTotVertBlks += meTotVertBlks;
    return tempFiltSegAcc == static_cast<std::uint16_t>(tfSegmentsTotalCount);
}

// temporal_filtering.c:2665-2733, 1:1: the decay_control derivation, the
// q/q_decay chain, n_decay_fp10.
void tfStrengthCalculation(TfCtx& meCtx, const TfStrengthIn& in, const std::int32_t* noiseLevelsLog1pFp16,
                           std::int32_t* nDecayFp10Out) {
    int decayControl[3];

    if (in.vqSharpnessTf && in.isNoiseLevel && in.calculateVariance && in.picAvgVariance < 1000 /*VQ_PIC_AVG_VARIANCE_TH*/) {
        decayControl[0] = 1;
        decayControl[1] = 1;
        decayControl[2] = 1;
    } else {
        decayControl[0] = 3;
        decayControl[1] = 6;
        decayControl[2] = 6;

        if (in.sliceType != 1 /*I_SLICE*/) {
            int ratio = noiseLevelsLog1pFp16[0]
                ? static_cast<int>((in.filtToUnfiltDiff * 100) / static_cast<std::uint32_t>(noiseLevelsLog1pFp16[0]))
                : 0;

            if (ratio > 150) {
                decayControl[0] += 1;
            }
        }
    }

    // Adjust filtering based on q.
    // Larger q -> stronger filtering -> larger weight.
    // Smaller q -> weaker filtering -> smaller weight.

    // Fixed-QP offsets are use here since final picture QP(s) are not
    // generated @ this early stage
    const int bitDepth = 8;  // scs->static_config.encoder_bit_depth, the 8-bit live row
    int activeBestQuality = 0;
    const int activeWorstQuality = kQuantizerToQindex[static_cast<std::uint8_t>(in.qp)];
    int q;
    int offsetIdx;
    if (!in.isRef) {
        offsetIdx = -1;
    } else if (in.idrFlag) {
        offsetIdx = 0;
    } else {
        offsetIdx = tfAomMinInt(in.temporalLayerIndex + 1, kFixedQpOffsetCount - 1);
    }

    // Fixed-QP offsets are use here since final picture QP(s) are not
    // generated @ this early stage
    const std::int32_t qValFp8 = tfConvertQindexToQFp8(activeWorstQuality, bitDepth);

    const std::int32_t qValTargetFp8 = (offsetIdx == -1)
        ? qValFp8
        : tfAomMaxInt(qValFp8 - (qValFp8 * kPercents[in.hierarchicalLevels <= 4][offsetIdx] / 100), 0);

    const std::int32_t deltaQindexF = tfComputeQdeltaFp(qValFp8, qValTargetFp8, bitDepth);
    activeBestQuality = static_cast<std::int32_t>(activeWorstQuality + deltaQindexF);
    q = activeBestQuality;

    // Max q_factor is 255, therefore the upper bound of q_decay is 8.
    // We do not need a clip here.
    std::uint32_t qDecayFp8 = 256;
    if (q >= 128 /*TF_QINDEX_CUTOFF*/) {
        qDecayFp8 = static_cast<std::uint32_t>(q * q) >> 5;
    } else {
        qDecayFp8 = q << 2 > 1 ? static_cast<std::uint32_t>(q << 2) : 1;
    }
    const std::int32_t const0dot7Fp16 = 45875;  // 0.7
    // decay_control * (0.7 + log1p(noise_levels[PLANE_Y]))
    std::int32_t nDecayFp10 =
        (decayControl[0] * (const0dot7Fp16 + noiseLevelsLog1pFp16[0])) / (static_cast<std::int32_t>(1) << 6);
    *nDecayFp10Out = nDecayFp10;

    // TF STRENGTH CALCULATION
    // (the frame_update_type wall is the carrier value in.frameUpdateType)
    if (in.enableTf > 1) {
        const std::uint8_t adaptiveTfShiftFactor = calculateTfShiftFactor(meCtx.tf64x64BlockError);
        const std::uint8_t kfTfShiftFactor = adaptiveTfShiftFactor + 1 < 0 ? 0
            : adaptiveTfShiftFactor + 1 > 14 ? 14
                                             : static_cast<std::uint8_t>(adaptiveTfShiftFactor + 1);

        if (in.frameUpdateType == 0 /*SVT_AV1_KF_UPDATE*/ && kfTfShiftFactor == 14) {
            meCtx.tfDecayFactorFp16[0] = 0;
            meCtx.tfDecayFactorFp16[1] = 0;
            meCtx.tfDecayFactorFp16[2] = 0;
        } else if (in.frameUpdateType == 0 /*SVT_AV1_KF_UPDATE*/) {
            calculateDecayFactor(meCtx.tfDecayFactorFp16, nDecayFp10, qDecayFp8, decayControl[1], decayControl[2],
                                 const0dot7Fp16, noiseLevelsLog1pFp16, kfTfShiftFactor, meCtx.tfChroma != 0);
        } else {
            calculateDecayFactor(meCtx.tfDecayFactorFp16, nDecayFp10, qDecayFp8, decayControl[1], decayControl[2],
                                 const0dot7Fp16, noiseLevelsLog1pFp16, adaptiveTfShiftFactor, meCtx.tfChroma != 0);
        }
    } else {
        // tf_shift_factor is manually adjusted by the user via --tf-strength
        const std::uint8_t tfShiftFactor = static_cast<std::uint8_t>(10 + (4 - in.tfStrength));

        // kf_tf_shift_factor is 1 + tf strength when using Tune 0 (VQ)
        std::uint8_t kfTfShiftFactor = tfShiftFactor;
        if (in.vqSharpnessTf) {
            kfTfShiftFactor = tfShiftFactor + 1 < 14 ? static_cast<std::uint8_t>(tfShiftFactor + 1) : 14;
        }

        // when kf_tf_shift_factor is 14, we disable tf on keyframes
        if (in.frameUpdateType == 0 /*SVT_AV1_KF_UPDATE*/ && kfTfShiftFactor == 14) {
            meCtx.tfDecayFactorFp16[0] = 0;
            meCtx.tfDecayFactorFp16[1] = 0;
            meCtx.tfDecayFactorFp16[2] = 0;
        } else if (in.frameUpdateType == 0 /*SVT_AV1_KF_UPDATE*/) {
            calculateDecayFactor(meCtx.tfDecayFactorFp16, nDecayFp10, qDecayFp8, decayControl[1], decayControl[2],
                                 const0dot7Fp16, noiseLevelsLog1pFp16, kfTfShiftFactor, meCtx.tfChroma != 0);
        } else {
            calculateDecayFactor(meCtx.tfDecayFactorFp16, nDecayFp10, qDecayFp8, decayControl[1], decayControl[2],
                                 const0dot7Fp16, noiseLevelsLog1pFp16, tfShiftFactor, meCtx.tfChroma != 0);
        }
    }
}

// temporal_filtering.c:2594-3166, 1:1 over the carriers (the ME step and
// the predictor allocation parked; see temporal_driver.h).
void produceTemporallyFilteredPic(TfCtx& meCtx, const TfProduceIn& in, TfMeStepFn meStep, void* meStepCtx,
                                  TfUnipredFn unipred, void* unipredCtx, TfInterpredFn interpred,
                                  void* interpredCtx, std::uint8_t* predictor, std::uint16_t* predictor16bit,
                                  std::uint32_t* accumulator, std::uint16_t* counter) {
    std::uint32_t* accum[kMaxPlanes] = {accumulator, accumulator + kBlkPels, accumulator + (kBlkPels << 1)};
    std::uint16_t* count[kMaxPlanes] = {counter, counter + kBlkPels, counter + (kBlkPels << 1)};

    const TfPcs& centrePcs = in.pcsList[in.indexCenter];
    const TfPicDesc& inputPicture = *in.listInputPicturePtr[in.indexCenter];
    const bool isHighbd = in.isHighbd;

    // pred[MAX_PLANES] (the reference's ADD_OFFSET_OR_NULL on the
    // caller-owned predictor).
    const std::uint8_t* predArr[kMaxPlanes] = {predictor, predictor + kBlkPels, predictor + (kBlkPels << 1)};
    const std::uint16_t* pred16Arr[kMaxPlanes] = {predictor16bit, predictor16bit + kBlkPels,
                                                  predictor16bit + (kBlkPels << 1)};
    const int encoderBitDepth = in.encoderBitDepth;

    // chroma subsampling
    const std::uint32_t ssX = in.ssX;
    const std::uint32_t ssY = in.ssY;
    const std::uint16_t blkWidthCh = static_cast<std::uint16_t>(kTfBw >> ssX);
    const std::uint16_t blkHeightCh = static_cast<std::uint16_t>(kTfBh >> ssY);

    const std::uint32_t blkCols = (static_cast<std::uint32_t>(inputPicture.width) + kTfBw - 1) / kTfBw;
    const std::uint32_t blkRows = (static_cast<std::uint32_t>(inputPicture.height) + kTfBh - 1) / kTfBh;

    std::uint32_t stride[kMaxPlanes] = {inputPicture.yStride, inputPicture.uStride, inputPicture.vStride};
    std::uint32_t stridePred[kMaxPlanes] = {kTfBw, blkWidthCh, blkWidthCh};
    std::uint32_t xSegIdx;
    std::uint32_t ySegIdx;
    const std::uint32_t pictureWidthInB64 = blkCols;
    const std::uint32_t pictureHeightInB64 = blkRows;
    // SEGMENT_CONVERT_IDX_TO_XY (av1_common.h:25-28): y = index / width;
    // x = index - y * width. SEGMENT_START/END_IDX (:29-:30).
    ySegIdx = static_cast<std::uint32_t>(in.segmentIndex) / static_cast<std::uint32_t>(centrePcs.tfSegmentsColumnCount);
    xSegIdx = static_cast<std::uint32_t>(in.segmentIndex) -
        ySegIdx * static_cast<std::uint32_t>(centrePcs.tfSegmentsColumnCount);
    const std::uint32_t xB64StartIdx =
        (xSegIdx * pictureWidthInB64) / static_cast<std::uint32_t>(centrePcs.tfSegmentsColumnCount);
    const std::uint32_t xB64EndIdx =
        ((xSegIdx + 1) * pictureWidthInB64) / static_cast<std::uint32_t>(centrePcs.tfSegmentsColumnCount);
    const std::uint32_t yB64StartIdx =
        (ySegIdx * pictureHeightInB64) / static_cast<std::uint32_t>(centrePcs.tfSegmentsRowCount);
    const std::uint32_t yB64EndIdx =
        ((ySegIdx + 1) * pictureHeightInB64) / static_cast<std::uint32_t>(centrePcs.tfSegmentsRowCount);

    // first position of the frame buffer according to the index center
    std::uint8_t* srcCenterPtrStart[kMaxPlanes] = {inputPicture.yBuffer, inputPicture.uBuffer, inputPicture.vBuffer};

    std::uint16_t* altrefBufferHighbdStart[kMaxPlanes] = {
        centrePcs.altrefBufferHighbd[0] != nullptr
            ? centrePcs.altrefBufferHighbd[0] +
            static_cast<std::uint32_t>(inputPicture.border) * inputPicture.yStride + inputPicture.border
            : nullptr,
        centrePcs.altrefBufferHighbd[1] != nullptr
            ? centrePcs.altrefBufferHighbd[1] + (inputPicture.border >> ssY) * inputPicture.uStride +
            (inputPicture.border >> ssX)
            : nullptr,
        centrePcs.altrefBufferHighbd[2] != nullptr
            ? centrePcs.altrefBufferHighbd[2] + (inputPicture.border >> ssY) * inputPicture.vStride +
            (inputPicture.border >> ssX)
            : nullptr,
    };

    // TF STRENGTH CALCULATION (:2665-2815, the S11a carrier chain).
    {
        TfStrengthIn sin;
        sin.vqSharpnessTf = in.vqSharpnessTf;
        sin.calculateVariance = in.calculateVariance;
        sin.qp = in.qp;
        sin.enableTf = in.enableTf;
        sin.tfStrength = in.tfStrength;
        sin.isNoiseLevel = centrePcs.isNoiseLevel;
        sin.picAvgVariance = centrePcs.picAvgVariance;
        sin.sliceType = centrePcs.sliceType;
        sin.isRef = centrePcs.isRef;
        sin.idrFlag = centrePcs.idrFlag;
        sin.temporalLayerIndex = centrePcs.temporalLayerIndex;
        sin.hierarchicalLevels = centrePcs.hierarchicalLevels;
        sin.filtToUnfiltDiff = centrePcs.filtToUnfiltDiff;
        sin.frameUpdateType = in.frameUpdateType;
        std::int32_t nDecayFp10 = 0;
        tfStrengthCalculation(meCtx, sin, in.noiseLevelsLog1pFp16, &nDecayFp10);
    }

    for (std::uint32_t blkRow = yB64StartIdx; blkRow < yB64EndIdx; blkRow++) {
        for (std::uint32_t blkCol = xB64StartIdx; blkCol < xB64EndIdx; blkCol++) {
            const int blkYSrcOffset =
                static_cast<int>(blkCol * kTfBw) + static_cast<int>(blkRow * kTfBh) * static_cast<int>(stride[0]);
            const int blkChSrcOffset = static_cast<int>(blkCol * blkWidthCh) +
                static_cast<int>(blkRow * blkHeightCh) * static_cast<int>(stride[1]);

            // reset accumulator and count
            std::memset(accumulator, 0, kBlkPels * kMaxPlanes * sizeof(accumulator[0]));
            std::memset(counter, 0, kBlkPels * kMaxPlanes * sizeof(counter[0]));

            const std::uint8_t* srcCenterPtr[kMaxPlanes] = {nullptr, nullptr, nullptr};
            std::uint16_t* altrefBufferHighbdPtr[kMaxPlanes] = {nullptr, nullptr, nullptr};
            // Prep 8bit source if 8bit content or using 8bit for subpel
            if (!isHighbd || meCtx.ctrls.use8bitSubpel) {
                srcCenterPtr[0] = srcCenterPtrStart[0] + blkYSrcOffset;
                if (meCtx.tfChroma) {
                    srcCenterPtr[1] = srcCenterPtrStart[1] + blkChSrcOffset;
                    srcCenterPtr[2] = srcCenterPtrStart[2] + blkChSrcOffset;
                }
            }

            if (isHighbd) {
                altrefBufferHighbdPtr[0] = altrefBufferHighbdStart[0] + blkYSrcOffset;
                if (meCtx.tfChroma) {
                    altrefBufferHighbdPtr[1] = altrefBufferHighbdStart[1] + blkChSrcOffset;
                    altrefBufferHighbdPtr[2] = altrefBufferHighbdStart[2] + blkChSrcOffset;
                }
            }

            if (!isHighbd) {
                applyFilteringCentral(meCtx.tfChroma != 0, srcCenterPtr, accum, count, kTfBw, kTfBh, ssX, ssY,
                                      static_cast<std::uint16_t>(stride[0]));
            } else {
                applyFilteringCentralHbd(meCtx.tfChroma != 0,
                                         reinterpret_cast<const std::uint16_t* const*>(altrefBufferHighbdPtr), accum,
                                         count, kTfBw, kTfBh, ssX, ssY, static_cast<std::uint16_t>(stride[0]));
            }

            // 1st segment: past pics - from closest to farthest
            // 2nd segment: current pic
            // 3rd segment: future pics - from closest to farthest

            const int startFrameIndex[3] = {0, centrePcs.pastAltrefNframes,
                                            static_cast<int>(centrePcs.pastAltrefNframes) + 1};

            const int endFrameIndex[3] = {static_cast<int>(centrePcs.pastAltrefNframes) - 1,
                                          centrePcs.pastAltrefNframes,
                                          static_cast<int>(centrePcs.pastAltrefNframes + centrePcs.futureAltrefNframes)};

            for (int segmentIdx = 0; segmentIdx < 3; segmentIdx++) {
                for (int frameIndex = startFrameIndex[segmentIdx];
                     frameIndex <= endFrameIndex[segmentIdx];
                     frameIndex = frameIndex + static_cast<int>(meCtx.ctrls.refFrameFactor)) {
                    // Use ahd-error to central/avg to identify/skip outlier ref-frame(s)
                    if (frameIndex != in.indexCenter) {
                        const std::uint32_t lowAhdErr =
                            static_cast<std::uint32_t>(centrePcs.alignedWidth) * centrePcs.alignedHeight;
                        const std::uint8_t th = (centrePcs.sliceType == 1 /*I_SLICE*/) ? 20 : 40;
                        if (in.pcsList[frameIndex].tfAhdErrorToCentral > lowAhdErr &&
                            ((int)((static_cast<int>(in.pcsList[frameIndex].tfAhdErrorToCentral) -
                                    static_cast<int>(centrePcs.tfAvgAhdError)) *
                                   100)) >
                                (th * static_cast<int>(centrePcs.tfAvgAhdError))) {
                            continue;
                        }

                        std::uint32_t brightChangeRegionCnt = 0;
                        for (std::uint32_t regionInPictureWidthIndex = 0;
                             regionInPictureWidthIndex < in.regionsPerWidth;
                             regionInPictureWidthIndex++) {  // loop over horizontal regions
                            for (std::uint32_t regionInPictureHeightIndex = 0;
                                 regionInPictureHeightIndex < in.regionsPerHeight;
                                 regionInPictureHeightIndex++) {  // loop over vertical regions

                                if (std::abs(static_cast<int>(in.pcsList[frameIndex].averageIntensityPerRegion
                                                                  [regionInPictureWidthIndex]
                                                                  [regionInPictureHeightIndex]) -
                                             static_cast<int>(centrePcs.averageIntensityPerRegion
                                                                  [regionInPictureWidthIndex]
                                                                  [regionInPictureHeightIndex])) > 2 &&
                                    in.pcsList[frameIndex].avgLuma != centrePcs.tfAvgLuma) {
                                    brightChangeRegionCnt++;
                                }
                            }
                        }
                        if (brightChangeRegionCnt >=
                            ((14 * in.regionsPerWidth * in.regionsPerHeight) / 16)) {
                            continue;
                        }
                    }
                    // ------------
                    // Step 1: motion estimation + compensation
                    // ------------
                    meCtx.tfFrameIndex = frameIndex;
                    meCtx.tfIndexCenter = in.indexCenter;
                    if (frameIndex != in.indexCenter) {
                        // [PARKED WALL: create_me_context_and_picture_control
                        // + the me_ds_ref_array plumbing + the tf_*_th sets
                        // + set_hme_search_params_mctf(ctx, 0) +
                        // svt_aom_motion_estimation_b64,
                        // temporal_filtering.c:2915-2948.]
                        TfMeStepCall meCall;
                        meCall.frameIndex = frameIndex;
                        meCall.blkRow = blkRow;
                        meCall.blkCol = blkCol;
                        meStep(meCtx, meCall, meStepCtx);

                        const int subpelBitDepth =
                            meCtx.ctrls.use8bitSubpel ? 8 /*EB_EIGHT_BIT*/ : encoderBitDepth;
                        if (meCtx.ctrls.usePred64x64OnlyTh &&
                            (meCtx.ctrls.usePred64x64OnlyTh == static_cast<std::uint8_t>(~0) ||
                             tfUse64x64Pred(meCtx.pBestSad32x32, meCtx.pBestSad64x64,
                                            meCtx.ctrls.usePred64x64OnlyTh) != 0)) {
                            tf64x64SubPelSearch(meCtx, in.pcsList[frameIndex], in.pcsList[frameIndex],
                                                *in.listInputPicturePtr[frameIndex], unipred, unipredCtx, predArr,
                                                pred16Arr, stridePred, srcCenterPtr, altrefBufferHighbdPtr, stride,
                                                static_cast<std::uint32_t>(blkCol) * kTfBw,
                                                static_cast<std::uint32_t>(blkRow) * kTfBh, ssX, subpelBitDepth);

                            // Perform MC using the information acquired using the ME step
                            tf64x64InterPrediction(meCtx, in.pcsList[frameIndex], in.pcsList[frameIndex],
                                                   *in.listInputPicturePtr[frameIndex], interpred, interpredCtx,
                                                   predArr, pred16Arr, static_cast<std::uint32_t>(blkCol) * kTfBw,
                                                   static_cast<std::uint32_t>(blkRow) * kTfBh, ssX, encoderBitDepth);
                            convert64x64InfoTo32x32Info(
                                meCtx.ctrls.subSamplingShift, meCtx.tf64x64MvX, meCtx.tf64x64MvY,
                                meCtx.tf32x32MvX, meCtx.tf32x32MvY, meCtx.tf32x32BlockSplitFlag,
                                &meCtx.tf16x16BlockSplitFlag[0][0], meCtx.tf32x32BlockError, predArr, pred16Arr,
                                stridePred, srcCenterPtr, altrefBufferHighbdPtr, stride, isHighbd);
                        } else {
                            // 64x64 Sub-Pel search
                            tf64x64SubPelSearch(meCtx, in.pcsList[frameIndex], in.pcsList[frameIndex],
                                                *in.listInputPicturePtr[frameIndex], unipred, unipredCtx, predArr,
                                                pred16Arr, stridePred, srcCenterPtr, altrefBufferHighbdPtr, stride,
                                                static_cast<std::uint32_t>(blkCol) * kTfBw,
                                                static_cast<std::uint32_t>(blkRow) * kTfBh, ssX, subpelBitDepth);

                            // 32x32 Sub-Pel search
                            for (int blockRow = 0; blockRow < 2; blockRow++) {
                                for (int blockCol = 0; blockCol < 2; blockCol++) {
                                    meCtx.idx32x32 = static_cast<std::uint32_t>(blockCol + (blockRow << 1));

                                    tf32x32SubPelSearch(meCtx, in.pcsList[frameIndex], in.pcsList[frameIndex],
                                                        *in.listInputPicturePtr[frameIndex], unipred, unipredCtx,
                                                        predArr, pred16Arr, stridePred, srcCenterPtr,
                                                        altrefBufferHighbdPtr, stride,
                                                        static_cast<std::uint32_t>(blkCol) * kTfBw,
                                                        static_cast<std::uint32_t>(blkRow) * kTfBh, ssX,
                                                        subpelBitDepth);
                                }
                            }

                            const std::uint64_t sum32x32BlockError = meCtx.tf32x32BlockError[0] +
                                meCtx.tf32x32BlockError[1] + meCtx.tf32x32BlockError[2] +
                                meCtx.tf32x32BlockError[3];
                            if ((meCtx.tf64x64BlockError * 14 < sum32x32BlockError * 16) &&
                                meCtx.tf64x64BlockError < (1ull << 18)) {
                                tf64x64InterPrediction(meCtx, in.pcsList[frameIndex], in.pcsList[frameIndex],
                                                       *in.listInputPicturePtr[frameIndex], interpred, interpredCtx,
                                                       predArr, pred16Arr,
                                                       static_cast<std::uint32_t>(blkCol) * kTfBw,
                                                       static_cast<std::uint32_t>(blkRow) * kTfBh, ssX,
                                                       encoderBitDepth);
                                convert64x64InfoTo32x32Info(
                                    meCtx.ctrls.subSamplingShift, meCtx.tf64x64MvX, meCtx.tf64x64MvY,
                                    meCtx.tf32x32MvX, meCtx.tf32x32MvY, meCtx.tf32x32BlockSplitFlag,
                                    &meCtx.tf16x16BlockSplitFlag[0][0], meCtx.tf32x32BlockError, predArr, pred16Arr,
                                    stridePred, srcCenterPtr, altrefBufferHighbdPtr, stride, isHighbd);
                            } else {
                                // 16x16 Sub-Pel search, and 32x32 partitioning
                                for (int blockRow = 0; blockRow < 2; blockRow++) {
                                    for (int blockCol = 0; blockCol < 2; blockCol++) {
                                        meCtx.idx32x32 = static_cast<std::uint32_t>(blockCol + (blockRow << 1));
                                        if (meCtx.tf32x32BlockError[meCtx.idx32x32] <
                                            meCtx.ctrls.predError32x32Th) {
                                            meCtx.tf32x32BlockSplitFlag[meCtx.idx32x32] = 0;
                                            std::memset(&meCtx.tf16x16BlockSplitFlag[meCtx.idx32x32][0], 0,
                                                        sizeof(meCtx.tf16x16BlockSplitFlag[meCtx.idx32x32][0]) * 4);
                                        } else {
                                            tf16x16SubPelSearch(meCtx, in.pcsList[frameIndex],
                                                                in.pcsList[frameIndex],
                                                                *in.listInputPicturePtr[frameIndex], unipred, unipredCtx,
                                                                predArr, pred16Arr, stridePred, srcCenterPtr,
                                                                altrefBufferHighbdPtr, stride,
                                                                static_cast<std::uint32_t>(blkCol) * kTfBw,
                                                                static_cast<std::uint32_t>(blkRow) * kTfBh, ssX,
                                                                subpelBitDepth);

                                            if (meCtx.ctrls.enable8x8Pred) {
                                                tf8x8SubPelSearch(meCtx, in.pcsList[frameIndex],
                                                                  in.pcsList[frameIndex],
                                                                  *in.listInputPicturePtr[frameIndex], unipred,
                                                                  unipredCtx, predArr, pred16Arr, stridePred,
                                                                  srcCenterPtr, altrefBufferHighbdPtr, stride,
                                                                  static_cast<std::uint32_t>(blkCol) * kTfBw,
                                                                  static_cast<std::uint32_t>(blkRow) * kTfBh, ssX,
                                                                  subpelBitDepth);
                                            }

                                            // Derive tf_32x32_block_split_flag
                                            deriveTf32x32BlockSplitFlag(meCtx);
                                        }
                                        // Perform MC using the information acquired using the ME step
                                        tf32x32InterPrediction(meCtx, in.pcsList[frameIndex],
                                                               in.pcsList[frameIndex],
                                                               *in.listInputPicturePtr[frameIndex], interpred,
                                                               interpredCtx, predArr, pred16Arr,
                                                               static_cast<std::uint32_t>(blkCol) * kTfBw,
                                                               static_cast<std::uint32_t>(blkRow) * kTfBh, ssX,
                                                               encoderBitDepth);
                                    }
                                }
                            }
                        }

                        for (int blockRow = 0; blockRow < 2; blockRow++) {
                            for (int blockCol = 0; blockCol < 2; blockCol++) {
                                meCtx.tfBlockCol = blockCol;
                                meCtx.tfBlockRow = blockRow;

                                applyFilteringBlockPlaneWise(meCtx, blockRow, blockCol, srcCenterPtr,
                                                             altrefBufferHighbdPtr, predArr, pred16Arr, accum,
                                                             count, stride, stridePred, kTfBw >> 1, kTfBh >> 1, ssX,
                                                             ssY, static_cast<std::uint32_t>(encoderBitDepth));
                            }
                        }
                    }
                }
            }

            // Normalize filter output to produce temporally filtered frame
            getFinalFilteredPixels(meCtx.tfChroma != 0, isHighbd, srcCenterPtrStart, altrefBufferHighbdStart, accum,
                                   count, stride, blkYSrcOffset, blkChSrcOffset, blkWidthCh, blkHeightCh);
        }
    }
}

// temporal_filtering.c:3170-3545, 1:1 (the LD variant).
void produceTemporallyFilteredPicLd(TfCtx& meCtx, const TfProduceIn& in, TfMeStepFn meStep, void* meStepCtx,
                                    TfInterpredFn interpred, void* interpredCtx, std::uint8_t* predictor,
                                    std::uint16_t* predictor16bit, std::uint32_t* accumulator,
                                    std::uint16_t* counter) {
    std::uint32_t* accum[kMaxPlanes] = {accumulator, accumulator + kBlkPels, accumulator + (kBlkPels << 1)};
    std::uint16_t* count[kMaxPlanes] = {counter, counter + kBlkPels, counter + (kBlkPels << 1)};

    const TfPcs& centrePcs = in.pcsList[in.indexCenter];
    const TfPicDesc& inputPicture = *in.listInputPicturePtr[in.indexCenter];
    const bool isHighbd = in.isHighbd;

    const std::uint8_t* predArr[kMaxPlanes] = {predictor, predictor + kBlkPels, predictor + (kBlkPels << 1)};
    const std::uint16_t* pred16Arr[kMaxPlanes] = {predictor16bit, predictor16bit + kBlkPels,
                                                  predictor16bit + (kBlkPels << 1)};
    const int encoderBitDepth = in.encoderBitDepth;

    const std::uint32_t ssX = in.ssX;
    const std::uint32_t ssY = in.ssY;
    const std::uint16_t blkWidthCh = static_cast<std::uint16_t>(kTfBw >> ssX);
    const std::uint16_t blkHeightCh = static_cast<std::uint16_t>(kTfBh >> ssY);

    const std::uint32_t blkCols = (static_cast<std::uint32_t>(inputPicture.width) + kTfBw - 1) / kTfBw;
    const std::uint32_t blkRows = (static_cast<std::uint32_t>(inputPicture.height) + kTfBh - 1) / kTfBh;

    std::uint32_t stride[kMaxPlanes] = {inputPicture.yStride, inputPicture.uStride, inputPicture.vStride};
    std::uint32_t stridePred[kMaxPlanes] = {kTfBw, blkWidthCh, blkWidthCh};
    std::uint32_t xSegIdx;
    std::uint32_t ySegIdx;
    const std::uint32_t pictureWidthInB64 = blkCols;
    const std::uint32_t pictureHeightInB64 = blkRows;
    ySegIdx = static_cast<std::uint32_t>(in.segmentIndex) / static_cast<std::uint32_t>(centrePcs.tfSegmentsColumnCount);
    xSegIdx = static_cast<std::uint32_t>(in.segmentIndex) -
        ySegIdx * static_cast<std::uint32_t>(centrePcs.tfSegmentsColumnCount);
    const std::uint32_t xB64StartIdx =
        (xSegIdx * pictureWidthInB64) / static_cast<std::uint32_t>(centrePcs.tfSegmentsColumnCount);
    const std::uint32_t xB64EndIdx =
        ((xSegIdx + 1) * pictureWidthInB64) / static_cast<std::uint32_t>(centrePcs.tfSegmentsColumnCount);
    const std::uint32_t yB64StartIdx =
        (ySegIdx * pictureHeightInB64) / static_cast<std::uint32_t>(centrePcs.tfSegmentsRowCount);
    const std::uint32_t yB64EndIdx =
        ((ySegIdx + 1) * pictureHeightInB64) / static_cast<std::uint32_t>(centrePcs.tfSegmentsRowCount);

    std::uint8_t* srcCenterPtrStart[kMaxPlanes] = {inputPicture.yBuffer, inputPicture.uBuffer, inputPicture.vBuffer};

    std::uint16_t* altrefBufferHighbdStart[kMaxPlanes] = {
        centrePcs.altrefBufferHighbd[0] != nullptr
            ? centrePcs.altrefBufferHighbd[0] +
            static_cast<std::uint32_t>(inputPicture.border) * inputPicture.yStride + inputPicture.border
            : nullptr,
        centrePcs.altrefBufferHighbd[1] != nullptr
            ? centrePcs.altrefBufferHighbd[1] + (inputPicture.border >> ssY) * inputPicture.uStride +
            (inputPicture.border >> ssX)
            : nullptr,
        centrePcs.altrefBufferHighbd[2] != nullptr
            ? centrePcs.altrefBufferHighbd[2] + (inputPicture.border >> ssY) * inputPicture.vStride +
            (inputPicture.border >> ssX)
            : nullptr,
    };

    // LD decay control: ONE value (the reference's :3241-3253).
    int decayControl;
    if (in.vqSharpnessTf && centrePcs.isNoiseLevel && in.calculateVariance &&
        centrePcs.picAvgVariance < 1000 /*VQ_PIC_AVG_VARIANCE_TH*/) {
        decayControl = 1;
    } else {
        // Hyper-parameter for filter weight adjustment.
        decayControl = 3;
        // Decrease the filter strength for low QPs
        if (in.qp <= 20 /*ALT_REF_QP_THRESH*/) {
            decayControl--;
        }
    }

    const std::uint32_t qDecayFp8 = 256;  // :3256
    const std::int32_t const0dot7Fp16 = 45875;  // 0.7
    // decay_control * (0.7 + log1p(noise_levels[PLANE_Y]))
    std::int32_t nDecayFp10 =
        (decayControl * (const0dot7Fp16 + in.noiseLevelsLog1pFp16[0])) / (static_cast<std::int32_t>(1) << 6);

    // TF STRENGTH CALCULATION (2) - the frame_update_type wall carried.
    if (in.enableTf > 1) {
        const std::uint8_t adaptiveTfShiftFactor = calculateTfShiftFactor(meCtx.tf64x64BlockError);
        const std::uint8_t kfTfShiftFactor = adaptiveTfShiftFactor + 1 > 14
            ? 14
            : static_cast<std::uint8_t>(adaptiveTfShiftFactor + 1);

        if (in.frameUpdateType == 0 /*SVT_AV1_KF_UPDATE*/ && kfTfShiftFactor == 14) {
            meCtx.tfDecayFactorFp16[0] = 0;
            meCtx.tfDecayFactorFp16[1] = 0;
            meCtx.tfDecayFactorFp16[2] = 0;
        } else if (in.frameUpdateType == 0 /*SVT_AV1_KF_UPDATE*/) {
            calculateDecayFactor(meCtx.tfDecayFactorFp16, nDecayFp10, qDecayFp8, decayControl, decayControl,
                                 const0dot7Fp16, in.noiseLevelsLog1pFp16, kfTfShiftFactor, meCtx.tfChroma != 0);
        } else {
            calculateDecayFactor(meCtx.tfDecayFactorFp16, nDecayFp10, qDecayFp8, decayControl, decayControl,
                                 const0dot7Fp16, in.noiseLevelsLog1pFp16, adaptiveTfShiftFactor,
                                 meCtx.tfChroma != 0);
        }
    } else {
        const std::uint8_t tfShiftFactor = static_cast<std::uint8_t>(10 + (4 - in.tfStrength));

        std::uint8_t kfTfShiftFactor = tfShiftFactor;
        if (in.vqSharpnessTf) {
            kfTfShiftFactor = tfShiftFactor + 1 < 14 ? static_cast<std::uint8_t>(tfShiftFactor + 1) : 14;
        }

        if (in.frameUpdateType == 0 /*SVT_AV1_KF_UPDATE*/ && kfTfShiftFactor == 14) {
            meCtx.tfDecayFactorFp16[0] = 0;
            meCtx.tfDecayFactorFp16[1] = 0;
            meCtx.tfDecayFactorFp16[2] = 0;
        } else if (in.frameUpdateType == 0 /*SVT_AV1_KF_UPDATE*/) {
            calculateDecayFactor(meCtx.tfDecayFactorFp16, nDecayFp10, qDecayFp8, decayControl, decayControl,
                                 const0dot7Fp16, in.noiseLevelsLog1pFp16, kfTfShiftFactor, meCtx.tfChroma != 0);
        } else {
            calculateDecayFactor(meCtx.tfDecayFactorFp16, nDecayFp10, qDecayFp8, decayControl, decayControl,
                                 const0dot7Fp16, in.noiseLevelsLog1pFp16, tfShiftFactor, meCtx.tfChroma != 0);
        }
    }

    for (std::uint32_t blkRow = yB64StartIdx; blkRow < yB64EndIdx; blkRow++) {
        for (std::uint32_t blkCol = xB64StartIdx; blkCol < xB64EndIdx; blkCol++) {
            const int blkYSrcOffset =
                static_cast<int>(blkCol * kTfBw) + static_cast<int>(blkRow * kTfBh) * static_cast<int>(stride[0]);
            const int blkChSrcOffset = static_cast<int>(blkCol * blkWidthCh) +
                static_cast<int>(blkRow * blkHeightCh) * static_cast<int>(stride[1]);

            // reset accumulator and count
            std::memset(accumulator, 0, kBlkPels * kMaxPlanes * sizeof(accumulator[0]));
            std::memset(counter, 0, kBlkPels * kMaxPlanes * sizeof(counter[0]));
            const std::uint8_t* srcCenterPtr[kMaxPlanes] = {nullptr, nullptr, nullptr};
            std::uint16_t* altrefBufferHighbdPtr[kMaxPlanes] = {nullptr, nullptr, nullptr};
            if (!isHighbd || meCtx.ctrls.use8bitSubpel) {
                srcCenterPtr[0] = srcCenterPtrStart[0] + blkYSrcOffset;
                if (meCtx.tfChroma) {
                    srcCenterPtr[1] = srcCenterPtrStart[1] + blkChSrcOffset;
                    srcCenterPtr[2] = srcCenterPtrStart[2] + blkChSrcOffset;
                }
            }

            if (isHighbd) {
                altrefBufferHighbdPtr[0] = altrefBufferHighbdStart[0] + blkYSrcOffset;
                if (meCtx.tfChroma) {
                    altrefBufferHighbdPtr[1] = altrefBufferHighbdStart[1] + blkChSrcOffset;
                    altrefBufferHighbdPtr[2] = altrefBufferHighbdStart[2] + blkChSrcOffset;
                }
            }

            if (!isHighbd) {
                applyFilteringCentral(meCtx.tfChroma != 0, srcCenterPtr, accum, count, kTfBw, kTfBh, ssX, ssY,
                                      static_cast<std::uint16_t>(stride[0]));
            } else {
                applyFilteringCentralHbd(meCtx.tfChroma != 0,
                                         reinterpret_cast<const std::uint16_t* const*>(altrefBufferHighbdPtr), accum,
                                         count, kTfBw, kTfBh, ssX, ssY, static_cast<std::uint16_t>(stride[0]));
            }

            // for every frame to filter
            for (int frameIndex = 0;
                 frameIndex < static_cast<int>(centrePcs.pastAltrefNframes + centrePcs.futureAltrefNframes) + 1;
                 frameIndex++) {
                // ------------
                // Step 1: motion estimation + compensation
                // ------------
                meCtx.tfFrameIndex = frameIndex;
                meCtx.tfIndexCenter = in.indexCenter;
                // if frame to process is the center frame
                if (frameIndex != in.indexCenter) {
                    // [PARKED WALL: create_me_context_and_picture_control +
                    // the num_of_list/ref_pic/layer/is_ref sets + the
                    // me_ds_ref_array plumbing, :3394-3412.]
                    TfMeStepCall meCall;
                    meCall.frameIndex = frameIndex;
                    meCall.blkRow = blkRow;
                    meCall.blkCol = blkCol;
                    meStep(meCtx, meCall, meStepCtx);
                    meCtx.tfMeExitTh = centrePcs.ctrls.meExitTh;                 // :3413
                    meCtx.tfUsePred64x64OnlyTh = centrePcs.ctrls.usePred64x64OnlyTh;
                    meCtx.tfSubpelEarlyExitTh = centrePcs.ctrls.subpelEarlyExitTh;
                    meCtx.hmeScX = 0;  // search_results[0][0].hme_sc_* = 0 (:3416-3417)
                    meCtx.hmeScY = 0;

                    meCtx.tf64x64MvX = 0;  // :3419-3420
                    meCtx.tf64x64MvY = 0;

                    tf64x64InterPrediction(meCtx, in.pcsList[frameIndex], in.pcsList[frameIndex],
                                           *in.listInputPicturePtr[frameIndex], interpred, interpredCtx, predArr,
                                           pred16Arr, static_cast<std::uint32_t>(blkCol) * kTfBw,
                                           static_cast<std::uint32_t>(blkRow) * kTfBh, ssX, encoderBitDepth);

                    meCtx.tf32x32MvX[0] = meCtx.tf64x64MvX;  // :3433-3448
                    meCtx.tf32x32MvY[0] = meCtx.tf64x64MvY;

                    meCtx.tf32x32MvX[1] = meCtx.tf64x64MvX;
                    meCtx.tf32x32MvY[1] = meCtx.tf64x64MvY;

                    meCtx.tf32x32MvX[2] = meCtx.tf64x64MvX;
                    meCtx.tf32x32MvY[2] = meCtx.tf64x64MvY;

                    meCtx.tf32x32MvX[3] = meCtx.tf64x64MvX;
                    meCtx.tf32x32MvY[3] = meCtx.tf32x32MvY[1];  // mutated: y[3] <- y[1]

                    meCtx.tf32x32BlockSplitFlag[0] = 0;  // :3445-3448
                    meCtx.tf32x32BlockSplitFlag[1] = 0;
                    meCtx.tf32x32BlockSplitFlag[2] = 0;
                    meCtx.tf32x32BlockSplitFlag[3] = 0;

                    // Update the 32x32 block-error
                    for (int blockRow = 0; blockRow < 2; blockRow++) {
                        for (int blockCol = 0; blockCol < 2; blockCol++) {
                            const std::uint32_t bsize = 32;
                            std::uint64_t distortion;
                            meCtx.idx32x32 = static_cast<std::uint32_t>(blockCol + (blockRow << 1));

                            if (!isHighbd) {
                                const std::uint8_t* predYPtr = predArr[0] + bsize * blockRow * stridePred[0] +
                                    bsize * blockCol;
                                const std::uint8_t* srcYPtr = srcCenterPtr[0] + bsize * blockRow * stride[0] +
                                    bsize * blockCol;

                                const TfVarianceFn vf = meCtx.ctrls.subSamplingShift
                                    ? kTfMefnVf[kVar32x16]
                                    : kTfMefnVf[kVar32x32];
                                std::uint32_t sse;
                                distortion = static_cast<std::uint64_t>(
                                    vf(predYPtr, static_cast<int>(stridePred[0] << meCtx.ctrls.subSamplingShift),
                                       srcYPtr, static_cast<int>(stride[0] << meCtx.ctrls.subSamplingShift), &sse))
                                    << meCtx.ctrls.subSamplingShift;
                            } else {
                                const std::uint16_t* predYPtr = pred16Arr[0] + bsize * blockRow * stridePred[0] +
                                    bsize * blockCol;
                                const std::uint16_t* srcYPtr = altrefBufferHighbdPtr[0] +
                                    bsize * blockRow * stride[0] + bsize * blockCol;
                                const TfVarianceFn16 vf = meCtx.ctrls.subSamplingShift
                                    ? kTfMefnVfHbd10[kVar32x16]
                                    : kTfMefnVfHbd10[kVar32x32];

                                std::uint32_t sse;

                                distortion = static_cast<std::uint64_t>(
                                    vf(predYPtr, static_cast<int>(stridePred[0] << meCtx.ctrls.subSamplingShift),
                                       srcYPtr, static_cast<int>(stride[0] << meCtx.ctrls.subSamplingShift), &sse))
                                    << meCtx.ctrls.subSamplingShift;
                            }
                            meCtx.tf32x32BlockError[meCtx.idx32x32] = distortion;
                        }
                    }

                    for (int blockRow = 0; blockRow < 2; blockRow++) {
                        for (int blockCol = 0; blockCol < 2; blockCol++) {
                            meCtx.tfBlockCol = blockCol;
                            meCtx.tfBlockRow = blockRow;

                            applyFilteringBlockPlaneWise(meCtx, blockRow, blockCol, srcCenterPtr,
                                                         altrefBufferHighbdPtr, predArr, pred16Arr, accum, count,
                                                         stride, stridePred, kTfBw >> 1, kTfBh >> 1, ssX, ssY,
                                                         static_cast<std::uint32_t>(encoderBitDepth));
                        }
                    }
                }
            }

            // Normalize filter output to produce temporally filtered frame
            getFinalFilteredPixels(meCtx.tfChroma != 0, isHighbd, srcCenterPtrStart, altrefBufferHighbdStart, accum,
                                   count, stride, blkYSrcOffset, blkChSrcOffset, blkWidthCh, blkHeightCh);
        }
    }
}

// temporal_filtering.c:3735-3774, 1:1 (the scs/pa-ref walls threaded).
void padAndDecimateFilteredPic(const TfPcs& centrePcs, TfPicDesc& inputPic, std::uint32_t padRight,
                               std::uint32_t padBottom, TfPicDesc& quarterPic, TfPicDesc& sixteenthPic) {
    // Refine the non-8 padding
    if (((inputPic.width - padRight) % 8 != 0) || ((inputPic.height - padBottom) % 8 != 0)) {
        padToMinBlkSizeDimensions(inputPic.yBuffer, inputPic.yStride, inputPic.uBuffer, inputPic.uStride,
                                  inputPic.vBuffer, inputPic.vStride, nullptr, nullptr, nullptr, inputPic.width,
                                  inputPic.height, padRight, padBottom, false, ColorFormat::Yuv420);
    }

    // Generate padding first, then copy
    generatePadding(inputPic.yBuffer, inputPic.yStride, inputPic.width, inputPic.height, inputPic.border,
                    inputPic.border);
    // Padding chroma after altref
    if (centrePcs.ctrls.chromaLvl) {
        generatePadding(inputPic.uBuffer, inputPic.uStride, inputPic.width >> 1, inputPic.height >> 1,
                        inputPic.border >> 1, inputPic.border >> 1);
        generatePadding(inputPic.vBuffer, inputPic.vStride, inputPic.width >> 1, inputPic.height >> 1,
                        inputPic.border >> 1, inputPic.border >> 1);
    }

    // 1/4 & 1/16 input picture downsampling
    downsampleFilteringInputPicture(
        inputPic.yBuffer, inputPic.yStride, inputPic.width, inputPic.height, quarterPic.yBuffer,
        quarterPic.yStride, quarterPic.width, quarterPic.height, quarterPic.border, sixteenthPic.yBuffer,
        sixteenthPic.yStride, sixteenthPic.width, sixteenthPic.height, sixteenthPic.border,
        centrePcs.enableHmeFlag, centrePcs.tfEnableHmeFlag, centrePcs.enableHmeLevel1Flag,
        centrePcs.tfEnableHmeLevel1Flag, centrePcs.enableHmeLevel0Flag, centrePcs.tfEnableHmeLevel0Flag);
}

// C_DEFAULT/picture_operators_c.c:323-329 svt_av1_copy_wxh_8bit_c CARRY
// (l9 cannot link the landed l6 copy - the SYM1 dup precedent). Returns
// the copied byte count for the test's poison discipline.
std::uint32_t copyWxh8bit(const std::uint8_t* src, std::uint32_t srcStride, std::uint8_t* dst,
                          std::uint32_t dstStride, std::uint32_t height, std::uint32_t width) {
    std::uint32_t copied = 0;
    for (std::uint32_t j = 0; j < height; j++) {
        std::memcpy(dst + j * dstStride, src + j * srcStride, width);
        copied += width;
    }
    return copied;
}

// temporal_filtering.c:3776-3858, 1:1 (the ctor wall parked: savedPic is
// caller-provided). ss_x = (cf == EB_YUV444 ? 0 : 1), ss_y = (cf >=
// EB_YUV422 ? 0 : 1) - EB_YUV400=0, 420=1, 422=2, 444=3.
void saveSrcPicBuffers(const TfPicDesc& srcPic, TfPicDesc& savedPic, const TfPicDesc& enhancedPic, bool is16bit,
                       std::uint32_t colorFormat) {
    const std::uint8_t ssX = (colorFormat == 3 /*EB_YUV444*/) ? 0 : 1;
    const std::uint8_t ssY = (colorFormat >= 2 /*EB_YUV422*/) ? 0 : 1;

    // Copy the picture data
    // Y
    const std::uint32_t heightY = srcPic.height;
    const std::uint32_t widthY = srcPic.width;
    copyWxh8bit(srcPic.yBuffer, srcPic.yStride, savedPic.yBuffer, savedPic.yStride, heightY, widthY);

    const std::uint32_t heightUv = heightY >> ssY;
    const std::uint32_t widthUv = widthY >> ssX;
    // U
    copyWxh8bit(srcPic.uBuffer, srcPic.uStride, savedPic.uBuffer, savedPic.uStride, heightUv, widthUv);

    // V
    copyWxh8bit(srcPic.vBuffer, srcPic.vStride, savedPic.vBuffer, savedPic.vStride, heightUv, widthUv);

    // if highbd, copy bit inc buffers
    if (is16bit) {
        // Y
        packunpack::unpackCompressed10bit(enhancedPic.yBufferBitInc, enhancedPic.yStrideBitInc / 4, savedPic.yBufferBitInc,
                              savedPic.yStrideBitInc, widthY, heightY);

        // U
        packunpack::unpackCompressed10bit(enhancedPic.uBufferBitInc, enhancedPic.uStrideBitInc / 4, savedPic.uBufferBitInc,
                              savedPic.uStrideBitInc, widthUv, heightUv);

        // V
        packunpack::unpackCompressed10bit(enhancedPic.vBufferBitInc, enhancedPic.vStrideBitInc / 4, savedPic.vBufferBitInc,
                              savedPic.vStrideBitInc, widthUv, heightUv);
    }
}

// temporal_filtering.c:3860-3906, 1:1 (the luma-only twin; the ctor wall
// parked: savedPic is caller-provided).
void saveYSrcPicBuffers(const TfPicDesc& srcPic, TfPicDesc& savedPic, const TfPicDesc& enhancedPic, bool is16bit,
                        std::uint32_t colorFormat) {
    (void)colorFormat;  // the reference derives ss_* but never uses them here
    // Copy the picture data
    // Y
    const std::uint32_t heightY = srcPic.height;
    const std::uint32_t widthY = srcPic.width;
    copyWxh8bit(srcPic.yBuffer, srcPic.yStride, savedPic.yBuffer, savedPic.yStride, heightY, widthY);

    // if highbd, copy bit inc buffers
    if (is16bit) {
        // Y
        packunpack::unpackCompressed10bit(enhancedPic.yBufferBitInc, enhancedPic.yStrideBitInc / 4, savedPic.yBufferBitInc,
                              savedPic.yStrideBitInc, widthY, heightY);
    }
}

// temporal_filtering.c:2102-2197, 1:1.
void tf64x64InterPrediction(TfCtx& meCtx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                            TfInterpredFn interpred, void* interpredCtx, const std::uint8_t* const* pred,
                            const std::uint16_t* const* pred16bit, std::uint32_t sbOriginX,
                            std::uint32_t sbOriginY, std::uint32_t ssX, int encoderBitDepth) {
    const bool isHighbd = (((encoderBitDepth + 7) >> 3) != 1);
    TfPicDesc prediction;
    tfBuildPredictionDesc(prediction, pred, pred16bit, isHighbd, ssX);
    TfPicDesc reference;
    if (isHighbd) {
        tfBuildReferenceDescHbd(reference, pcsRef, picRef, ssX);
    }

    std::uint16_t localOriginX = 0;
    std::uint16_t localOriginY = 0;
    std::uint16_t puOriginX = static_cast<std::uint16_t>(sbOriginX + localOriginX);
    std::uint16_t puOriginY = static_cast<std::uint16_t>(sbOriginY + localOriginY);
    const std::int32_t mirow = puOriginY >> 2;
    const std::int32_t micol = puOriginX >> 2;

    const TfBlkEdges blkEdges = tfBuildBlkEdges(pcs, mirow, micol, 16, 16);

    // Perform final pass using the 1/8 MV
    // AV1 MVs are always in 1/8th pel precision.
    TfInterpredCall call;
    call.mvX = meCtx.tf64x64MvX;
    call.mvY = meCtx.tf64x64MvY;
    call.interpFilters = tfMakeInterpFilters(kTfMultitapSharp, kTfMultitapSharp);
    call.bsizeGeom = 0;  // BLOCK_64X64
    call.puOriginX = puOriginX;
    call.puOriginY = puOriginY;
    call.localOriginX = localOriginX;
    call.localOriginY = localOriginY;
    call.tfChroma = meCtx.tfChroma != 0;
    call.encoderBitDepth = static_cast<std::uint8_t>(encoderBitDepth);
    call.isHighbd = isHighbd;
    call.blkEdges = &blkEdges;
    call.picRef = !isHighbd ? &picRef : &reference;
    call.prediction = &prediction;
    interpred(call, interpredCtx);
}

// temporal_filtering.c:2199-2424, 1:1.
void tf32x32InterPrediction(TfCtx& meCtx, const TfPcs& pcs, TfPcs pcsRef, const TfPicDesc& picRef,
                            TfInterpredFn interpred, void* interpredCtx, const std::uint8_t* const* pred,
                            const std::uint16_t* const* pred16bit, std::uint32_t sbOriginX,
                            std::uint32_t sbOriginY, std::uint32_t ssX, int encoderBitDepth) {
    const bool isHighbd = (((encoderBitDepth + 7) >> 3) != 1);
    TfPicDesc prediction;
    tfBuildPredictionDesc(prediction, pred, pred16bit, isHighbd, ssX);
    TfPicDesc reference;
    if (isHighbd) {
        tfBuildReferenceDescHbd(reference, pcsRef, picRef, ssX);
    }

    std::uint32_t idx32x32 = meCtx.idx32x32;
    if (meCtx.tf32x32BlockSplitFlag[idx32x32]) {
        for (std::uint32_t idx16x16 = 0; idx16x16 < 4; idx16x16++) {
            if (meCtx.tf16x16BlockSplitFlag[idx32x32][idx16x16]) {
                std::uint32_t bsize = 8;

                for (std::uint32_t idx8x8 = 0; idx8x8 < 4; idx8x8++) {
                    std::uint32_t puIndex = idx32x32ToIdx8x8[idx32x32][idx16x16][idx8x8];

                    std::uint32_t idxY = subblockXy8x8[puIndex][0];
                    std::uint32_t idxX = subblockXy8x8[puIndex][1];
                    std::uint16_t localOriginX = static_cast<std::uint16_t>(idxX * bsize);
                    std::uint16_t localOriginY = static_cast<std::uint16_t>(idxY * bsize);
                    std::uint16_t puOriginX = static_cast<std::uint16_t>(sbOriginX + localOriginX);
                    std::uint16_t puOriginY = static_cast<std::uint16_t>(sbOriginY + localOriginY);
                    const std::int32_t mirow = puOriginY >> 2;
                    const std::int32_t micol = puOriginX >> 2;

                    const TfBlkEdges blkEdges = tfBuildBlkEdges(pcs, mirow, micol, 2, 2);
                    TfInterpredCall call;
                    call.mvX = meCtx.tf8x8MvX[idx32x32 * 16 + 4 * idx16x16 + idx8x8];
                    call.mvY = meCtx.tf8x8MvY[idx32x32 * 16 + 4 * idx16x16 + idx8x8];
                    call.interpFilters = tfMakeInterpFilters(kTfMultitapSharp, kTfMultitapSharp);
                    call.bsizeGeom = 1;  // BLOCK_8X8
                    call.puOriginX = puOriginX;
                    call.puOriginY = puOriginY;
                    call.localOriginX = localOriginX;
                    call.localOriginY = localOriginY;
                    call.tfChroma = meCtx.tfChroma != 0;
                    call.encoderBitDepth = static_cast<std::uint8_t>(encoderBitDepth);
                    call.isHighbd = isHighbd;
                    call.blkEdges = &blkEdges;
                    call.picRef = !isHighbd ? &picRef : &reference;
                    call.prediction = &prediction;
                    interpred(call, interpredCtx);
                }
            } else {
                std::uint32_t bsize = 16;
                std::uint32_t puIndex = idx32x32ToIdx16x16[idx32x32][idx16x16];

                std::uint32_t idxY = subblockXy16x16[puIndex][0];
                std::uint32_t idxX = subblockXy16x16[puIndex][1];
                std::uint16_t localOriginX = static_cast<std::uint16_t>(idxX * bsize);
                std::uint16_t localOriginY = static_cast<std::uint16_t>(idxY * bsize);
                std::uint16_t puOriginX = static_cast<std::uint16_t>(sbOriginX + localOriginX);
                std::uint16_t puOriginY = static_cast<std::uint16_t>(sbOriginY + localOriginY);
                const std::int32_t mirow = puOriginY >> 2;
                const std::int32_t micol = puOriginX >> 2;

                const TfBlkEdges blkEdges = tfBuildBlkEdges(pcs, mirow, micol, 4, 4);
                TfInterpredCall call;
                call.mvX = meCtx.tf16x16MvX[idx32x32 * 4 + idx16x16];
                call.mvY = meCtx.tf16x16MvY[idx32x32 * 4 + idx16x16];
                call.interpFilters = tfMakeInterpFilters(kTfMultitapSharp, kTfMultitapSharp);
                call.bsizeGeom = 2;  // BLOCK_16X16
                call.puOriginX = puOriginX;
                call.puOriginY = puOriginY;
                call.localOriginX = localOriginX;
                call.localOriginY = localOriginY;
                call.tfChroma = meCtx.tfChroma != 0;
                call.encoderBitDepth = static_cast<std::uint8_t>(encoderBitDepth);
                call.isHighbd = isHighbd;
                call.blkEdges = &blkEdges;
                call.picRef = !isHighbd ? &picRef : &reference;
                call.prediction = &prediction;
                interpred(call, interpredCtx);
            }
        }
    } else {
        std::uint32_t bsize = 32;

        std::uint32_t idxX = idx32x32 & 0x1;
        std::uint32_t idxY = idx32x32 >> 1;

        std::uint16_t localOriginX = static_cast<std::uint16_t>(idxX * bsize);
        std::uint16_t localOriginY = static_cast<std::uint16_t>(idxY * bsize);
        std::uint16_t puOriginX = static_cast<std::uint16_t>(sbOriginX + localOriginX);
        std::uint16_t puOriginY = static_cast<std::uint16_t>(sbOriginY + localOriginY);
        const std::int32_t mirow = puOriginY >> 2;
        const std::int32_t micol = puOriginX >> 2;

        const TfBlkEdges blkEdges = tfBuildBlkEdges(pcs, mirow, micol, 8, 8);

        TfInterpredCall call;
        call.mvX = meCtx.tf32x32MvX[idx32x32];
        call.mvY = meCtx.tf32x32MvY[idx32x32];
        call.interpFilters = tfMakeInterpFilters(kTfMultitapSharp, kTfMultitapSharp);
        call.bsizeGeom = 3;  // BLOCK_32X32
        call.puOriginX = puOriginX;
        call.puOriginY = puOriginY;
        call.localOriginX = localOriginX;
        call.localOriginY = localOriginY;
        call.tfChroma = meCtx.tfChroma != 0;
        call.encoderBitDepth = static_cast<std::uint8_t>(encoderBitDepth);
        call.isHighbd = isHighbd;
        call.blkEdges = &blkEdges;
        call.picRef = !isHighbd ? &picRef : &reference;
        call.prediction = &prediction;
        interpred(call, interpredCtx);
    }
}

std::uint32_t variance16x16TwoBuf(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                                  std::uint32_t* sse) {
    int sum;
    varianceCore(a, aStride, b, bStride, 16, 16, sse, &sum);
    const std::int64_t var = static_cast<std::int64_t>(*sse) - (static_cast<std::int64_t>(sum) * sum) / (16 * 16);
    return (var >= 0) ? static_cast<std::uint32_t>(var) : 0;
}

std::uint32_t variance8x8TwoBuf(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                                std::uint32_t* sse) {
    int sum;
    varianceCore(a, aStride, b, bStride, 8, 8, sse, &sum);
    const std::int64_t var = static_cast<std::int64_t>(*sse) - (static_cast<std::int64_t>(sum) * sum) / (8 * 8);
    return (var >= 0) ? static_cast<std::uint32_t>(var) : 0;
}

// temporal_filtering.c:1431-1529, 1:1.
void checkPosition(TfCtx& meCtx, TfSubpelSearchParams* tfSpParam, TfUnipredFn unipred, void* unipredCtx,
                   const TfBlkEdges& blkEdges, const TfPicDesc* picRef, const TfPicDesc* prediction,
                   const std::uint8_t* const* pred, const std::uint16_t* const* pred16bit,
                   const std::uint32_t* stridePred, const std::uint8_t* const* src,
                   const std::uint16_t* const* src16bit, const std::uint32_t* strideSrc, std::uint64_t* bestDist,
                   std::int16_t* bestMvX, std::int16_t* bestMvY) {
    if (tfSpParam->subpelPelMode >= 2 && tfSpParam->xd != 0 && tfSpParam->yd != 0) {
        return;
    }

    // If the best distortion is already 0, the new point cannot beat it, so
    // no need to test
    if (*bestDist == 0) {
        return;
    }

    // If previously checked position is good enough then quit
    if (meCtx.tfSubpelEarlyExitTh) {
        std::uint64_t dist = *bestDist;
        if (dist < ((static_cast<std::uint64_t>(tfSpParam->bsize) * tfSpParam->bsize) * meCtx.tfSubpelEarlyExitTh)
                << tfSpParam->isHighbd) {
            return;
        }
    }

    TfUnipredCall call;
    call.sp = tfSpParam;
    call.mvX = static_cast<std::int16_t>(tfSpParam->mvX + tfSpParam->xd);
    call.mvY = static_cast<std::int16_t>(tfSpParam->mvY + tfSpParam->yd);
    call.subsamplingClip =
        (tfSpParam->xd == 0 && tfSpParam->yd == 0) ? tfSpParam->subsamplingShift : 0;
    call.mbToTopEdge = blkEdges.mbToTopEdge;
    call.mbToBottomEdge = blkEdges.mbToBottomEdge;
    call.mbToLeftEdge = blkEdges.mbToLeftEdge;
    call.mbToRightEdge = blkEdges.mbToRightEdge;
    call.picRef = picRef;
    call.prediction = prediction;
    unipred(call, unipredCtx);

    TfVarGeom varGeom = kVar64x64;
    switch (tfSpParam->bsize) {
    case 64:
        varGeom = tfSpParam->subsamplingShift ? kVar64x32 : kVar64x64;
        break;
    case 32:
        varGeom = tfSpParam->subsamplingShift ? kVar32x16 : kVar32x32;
        break;
    case 16:
        varGeom = tfSpParam->subsamplingShift ? kVar16x8 : kVar16x16;
        break;
    case 8:
        varGeom = tfSpParam->subsamplingShift ? kVar8x4 : kVar8x8;
        break;
    default:
        varGeom = kVar64x64;  // the reference's assert(0) branch - unreachable
        break;
    }
    std::uint64_t distortion;
    if (!tfSpParam->isHighbd) {
        const std::uint8_t* predYPtr =
            pred[0] + static_cast<std::size_t>(tfSpParam->bsize) * tfSpParam->idxY * stridePred[0] +
            static_cast<std::size_t>(tfSpParam->bsize) * tfSpParam->idxX;
        const std::uint8_t* srcYPtr =
            src[0] + static_cast<std::size_t>(tfSpParam->bsize) * tfSpParam->idxY * strideSrc[0] +
            static_cast<std::size_t>(tfSpParam->bsize) * tfSpParam->idxX;
        std::uint32_t sse;
        distortion = static_cast<std::uint64_t>(kTfMefnVf[varGeom](
            predYPtr, static_cast<int>(stridePred[0] << tfSpParam->subsamplingShift), srcYPtr,
            static_cast<int>(strideSrc[0] << tfSpParam->subsamplingShift), &sse))
            << tfSpParam->subsamplingShift;
    } else {
        const std::uint16_t* predYPtr =
            pred16bit[0] + static_cast<std::size_t>(tfSpParam->bsize) * tfSpParam->idxY * stridePred[0] +
            static_cast<std::size_t>(tfSpParam->bsize) * tfSpParam->idxX;
        const std::uint16_t* srcYPtr =
            src16bit[0] + static_cast<std::size_t>(tfSpParam->bsize) * tfSpParam->idxY * strideSrc[0] +
            static_cast<std::size_t>(tfSpParam->bsize) * tfSpParam->idxX;
        std::uint32_t sse;
        distortion = static_cast<std::uint64_t>(kTfMefnVfHbd10[varGeom](
            predYPtr, static_cast<int>(stridePred[0] << tfSpParam->subsamplingShift), srcYPtr,
            static_cast<int>(strideSrc[0] << tfSpParam->subsamplingShift), &sse))
            << tfSpParam->subsamplingShift;
    }

    // If the new point is better than the old, update MV and distortion
    if (distortion < *bestDist) {
        *bestDist = distortion;
        *bestMvX = call.mvX;
        *bestMvY = call.mvY;
    }
}

// temporal_filtering.c:3589-3619, 1:1. EDGE_THRESHOLD 50 / SMOOTH_THRESHOLD
// 16 / SQRT_PI_BY_2_FP16 82137 (temporal_filtering.h:19-21).
std::int32_t estimateNoiseHighbdFp16(const std::uint16_t* src, int width, int height, int stride, int bd) {
    std::int64_t sum = 0;
    std::int64_t num = 0;

    for (int i = 1; i < height - 1; ++i) {
        for (int j = 1; j < width - 1; ++j) {
            const int k = i * stride + j;
            // Sobel gradients
            const int gX = (src[k - stride - 1] - src[k - stride + 1]) +
                (src[k + stride - 1] - src[k + stride + 1]) + 2 * (src[k - 1] - src[k + 1]);
            const int gY = (src[k - stride - 1] - src[k + stride - 1]) +
                (src[k - stride + 1] - src[k + stride + 1]) + 2 * (src[k - stride] - src[k + stride]);
            const int ga = tfRoundPowerOfTwo(std::abs(gX) + std::abs(gY), bd - 8);
            if (ga < 50 /*EDGE_THRESHOLD*/) {  // Do not consider edge pixels to estimate the noise
                // Find Laplacian
                const int v = 4 * src[k] -
                    2 * (src[k - 1] + src[k + 1] + src[k - stride] + src[k + stride]) +
                    (src[k - stride - 1] + src[k - stride + 1] + src[k + stride - 1] + src[k + stride + 1]);
                sum += tfRoundPowerOfTwo(std::abs(v), bd - 8);
                ++num;
            }
        }
    }
    // If very few smooth pels, return -1 since the estimate is unreliable
    if (num < 16 /*SMOOTH_THRESHOLD*/) {
        return -65536 /*-1:fp16*/;
    }

    return static_cast<std::int32_t>((sum * 82137 /*SQRT_PI_BY_2_FP16*/) / (6 * num));
}


// temporal_filtering.c:152-202, 1:1 (the MeContext fields read through the
// TfCtx carrier; INT_MAX = 2147483647, limits.h).
void deriveTf32x32BlockSplitFlag(TfCtx& meCtx) {
    int subblockErrors[4];
    std::uint32_t idx32x32 = meCtx.idx32x32;
    int blockError = static_cast<int>(meCtx.tf32x32BlockError[idx32x32]);

    // `block_error` is initialized as INT_MAX and will be overwritten after
    // motion search with reference frame, therefore INT_MAX can ONLY be
    // accessed by to-filter frame. (reference :157-159)
    if (blockError == INT_MAX) {
        meCtx.tf32x32BlockSplitFlag[idx32x32] = 0;
        std::memset(&meCtx.tf16x16BlockSplitFlag[idx32x32][0], 0,
                    sizeof(meCtx.tf16x16BlockSplitFlag[idx32x32][0]) * 4);
        return;
    }

    int minSubblockError = INT_MAX;
    int maxSubblockError = INT_MIN;
    int sumSubblockError = 0;
    for (int i = 0; i < 4; ++i) {
        subblockErrors[i] = static_cast<int>(meCtx.tf16x16BlockError[idx32x32 * 4 + i]);

        if (meCtx.ctrls.enable8x8Pred) {
            // check 8x8
            int error8x8 = 0;
            for (int idx8x8 = 0; idx8x8 < 4; ++idx8x8) {
                error8x8 += static_cast<int>(meCtx.tf8x8BlockError[idx32x32 * 16 + 4 * i + idx8x8]);
            }

            // Determine if 16x16 should be split into 8x8
            if (subblockErrors[i] * 8 < error8x8 * 16) {  // No split.
                meCtx.tf16x16BlockSplitFlag[idx32x32][i] = 0;
            } else {  // Do split.
                meCtx.tf16x16BlockSplitFlag[idx32x32][i] = 1;
                meCtx.tf16x16BlockError[idx32x32 * 4 + i] = static_cast<std::uint64_t>(error8x8);
                subblockErrors[i] = error8x8;
            }
        } else {
            meCtx.tf16x16BlockSplitFlag[idx32x32][i] = 0;
        }

        sumSubblockError += subblockErrors[i];
        minSubblockError = tfAomMinInt(minSubblockError, subblockErrors[i]);
        maxSubblockError = tfAomMaxInt(maxSubblockError, subblockErrors[i]);
    }
    if (blockError * 14 < sumSubblockError * 16) {  // No split.
        meCtx.tf32x32BlockSplitFlag[idx32x32] = 0;
    } else {  // Do split.
        meCtx.tf32x32BlockSplitFlag[idx32x32] = 1;
    }
}


// temporal_filtering.c:1536-1658, 1:1.
void tfSubpelSearch(TfCtx& meCtx, TfSubpelSearchParams* tfSpParam, TfUnipredFn unipred, void* unipredCtx,
                    const TfBlkEdges& blkEdges, const TfPicDesc* picRef, const TfPicDesc* prediction,
                    const std::uint8_t* const* pred, const std::uint16_t* const* pred16bit,
                    const std::uint32_t* stridePred, const std::uint8_t* const* src,
                    const std::uint16_t* const* src16bit, const std::uint32_t* strideSrc, std::uint64_t* bestDist,
                    std::int16_t* bestMvX, std::int16_t* bestMvY) {
    // Check centre position
    tfSpParam->subpelPelMode = meCtx.ctrls.halfPelMode;
    tfSpParam->mvX = *bestMvX;
    tfSpParam->mvY = *bestMvY;
    tfSpParam->xd = 0;
    tfSpParam->yd = 0;
    checkPosition(meCtx, tfSpParam, unipred, unipredCtx, blkEdges, picRef, prediction, pred, pred16bit, stridePred,
                  src, src16bit, strideSrc, bestDist, bestMvX, bestMvY);

    // Perform 1/2 Pel MV Refinement
    if (meCtx.ctrls.halfPelMode) {
        tfSpParam->subpelPelMode = meCtx.ctrls.halfPelMode;
        tfSpParam->mvX = *bestMvX;
        tfSpParam->mvY = *bestMvY;
        for (signed short i = -4; i <= 4; i = static_cast<signed short>(i + 4)) {
            for (signed short j = -4; j <= 4; j = static_cast<signed short>(j + 4)) {
                if (i == 0 && j == 0) {  // point already searched
                    continue;
                }

                tfSpParam->xd = i;
                tfSpParam->yd = j;
                checkPosition(meCtx, tfSpParam, unipred, unipredCtx, blkEdges, picRef, prediction, pred, pred16bit,
                              stridePred, src, src16bit, strideSrc, bestDist, bestMvX, bestMvY);
            }
        }
    }

    // Perform 1/4 Pel MV Refinement
    if (meCtx.ctrls.quarterPelMode) {
        tfSpParam->subpelPelMode = meCtx.ctrls.quarterPelMode;
        tfSpParam->mvX = *bestMvX;
        tfSpParam->mvY = *bestMvY;
        for (signed short i = -2; i <= 2; i = static_cast<signed short>(i + 2)) {
            for (signed short j = -2; j <= 2; j = static_cast<signed short>(j + 2)) {
                if (i == 0 && j == 0) {  // point already searched
                    continue;
                }

                tfSpParam->xd = i;
                tfSpParam->yd = j;
                checkPosition(meCtx, tfSpParam, unipred, unipredCtx, blkEdges, picRef, prediction, pred, pred16bit,
                              stridePred, src, src16bit, strideSrc, bestDist, bestMvX, bestMvY);
            }
        }
    }

    // Perform 1/8 Pel MV Refinement
    if (meCtx.ctrls.eightPelMode) {
        tfSpParam->subpelPelMode = meCtx.ctrls.eightPelMode;
        tfSpParam->mvX = *bestMvX;
        tfSpParam->mvY = *bestMvY;
        for (signed short i = -1; i <= 1; ++i) {
            for (signed short j = -1; j <= 1; ++j) {
                if (i == 0 && j == 0) {  // point already searched
                    continue;
                }

                tfSpParam->xd = i;
                tfSpParam->yd = j;
                checkPosition(meCtx, tfSpParam, unipred, unipredCtx, blkEdges, picRef, prediction, pred, pred16bit,
                              stridePred, src, src16bit, strideSrc, bestDist, bestMvX, bestMvY);
            }
        }
    }
}

// temporal_filtering.c:1289-1424, 1:1: the sub-block offsets, the per-plane
// accum/count pointers, then the four kernel dispatches with the resolved
// 32x32 slices (idx = tfBlockCol + tfBlockRow*2, the reference's internal
// :1112 form resolved at the carrier level; the ADD_OFFSET_OR_NULL src
// offsets are plain adds here - the src buffers are non-null per the
// carrier contract, the reference's NULL-guard degenerates to the same
// arithmetic).
void applyFilteringBlockPlaneWise(TfCtx& meCtx, int blockRow, int blockCol, const std::uint8_t* const* src,
                                  const std::uint16_t* const* src16bit, const std::uint8_t* const* pred,
                                  const std::uint16_t* const* pred16bit, std::uint32_t** accum,
                                  std::uint16_t** count, const std::uint32_t* stride,
                                  const std::uint32_t* stridePred, int blockWidth, int blockHeight,
                                  std::uint32_t ssX, std::uint32_t ssY, std::uint32_t encoderBitDepth) {
    int blkH = blockHeight;
    int blkW = blockWidth;
    int offsetSrcBufferY = blockRow * blkH * static_cast<int>(stride[0]) + blockCol * blkW;
    int offsetSrcBufferU =
        blockRow * (blkH >> ssY) * static_cast<int>(stride[1]) + blockCol * (blkW >> ssX);
    int offsetSrcBufferV =
        blockRow * (blkH >> ssY) * static_cast<int>(stride[2]) + blockCol * (blkW >> ssX);

    int offsetBlockBufferY = blockRow * blkH * static_cast<int>(stridePred[0]) + blockCol * blkW;
    int offsetBlockBufferU =
        blockRow * (blkH >> ssY) * static_cast<int>(stridePred[1]) + blockCol * (blkW >> ssX);
    int offsetBlockBufferV =
        blockRow * (blkH >> ssY) * static_cast<int>(stridePred[2]) + blockCol * (blkW >> ssX);

    std::uint32_t* accumPtr[kMaxPlanes];
    std::uint16_t* countPtr[kMaxPlanes];

    accumPtr[0] = accum[0] + offsetBlockBufferY;
    accumPtr[1] = accum[1] + offsetBlockBufferU;
    accumPtr[2] = accum[2] + offsetBlockBufferV;

    countPtr[0] = count[0] + offsetBlockBufferY;
    countPtr[1] = count[1] + offsetBlockBufferU;
    countPtr[2] = count[2] + offsetBlockBufferV;

    // SVT_EFFECTIVE_BIT_DEPTH(encoder_bit_depth) == 8 (definitions.h:2020):
    // > 8 -> (bd + 7) >> 3 == 2.
    const bool is8bit = ((encoderBitDepth + 7) >> 3) == 1;
    const unsigned idx32x32 =
        static_cast<unsigned>(meCtx.tfBlockCol + meCtx.tfBlockRow * 2);

    if (is8bit) {
        const std::uint8_t* predPtr[kMaxPlanes] = {
            pred[0] + offsetBlockBufferY, pred[1] + offsetBlockBufferU, pred[2] + offsetBlockBufferV};
        if (meCtx.ctrls.useZzBasedFilter) {
            applyZzBasedTemporalFilterPlanewiseMedium(meCtx.tf32x32BlockSplitFlag[idx32x32] != 0,
                                                      &meCtx.tf16x16BlockError[idx32x32 * 4],
                                                      meCtx.tf32x32BlockError[idx32x32], predPtr[0],
                                                      static_cast<int>(stridePred[0]), predPtr[1], predPtr[2],
                                                      static_cast<int>(stridePred[1]), static_cast<unsigned>(blockWidth),
                                                      static_cast<unsigned>(blockHeight), static_cast<int>(ssX),
                                                      static_cast<int>(ssY), accumPtr[0], countPtr[0], accumPtr[1],
                                                      countPtr[1], accumPtr[2], countPtr[2], meCtx.tfDecayFactorFp16,
                                                      meCtx.tfChroma != 0);
        } else {
            const std::uint8_t* srcPtr[kMaxPlanes] = {
                src[0] + offsetSrcBufferY, src[1] + offsetSrcBufferU, src[2] + offsetSrcBufferV};
            applyTemporalFilterPlanewiseMedium(
                meCtx.tfMvDistTh, meCtx.tf32x32BlockSplitFlag[idx32x32] != 0,
                &meCtx.tf16x16MvX[idx32x32 * 4], &meCtx.tf16x16MvY[idx32x32 * 4],
                &meCtx.tf16x16BlockError[idx32x32 * 4], meCtx.tf32x32MvX[idx32x32], meCtx.tf32x32MvY[idx32x32],
                meCtx.tf32x32BlockError[idx32x32], srcPtr[0], static_cast<int>(stride[0]), predPtr[0],
                static_cast<int>(stridePred[0]), srcPtr[1], srcPtr[2], static_cast<int>(stride[1]), predPtr[1],
                predPtr[2], static_cast<int>(stridePred[1]), static_cast<unsigned>(blockWidth),
                static_cast<unsigned>(blockHeight), static_cast<int>(ssX), static_cast<int>(ssY), accumPtr[0],
                countPtr[0], accumPtr[1], countPtr[1], accumPtr[2], countPtr[2], meCtx.tfDecayFactorFp16,
                meCtx.tfChroma != 0);
        }
    } else {
        const std::uint16_t* predPtr16bit[kMaxPlanes] = {
            pred16bit[0] + offsetBlockBufferY, pred16bit[1] + offsetBlockBufferU, pred16bit[2] + offsetBlockBufferV};
        if (meCtx.ctrls.useZzBasedFilter) {
            applyZzBasedTemporalFilterPlanewiseMediumHbd(
                meCtx.tf32x32BlockSplitFlag[idx32x32] != 0, &meCtx.tf16x16BlockError[idx32x32 * 4],
                meCtx.tf32x32BlockError[idx32x32], predPtr16bit[0], static_cast<int>(stridePred[0]), predPtr16bit[1],
                predPtr16bit[2], static_cast<int>(stridePred[1]), static_cast<unsigned>(blockWidth),
                static_cast<unsigned>(blockHeight), static_cast<int>(ssX), static_cast<int>(ssY), accumPtr[0],
                countPtr[0], accumPtr[1], countPtr[1], accumPtr[2], countPtr[2], meCtx.tfDecayFactorFp16,
                meCtx.tfChroma != 0);
        } else {
            const std::uint16_t* srcPtr16bit[kMaxPlanes] = {
                src16bit[0] + offsetSrcBufferY, src16bit[1] + offsetSrcBufferU, src16bit[2] + offsetSrcBufferV};
            applyTemporalFilterPlanewiseMediumHbd(
                meCtx.tfMvDistTh, meCtx.tf32x32BlockSplitFlag[idx32x32] != 0,
                &meCtx.tf16x16MvX[idx32x32 * 4], &meCtx.tf16x16MvY[idx32x32 * 4],
                &meCtx.tf16x16BlockError[idx32x32 * 4], meCtx.tf32x32MvX[idx32x32], meCtx.tf32x32MvY[idx32x32],
                meCtx.tf32x32BlockError[idx32x32], srcPtr16bit[0], static_cast<int>(stride[0]), predPtr16bit[0],
                static_cast<int>(stridePred[0]), srcPtr16bit[1], srcPtr16bit[2], static_cast<int>(stride[1]),
                predPtr16bit[1], predPtr16bit[2], static_cast<int>(stridePred[1]),
                static_cast<unsigned>(blockWidth), static_cast<unsigned>(blockHeight), static_cast<int>(ssX),
                static_cast<int>(ssY), accumPtr[0], countPtr[0], accumPtr[1], countPtr[1], accumPtr[2], countPtr[2],
                meCtx.tfDecayFactorFp16, meCtx.tfChroma != 0, encoderBitDepth);
        }
    }
}

// temporal_filtering.c:46-61.
const std::uint32_t subblockXy16x16[16][2] = {{0, 0}, {0, 1}, {0, 2}, {0, 3}, {1, 0}, {1, 1}, {1, 2},
                                              {1, 3}, {2, 0}, {2, 1}, {2, 2}, {2, 3}, {3, 0}, {3, 1},
                                              {3, 2}, {3, 3}};

// temporal_filtering.c:62-63.
const std::uint32_t idx32x32ToIdx16x16[4][4] = {{0, 1, 4, 5}, {2, 3, 6, 7}, {8, 9, 12, 13}, {10, 11, 14, 15}};

// temporal_filtering.c:65-74.
const std::uint32_t subblockXy8x8[64][2] = {
    {0, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {0, 6}, {0, 7},
    {1, 0}, {1, 1}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {1, 6}, {1, 7},
    {2, 0}, {2, 1}, {2, 2}, {2, 3}, {2, 4}, {2, 5}, {2, 6}, {2, 7},
    {3, 0}, {3, 1}, {3, 2}, {3, 3}, {3, 4}, {3, 5}, {3, 6}, {3, 7},
    {4, 0}, {4, 1}, {4, 2}, {4, 3}, {4, 4}, {4, 5}, {4, 6}, {4, 7},
    {5, 0}, {5, 1}, {5, 2}, {5, 3}, {5, 4}, {5, 5}, {5, 6}, {5, 7},
    {6, 0}, {6, 1}, {6, 2}, {6, 3}, {6, 4}, {6, 5}, {6, 6}, {6, 7},
    {7, 0}, {7, 1}, {7, 2}, {7, 3}, {7, 4}, {7, 5}, {7, 6}, {7, 7}};

// temporal_filtering.c:76-81.
const std::uint32_t idx32x32ToIdx8x8[4][4][4] = {
    {{0, 1, 8, 9}, {2, 3, 10, 11}, {16, 17, 24, 25}, {18, 19, 26, 27}},
    {{4, 5, 12, 13}, {6, 7, 14, 15}, {20, 21, 28, 29}, {22, 23, 30, 31}},
    {{32, 33, 40, 41}, {34, 35, 42, 43}, {48, 49, 56, 57}, {50, 51, 58, 59}},
    {{36, 37, 44, 45}, {38, 39, 46, 47}, {52, 53, 60, 61}, {54, 55, 62, 63}}};

// motion_estimation.h:81-85 CARRY.
const std::uint32_t tab16x16[16] = {0, 1, 4, 5, 2, 3, 6, 7, 8, 9, 12, 13, 10, 11, 14, 15};

// motion_estimation.h:87-94 CARRY.
const std::uint32_t tab8x8[64] = {0,  1,  4,  5,  16, 17, 20, 21, 2,  3,  6,  7,  18, 19, 22, 23,
                                  8,  9,  12, 13, 24, 25, 28, 29, 10, 11, 14, 15, 26, 27, 30, 31,
                                  32, 33, 36, 37, 48, 49, 52, 53, 34, 35, 38, 39, 50, 51, 54, 55,
                                  40, 41, 44, 45, 56, 57, 60, 61, 42, 43, 46, 47, 58, 59, 62, 63};

// temporal_filtering.c:205-259. See the header for the wall treatment: the
// MotionEstimationContext wrapper and the pa_ref_pic_wrapper reads stay with
// the caller; the #ifdef ARCH_X86_64 _mm_prefetch block (:230-244) is
// omitted as a named deviation (stateless hint, no observable effect).
void createMeContextAndPictureControl(TfMeSetupCarrier& meCtx, void* altRefReferencePtr,
                                      std::uint8_t* paddedYBuffer, std::uint16_t paddedYStride,
                                      std::uint8_t* quarterYBuffer, std::uint16_t quarterYStride,
                                      std::uint8_t* sixteenthYBuffer, std::uint16_t sixteenthYStride,
                                      std::uint16_t inputPicCentralYStride,
                                      std::int32_t blkRow, std::int32_t blkCol,
                                      std::uint32_t ssX, std::uint32_t ssY) {
    // :211-213 the alt-ref pointer + me_type = ME_MCTF (me_context.h:38).
    meCtx.altRefReferencePtr = altRefReferencePtr;
    meCtx.meType = 1 /* ME_MCTF */;

    // :222-223 the 64x64 TF block origin (TF_BW/TF_BH = 64,
    // temporal_filtering.h:23-24).
    const std::uint32_t b64OriginX = (std::uint32_t)(blkCol * 64 /*TF_BW*/);
    const std::uint32_t b64OriginY = (std::uint32_t)(blkRow * 64 /*TF_BH*/);

    // :226 the SB index into the padded input. The reference computes in
    // uint32 (the uint16_t y_stride promotes to int, then converts to
    // unsigned) and assigns to int buffer_index; the conversion is made
    // explicit for /WX. :229 hme_search_method = FULL_SAD_SEARCH
    // (definitions.h:1806).
    std::int32_t bufferIndex = (std::int32_t)(b64OriginY * inputPicCentralYStride + b64OriginX);
    meCtx.hmeSearchMethod = 1 /* FULL_SAD_SEARCH */;
    // :245-246 the padded source buffer. The uint16_t -> uint32_t stride
    // widening matches the reference's assignment into me_context.h:360.
    meCtx.b64SrcPtr = paddedYBuffer + bufferIndex;
    meCtx.b64SrcStride = paddedYStride;

    // :249-252 the quarter buffer (y >> ss_y, x >> ss_x).
    bufferIndex = (std::int32_t)((b64OriginY >> ssY) * quarterYStride + (b64OriginX >> ssX));
    meCtx.quarterB64Buffer = quarterYBuffer + bufferIndex;
    meCtx.quarterB64BufferStride = quarterYStride;

    // :255-258 the sixteenth buffer (>> 2, as the reference).
    bufferIndex = (std::int32_t)((b64OriginY >> 2) * sixteenthYStride + (b64OriginX >> 2));
    meCtx.sixteenthB64Buffer = sixteenthYBuffer + bufferIndex;
    meCtx.sixteenthB64BufferStride = sixteenthYStride;
}

}  // namespace temporal
}  // namespace analysis
