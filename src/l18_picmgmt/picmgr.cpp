// l18_picmgmt - pic_manager_process.c port. See picmgr.h for the span map.
#include "picmgr.h"

namespace l18_picmgmt {

// heap_swap (pic_manager_process.c:64-:68).
void heapSwap(std::uint64_t* heap, int i, int j) {
    std::uint64_t t = heap[i];
    heap[i] = heap[j];
    heap[j] = t;
}

// heap_sift_up (:71-:80): restore the heap property upward after insertion.
void heapSiftUp(std::uint64_t* heap, int index) {
    while (index > 0) {
        int parent = (index - 1) >> 1;
        if (heap[parent] <= heap[index]) {
            break;
        }
        heapSwap(heap, parent, index);
        index = parent;
    }
}

// heap_sift_down (:83-:103): restore the heap property downward after removal.
void heapSiftDown(std::uint64_t* heap, int count, int index) {
    for (;;) {
        int left = (index << 1) + 1;
        int right = left + 1;
        int min = index;

        if (left < count && heap[left] < heap[min]) {
            min = left;
        }
        if (right < count && heap[right] < heap[min]) {
            min = right;
        }

        if (min == index) {
            break;
        }

        heapSwap(heap, index, min);
        index = min;
    }
}

// heap_min (:106-:108).
std::uint64_t heapMin(const std::uint64_t* heap, int count) {
    return (count > 0) ? heap[0] : UINT64_MAX;
}

// heap_pop_min (:111-:118).
std::uint64_t heapPopMin(std::uint64_t* heap, int* countIo) {
    int count = *countIo;
    std::uint64_t val = heap[0];
    heap[0] = heap[--count];
    heapSiftDown(heap, count, 0);
    *countIo = count;
    return val;
}

// heap_push (:122-:131).
bool heapPush(std::uint64_t* heap, int* countIo, int capacity, std::uint64_t value) {
    int count = *countIo;
    if (count == capacity) {
        return false; // heap full, drop or handle overflow
    }
    heap[count] = value;
    heapSiftUp(heap, count);
    *countIo = count + 1;
    return true;
}

// ---------------------------------------------------------------------------
// pic_manager_queue.c + pic_manager_process.c spans.
// ---------------------------------------------------------------------------

// svt_aom_reference_queue_entry_ctor (pic_manager_queue.c:24-:28). The
// dctor assignment is parked (the reference's dctor is a no-op shell).
void referenceQueueEntryCtor(RefQueueEntry* entry) {
    entry->pictureNumber = ~0u;
    entry->isValid = 0;
}

// search_ref_in_ref_queue (pic_manager_process.c:178-:188).
RefQueueEntry* searchRefInRefQueue(EncCtxCarrier* encCtx, std::uint64_t refPoc) {
    RefQueueEntry* refPicEntry = nullptr;
    for (std::uint32_t i = 0; i < encCtx->refPicListLength; i++) {
        refPicEntry = encCtx->refPicList[i];
        if (refPicEntry->isValid && refPicEntry->pictureNumber == refPoc) {
            return refPicEntry;
        }
    }
    return nullptr;
}

// get_token_alloc (pic_manager_process.c:31-:43). ALIGN_POWER_OF_TWO
// (definitions.h:996) inlined; AOMMIN(2, num_planes) kept.
unsigned getTokenAlloc(int mbRows, int mbCols, int sbSizeLog2, int numPlanes) {
    // Calculate the maximum number of max superblocks in the image.
    const int shift = sbSizeLog2 - 4;
    const int sbSize = 1 << sbSizeLog2;
    const int sbSizeSquare = sbSize * sbSize;
    const int sbRows = (((mbRows) + ((1 << shift) - 1)) & ~((1 << shift) - 1)) >> shift;
    const int sbCols = (((mbCols) + ((1 << shift) - 1)) & ~((1 << shift) - 1)) >> shift;

    // One palette token for each pixel. There can be palettes on two planes.
    const int sbPaletteToks = (numPlanes < 2 ? numPlanes : 2) * sbSizeSquare;

    return (unsigned)(sbRows * sbCols * sbPaletteToks);
}

// ---------------------------------------------------------------------------
// PM2: svt_aom_init_enc_dec_segement (pic_manager_process.c:190-:269).
// ---------------------------------------------------------------------------

void initEncDecSegment(PicMgrPpcsCarrier* ppcs) {
    // :192-:193 - the uint8-truncated SB dims off the ALIGNED dims.
    std::uint8_t picWidthInSb = (std::uint8_t)((ppcs->alignedWidth + ppcs->sbSize - 1) / ppcs->sbSize);
    std::uint8_t pictureHeightInSb = (std::uint8_t)((ppcs->alignedHeight + ppcs->sbSize - 1) / ppcs->sbSize);
    // :194 svt_aom_set_tile_info(ppcs) - PARKED; the tiles_info carrier is
    // the input.
    int sbSizeLog2 = ppcs->sbSizeLog2;
    std::uint32_t encDecSegColCnt = ppcs->encDecSegColCount;
    std::uint32_t encDecSegRowCnt = ppcs->encDecSegRowCount;
    const int tileCols = ppcs->tiles.tileCols;
    const int tileRows = ppcs->tiles.tileRows;
    std::uint8_t tileGroupCols = tileCols < ppcs->tileGroupColCountArray ? (std::uint8_t)tileCols
                                                                         : ppcs->tileGroupColCountArray;
    std::uint8_t tileGroupRows = tileRows < ppcs->tileGroupRowCountArray ? (std::uint8_t)tileRows
                                                                         : ppcs->tileGroupRowCountArray;

    if (tileGroupCols * tileGroupRows > 1) {
        encDecSegColCnt = encDecSegColCnt < (std::uint8_t)(picWidthInSb / tileGroupCols)
            ? encDecSegColCnt
            : (std::uint8_t)(picWidthInSb / tileGroupCols);
        encDecSegRowCnt = encDecSegRowCnt < (std::uint8_t)(pictureHeightInSb / tileGroupRows)
            ? encDecSegRowCnt
            : (std::uint8_t)(pictureHeightInSb / tileGroupRows);
    }
    ppcs->tileGroupColsOut = tileGroupCols;
    ppcs->tileGroupRowsOut = tileGroupRows;

    // The MIN's uint8_t narrowing (:205-:206) binds at the comparison: the
    // clamped counts keep the reference's (uint8_t) truncation on the
    // group-derived bound only. Re-derive exactly as written:
    //   enc_dec_seg_col_cnt = MIN(enc_dec_seg_col_cnt, (uint8_t)(w/g))
    // The comparison promotes both to int, so a truncated bound below 256
    // is exact; the seg counts themselves stay uint32.

    std::vector<std::uint8_t> tileGroupColStartTileIdx(1024, 0);
    std::vector<std::uint8_t> tileGroupRowStartTileIdx(1024, 0);

    // Get the tile start index for tile group (:215-:220).
    for (std::uint8_t c = 0; c <= tileGroupCols; c++) {
        tileGroupColStartTileIdx[c] = (std::uint8_t)(c * tileCols / tileGroupCols);
    }
    for (std::uint8_t r = 0; r <= tileGroupRows; r++) {
        tileGroupRowStartTileIdx[r] = (std::uint8_t)(r * tileRows / tileGroupRows);
    }
    for (std::uint8_t r = 0; r < tileGroupRows; r++) {
        for (std::uint8_t c = 0; c < tileGroupCols; c++) {
            std::uint16_t tileGroupIdx = (std::uint16_t)(r * tileGroupCols + c);
            std::uint16_t topLeftTileColIdx = tileGroupColStartTileIdx[c];
            std::uint16_t topLeftTileRowIdx = tileGroupRowStartTileIdx[r];
            std::uint16_t bottomRightTileColIdx = tileGroupColStartTileIdx[c + 1];
            std::uint16_t bottomRightTileRowIdx = tileGroupRowStartTileIdx[r + 1];

            TileGroupInfo* tgInfoPtr = &ppcs->tileGroupInfo[tileGroupIdx];

            tgInfoPtr->tileGroupTileStartX = topLeftTileColIdx;
            tgInfoPtr->tileGroupTileEndX = bottomRightTileColIdx;

            tgInfoPtr->tileGroupTileStartY = topLeftTileRowIdx;
            tgInfoPtr->tileGroupTileEndY = bottomRightTileRowIdx;

            tgInfoPtr->tileGroupSbStartX =
                (std::uint16_t)(ppcs->tiles.tileColStartMi[topLeftTileColIdx] >> sbSizeLog2);
            tgInfoPtr->tileGroupSbStartY =
                (std::uint16_t)(ppcs->tiles.tileRowStartMi[topLeftTileRowIdx] >> sbSizeLog2);

            // Get the SB end of the bottom right tile (:243-:246).
            tgInfoPtr->tileGroupSbEndX =
                (std::uint16_t)(ppcs->tiles.tileColStartMi[bottomRightTileColIdx] >> sbSizeLog2);
            tgInfoPtr->tileGroupSbEndY =
                (std::uint16_t)(ppcs->tiles.tileRowStartMi[bottomRightTileRowIdx] >> sbSizeLog2);

            // Get the width/height of tile group in SB (:249-:251).
            tgInfoPtr->tileGroupHeightInSb = tgInfoPtr->tileGroupSbEndY - tgInfoPtr->tileGroupSbStartY;
            tgInfoPtr->tileGroupWidthInSb = tgInfoPtr->tileGroupSbEndX - tgInfoPtr->tileGroupSbStartX;

            // Init segments within the tile group (:254-:258).
            segInit(ppcs->encDecSegmentCtrl[tileGroupIdx], encDecSegColCnt, encDecSegRowCnt,
                    tgInfoPtr->tileGroupWidthInSb, tgInfoPtr->tileGroupHeightInSb);
            // Enable tile parallelism in Entropy Coding stage (:260-:264).
            for (std::uint16_t s = topLeftTileRowIdx; s < bottomRightTileRowIdx; s++) {
                for (std::uint16_t d = topLeftTileColIdx; d < bottomRightTileColIdx; d++) {
                    std::uint16_t tileIdx = (std::uint16_t)(s * tileCols + d);
                    ppcs->ecTileDone[tileIdx] = false;
                }
            }
            ppcs->entropyCodingPicResetFlag = true;
        }
    }
}

// The dims of superres_setup_child_pcs (pic_manager_process.c:277-:283 and
// :311). The uint8 locals (:274-:275) truncate at 256 SBs - pinned.
SbDims superresDims(std::uint32_t alignedWidth, std::uint32_t alignedHeight, std::uint32_t sbSize) {
    SbDims d;
    std::uint8_t picWidthInSb = (std::uint8_t)((alignedWidth + sbSize - 1) / sbSize);
    std::uint8_t pictureHeightInSb = (std::uint8_t)((alignedHeight + sbSize - 1) / sbSize);
    d.picWidthInSb = picWidthInSb;
    d.picHeightInSb = pictureHeightInSb;
    d.sbTotalCount = picWidthInSb * pictureHeightInSb;
    d.miStride = (std::uint32_t)(picWidthInSb * (sbSize >> miSizeLog2));
    return d;
}

// The kernel-iter twin (pic_manager_process.c:709-:710 and :755): uint16
// locals, no truncation.
SbDims kernelSbDims(std::uint32_t alignedWidth, std::uint32_t alignedHeight, std::uint32_t sbSize) {
    SbDims d;
    std::uint16_t picWidthInSb = (std::uint16_t)((alignedWidth + sbSize - 1) / sbSize);
    std::uint16_t pictureHeightInSb = (std::uint16_t)((alignedHeight + sbSize - 1) / sbSize);
    d.picWidthInSb = picWidthInSb;
    d.picHeightInSb = pictureHeightInSb;
    d.sbTotalCount = picWidthInSb * pictureHeightInSb;
    d.miStride = (std::uint32_t)(picWidthInSb * (sbSize >> miSizeLog2));
    return d;
}

// ---------------------------------------------------------------------------
// PM3: the kernel ref-queue state machine.
// ---------------------------------------------------------------------------

// get_list_idx / get_ref_frame_idx (inter_prediction.h:505-:515) -
// DUPLICATED from l17 (l18 cannot link l17; the SYM1 wb-trio precedent).
// ref_type_to_list_idx = {0, 0, 0, 0, 0, 1, 1, 1};
// ref_type_to_ref_idx = {0, 0, 1, 2, 3, 0, 1, 2}.
namespace {
std::uint8_t getListIdx(std::uint8_t refType) {
    static const std::uint8_t kRefTypeToListIdx[kInterRefs + 1 + 1] = {0, 0, 0, 0, 0, 1, 1, 1};
    return kRefTypeToListIdx[refType];
}
std::uint8_t getRefFrameIdx(std::uint8_t refType) {
    static const std::uint8_t kRefTypeToRefIdx[kInterRefs + 1 + 1] = {0, 0, 1, 2, 3, 0, 1, 2};
    return kRefTypeToRefIdx[refType];
}
} // namespace

// The input-queue slot assignment (:421-:429).
int inputQueueAssign(std::vector<InputQueueEntry*>& list, Wrapper* wrapper) {
    for (std::uint32_t inputListIdx = 0; inputListIdx < list.size(); inputListIdx++) {
        InputQueueEntry* inputEntry = list[inputListIdx];
        // If list entry available, add input pic to that slot
        if (inputEntry->inputObjectPtr == nullptr) {
            inputEntry->inputObjectPtr = wrapper;
            return (int)inputListIdx;
        }
    }
    return -1;
}

// The ref-queue entry open (:434-:456).
RefQueueEntry* refQueueOpenEntry(EncCtxCarrier* encCtx, const PcsRefInfo& pcs, EbError* err) {
    RefQueueEntry* refEntry = nullptr;
    *err = EbError::None;
    for (std::uint32_t i = 0; i < encCtx->refPicListLength; i++) {
        refEntry = encCtx->refPicList[i];
        if (!refEntry->isValid) {
            refEntry->isValid = true;
            refEntry->pictureNumber = pcs.pictureNumber;
            refEntry->referenceObjectPtr = nullptr;
            refEntry->releaseEnable = true;
            refEntry->referenceAvailable = false;
            refEntry->sliceType = pcs.sliceType;
            refEntry->temporalLayerIndex = pcs.temporalLayerIndex;
            refEntry->frameContextUpdated = false;
            refEntry->isAltRef = pcs.isAltRef;
            refEntry->feedbackArrived = false;
            refEntry->isRef = pcs.isRef;
            refEntry->decodeOrder = pcs.decodeOrder;
            refEntry->refreshFrameMask = pcs.refreshFrameMask;
            refEntry->decOrderOfLastRef = 0xFFFFFFFFFFFFFFFFull; // UINT64_MAX, :455
            refEntry->frameEndCdfUpdateRequired = pcs.frameEndCdfUpdateMode;
            return refEntry;
        }
        // Check if the reference list is full - the CHECK_REPORT_ERROR
        // (EB_ENC_PM_ERROR5) fires on the last entry; mapped to the error
        // return here (named deviation).
        if (i == encCtx->refPicListLength - 1) {
            *err = EbError::Assert;
            return nullptr;
        }
    }
    // Empty list: the loop never ran; the reference's CHECK fires through
    // the same EB_ENC_PM_ERROR5 path only when i reaches length-1, so an
    // empty list is unreachable there (length >= 1 in the reference).
    return nullptr;
}

// The reference-match assignment (:471-:486).
RefQueueEntry* refQueueAssignReference(EncCtxCarrier* encCtx, std::uint64_t picNum, Wrapper* refWrapper,
                                       EbError* err) {
    RefQueueEntry* refEntry = nullptr;
    *err = EbError::None;
    for (std::uint32_t i = 0; i < encCtx->refPicListLength; i++) {
        refEntry = encCtx->refPicList[i];
        if (refEntry->isValid && refEntry->pictureNumber == picNum) {
            // Assign the reference object if there is a match
            refEntry->referenceObjectPtr = refWrapper;
            // Set the reference availability
            refEntry->referenceAvailable = true;
            return refEntry;
        }
        // Check if the reference list is full (:481-:482).
        if (i == encCtx->refPicListLength - 1) {
            *err = EbError::Assert; // EB_ENC_PM_ERROR5
            return nullptr;
        }
    }
    return nullptr;
}

// The feedback mark (:495-:506).
RefQueueEntry* refQueueMarkFeedback(EncCtxCarrier* encCtx, std::uint64_t picNum) {
    for (std::uint32_t i = 0; i < encCtx->refPicListLength; i++) {
        RefQueueEntry* refEntry = encCtx->refPicList[i];
        if (refEntry->isValid && refEntry->pictureNumber == picNum) {
            // Set the feedback arrived
            refEntry->feedbackArrived = true;
            refEntry->frameContextUpdated = true;
            return refEntry;
        }
        // Sometimes the reference may not be in the queue (:503-:505) -
        // silently absent.
    }
    return nullptr;
}

// The B-slice availability chain (:572-:599).
bool refsAvailableForStart(const EncCtxCarrier* encCtx, const PcsRefInfo& entry, const ScsPmCarrier& scs) {
    bool refsAvailable = true;
    // For INTER frames, check that all references are available before
    // starting the pic
    if (entry.sliceType == B_SLICE) {
        for (int ref = 0; ref < kInterRefs; ref++) { // LAST..ALT
            if (!refsAvailable) {
                break;
            }
            // hardcode the reference for the overlay frame
            std::uint64_t refPoc = entry.isOverlay ? entry.pictureNumber : entry.refPocArray[ref];
            const RefQueueEntry* refEntry = searchRefInRefQueue(const_cast<EncCtxCarrier*>(encCtx), refPoc);

            refsAvailable = (refEntry == nullptr) ? false
                : (scs.rateControlMode && entry.temporalLayerIndex == 0 && !refEntry->feedbackArrived &&
                   !scs.terminatingSequenceFlagReceived)
                    ? false
                    : (entry.frameEndCdfUpdateMode && !refEntry->frameContextUpdated)
                        ? false
                        : refEntry->referenceAvailable;
        }
    }
    return refsAvailable;
}

// The start gate (:536-:570).
bool canStartEntry(const InputQueueEntry* slot, const PcsRefInfo& entry, const ScsPmCarrier& scs,
                   std::uint64_t ctxDecodeOrder, std::uint64_t pmgrDecOrder, std::uint64_t consecutiveDecOrder) {
    // If list entry invalid/unavailable, check next entry (:543-:545).
    if (slot == nullptr || slot->inputObjectPtr == nullptr) {
        return false;
    }
    if (entry.decodeOrder != ctxDecodeOrder && scs.enableDecOrder) {
        return false;
    }
    // pic mgr starts pictures in dec order (no need to wait for feedback)
    if (scs.enablePicMgrDecOrder) {
        if (entry.pictureNumber > 0 && entry.decodeOrder != pmgrDecOrder + 1) {
            return false;
        }
    }
    // Only start pictures that can be reached with the given number of
    // reference buffers (:559-:570).
    if (!scs.enableDecOrder &&
        entry.decodeOrder > (consecutiveDecOrder + scs.referencePictureBufferInitCount - kRefFrames)) {
        return false;
    }
    return true;
}

// The decode-order advance (:683-:707).
void advanceDecOrder(DecOrderState* st, std::uint64_t entryDecodeOrder, bool* restartList) {
    if (entryDecodeOrder == st->consecutiveDecOrder + 1) {
        // Next expected picture arrived
        st->consecutiveDecOrder++;
        // Consume consecutive values already waiting in the heap
        while (st->count > 0 && heapMin(st->heap.data(), st->count) == st->consecutiveDecOrder + 1) {
            heapPopMin(st->heap.data(), &st->count);
            st->consecutiveDecOrder++;
        }
        *restartList = true;
    } else if (entryDecodeOrder > st->consecutiveDecOrder) {
        // Out-of-order arrival, push directly
        heapPush(st->heap.data(), &st->count, st->capacity, entryDecodeOrder);
    }
    // An at-or-below arrival falls through: neither advanced nor queued.
}

// The dec_order_of_last_ref marking (:888-:898).
void markDecOrderOfLastRef(EncCtxCarrier* encCtx, const PcsRefInfo& entryPpcs) {
    for (std::uint32_t i = 0; i < encCtx->refPicListLength; i++) {
        RefQueueEntry* refEntry = encCtx->refPicList[i];
        if (refEntry->isValid) {
            for (std::uint8_t idx = 0; idx < entryPpcs.releasedPicsCount; idx++) {
                if (refEntry->decodeOrder == entryPpcs.releasedPics[idx]) {
                    refEntry->decOrderOfLastRef = entryPpcs.decodeOrder;
                }
            }
        }
    }
}

// The release sweep (:903-:923).
int releaseReadyRefEntries(EncCtxCarrier* encCtx, std::uint64_t consecutiveDecOrder, MuxingQueue* emptyQueue) {
    int released = 0;
    for (std::uint32_t i = 0; i < encCtx->refPicListLength; i++) {
        RefQueueEntry* refEntry = encCtx->refPicList[i];
        if (refEntry->isValid) {
            // Remove the entry & release the reference if there are no
            // remaining references
            if (refEntry->decOrderOfLastRef <= consecutiveDecOrder && refEntry->releaseEnable &&
                refEntry->referenceAvailable && refEntry->referenceObjectPtr &&
                (!refEntry->frameEndCdfUpdateRequired || refEntry->frameContextUpdated)) {
                // Release the nominal live_count value
                releaseObject(refEntry->referenceObjectPtr, emptyQueue);
                refEntry->referenceObjectPtr = nullptr;
                refEntry->referenceAvailable = false;
                refEntry->isRef = false;
                refEntry->isValid = false;
                refEntry->frameContextUpdated = false;
                refEntry->feedbackArrived = false;
                // the ref_buffer_available_semaphore post - PARKED.
                ++released;
            }
        }
    }
    return released;
}

} // namespace l18_picmgmt
