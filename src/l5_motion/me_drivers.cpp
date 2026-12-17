// A3F: the ME/HME driver arithmetic (motion_estimation.c). Bodies land
// slice by slice under the nano-cycle.
#include "me_drivers.h"

#include "motion.h"

#include <algorithm>
#include <cstring>

namespace motion {

// definitions.h:89-90 NUM_MV_COMPONENTS / NUM_MV_HIST (performGmDetection's
// per-signature count dims).
constexpr int kNumMvComponents = 2;
constexpr int kNumMvHist = 2;

// me_sad_calculation.c:14-19 svt_initialize_buffer_32bits_c, verbatim.
void initializeBuffer32bits(std::uint32_t* pointer, std::uint32_t count128, std::uint32_t count32,
                            std::uint32_t value) {
    for (std::uint32_t counter = 0; counter < count128 * 4 + count32; ++counter) {
        pointer[counter] = value;
    }
}

// motion_estimation.c:408-451 open_loop_me_get_eight_search_point_results_
// block, verbatim (the me_ctx->p_best_* pointer indirections carried as the
// MeCtx pointer fields; the sub_sad gate reads me_ctx->me_search_method).
void openLoopMeGetEightSearchPointResultsBlock(MeCtx& meCtx, std::uint32_t listIndex, std::uint32_t refPicIndex,
                                               std::int32_t searchRegionIndex, std::int32_t xSearchIndex,
                                               std::int32_t ySearchIndex) {
    const bool subSad = (meCtx.meSearchMethod == kSubSadSearch);
    const std::uint32_t refLumaStride = meCtx.interpolatedFullStride[listIndex][refPicIndex];
    const std::uint8_t* refPtr = meCtx.integerBufferPtr[listIndex][refPicIndex] +
        ((kMeFilterTap >> 1) * meCtx.interpolatedFullStride[listIndex][refPicIndex]) + (kMeFilterTap >> 1) +
        searchRegionIndex;

    const std::uint32_t currMv1 = (((std::uint32_t)ySearchIndex) << 16);
    const std::uint16_t currMv2 = ((std::uint16_t)xSearchIndex);
    const std::uint32_t currMv = currMv1 | currMv2;

    extAllSadCalculation8x8_16x16(meCtx.b64SrcPtr,
                                  meCtx.b64SrcStride,
                                  refPtr,
                                  refLumaStride,
                                  currMv,
                                  meCtx.pBestSad8x8,
                                  meCtx.pBestSad16x16,
                                  meCtx.pBestMv8x8,
                                  meCtx.pBestMv16x16,
                                  meCtx.pEightSad16x16,
                                  meCtx.pEightSad8x8,
                                  subSad);

    extEightSadCalculation32x32_64x64(meCtx.pEightSad16x16,
                                      meCtx.pBestSad32x32,
                                      meCtx.pBestSad64x64,
                                      meCtx.pBestMv32x32,
                                      meCtx.pBestMv64x64,
                                      currMv,
                                      meCtx.pEightSad32x32);
}

// motion_estimation.c:456-750 open_loop_me_get_search_point_results_block,
// verbatim. The 16 16x16 blocks run in the reference's raster advance
// (block_index += 16 within a 2x2 group, reset to src_next_16x16_offset *
// row at the group start); the z-order slot labels 0,1,4,5 / 2,3,6,7 /
// 8,9,12,13 / 10,11,14,15 follow the same offsets table the eight-point
// walker uses (motion_estimation.c:323).
void openLoopMeGetSearchPointResultsBlock(MeCtx& meCtx, std::uint32_t listIndex, std::uint32_t refPicIndex,
                                          std::int32_t searchRegionIndex, std::int32_t xSearchIndex,
                                          std::int32_t ySearchIndex) {
    const bool subSad = (meCtx.meSearchMethod == kSubSadSearch);
    const std::uint8_t* srcPtr = meCtx.b64SrcPtr;

    const std::uint8_t* refPtr = meCtx.integerBufferPtr[listIndex][refPicIndex] + (kMeFilterTap >> 1) +
        ((kMeFilterTap >> 1) * meCtx.interpolatedFullStride[listIndex][refPicIndex]);
    const std::uint32_t refLumaStride = meCtx.interpolatedFullStride[listIndex][refPicIndex];
    const std::int32_t searchPositionTlIndex = searchRegionIndex;
    std::int32_t searchPositionIndex;
    std::int32_t blockIndex;
    const std::uint32_t refNext16x16Offset = (refLumaStride << 4);
    const std::uint32_t currMv1 = (((std::uint32_t)ySearchIndex) << 16);
    const std::uint16_t currMv2 = ((std::uint16_t)xSearchIndex);
    const std::uint32_t currMv = currMv1 | currMv2;
    std::uint32_t* pBestSad8x8 = meCtx.pBestSad8x8;
    std::uint32_t* pBestSad16x16 = meCtx.pBestSad16x16;
    std::uint32_t* pBestSad32x32 = meCtx.pBestSad32x32;
    std::uint32_t* pBestSad64x64 = meCtx.pBestSad64x64;
    std::uint32_t* pBestMv8x8 = meCtx.pBestMv8x8;
    std::uint32_t* pBestMv16x16 = meCtx.pBestMv16x16;
    std::uint32_t* pBestMv32x32 = meCtx.pBestMv32x32;
    std::uint32_t* pBestMv64x64 = meCtx.pBestMv64x64;
    std::uint32_t* pSad32x32 = meCtx.pSad32x32;
    std::uint32_t* pSad16x16 = meCtx.pSad16x16;
    std::uint32_t* pSad8x8 = meCtx.pSad8x8;

    const std::uint32_t srcStride = meCtx.b64SrcStride;
    const std::int32_t srcNext16x16Offset = (std::int32_t)(srcStride << 4);

    // The per-16x16 call (the reference's svt_ext_sad_calculation_8x8_16x16
    // argument tuple at the block's slot pair).
    auto one16x16 = [&](std::int32_t bIdx, std::int32_t spIdx, std::uint32_t z) {
        extSadCalculation8x8_16x16(srcPtr + bIdx,
                                   srcStride,
                                   refPtr + spIdx,
                                   refLumaStride,
                                   &pBestSad8x8[4 * z],
                                   &pBestSad16x16[z],
                                   &pBestMv8x8[4 * z],
                                   &pBestMv16x16[z],
                                   currMv,
                                   &pSad16x16[z],
                                   &pSad8x8[4 * z],
                                   subSad);
    };

    //---- 16x16 : 0
    blockIndex = 0;
    searchPositionIndex = searchPositionTlIndex;
    one16x16(blockIndex, searchPositionIndex, 0);

    //---- 16x16 : 1
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 1);

    //---- 16x16 : 4
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 4);

    //---- 16x16 : 5
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 5);

    //---- 16x16 : 2
    blockIndex = srcNext16x16Offset;
    searchPositionIndex = searchPositionTlIndex + (std::int32_t)refNext16x16Offset;
    one16x16(blockIndex, searchPositionIndex, 2);

    //---- 16x16 : 3
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 3);

    //---- 16x16 : 6
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 6);

    //---- 16x16 : 7
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 7);

    //---- 16x16 : 8
    blockIndex = (srcNext16x16Offset << 1);
    searchPositionIndex = searchPositionTlIndex + ((std::int32_t)refNext16x16Offset << 1);
    one16x16(blockIndex, searchPositionIndex, 8);

    //---- 16x16 : 9
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 9);

    //---- 16x16 : 12
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 12);

    //---- 16x16 : 13
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 13);

    //---- 16x16 : 10
    blockIndex = (srcNext16x16Offset * 3);
    searchPositionIndex = searchPositionTlIndex + ((std::int32_t)refNext16x16Offset * 3);
    one16x16(blockIndex, searchPositionIndex, 10);

    //---- 16x16 : 11
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 11);

    //---- 16x16 : 14
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 14);

    //---- 16x16 : 15
    blockIndex = blockIndex + 16;
    searchPositionIndex = searchPositionIndex + 16;
    one16x16(blockIndex, searchPositionIndex, 15);

    extSadCalculation32x32_64x64(pSad16x16, pBestSad32x32, pBestSad64x64, pBestMv32x32, pBestMv64x64, currMv,
                                 pSad32x32);
}

// motion_estimation.c:755-784 open_loop_me_fullpel_search_sblock, verbatim.
void openLoopMeFullpelSearchSblock(MeCtx& meCtx, std::uint32_t listIndex, std::uint32_t refPicIndex,
                                   std::int16_t xSearchAreaOrigin, std::int16_t ySearchAreaOrigin,
                                   std::uint32_t searchAreaWidth, std::uint32_t searchAreaHeight) {
    std::uint32_t xSearchIndex, ySearchIndex;
    const std::uint32_t searchAreaWidthRest8 = searchAreaWidth & 7;
    const std::uint32_t searchAreaWidthMult8 = searchAreaWidth - searchAreaWidthRest8;

    for (ySearchIndex = 0; ySearchIndex < searchAreaHeight; ySearchIndex++) {
        for (xSearchIndex = 0; xSearchIndex < searchAreaWidthMult8; xSearchIndex += 8) {
            // this function will do:  x_search_index, +1, +2, ..., +7
            openLoopMeGetEightSearchPointResultsBlock(
                meCtx,
                listIndex,
                refPicIndex,
                (std::int32_t)(xSearchIndex + ySearchIndex * meCtx.interpolatedFullStride[listIndex][refPicIndex]),
                (std::int32_t)xSearchIndex + xSearchAreaOrigin,
                (std::int32_t)ySearchIndex + ySearchAreaOrigin);
        }

        for (xSearchIndex = searchAreaWidthMult8; xSearchIndex < searchAreaWidth; xSearchIndex++) {
            openLoopMeGetSearchPointResultsBlock(
                meCtx,
                listIndex,
                refPicIndex,
                (std::int32_t)(xSearchIndex + ySearchIndex * meCtx.interpolatedFullStride[listIndex][refPicIndex]),
                (std::int32_t)xSearchIndex + xSearchAreaOrigin,
                (std::int32_t)ySearchIndex + ySearchAreaOrigin);
        }
    }
}

// The utility.h MAX macro on the int16 search-area sizes.
static std::int16_t maxInt16(std::int32_t a, std::int32_t b) {
    return (std::int16_t)(a > b ? a : b);
}

// motion_estimation.c:787-875 hme_level_0, verbatim (the
// svt_sad_loop_kernel rtcd call routed to the landed sadLoopKernel; the
// skip_search_line argument is the reference's literal 0).
void hmeLevel0(MeCtx& meCtx, std::int16_t orgX, std::int16_t orgY, std::uint32_t blockWidth,
               std::uint32_t blockHeight, std::int16_t saWidth, std::int16_t saHeight,
               const RefPic& sixteenthRefPic, std::uint32_t srW, std::uint32_t srH, std::uint64_t* bestSad,
               std::int16_t* hmeL0ScX, std::int16_t* hmeL0ScY) {
    // round up the search region width to nearest multiple of 8 because the
    // SAD calculation performance (for intrinsic functions) is the same for
    // search region width from 1 to 8
    saWidth = (std::int16_t)((saWidth + 7) & ~0x07);
    const std::int16_t padWidth = (std::int16_t)sixteenthRefPic.border - 1;
    const std::int16_t padHeight = (std::int16_t)sixteenthRefPic.border - 1;

    const std::int16_t xSearchRegionDistance = (std::int16_t)(saWidth * (std::int16_t)srW);
    const std::int16_t ySearchRegionDistance = (std::int16_t)(saHeight * (std::int16_t)srH);
    std::int16_t saOriginX = (std::int16_t)(
        -(std::int16_t)((saWidth * (std::int16_t)meCtx.numHmeSaW) >> 1) + xSearchRegionDistance);
    std::int16_t saOriginY = (std::int16_t)(
        -(std::int16_t)((saHeight * (std::int16_t)meCtx.numHmeSaH) >> 1) + ySearchRegionDistance);
    // Correct the left edge of the Search Area if it is not on the reference
    // picture
    if (((std::int16_t)(orgX + saOriginX) < -padWidth)) {
        saOriginX = (std::int16_t)(-padWidth - orgX);
        saWidth = (std::int16_t)(saWidth - (-padWidth - (std::int16_t)(orgX + saOriginX)));
    }

    // Correct the right edge of the Search Area if its not on the reference
    // picture
    if (((std::int16_t)(orgX + saOriginX) > (std::int16_t)sixteenthRefPic.width - 1)) {
        saOriginX = (std::int16_t)(saOriginX -
            ((std::int16_t)(orgX + saOriginX) - ((std::int16_t)sixteenthRefPic.width - 1)));
    }

    if (((std::int16_t)(orgX + saOriginX + saWidth) > (std::int16_t)sixteenthRefPic.width)) {
        saWidth = maxInt16(1, saWidth - ((std::int16_t)(orgX + saOriginX + saWidth) -
                                          (std::int16_t)sixteenthRefPic.width));
    }
    // Constrain x_HME_L1 to be a multiple of 8 (round down as cropping alrea
    // performed)
    saWidth = (saWidth < 8) ? saWidth : (std::int16_t)(saWidth & ~0x07);
    // Correct the top edge of the Search Area if it is not on the reference
    // picture
    if (((std::int16_t)(orgY + saOriginY) < -padHeight)) {
        saOriginY = (std::int16_t)(-padHeight - orgY);
        saHeight = (std::int16_t)(saHeight - (-padHeight - (std::int16_t)(orgY + saOriginY)));
    }

    // Correct the bottom edge of the Search Area if its not on the reference
    // picture
    if (((std::int16_t)(orgY + saOriginY) > (std::int16_t)sixteenthRefPic.height - 1)) {
        saOriginY = (std::int16_t)(saOriginY -
            ((std::int16_t)(orgY + saOriginY) - ((std::int16_t)sixteenthRefPic.height - 1)));
    }

    if ((std::int16_t)(orgY + saOriginY + saHeight) > (std::int16_t)sixteenthRefPic.height) {
        saHeight = maxInt16(1, saHeight - ((std::int16_t)(orgY + saOriginY + saHeight) -
                                             (std::int16_t)sixteenthRefPic.height));
    }

    // Move to the top left of the search region
    const std::int16_t xTopLeftSearchRegion = (std::int16_t)(orgX + saOriginX);
    const std::int16_t yTopLeftSearchRegion = (std::int16_t)(orgY + saOriginY);
    const std::int32_t searchRegionIndex =
        xTopLeftSearchRegion + yTopLeftSearchRegion * (std::int32_t)sixteenthRefPic.yStride;

    // Put the first search location into level0 results
    sadLoopKernel(&meCtx.sixteenthB64Buffer[0],
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? meCtx.sixteenthB64BufferStride
                                                            : meCtx.sixteenthB64BufferStride * 2,
                  &sixteenthRefPic.yBuffer[searchRegionIndex],
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? sixteenthRefPic.yStride
                                                            : sixteenthRefPic.yStride * 2,
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? blockHeight : blockHeight >> 1,
                  blockWidth,
                  /* results */
                  bestSad,
                  hmeL0ScX,
                  hmeL0ScY,
                  /* range */
                  sixteenthRefPic.yStride,
                  0,  // skip search line
                  saWidth,
                  saHeight);

    *bestSad = (meCtx.hmeSearchMethod == kFullSadSearch)
        ? *bestSad
        : *bestSad * 2;  // Multiply by 2 because considered only ever other line
    *hmeL0ScX += saOriginX;
    *hmeL0ScX *= 4;  // Multiply by 4 because operating on 1/4 resolution
    *hmeL0ScY += saOriginY;
    *hmeL0ScY *= 4;  // Multiply by 4 because operating on 1/4 resolution
}

// motion_estimation.c:878-968 hme_level_1, verbatim (the svt_sad_loop_kernel
// rtcd call routed to the landed sadLoopKernel; the skip_search_line
// argument is the reference's literal 0).
void hmeLevel1(MeCtx& meCtx, std::int16_t orgX, std::int16_t orgY, std::uint32_t blockWidth,
               std::uint32_t blockHeight, const RefPic& quarterRefPic, std::int16_t saWidth, std::int16_t saHeight,
               std::int16_t hmeL0ScX, std::int16_t hmeL0ScY, std::uint64_t* bestSad, std::int16_t* hmeL1ScX,
               std::int16_t* hmeL1ScY) {
    // round up the search region width to nearest multiple of 8 because the
    // SAD calculation performance (for intrinsic functions) is the same for
    // search region width from 1 to 8
    saWidth = (std::int16_t)((saWidth + 7) & ~0x07);

    const std::int16_t padWidth = (std::int16_t)quarterRefPic.border - 1;
    const std::int16_t padHeight = (std::int16_t)quarterRefPic.border - 1;

    std::int16_t saOriginX = (std::int16_t)(-(saWidth >> 1) + hmeL0ScX);
    std::int16_t saOriginY = (std::int16_t)(-(saHeight >> 1) + hmeL0ScY);

    // Correct the left edge of the Search Area if it is not on the reference
    // picture
    if (((std::int16_t)(orgX + saOriginX) < -padWidth)) {
        saOriginX = (std::int16_t)(-padWidth - orgX);
        saWidth = (std::int16_t)(saWidth - (-padWidth - (std::int16_t)(orgX + saOriginX)));
    }

    // Correct the right edge of the Search Area if its not on the reference
    // picture
    if (((std::int16_t)(orgX + saOriginX) > (std::int16_t)quarterRefPic.width - 1)) {
        saOriginX = (std::int16_t)(saOriginX -
            ((std::int16_t)(orgX + saOriginX) - ((std::int16_t)quarterRefPic.width - 1)));
    }

    if (((std::int16_t)(orgX + saOriginX + saWidth) > (std::int16_t)quarterRefPic.width)) {
        saWidth = maxInt16(1, saWidth - ((std::int16_t)(orgX + saOriginX + saWidth) -
                                           (std::int16_t)quarterRefPic.width));
    }

    // Constrain x_HME_L1 to be a multiple of 8 (round down as cropping alrea
    // performed)
    saWidth = (saWidth < 8) ? saWidth : (std::int16_t)(saWidth & ~0x07);

    // Correct the top edge of the Search Area if it is not on the reference
    // picture
    if (((std::int16_t)(orgY + saOriginY) < -padHeight)) {
        saOriginY = (std::int16_t)(-padHeight - orgY);
        saHeight = (std::int16_t)(saHeight - (-padHeight - (std::int16_t)(orgY + saOriginY)));
    }

    // Correct the bottom edge of the Search Area if its not on the reference
    // picture
    if (((std::int16_t)(orgY + saOriginY) > (std::int16_t)quarterRefPic.height - 1)) {
        saOriginY = (std::int16_t)(saOriginY -
            ((std::int16_t)(orgY + saOriginY) - ((std::int16_t)quarterRefPic.height - 1)));
    }

    if ((std::int16_t)(orgY + saOriginY + saHeight) > (std::int16_t)quarterRefPic.height) {
        saHeight = maxInt16(1, saHeight - ((std::int16_t)(orgY + saOriginY + saHeight) -
                                             (std::int16_t)quarterRefPic.height));
    }

    // Move to the top left of the search region
    const std::int16_t xTopLeftSearchRegion = (std::int16_t)(orgX + saOriginX);
    const std::int16_t yTopLeftSearchRegion = (std::int16_t)(orgY + saOriginY);
    const std::int32_t searchRegionIndex =
        xTopLeftSearchRegion + yTopLeftSearchRegion * (std::int32_t)quarterRefPic.yStride;

    // Put the first search location into level1 results
    sadLoopKernel(&meCtx.quarterB64Buffer[0],
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? meCtx.quarterB64BufferStride
                                                            : meCtx.quarterB64BufferStride * 2,
                  &quarterRefPic.yBuffer[searchRegionIndex],
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? quarterRefPic.yStride
                                                            : quarterRefPic.yStride * 2,
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? blockHeight : blockHeight >> 1,
                  blockWidth,
                  /* results */
                  bestSad,
                  hmeL1ScX,
                  hmeL1ScY,
                  /* range */
                  quarterRefPic.yStride,
                  0,  // skip search line
                  saWidth,
                  saHeight);

    *bestSad = (meCtx.hmeSearchMethod == kFullSadSearch)
        ? *bestSad
        : *bestSad * 2;  // Multiply by 2 because considered only ever other line
    *hmeL1ScX += saOriginX;
    *hmeL1ScX *= 2;  // Multiply by 2 because operating on 1/2 resolution
    *hmeL1ScY += saOriginY;
    *hmeL1ScY *= 2;  // Multiply by 2 because operating on 1/2 resolution
}

// motion_estimation.c:971-1058 hme_level_2, verbatim. The pad is the
// BLOCK_SIZE_64 constant (definitions.h:2017 BLOCK_SIZE_64 = 64), NOT the
// picture's border.
void hmeLevel2(MeCtx& meCtx, std::int16_t orgX, std::int16_t orgY, std::uint32_t blockWidth,
               std::uint32_t blockHeight, const RefPic& refPic, std::int16_t saWidth, std::int16_t saHeight,
               std::int16_t hmeL1ScX, std::int16_t hmeL1ScY, std::uint64_t* bestSad, std::int16_t* hmeL2ScX,
               std::int16_t* hmeL2ScY) {
    // round up the search region width to nearest multiple of 8 because the
    // SAD calculation performance (for intrinsic functions) is the same for
    // search region width from 1 to 8
    saWidth = (std::int16_t)((saWidth + 7) & ~0x07);

    const std::int16_t padWidth = (std::int16_t)64 - 1;
    const std::int16_t padHeight = (std::int16_t)64 - 1;

    std::int16_t saOriginX = (std::int16_t)(-(saWidth >> 1) + hmeL1ScX);
    std::int16_t saOriginY = (std::int16_t)(-(saHeight >> 1) + hmeL1ScY);

    // Correct the left edge of the Search Area if it is not on the reference
    // picture
    if (((std::int16_t)(orgX + saOriginX) < -padWidth)) {
        saOriginX = (std::int16_t)(-padWidth - orgX);
        saWidth = (std::int16_t)(saWidth - (-padWidth - (std::int16_t)(orgX + saOriginX)));
    }

    // Correct the right edge of the Search Area if its not on the reference
    // picture
    if (((std::int16_t)(orgX + saOriginX) > (std::int16_t)refPic.width - 1)) {
        saOriginX = (std::int16_t)(saOriginX - ((std::int16_t)(orgX + saOriginX) - ((std::int16_t)refPic.width - 1)));
    }

    if (((std::int16_t)(orgX + saOriginX + saWidth) > (std::int16_t)refPic.width)) {
        saWidth = maxInt16(1, saWidth - ((std::int16_t)(orgX + saOriginX + saWidth) - (std::int16_t)refPic.width));
    }

    // Constrain x_HME_L1 to be a multiple of 8 (round down as cropping alrea
    // performed)
    saWidth = (saWidth < 8) ? saWidth : (std::int16_t)(saWidth & ~0x07);

    // Correct the top edge of the Search Area if it is not on the reference
    // picture
    if (((std::int16_t)(orgY + saOriginY) < -padHeight)) {
        saOriginY = (std::int16_t)(-padHeight - orgY);
        saHeight = (std::int16_t)(saHeight - (-padHeight - (std::int16_t)(orgY + saOriginY)));
    }

    // Correct the bottom edge of the Search Area if its not on the reference
    // picture
    if (((std::int16_t)(orgY + saOriginY) > (std::int16_t)refPic.height - 1)) {
        saOriginY = (std::int16_t)(saOriginY - ((std::int16_t)(orgY + saOriginY) - ((std::int16_t)refPic.height - 1)));
    }

    if ((std::int16_t)(orgY + saOriginY + saHeight) > (std::int16_t)refPic.height) {
        saHeight = maxInt16(1, saHeight - ((std::int16_t)(orgY + saOriginY + saHeight) - (std::int16_t)refPic.height));
    }

    // Move to the top left of the search region
    const std::int16_t xTopLeftSearchRegion = (std::int16_t)(orgX + saOriginX);
    const std::int16_t yTopLeftSearchRegion = (std::int16_t)(orgY + saOriginY);
    const std::int32_t searchRegionIndex =
        xTopLeftSearchRegion + yTopLeftSearchRegion * (std::int32_t)refPic.yStride;

    // Put the first search location into level2 results
    sadLoopKernel(meCtx.b64SrcPtr,
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? meCtx.b64SrcStride : meCtx.b64SrcStride * 2,
                  &refPic.yBuffer[searchRegionIndex],
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? refPic.yStride : refPic.yStride * 2,
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? blockHeight : blockHeight >> 1,
                  blockWidth,
                  /* results */
                  bestSad,
                  hmeL2ScX,
                  hmeL2ScY,
                  /* range */
                  refPic.yStride,
                  0,  // skip search line
                  saWidth,
                  saHeight);

    *bestSad = (meCtx.hmeSearchMethod == kFullSadSearch)
        ? *bestSad
        : *bestSad * 2;  // Multiply by 2 because considered only ever other line
    *hmeL2ScX += saOriginX;
    *hmeL2ScY += saOriginY;
}

// motion_estimation.c:1128-1149 get_me_reference, verbatim (the
// SVT_WARN mismatch log produces no data effect and is dropped - the
// named deviation).
const RefPic& getMeReference(const MeDsRef& dsRef, std::uint8_t level, std::uint64_t pictureNumber,
                             std::uint16_t* dist) {
    const RefPic& refPic = level == 0 ? dsRef.sixteenthPicture
        : level == 1                  ? dsRef.quarterPicture
                                      : dsRef.picture;

    *dist = (std::uint16_t)(pictureNumber > dsRef.pictureNumber ? pictureNumber - dsRef.pictureNumber
                                                                : dsRef.pictureNumber - pictureNumber);
    return refPic;
}

// motion_estimation.c:1457-1538 prehme_core, verbatim (the
// svt_sad_loop_kernel rtcd call routed to the landed sadLoopKernel; the
// skip_search_line argument carries me_ctx->prehme_ctrl.skip_search_line).
void prehmeCore(MeCtx& meCtx, std::int16_t orgX, std::int16_t orgY, std::uint32_t sbWidth, std::uint32_t sbHeight,
                const RefPic& sixteenthRefPic, SearchInfo* prehmeData) {
    std::int16_t xTopLeftSearchRegion;
    std::int16_t yTopLeftSearchRegion;
    std::int32_t searchRegionIndex;

    const std::int16_t padWidth = (std::int16_t)sixteenthRefPic.border - 1;
    const std::int16_t padHeight = (std::int16_t)sixteenthRefPic.border - 1;

    std::int16_t searchAreaWidth = (std::int16_t)prehmeData->sa.width;
    std::int16_t searchAreaHeight = (std::int16_t)prehmeData->sa.height;

    std::int16_t xSearchAreaOrigin = (std::int16_t)(-(searchAreaWidth >> 1));
    std::int16_t ySearchAreaOrigin = (std::int16_t)(-(searchAreaHeight >> 1));

    // Correct the left edge of the Search Area if it is not on the reference
    // Picture
    xSearchAreaOrigin = ((std::int16_t)(orgX + xSearchAreaOrigin) < -padWidth)
        ? (std::int16_t)(-padWidth - orgX)
        : xSearchAreaOrigin;

    searchAreaWidth = ((std::int16_t)(orgX + xSearchAreaOrigin) < -padWidth)
        ? (std::int16_t)(searchAreaWidth - (-padWidth - (std::int16_t)(orgX + xSearchAreaOrigin)))
        : searchAreaWidth;

    // Correct the right edge of the Search Area if its not on the reference
    // Picture
    xSearchAreaOrigin = ((std::int16_t)(orgX + xSearchAreaOrigin) > (std::int16_t)sixteenthRefPic.width - 1)
        ? (std::int16_t)(xSearchAreaOrigin -
            ((std::int16_t)(orgX + xSearchAreaOrigin) - ((std::int16_t)sixteenthRefPic.width - 1)))
        : xSearchAreaOrigin;

    searchAreaWidth = ((std::int16_t)(orgX + xSearchAreaOrigin + searchAreaWidth) >
                          (std::int16_t)sixteenthRefPic.width)
        ? maxInt16(1, searchAreaWidth - ((std::int16_t)(orgX + xSearchAreaOrigin + searchAreaWidth) -
                                           (std::int16_t)sixteenthRefPic.width))
        : searchAreaWidth;

    // Correct the top edge of the Search Area if it is not on the reference
    // Picture
    ySearchAreaOrigin = ((std::int16_t)(orgY + ySearchAreaOrigin) < -padHeight)
        ? (std::int16_t)(-padHeight - orgY)
        : ySearchAreaOrigin;

    searchAreaHeight = ((std::int16_t)(orgY + ySearchAreaOrigin) < -padHeight)
        ? (std::int16_t)(searchAreaHeight - (-padHeight - (std::int16_t)(orgY + ySearchAreaOrigin)))
        : searchAreaHeight;

    // Correct the bottom edge of the Search Area if its not on the reference
    // Picture
    ySearchAreaOrigin = ((std::int16_t)(orgY + ySearchAreaOrigin) > (std::int16_t)sixteenthRefPic.height - 1)
        ? (std::int16_t)(ySearchAreaOrigin -
            ((std::int16_t)(orgY + ySearchAreaOrigin) - ((std::int16_t)sixteenthRefPic.height - 1)))
        : ySearchAreaOrigin;

    searchAreaHeight = (std::int16_t)(orgY + ySearchAreaOrigin + searchAreaHeight) >
            (std::int16_t)sixteenthRefPic.height
        ? maxInt16(1, searchAreaHeight - ((std::int16_t)(orgY + ySearchAreaOrigin + searchAreaHeight) -
                                            (std::int16_t)sixteenthRefPic.height))
        : searchAreaHeight;

    xTopLeftSearchRegion = (std::int16_t)(orgX + xSearchAreaOrigin);
    yTopLeftSearchRegion = (std::int16_t)(orgY + ySearchAreaOrigin);
    searchRegionIndex = xTopLeftSearchRegion + yTopLeftSearchRegion * (std::int32_t)sixteenthRefPic.yStride;

    sadLoopKernel(&meCtx.sixteenthB64Buffer[0],
                  meCtx.hmeSearchMethod == kFullSadSearch ? meCtx.sixteenthB64BufferStride
                                                          : meCtx.sixteenthB64BufferStride * 2,
                  &sixteenthRefPic.yBuffer[searchRegionIndex],
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? sixteenthRefPic.yStride
                                                            : sixteenthRefPic.yStride * 2,
                  (meCtx.hmeSearchMethod == kFullSadSearch) ? sbHeight : sbHeight >> 1,
                  sbWidth,
                  /* results */
                  &prehmeData->sad,
                  &prehmeData->bestMv.x,
                  &prehmeData->bestMv.y,
                  sixteenthRefPic.yStride,
                  meCtx.prehmeSkipSearchLine,
                  searchAreaWidth,
                  searchAreaHeight);

    prehmeData->sad = (meCtx.hmeSearchMethod == kFullSadSearch)
        ? prehmeData->sad
        : prehmeData->sad * 2;  // Multiply by 2 because considered only ever other line
    prehmeData->bestMv.x = (std::int16_t)((prehmeData->bestMv.x + xSearchAreaOrigin) * 4);  // 1/4 resolution
    prehmeData->bestMv.y = (std::int16_t)((prehmeData->bestMv.y + ySearchAreaOrigin) * 4);  // 1/4 resolution
    prehmeData->valid = 1;
}

// motion_estimation.c:1594-1669 prehme_b64, verbatim (get_me_reference
// routed to getMeReference; frame_is_boosted threaded as frameBoosted;
// MAX_U32 = 0xFFFFFFFF, definitions.h:2182).
void prehmeB64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber,
               bool frameBoosted) {
    const std::uint32_t blockWidth = meCtx.b64Width;
    const std::uint32_t blockHeight = meCtx.b64Height;
    std::uint32_t bestSad = 0xFFFFFFFFu;
    // List Loop
    for (int listI = 0; listI < meCtx.numOfListToSearch; ++listI) {
        // Ref Picture Loop
        const std::uint8_t numOfRefPicToSearch = meCtx.numOfRefPicToSearch[listI];
        for (std::uint8_t refI = 0; refI < numOfRefPicToSearch; ++refI) {
            std::uint16_t dist = 0;
            const RefPic& sixteenthRefPic = getMeReference(meCtx.meDsRefArray[listI][refI], 0, pictureNumber, &dist);

            if (meCtx.temporalLayerIndex > 0 || listI == 0) {
                const std::uint32_t hmeSrFactor = getScaledPictureDistance(dist);

                for (std::uint8_t srI = 0; srI < 2; ++srI) {
                    if (checkPrehmeEarlyExit(meCtx, (std::uint8_t)listI, refI, srI)) {
                        continue;
                    }

                    SearchInfo* prehmeData = &meCtx.prehmeData[listI][refI][srI];
                    if (!meCtx.searchResults[listI][refI].doRef) {
                        prehmeData->bestMv.as_int = 0;
                        prehmeData->sad = 0xFFFFFFFFu;
                        continue;
                    }
                    prehmeData->sa.width = (std::uint16_t)std::min<std::uint32_t>(
                        ((std::uint32_t)meCtx.prehmeSaCfg[srI].saMin.width * hmeSrFactor),
                        meCtx.prehmeSaCfg[srI].saMax.width);
                    prehmeData->sa.height = (std::uint16_t)std::min<std::uint32_t>(
                        ((std::uint32_t)meCtx.prehmeSaCfg[srI].saMin.height * hmeSrFactor),
                        meCtx.prehmeSaCfg[srI].saMax.height);

                    prehmeCore(meCtx,
                               ((std::int16_t)orgX) >> 2,
                               ((std::int16_t)orgY) >> 2,
                               blockWidth >> 2,
                               blockHeight >> 2,
                               sixteenthRefPic,
                               prehmeData);
                    meCtx.performedPhme[listI][refI][srI] = 1;
                }
                const std::uint32_t minSad =
                    (std::uint32_t)(meCtx.prehmeData[listI][refI][0].sad < meCtx.prehmeData[listI][refI][1].sad
                        ? meCtx.prehmeData[listI][refI][0].sad
                        : meCtx.prehmeData[listI][refI][1].sad);
                bestSad = (bestSad < minSad) ? bestSad : minSad;
            } else {
                // PW: Does this account for base pictures
                for (std::uint8_t srI = 0; srI < 2; ++srI) {
                    meCtx.prehmeData[1][refI][srI].bestMv.x = -meCtx.prehmeData[0][refI][srI].bestMv.x;
                    meCtx.prehmeData[1][refI][srI].bestMv.y = -meCtx.prehmeData[0][refI][srI].bestMv.y;
                    meCtx.prehmeData[1][refI][srI].sad = meCtx.prehmeData[0][refI][srI].sad;
                }
            }
        }  // End ref pic loop
    }  // End list loop
    if (!frameBoosted && bestSad < meCtx.phmeSadTh) {
        for (int listI = 0; listI < meCtx.numOfListToSearch; ++listI) {
            for (std::uint8_t refI = 0; refI < meCtx.numOfRefPicToSearch[listI]; ++refI) {
                if (!meCtx.searchResults[listI][refI].doRef) {
                    continue;
                }
                if (refI == 0) {
                    continue;
                }

                const std::uint32_t prhmeTh = meCtx.phmeSadPct;
                const std::uint32_t prehmeSad =
                    (std::uint32_t)(meCtx.prehmeData[listI][refI][0].sad < meCtx.prehmeData[listI][refI][1].sad
                        ? meCtx.prehmeData[listI][refI][0].sad
                        : meCtx.prehmeData[listI][refI][1].sad);
                if ((prehmeSad - bestSad) * 100 > (prhmeTh * bestSad)) {
                    meCtx.searchResults[listI][refI].doRef = 0;
                }
            }
        }
    }
}

// motion_estimation.c:1768-1889 hme_level0_b64, verbatim (the
// get_hme_l0_search_area + get_worst_quadrant + hme_level_0 calls routed
// to the landed twins; MAX_U32 = 0xFFFFFFFF).
void hmeLevel0B64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber) {
    const std::uint32_t blockWidth = meCtx.b64Width;
    const std::uint32_t blockHeight = meCtx.b64Height;

    // store base HME sizes, to be used if using ref-index based HME resizing
    SearchAreaMinMax baseHmeSa;
    baseHmeSa.saMin = meCtx.hmeL0Sa.saMin;
    baseHmeSa.saMax = meCtx.hmeL0Sa.saMax;

    // List Loop
    const std::uint8_t numOfListToSearch = meCtx.numOfListToSearch;
    for (std::uint8_t listIndex = 0; listIndex < numOfListToSearch; ++listIndex) {
        // Ref Picture Loop
        const std::uint8_t numOfRefPicToSearch = meCtx.numOfRefPicToSearch[listIndex];
        for (std::uint8_t refPicIndex = 0; refPicIndex < numOfRefPicToSearch; ++refPicIndex) {
            // If me_early_exit_th is enabled, skip HME L0 for the current
            // block if the zero-zero SAD is low
            if (meCtx.meEarlyExitTh) {
                if (meCtx.zzSad[listIndex][refPicIndex] < (meCtx.meEarlyExitTh >> 2)) {
                    for (std::uint32_t srIdxY = 0; srIdxY < meCtx.numHmeSaH; srIdxY++) {
                        for (std::uint32_t srIdxX = 0; srIdxX < meCtx.numHmeSaW; srIdxX++) {
                            meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                            meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                            meCtx.hmeLevel0Sad[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                        }
                    }
                    continue;
                }
            }
            if (meCtx.prevMeStageBasedExitTh) {
                const std::uint8_t srI =
                    meCtx.prehmeData[listIndex][refPicIndex][0].sad <=
                            meCtx.prehmeData[listIndex][refPicIndex][1].sad
                        ? 0
                        : 1;
                if (meCtx.performedPhme[listIndex][refPicIndex][srI]) {
                    if (meCtx.prehmeData[listIndex][refPicIndex][srI].sad <
                        (meCtx.prevMeStageBasedExitTh >> 4)) {
                        for (std::uint32_t srIdxY = 0; srIdxY < meCtx.numHmeSaH; srIdxY++) {
                            for (std::uint32_t srIdxX = 0; srIdxX < meCtx.numHmeSaW; srIdxX++) {
                                meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] =
                                    meCtx.prehmeData[listIndex][refPicIndex][srI].bestMv.x;
                                meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] =
                                    meCtx.prehmeData[listIndex][refPicIndex][srI].bestMv.y;
                                meCtx.hmeLevel0Sad[listIndex][refPicIndex][srIdxX][srIdxY] =
                                    meCtx.prehmeData[listIndex][refPicIndex][srI].sad;
                            }
                        }
                        continue;
                    }
                }
            }

            if (!meCtx.searchResults[listIndex][refPicIndex].doRef) {
                for (std::uint32_t srIdxY = 0; srIdxY < meCtx.numHmeSaH; srIdxY++) {
                    for (std::uint32_t srIdxX = 0; srIdxX < meCtx.numHmeSaW; srIdxX++) {
                        meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                        meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                        meCtx.hmeLevel0Sad[listIndex][refPicIndex][srIdxX][srIdxY] = 0xFFFFFFFFu;
                    }
                }
                continue;
            }
            // Get the sixteenth downsampled reference picture
            std::uint16_t dist = 0;
            const RefPic& sixteenthRefPic =
                getMeReference(meCtx.meDsRefArray[listIndex][refPicIndex], 0, pictureNumber, &dist);

            if (meCtx.temporalLayerIndex > 0 || listIndex == 0) {
                // Get the HME L0 search dimensions for the current frame
                std::int16_t saWidth = 0, saHeight = 0;
                getHmeL0SearchArea(meCtx, listIndex, refPicIndex, dist, &saWidth, &saHeight);
                for (std::uint8_t srH = 0; srH < meCtx.numHmeSaH; srH++) {
                    for (std::uint8_t srW = 0; srW < meCtx.numHmeSaW; srW++) {
                        hmeLevel0(meCtx,
                                  ((std::int16_t)orgX) >> 2,
                                  ((std::int16_t)orgY) >> 2,
                                  blockWidth >> 2,
                                  blockHeight >> 2,
                                  saWidth,
                                  saHeight,
                                  sixteenthRefPic,
                                  srW,
                                  srH,
                                  &(meCtx.hmeLevel0Sad[listIndex][refPicIndex][srW][srH]),
                                  &(meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex][srW][srH]),
                                  &(meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex][srW][srH]));
                    }
                }

                // reset base HME area
                if (meCtx.enableMeSrAdjustment && meCtx.distanceBasedHmeResizing) {
                    meCtx.hmeL0Sa.saMin = baseHmeSa.saMin;
                    meCtx.hmeL0Sa.saMax = baseHmeSa.saMax;
                }

                if (meCtx.prehmeEnable) {
                    // get the worst quadrant
                    std::uint8_t srHMax = 0, srWMax = 0;
                    getWorstQuadrant(meCtx, listIndex, refPicIndex, &srWMax, &srHMax);

                    const std::uint8_t srI =
                        meCtx.prehmeData[listIndex][refPicIndex][0].sad <=
                                meCtx.prehmeData[listIndex][refPicIndex][1].sad
                            ? 0
                            : 1;
                    // replace worst with pre-hme
                    if (meCtx.prehmeData[listIndex][refPicIndex][srI].sad <
                        meCtx.hmeLevel0Sad[listIndex][refPicIndex][srWMax][srHMax]) {
                        meCtx.hmeLevel0Sad[listIndex][refPicIndex][srWMax][srHMax] =
                            meCtx.prehmeData[listIndex][refPicIndex][srI].sad;

                        meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex][srWMax][srHMax] =
                            meCtx.prehmeData[listIndex][refPicIndex][srI].bestMv.x;

                        meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex][srWMax][srHMax] =
                            meCtx.prehmeData[listIndex][refPicIndex][srI].bestMv.y;
                    }
                }
            }
        }  // End ref pic loop
    }  // End list loop
}

// motion_estimation.c:1894-1966 hme_level1_b64, verbatim.
void hmeLevel1B64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber) {
    const std::uint32_t blockWidth = meCtx.b64Width;
    const std::uint32_t blockHeight = meCtx.b64Height;

    // List Loop
    const std::uint8_t numOfListToSearch = meCtx.numOfListToSearch;
    for (std::uint32_t listIndex = 0; listIndex < numOfListToSearch; ++listIndex) {
        // Ref Picture Loop
        const std::uint8_t numOfRefPicToSearch = meCtx.numOfRefPicToSearch[listIndex];
        for (std::uint8_t refPicIndex = 0; refPicIndex < numOfRefPicToSearch; ++refPicIndex) {
            std::uint16_t dist = 0;
            const RefPic& quarterRefPic =
                getMeReference(meCtx.meDsRefArray[listIndex][refPicIndex], 1, pictureNumber, &dist);

            if (meCtx.temporalLayerIndex > 0 || listIndex == 0) {
                // If me_early_exit_th is enabled, skip HME L0 for the
                // current block if the zero-zero SAD is low
                if (meCtx.meEarlyExitTh) {
                    if (meCtx.zzSad[listIndex][refPicIndex] < (meCtx.meEarlyExitTh >> 2)) {
                        for (std::uint32_t srIdxY = 0; srIdxY < meCtx.numHmeSaH; srIdxY++) {
                            for (std::uint32_t srIdxX = 0; srIdxX < meCtx.numHmeSaW; srIdxX++) {
                                meCtx.xHmeLevel1SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                                meCtx.yHmeLevel1SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                                meCtx.hmeLevel1Sad[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                            }
                        }
                        continue;
                    }
                }
                if (!meCtx.searchResults[listIndex][refPicIndex].doRef) {
                    for (std::uint32_t srIdxY = 0; srIdxY < meCtx.numHmeSaH; srIdxY++) {
                        for (std::uint32_t srIdxX = 0; srIdxX < meCtx.numHmeSaW; srIdxX++) {
                            meCtx.xHmeLevel1SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                            meCtx.yHmeLevel1SearchCenter[listIndex][refPicIndex][srIdxX][srIdxY] = 0;
                            meCtx.hmeLevel1Sad[listIndex][refPicIndex][srIdxX][srIdxY] = 0xFFFFFFFFu;
                        }
                    }
                    continue;
                }
                for (std::uint8_t srH = 0; srH < meCtx.numHmeSaH; srH++) {
                    for (std::uint8_t srW = 0; srW < meCtx.numHmeSaW; srW++) {
                        if (meCtx.prevMeStageBasedExitTh) {
                            if (meCtx.hmeLevel0Sad[listIndex][refPicIndex][srW][srH] <
                                (meCtx.prevMeStageBasedExitTh >> 5)) {
                                meCtx.xHmeLevel1SearchCenter[listIndex][refPicIndex][srW][srH] =
                                    meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex][srW][srH];
                                meCtx.yHmeLevel1SearchCenter[listIndex][refPicIndex][srW][srH] =
                                    meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex][srW][srH];
                                meCtx.hmeLevel1Sad[listIndex][refPicIndex][srW][srH] =
                                    meCtx.hmeLevel0Sad[listIndex][refPicIndex][srW][srH];
                                continue;
                            }
                        }

                        hmeLevel1(meCtx,
                                  ((std::int16_t)orgX) >> 1,
                                  ((std::int16_t)orgY) >> 1,
                                  blockWidth >> 1,
                                  blockHeight >> 1,
                                  quarterRefPic,
                                  (std::int16_t)meCtx.hmeL1Sa.width,
                                  (std::int16_t)meCtx.hmeL1Sa.height,
                                  meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex][srW][srH] >> 1,
                                  meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex][srW][srH] >> 1,
                                  &(meCtx.hmeLevel1Sad[listIndex][refPicIndex][srW][srH]),
                                  &(meCtx.xHmeLevel1SearchCenter[listIndex][refPicIndex][srW][srH]),
                                  &(meCtx.yHmeLevel1SearchCenter[listIndex][refPicIndex][srW][srH]));
                    }
                }
            }
        }  // End ref pic loop
    }  // End list loop
}

// motion_estimation.c:2025-2189 set_final_search_centre_sb, verbatim (the
// pcs wall is unused: UNUSED(pcs) in the reference).
void setFinalSearchCentreSb(MeCtx& meCtx) {
    // Hierarchical ME Search Center
    std::int16_t xHmeSearchCenter = 0;
    std::int16_t yHmeSearchCenter = 0;

    // Final ME Search Center
    std::int16_t xSearchCenter = 0;
    std::int16_t ySearchCenter = 0;

    // Search Center SADs
    std::uint64_t hmeMvSad = 0;
    std::uint32_t numOfListToSearch;
    std::uint32_t listIndex;
    std::uint8_t refPicIndex;
    // Configure HME level 0, level 1 and level 2 from static config
    // parameters
    const bool enableHmeLevel0Flag = meCtx.enableHmeLevel0Flag;
    const bool enableHmeLevel1Flag = meCtx.enableHmeLevel1Flag;
    const bool enableHmeLevel2Flag = meCtx.enableHmeLevel2Flag;

    std::uint64_t bestCost = (std::uint64_t)~0;
    meCtx.bestListIdx = 0;
    meCtx.bestRefIdx = 0;
    numOfListToSearch = meCtx.numOfListToSearch;

    // Uni-Prediction motion estimation loop
    // List Loop
    for (listIndex = 0; listIndex < numOfListToSearch; ++listIndex) {
        const std::uint8_t numOfRefPicToSearch = meCtx.numOfRefPicToSearch[listIndex];
        // Ref Picture Loop
        for (refPicIndex = 0; refPicIndex < numOfRefPicToSearch; ++refPicIndex) {
            if (meCtx.temporalLayerIndex > 0 || listIndex == 0) {
                if (meCtx.enableHmeFlag) {
                    // Hierarchical ME - Search Center
                    if (enableHmeLevel0Flag && !enableHmeLevel1Flag && !enableHmeLevel2Flag) {
                        xHmeSearchCenter = meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex][0][0];
                        yHmeSearchCenter = meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex][0][0];
                        hmeMvSad = meCtx.hmeLevel0Sad[listIndex][refPicIndex][0][0];

                        std::uint32_t searchRegionNumberInWidth = 1;
                        std::uint32_t searchRegionNumberInHeight = 0;
                        while (searchRegionNumberInHeight < meCtx.numHmeSaH) {
                            while (searchRegionNumberInWidth < meCtx.numHmeSaW) {
                                xHmeSearchCenter =
                                    (meCtx.hmeLevel0Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.xHmeLevel0SearchCenter[listIndex][refPicIndex]
                                                                      [searchRegionNumberInWidth]
                                                                      [searchRegionNumberInHeight]
                                        : xHmeSearchCenter;
                                yHmeSearchCenter =
                                    (meCtx.hmeLevel0Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.yHmeLevel0SearchCenter[listIndex][refPicIndex]
                                                                      [searchRegionNumberInWidth]
                                                                      [searchRegionNumberInHeight]
                                        : yHmeSearchCenter;
                                hmeMvSad =
                                    (meCtx.hmeLevel0Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.hmeLevel0Sad[listIndex][refPicIndex]
                                                            [searchRegionNumberInWidth]
                                                            [searchRegionNumberInHeight]
                                        : hmeMvSad;
                                searchRegionNumberInWidth++;
                            }
                            searchRegionNumberInWidth = 0;
                            searchRegionNumberInHeight++;
                        }
                    }

                    if (enableHmeLevel1Flag && !enableHmeLevel2Flag) {
                        xHmeSearchCenter = meCtx.xHmeLevel1SearchCenter[listIndex][refPicIndex][0][0];
                        yHmeSearchCenter = meCtx.yHmeLevel1SearchCenter[listIndex][refPicIndex][0][0];
                        hmeMvSad = meCtx.hmeLevel1Sad[listIndex][refPicIndex][0][0];

                        std::uint32_t searchRegionNumberInWidth = 1;
                        std::uint32_t searchRegionNumberInHeight = 0;
                        while (searchRegionNumberInHeight < meCtx.numHmeSaH) {
                            while (searchRegionNumberInWidth < meCtx.numHmeSaW) {
                                xHmeSearchCenter =
                                    (meCtx.hmeLevel1Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.xHmeLevel1SearchCenter[listIndex][refPicIndex]
                                                                      [searchRegionNumberInWidth]
                                                                      [searchRegionNumberInHeight]
                                        : xHmeSearchCenter;
                                yHmeSearchCenter =
                                    (meCtx.hmeLevel1Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.yHmeLevel1SearchCenter[listIndex][refPicIndex]
                                                                      [searchRegionNumberInWidth]
                                                                      [searchRegionNumberInHeight]
                                        : yHmeSearchCenter;
                                hmeMvSad =
                                    (meCtx.hmeLevel1Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.hmeLevel1Sad[listIndex][refPicIndex]
                                                            [searchRegionNumberInWidth]
                                                            [searchRegionNumberInHeight]
                                        : hmeMvSad;
                                searchRegionNumberInWidth++;
                            }
                            searchRegionNumberInWidth = 0;
                            searchRegionNumberInHeight++;
                        }
                    }

                    if (enableHmeLevel2Flag) {
                        xHmeSearchCenter = meCtx.xHmeLevel2SearchCenter[listIndex][refPicIndex][0][0];
                        yHmeSearchCenter = meCtx.yHmeLevel2SearchCenter[listIndex][refPicIndex][0][0];
                        hmeMvSad = meCtx.hmeLevel2Sad[listIndex][refPicIndex][0][0];

                        std::uint32_t searchRegionNumberInWidth = 1;
                        std::uint32_t searchRegionNumberInHeight = 0;
                        while (searchRegionNumberInHeight < meCtx.numHmeSaH) {
                            while (searchRegionNumberInWidth < meCtx.numHmeSaW) {
                                xHmeSearchCenter =
                                    (meCtx.hmeLevel2Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.xHmeLevel2SearchCenter[listIndex][refPicIndex]
                                                                      [searchRegionNumberInWidth]
                                                                      [searchRegionNumberInHeight]
                                        : xHmeSearchCenter;
                                yHmeSearchCenter =
                                    (meCtx.hmeLevel2Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.yHmeLevel2SearchCenter[listIndex][refPicIndex]
                                                                      [searchRegionNumberInWidth]
                                                                      [searchRegionNumberInHeight]
                                        : yHmeSearchCenter;
                                hmeMvSad =
                                    (meCtx.hmeLevel2Sad[listIndex][refPicIndex][searchRegionNumberInWidth]
                                                       [searchRegionNumberInHeight] < hmeMvSad)
                                        ? meCtx.hmeLevel2Sad[listIndex][refPicIndex]
                                                            [searchRegionNumberInWidth]
                                                            [searchRegionNumberInHeight]
                                        : hmeMvSad;
                                searchRegionNumberInWidth++;
                            }
                            searchRegionNumberInWidth = 0;
                            searchRegionNumberInHeight++;
                        }
                    }

                    xSearchCenter = xHmeSearchCenter;
                    ySearchCenter = yHmeSearchCenter;
                }
            } else {
                xSearchCenter = 0;
                ySearchCenter = 0;
            }

            // sc valid for all cases. 0,0 if hme not done.
            meCtx.searchResults[listIndex][refPicIndex].hmeScX = xSearchCenter;
            meCtx.searchResults[listIndex][refPicIndex].hmeScY = ySearchCenter;

            meCtx.searchResults[listIndex][refPicIndex].hmeSad =
                hmeMvSad;  // this is not valid in all cases. only when HME is done, and when HMELevel2 is done
            // also for base layer some references are redundant!!
            if (hmeMvSad < bestCost) {
                bestCost = hmeMvSad;
                meCtx.bestListIdx = (std::uint8_t)listIndex;
                meCtx.bestRefIdx = refPicIndex;
            }
        }
    }
}

// motion_estimation.c:2192-2243 init_zz_sad, verbatim (frame_is_boosted /
// frame_is_leaf / hierarchical_levels / similar_brightness_refs threaded
// as scalars; MAX_U32 = 0xFFFFFFFF).
void initZzSad(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, bool frameBoosted, bool frameLeaf,
               std::uint8_t hierarchicalLevels, bool similarBrightnessRefs) {
    const std::uint32_t blockWidth = meCtx.b64Width;
    const std::uint32_t blockHeight = meCtx.b64Height;
    std::uint32_t bestZzSad = 0xFFFFFFFFu;
    // List Loop
    for (int listI = 0; listI < meCtx.numOfListToSearch; ++listI) {
        // Ref Picture Loop
        for (std::uint8_t refI = 0; refI < meCtx.numOfRefPicToSearch[listI]; ++refI) {
            if (meCtx.temporalLayerIndex > 0 || listI == 0) {
                const RefPic& refPic = meCtx.meDsRefArray[listI][refI].picture;
                std::uint32_t zzSad = getZzSad(refPic, meCtx, orgX, orgY, blockWidth, blockHeight);
                // normalize for incomplete b64
                zzSad = (std::uint32_t)(((std::uint64_t)zzSad * 64 * 64) / (blockWidth * blockHeight));
                meCtx.zzSad[listI][refI] = zzSad;
                bestZzSad = (bestZzSad < zzSad) ? bestZzSad : zzSad;
            }
        }
    }
    const std::uint32_t zzTh = meCtx.zzSadTh;
    if (!frameBoosted && bestZzSad < zzTh) {
        for (int listI = 0; listI < meCtx.numOfListToSearch; ++listI) {
            for (std::uint8_t refI = 0; refI < meCtx.numOfRefPicToSearch[listI]; ++refI) {
                if (refI == 0) {
                    continue;
                }

                const std::uint32_t zzSadPct = meCtx.zzSadPct;
                if ((meCtx.zzSad[listI][refI] - bestZzSad) * 100 > (zzSadPct * bestZzSad)) {
                    meCtx.searchResults[listI][refI].doRef = 0;
                }
            }
        }
    }

    const std::uint32_t safeLimitZzTh = meCtx.meSafeLimitZzTh;
    if (safeLimitZzTh) {
        bool meSafeLimitRefs = false;
        if (hierarchicalLevels > 0 && meCtx.numOfListToSearch == 2 && frameLeaf && similarBrightnessRefs &&
            meCtx.zzSad[0][0] < safeLimitZzTh && meCtx.zzSad[1][0] < safeLimitZzTh) {
            meSafeLimitRefs = true;
        }

        for (int listI = 0; listI < meCtx.numOfListToSearch; ++listI) {
            for (std::uint8_t refI = 0; refI < meCtx.numOfRefPicToSearch[listI]; ++refI) {
                if (meSafeLimitRefs && refI > 0) {
                    meCtx.searchResults[listI][refI].doRef = 0;
                }
            }
        }
    }
}

// motion_estimation.c:2248-2287 hme_b64, verbatim.
void hmeB64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber, bool frameBoosted,
            bool frameLeaf, std::uint8_t hierarchicalLevels, bool similarBrightnessRefs) {
    // If needed, initialize the zz sad array
    if (meCtx.meEarlyExitTh || meCtx.meSafeLimitZzTh) {
        initZzSad(meCtx, orgX, orgY, frameBoosted, frameLeaf, hierarchicalLevels, similarBrightnessRefs);
    }

    if (meCtx.prehmeEnable) {
        // perform pre-HME
        prehmeB64(meCtx, orgX, orgY, pictureNumber, frameBoosted);
    }

    if (meCtx.enableHmeFlag) {
        // perform hierarchical ME level 0
        if (meCtx.enableHmeLevel0Flag) {
            hmeLevel0B64(meCtx, orgX, orgY, pictureNumber);
        }

        // perform hierarchical ME level 1
        if (meCtx.enableHmeLevel1Flag) {
            hmeLevel1B64(meCtx, orgX, orgY, pictureNumber);
        }

        // perform hierarchical ME level 2
        if (meCtx.enableHmeLevel2Flag) {
            hmeLevel2B64(meCtx, orgX, orgY, pictureNumber);
        }
    }

    // Set final MV centre
    setFinalSearchCentreSb(meCtx);

    if (meCtx.meType == kMeMctf) {
        const std::int16_t scx = meCtx.searchResults[0][0].hmeScX;
        const std::int16_t scy = meCtx.searchResults[0][0].hmeScY;
        const std::int16_t absX = scx < 0 ? (std::int16_t)-scx : scx;
        const std::int16_t absY = scy < 0 ? (std::int16_t)-scy : scy;
        if (absX > absY) {
            meCtx.tfTotHorzBlks++;
        } else {
            meCtx.tfTotVertBlks++;
        }
    }
}

// motion_estimation.c:1184-1408 integer_search_b64, verbatim (the
// pcs->aligned_width/height and the ahd-gate inputs threaded as
// parameters; INPUT_SIZE_COUNT = 7, definitions.h:1816; MAX_SAD_VALUE =
// the landed kMaxSadValue; the apply/check00/reduce/scaled calls route to
// the landed A3M twins; MAX_U32 = 0xFFFFFFFF).
void integerSearchB64(MeCtx& meCtx, std::uint32_t b64OriginX, std::uint32_t b64OriginY,
                      std::uint16_t pictureWidth, std::uint16_t pictureHeight, std::uint64_t pictureNumber,
                      std::uint32_t ahdError, std::uint32_t enhancedPicW, std::uint32_t enhancedPicH,
                      std::uint8_t inputResolution) {
    const std::int16_t padWidth = (std::int16_t)64 - 1;
    const std::int16_t padHeight = (std::int16_t)64 - 1;
    const std::int16_t orgX = (std::int16_t)b64OriginX;
    const std::int16_t orgY = (std::int16_t)b64OriginY;
    const std::uint32_t b64Width = meCtx.b64Width;
    const std::uint32_t b64Height = meCtx.b64Height;
    std::int16_t searchAreaWidth;
    std::int16_t searchAreaHeight;
    std::int16_t xSearchAreaOrigin;
    std::int16_t ySearchAreaOrigin;
    std::int16_t xTopLeftSearchRegion;
    std::int16_t yTopLeftSearchRegion;
    std::int32_t searchRegionIndex;
    std::uint32_t numOfListToSearch;
    std::uint32_t listIndex;
    std::uint8_t refPicIndex;
    // Final ME Search Center
    std::int16_t xSearchCenter = 0;
    std::int16_t ySearchCenter = 0;
    const RefPic* refPicPtr;
    numOfListToSearch = meCtx.numOfListToSearch;

    // Uni-Prediction motion estimation loop
    // List Loop
    for (listIndex = 0; listIndex < numOfListToSearch; ++listIndex) {
        const std::uint8_t numOfRefPicToSearch = meCtx.numOfRefPicToSearch[listIndex];

        // Ref Picture Loop
        for (refPicIndex = 0; refPicIndex < numOfRefPicToSearch; ++refPicIndex) {
            std::uint16_t dist = 0;
            refPicPtr = &getMeReference(meCtx.meDsRefArray[listIndex][refPicIndex], 2, pictureNumber, &dist);
            // Get hme results
            if (meCtx.searchResults[listIndex][refPicIndex].doRef == 0) {
                continue;  // so will not get ME results for those references.
            }
            xSearchCenter = meCtx.searchResults[listIndex][refPicIndex].hmeScX;
            ySearchCenter = meCtx.searchResults[listIndex][refPicIndex].hmeScY;
            searchAreaWidth = (std::int16_t)meCtx.meSa.saMin.width;
            searchAreaHeight = (std::int16_t)meCtx.meSa.saMin.height;

            // factor to slowdown the ME search region growth to MAX
            if (meCtx.meType != kMeMctf) {
                dist = getScaledPictureDistance(dist);
            }
            searchAreaWidth = (std::int16_t)std::min<std::int32_t>((searchAreaWidth * dist),
                                                                   (std::int16_t)meCtx.meSa.saMax.width);
            searchAreaHeight = (std::int16_t)std::min<std::int32_t>((searchAreaHeight * dist),
                                                                    (std::int16_t)meCtx.meSa.saMax.height);
            if (meCtx.mvBasedSaAdj.enabled && (!meCtx.mvBasedSaAdj.nearestRefOnly || refPicIndex == 0)) {
                if ((xSearchCenter < 0 ? -xSearchCenter : xSearchCenter) > (std::int16_t)meCtx.mvBasedSaAdj.mvSizeTh) {
                    searchAreaWidth = (std::int16_t)(searchAreaWidth * meCtx.mvBasedSaAdj.saMultiplier);
                }
                if ((ySearchCenter < 0 ? -ySearchCenter : ySearchCenter) > (std::int16_t)meCtx.mvBasedSaAdj.mvSizeTh) {
                    searchAreaHeight = (std::int16_t)(searchAreaHeight * meCtx.mvBasedSaAdj.saMultiplier);
                }
            }
            if (meCtx.scClassMeBoost &&
                (ahdError == 0xFFFFFFFFu ||  // Use ahd_error only when it is derived
                 ahdError < ((((20 * enhancedPicW * enhancedPicH) / 128)) *
                             (std::uint32_t)(7 - inputResolution)))) {  // Only if there are low temporal
                                                                        // variations between frames
                const std::uint64_t hmeSad = meCtx.searchResults[listIndex][refPicIndex].hmeSad;
                applyMeSaBoost(&searchAreaWidth, &searchAreaHeight, hmeSad, meCtx.scClassMeBoost);
            }
            // Constrain x_ME to be a multiple of 8 (round up)
            // Update ME search reagion size based on hme-data
            searchAreaWidth = (std::int16_t)(
                (std::max<std::int32_t>(1, searchAreaWidth / meCtx.reduceMeSrDivisor[listIndex][refPicIndex]) + 7) &
                ~0x07);
            searchAreaHeight = (std::int16_t)std::max<std::int32_t>(
                3, searchAreaHeight / meCtx.reduceMeSrDivisor[listIndex][refPicIndex]);
            const std::int16_t searchAreaHeightBeforeSrReduction = searchAreaHeight;
            std::uint64_t bestHmeSad = (std::uint64_t)~0;
            if (meCtx.meEarlyExitTh) {
                if (meCtx.zzSad[listIndex][refPicIndex] < (meCtx.meEarlyExitTh / 6)) {
                    searchAreaWidth = 1;
                    searchAreaHeight = 1;
                }
            } else {
                std::uint8_t hmeIsAccuarte = 1;
                if ((xSearchCenter != 0 || ySearchCenter != 0) && (meCtx.isRef == true)) {
                    bestHmeSad = check00Center(*refPicPtr,
                                               meCtx,
                                               b64OriginX,
                                               b64OriginY,
                                               b64Width,
                                               b64Height,
                                               &xSearchCenter,
                                               &ySearchCenter,
                                               meCtx.zzSad[listIndex][refPicIndex]);

                    if (xSearchCenter == 0 && ySearchCenter == 0) {
                        hmeIsAccuarte = 0;
                    }
                }
                if (meCtx.enableMeSrAdjustment == 2) {
                    if ((hmeIsAccuarte && (bestHmeSad < (24 * 24))) ||
                        (meCtx.isRef && meCtx.searchResults[listIndex][refPicIndex].hmeSad < (24 * 24))) {
                        searchAreaHeight = (std::int16_t)(searchAreaHeight / 2);
                    }
                    if (listIndex || refPicIndex) {
                        if (meCtx.pSbBestSad[0][0][0] < 5000) {
                            if (searchAreaHeight == searchAreaHeightBeforeSrReduction) {
                                searchAreaHeight = (std::int16_t)(searchAreaHeight >> 1);
                                searchAreaWidth = (std::int16_t)(searchAreaWidth >> 1);
                            }
                        }
                    }
                }
            }
            initializeBuffer32bits(meCtx.pSbBestSad[listIndex][refPicIndex], 21, 1, kMaxSadValue);
            meCtx.pBestSad64x64 = &(meCtx.pSbBestSad[listIndex][refPicIndex][0]);
            meCtx.pBestSad32x32 = &(meCtx.pSbBestSad[listIndex][refPicIndex][1]);
            meCtx.pBestSad16x16 = &(meCtx.pSbBestSad[listIndex][refPicIndex][5]);
            meCtx.pBestSad8x8 = &(meCtx.pSbBestSad[listIndex][refPicIndex][21]);

            meCtx.pBestMv64x64 = &(meCtx.pSbBestMv[listIndex][refPicIndex][0]);
            meCtx.pBestMv32x32 = &(meCtx.pSbBestMv[listIndex][refPicIndex][1]);
            meCtx.pBestMv16x16 = &(meCtx.pSbBestMv[listIndex][refPicIndex][5]);
            meCtx.pBestMv8x8 = &(meCtx.pSbBestMv[listIndex][refPicIndex][21]);

            /* If search area is large enough, check the ME 8x8 SAD variance, and if low, reduce search area
            * (as the 64x64 MVs are likely good for all the 8x8 blocks that make it up).  If the search area
            * is already low, the overhead of searching one additional point will be high (and fruitless, since
            * the minimum search size that will be set by the 8x8 SAD variance algorithm is 8x3.
            */
            if (meCtx.me8x8VarCtrls.enabled && (searchAreaWidth * searchAreaHeight > 24)) {
                xSearchAreaOrigin = xSearchCenter;
                ySearchAreaOrigin = ySearchCenter;
                xTopLeftSearchRegion = (std::int16_t)(b64OriginX) - (kMeFilterTap >> 1) + xSearchAreaOrigin;
                yTopLeftSearchRegion = (std::int16_t)(b64OriginY) - (kMeFilterTap >> 1) + ySearchAreaOrigin;
                searchRegionIndex =
                    (xTopLeftSearchRegion) + (yTopLeftSearchRegion) * (std::int32_t)refPicPtr->yStride;
                meCtx.integerBufferPtr[listIndex][refPicIndex] = &(refPicPtr->yBuffer[searchRegionIndex]);
                meCtx.interpolatedFullStride[listIndex][refPicIndex] = refPicPtr->yStride;

                openLoopMeFullpelSearchSblock(meCtx, listIndex, refPicIndex, xSearchCenter, ySearchCenter, 1, 1);

                // Since only one point was searched, the 64x64 SAD will be
                // the same as the sum of the 8x8 SADs
                const std::uint32_t meanDist8x8 = meCtx.pBestSad64x64[0] / 64;
                std::uint32_t sumOfsqDist8x8 = 0;
                for (unsigned i = 0; i < 64; i++) {
                    const std::int32_t diff = ((std::int32_t)meCtx.pBestSad8x8[i] - (std::int32_t)meanDist8x8);
                    sumOfsqDist8x8 += (std::uint32_t)(diff * diff);
                }

                const std::uint32_t me8x8CostVar = sumOfsqDist8x8 / 64;

                if (me8x8CostVar > meCtx.me8x8VarCtrls.meSrMult2Th) {
                    searchAreaWidth =
                        (std::int16_t)((std::max<std::int32_t>(1, searchAreaWidth * 3 / 2) + 7) & ~0x7);
                    searchAreaHeight = (std::int16_t)std::max<std::int32_t>(1, searchAreaHeight * 3 / 2);
                }

                if (me8x8CostVar < meCtx.me8x8VarCtrls.meSrDiv4Th) {
                    searchAreaWidth = (std::int16_t)((std::max<std::int32_t>(1, searchAreaWidth >> 2) + 7) & ~0x7);
                    searchAreaHeight = (std::int16_t)std::max<std::int32_t>(1, searchAreaHeight >> 2);
                    searchAreaHeight = (std::int16_t)std::max<std::int32_t>(3, searchAreaHeight);
                } else if (me8x8CostVar < meCtx.me8x8VarCtrls.meSrDiv2Th) {
                    searchAreaWidth = (std::int16_t)(
                        (std::min<std::int32_t>(searchAreaWidth, searchAreaWidth >> 1) + 7) & ~0x7);
                    searchAreaHeight = (std::int16_t)std::min<std::int32_t>(searchAreaHeight, searchAreaHeight >> 1);
                    searchAreaHeight = (std::int16_t)std::max<std::int32_t>(3, searchAreaHeight);
                }
            }
            xSearchAreaOrigin = (std::int16_t)(xSearchCenter - (searchAreaWidth >> 1));
            ySearchAreaOrigin = (std::int16_t)(ySearchCenter - (searchAreaHeight >> 1));

            // Correct the left edge of the Search Area if it is not on the
            // reference Picture
            xSearchAreaOrigin = ((orgX + xSearchAreaOrigin) < -padWidth) ? (std::int16_t)(-padWidth - orgX)
                                                                         : xSearchAreaOrigin;
            searchAreaWidth = ((orgX + xSearchAreaOrigin) < -padWidth)
                ? (std::int16_t)(searchAreaWidth - (-padWidth - (std::int16_t)(orgX + xSearchAreaOrigin)))
                : searchAreaWidth;
            // Correct the right edge of the Search Area if its not on the
            // reference Picture
            xSearchAreaOrigin = ((orgX + xSearchAreaOrigin) > (std::int16_t)pictureWidth - 1)
                ? (std::int16_t)(xSearchAreaOrigin -
                    ((orgX + xSearchAreaOrigin) - ((std::int16_t)pictureWidth - 1)))
                : xSearchAreaOrigin;

            searchAreaWidth = ((orgX + xSearchAreaOrigin + searchAreaWidth) > (std::int16_t)pictureWidth)
                ? (std::int16_t)std::max<std::int32_t>(
                      1, searchAreaWidth - ((orgX + xSearchAreaOrigin + searchAreaWidth) - (std::int16_t)pictureWidth))
                : searchAreaWidth;

            // Constrain x_ME to be a multiple of 8 (round down as cropping
            // already performed)
            searchAreaWidth = (searchAreaWidth < 8) ? searchAreaWidth : (std::int16_t)(searchAreaWidth & ~0x07);

            // Correct the top edge of the Search Area if it is not on the
            // reference Picture
            ySearchAreaOrigin = ((orgY + ySearchAreaOrigin) < -padHeight) ? (std::int16_t)(-padHeight - orgY)
                                                                          : ySearchAreaOrigin;
            searchAreaHeight = ((orgY + ySearchAreaOrigin) < -padHeight)
                ? (std::int16_t)(searchAreaHeight - (-padHeight - (std::int16_t)(orgY + ySearchAreaOrigin)))
                : searchAreaHeight;
            // Correct the bottom edge of the Search Area if its not on the
            // reference Picture
            ySearchAreaOrigin = ((orgY + ySearchAreaOrigin) > (std::int16_t)pictureHeight - 1)
                ? (std::int16_t)(ySearchAreaOrigin -
                    ((orgY + ySearchAreaOrigin) - ((std::int16_t)pictureHeight - 1)))
                : ySearchAreaOrigin;
            searchAreaHeight = (orgY + ySearchAreaOrigin + searchAreaHeight > (std::int16_t)pictureHeight)
                ? (std::int16_t)std::max<std::int32_t>(
                      1, searchAreaHeight -
                          ((orgY + ySearchAreaOrigin + searchAreaHeight) - (std::int16_t)pictureHeight))
                : searchAreaHeight;

            xTopLeftSearchRegion = (std::int16_t)(b64OriginX) - (kMeFilterTap >> 1) + xSearchAreaOrigin;
            yTopLeftSearchRegion = (std::int16_t)(b64OriginY) - (kMeFilterTap >> 1) + ySearchAreaOrigin;
            searchRegionIndex = (xTopLeftSearchRegion) + (yTopLeftSearchRegion) * (std::int32_t)refPicPtr->yStride;
            meCtx.integerBufferPtr[listIndex][refPicIndex] = &(refPicPtr->yBuffer[searchRegionIndex]);
            meCtx.interpolatedFullStride[listIndex][refPicIndex] = refPicPtr->yStride;

            // Move to the top left of the search region
            xTopLeftSearchRegion = (std::int16_t)(b64OriginX) + xSearchAreaOrigin;
            yTopLeftSearchRegion = (std::int16_t)(b64OriginY) + ySearchAreaOrigin;
            openLoopMeFullpelSearchSblock(meCtx,
                                          listIndex,
                                          refPicIndex,
                                          xSearchAreaOrigin,
                                          ySearchAreaOrigin,
                                          searchAreaWidth,
                                          searchAreaHeight);
        }
    }
}

// motion_estimation.c:1971-2019 hme_level2_b64, verbatim.
void hmeLevel2B64(MeCtx& meCtx, std::uint32_t orgX, std::uint32_t orgY, std::uint64_t pictureNumber) {
    const std::uint32_t blockWidth = meCtx.b64Width;
    const std::uint32_t blockHeight = meCtx.b64Height;
    // List Loop
    const std::uint8_t numOfListToSearch = meCtx.numOfListToSearch;
    for (int listIndex = 0; listIndex < numOfListToSearch; ++listIndex) {
        // Ref Picture Loop
        const std::uint8_t numOfRefPicToSearch = meCtx.numOfRefPicToSearch[listIndex];
        for (std::uint8_t refPicIndex = 0; refPicIndex < numOfRefPicToSearch; ++refPicIndex) {
            std::uint16_t dist = 0;
            const RefPic& refPic =
                getMeReference(meCtx.meDsRefArray[listIndex][refPicIndex], 2, pictureNumber, &dist);

            if (meCtx.temporalLayerIndex > 0 || listIndex == 0) {
                for (std::uint8_t srH = 0; srH < meCtx.numHmeSaH; srH++) {
                    for (std::uint8_t srW = 0; srW < meCtx.numHmeSaW; srW++) {
                        if (meCtx.prevMeStageBasedExitTh) {
                            if (meCtx.hmeLevel1Sad[listIndex][refPicIndex][srW][srH] <
                                (meCtx.prevMeStageBasedExitTh >> 2)) {
                                meCtx.xHmeLevel2SearchCenter[listIndex][refPicIndex][srW][srH] =
                                    meCtx.xHmeLevel1SearchCenter[listIndex][refPicIndex][srW][srH];
                                meCtx.yHmeLevel2SearchCenter[listIndex][refPicIndex][srW][srH] =
                                    meCtx.yHmeLevel1SearchCenter[listIndex][refPicIndex][srW][srH];
                                meCtx.hmeLevel2Sad[listIndex][refPicIndex][srW][srH] =
                                    meCtx.hmeLevel1Sad[listIndex][refPicIndex][srW][srH];
                                continue;
                            }
                        }

                        hmeLevel2(meCtx,
                                  (std::int16_t)orgX,
                                  (std::int16_t)orgY,
                                  blockWidth,
                                  blockHeight,
                                  refPic,
                                  (std::int16_t)meCtx.hmeL2Sa.width,
                                  (std::int16_t)meCtx.hmeL2Sa.height,
                                  meCtx.xHmeLevel1SearchCenter[listIndex][refPicIndex][srW][srH],
                                  meCtx.yHmeLevel1SearchCenter[listIndex][refPicIndex][srW][srH],
                                  &(meCtx.hmeLevel2Sad[listIndex][refPicIndex][srW][srH]),
                                  &(meCtx.xHmeLevel2SearchCenter[listIndex][refPicIndex][srW][srH]),
                                  &(meCtx.yHmeLevel2SearchCenter[listIndex][refPicIndex][srW][srH]));
                    }
                }
            }
        }  // End ref pic loop
    }  // End list loop
}

// motion_estimation.c:2636-2735 perform_gm_detection, verbatim. The
// pcs->ppcs/scs window travels as PcsCtx (enableMe8x8/enableMe16x16,
// sbResults, maxCand, rcMeAllowGm, gmEnabled, inputResolution480pOrBelow);
// the Mv components via the definitions.h:2036-2037 _MVXT/_MVYT twins.
void performGmDetection(PcsCtx& pcs, std::uint32_t b64Index, const MeCtx& meCtx) {
    std::uint64_t perSigCnt[kMaxNumOfRefPicList][kRefListMaxDepth][kNumMvComponents][kNumMvHist];
    std::uint64_t totCnt = 0;
    std::memset(perSigCnt, 0, sizeof(perSigCnt));

    if (pcs.inputResolution480pOrBelow) {
        for (unsigned i = 0; i < 64; i++) {
            std::uint8_t nIdx = (std::uint8_t)(21 + i);
            if (!pcs.enableMe8x8) {
                if (nIdx >= kMaxSb64PuCountNo8x8) {
                    nIdx = meIdx85To16x16Conversion[nIdx - kMaxSb64PuCountNo8x8];
                }
                if (!pcs.enableMe16x16) {
                    if (nIdx >= kMaxSb64PuCountWo16x16) {
                        nIdx = meIdx16x16ToParent32x32Conversion[nIdx - kMaxSb64PuCountWo16x16];
                    }
                }
            }
            const MeCandidate* meCandidate = &(pcs.sbResults->meCandidateArray[nIdx * pcs.maxCand]);

            const std::uint32_t listIndex = (meCandidate->direction == 0 || meCandidate->direction == 2)
                ? meCandidate->ref0List
                : meCandidate->ref1List;
            const std::uint32_t refPicIndex = (meCandidate->direction == 0 || meCandidate->direction == 2)
                ? meCandidate->refIdxL0
                : meCandidate->refIdxL1;

            // Active block detection
            const int activeTh = 4;
            const int mx = (int)mvxt(meCtx.pSbBestMv[listIndex][refPicIndex][nIdx]) * 4;
            if (mx < -activeTh) {
                perSigCnt[listIndex][refPicIndex][0][0]++;
            } else if (mx > activeTh) {
                perSigCnt[listIndex][refPicIndex][0][1]++;
            }
            const int my = (int)mvyt(meCtx.pSbBestMv[listIndex][refPicIndex][nIdx]) * 4;
            if (my < -activeTh) {
                perSigCnt[listIndex][refPicIndex][1][0]++;
            } else if (my > activeTh) {
                perSigCnt[listIndex][refPicIndex][1][1]++;
            }

            totCnt++;
        }
    } else {
        for (unsigned i = 0; i < 16; i++) {
            std::uint8_t nIdx = (std::uint8_t)(5 + i);
            if (!pcs.enableMe16x16) {
                if (nIdx >= kMaxSb64PuCountWo16x16) {
                    nIdx = meIdx16x16ToParent32x32Conversion[nIdx - kMaxSb64PuCountWo16x16];
                }
            }
            const MeCandidate* meCandidate = &(pcs.sbResults->meCandidateArray[nIdx * pcs.maxCand]);

            const std::uint32_t listIndex = (meCandidate->direction == 0 || meCandidate->direction == 2)
                ? meCandidate->ref0List
                : meCandidate->ref1List;
            const std::uint32_t refPicIndex = (meCandidate->direction == 0 || meCandidate->direction == 2)
                ? meCandidate->refIdxL0
                : meCandidate->refIdxL1;

            // Active block detection
            const int activeTh = 32;
            const int mx = (int)mvxt(meCtx.pSbBestMv[listIndex][refPicIndex][nIdx]) * 4;
            if (mx < -activeTh) {
                perSigCnt[listIndex][refPicIndex][0][0]++;
            } else if (mx > activeTh) {
                perSigCnt[listIndex][refPicIndex][0][1]++;
            }
            const int my = (int)mvyt(meCtx.pSbBestMv[listIndex][refPicIndex][nIdx]) * 4;
            if (my < -activeTh) {
                perSigCnt[listIndex][refPicIndex][1][0]++;
            } else if (my > activeTh) {
                perSigCnt[listIndex][refPicIndex][1][1]++;
            }

            totCnt++;
        }
    }

    for (int l = 0; l < kMaxNumOfRefPicList; l++) {
        for (int r = 0; r < kRefListMaxDepth; r++) {
            for (int c = 0; c < kNumMvComponents; c++) {
                for (int s = 0; s < kNumMvHist; s++) {
                    if (perSigCnt[l][r][c][s] > (totCnt / 2)) {
                        pcs.rcMeAllowGm[b64Index] = 1;
                        break;
                    }
                }
            }
        }
    }
}

// motion_estimation.c:2888-2963 svt_aom_motion_estimation_b64, verbatim. The
// pcs->ppcs/input_ptr window travels as PcsCtx + MeEntryCtx; the callees are
// the landed A3F drivers (hmeB64 / integerSearchB64 take their frame scalars
// as parameters) and the landed A3M helpers (static bypass, prune, candidate
// construct trio, computeDistortion).
void motionEstimationB64(PcsCtx& pcs, std::uint32_t b64Index, std::uint32_t b64OriginX,
                         std::uint32_t b64OriginY, MeCtx& meCtx, const MeEntryCtx& frame) {
    const std::uint32_t numOfListToSearch = meCtx.numOfListToSearch;

    // input picture width and height might be disaligned after resizing
    // we use aligned width and height to avoid disalignment of calculation
    // of block size
    const std::uint16_t alignedWidth = (std::uint16_t)((frame.inputWidth + 7) & ~7);
    const std::uint16_t alignedHeight = (std::uint16_t)((frame.inputHeight + 7) & ~7);
    meCtx.b64Width = (alignedWidth - b64OriginX) < 64u ? (std::uint32_t)(alignedWidth - b64OriginX) : 64u;
    meCtx.b64Height = (alignedHeight - b64OriginY) < 64u ? (std::uint32_t)(alignedHeight - b64OriginY) : 64u;

    // pruning of the references is not done for alt-ref / when HMeLevel2 not
    // done
    const bool pruneRef = meCtx.enableHmeFlag && meCtx.meType != kMeMctf;
    // Initialize ME/HME buffers. This MUST run for every b64, including the
    // static-b64 bypass below (init_me_hme_data zeroes p_sb_best_mv across
    // all lists/refs and resets the per-ref search_results).
    initMeHmeData(meCtx);
    if (!meStaticB64Bypass(meCtx, b64OriginX, b64OriginY)) {
        // HME: Perform Hierarchical Motion Estimation for all reference
        // frames for the current 64x64 block.
        hmeB64(meCtx, b64OriginX, b64OriginY, frame.pictureNumber, frame.frameBoosted, frame.frameLeaf,
               frame.hierarchicalLevels, frame.similarBrightnessRefs);

        if (meCtx.meType == kMeMctf && meCtx.searchResults[0][0].hmeSad < meCtx.tfMeExitTh) {
            meCtx.tfUsePred64x64OnlyTh = (std::uint8_t)~0;
            return;
        }
        // prune the reference frames based on the HME outputs.
        if (pruneRef) {
            hmePruneRefAndAdjustSr(meCtx);
        }
        // Full pel: Perform the Integer Motion Estimation on the allowed
        // reference frames.
        integerSearchB64(meCtx, b64OriginX, b64OriginY, frame.alignedWidth, frame.alignedHeight,
                         frame.pictureNumber, frame.ahdError, frame.enhancedPicW, frame.enhancedPicH,
                         frame.inputResolution);

        // prune the reference frames
        if (pruneRef && meCtx.enableMeHmeRefPruning) {
            mePruneRef(meCtx);
        }
    }

    if (meCtx.meType != kMeMctf) {
        if (meCtx.numOfRefPicToSearch[0] == 1 && meCtx.numOfRefPicToSearch[1] == 0) {
            constructMeCandidateArraySingleRef(pcs, meCtx, numOfListToSearch);
        } else if (meCtx.numOfRefPicToSearch[0] == 1 && meCtx.numOfRefPicToSearch[1] == 1) {
            constructMeCandidateArrayMrpOff(pcs, meCtx, numOfListToSearch);
        } else {
            constructMeCandidateArray(pcs, meCtx, numOfListToSearch);
        }
        // Save the distortion per block size
        computeDistortion(pcs, b64Index, meCtx);

        // Perform GM detection if GM is enabled
        pcs.rcMeAllowGm[b64Index] = 0;

        if (pcs.gmEnabled) {
            performGmDetection(pcs, b64Index, meCtx);
        }
    }
}

}  // namespace motion
