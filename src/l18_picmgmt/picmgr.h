// l18_picmgmt - pic_manager_process.c spans (PICMGR).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/pic_manager_process.c,
// pic_manager_queue.h. Struct-free carrier pattern (the RE8A DeblockContext
// precedent): the reference pokes EncodeContext / PictureParentControlSet /
// PictureControlSet; the carriers below hold EXACTLY the fields each ported
// span consumes. The EB_GET_FULL_OBJECT / svt_get_empty_object /
// svt_block_on_mutex walls thread as parameters or are parked.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace l18_picmgmt {

// ---------------------------------------------------------------------------
// pic_manager_process.c spans.
// ---------------------------------------------------------------------------

// The min-heap family (pic_manager_process.c:64-:131), file-local static in
// the reference; exported for direct testability (named deviation, the A10P
// file-local precedent). heapSwap is consumed by both sifts and stays a
// twin of :64-:68.

// heap_swap (:64-:68).
void heapSwap(std::uint64_t* heap, int i, int j);

// heap_sift_up (:71-:80).
void heapSiftUp(std::uint64_t* heap, int index);

// heap_sift_down (:83-:103).
void heapSiftDown(std::uint64_t* heap, int count, int index);

// heap_min (:106-:108): UINT64_MAX on an empty heap.
std::uint64_t heapMin(const std::uint64_t* heap, int count);

// heap_pop_min (:111-:118).
std::uint64_t heapPopMin(std::uint64_t* heap, int* countIo);

// heap_push (:122-:131): false when the heap is full, no growth.
bool heapPush(std::uint64_t* heap, int* countIo, int capacity, std::uint64_t value);

// ---------------------------------------------------------------------------
// pic_manager_queue.h carriers + pic_manager_process.c / pic_manager_queue.c
// spans.
// ---------------------------------------------------------------------------

// SliceType values the ref-queue entry carries (definitions.h:1694-:1700):
// only the enum identity is consumed by the ported spans.
enum SliceType { I_SLICE = 0, P_SLICE = 1, B_SLICE = 2 };

// ReferenceQueueEntry (pic_manager_queue.h:41-:62), verbatim fields; the
// dctor pointer is parked (the reference's is a no-op, :20-:22).
struct RefQueueEntry {
    std::uint64_t pictureNumber;
    std::uint64_t decodeOrder;
    void* referenceObjectPtr;
    bool releaseEnable;
    bool referenceAvailable;
    bool isRef;
    std::uint64_t rcGroupIndex;
    bool isAltRef;
    bool feedbackArrived;
    SliceType sliceType;
    std::uint8_t temporalLayerIndex;
    bool frameContextUpdated;
    std::uint8_t refreshFrameMask;
    std::uint64_t decOrderOfLastRef;
    bool frameEndCdfUpdateRequired;
    bool isValid;
};

// EncodeContext, minimal carry: only the ref-queue surface
// search_ref_in_ref_queue consumes (encode_context.h). The mutex is parked.
struct EncCtxCarrier {
    std::vector<RefQueueEntry*> refPicList;
    std::uint32_t refPicListLength;
};

// svt_aom_reference_queue_entry_ctor (pic_manager_queue.c:24-:28): the ~0u
// seed widened into the uint64 field and the invalid flag.
void referenceQueueEntryCtor(RefQueueEntry* entry);

// search_ref_in_ref_queue (pic_manager_process.c:178-:188): the first valid
// entry whose picture_number matches ref_poc, else NULL.
RefQueueEntry* searchRefInRefQueue(EncCtxCarrier* encCtx, std::uint64_t refPoc);

// get_token_alloc (pic_manager_process.c:31-:43): the palette-token budget.
// ALIGN_POWER_OF_TWO (definitions.h:996) and AOMMIN folded testably.
unsigned getTokenAlloc(int mbRows, int mbCols, int sbSizeLog2, int numPlanes);

} // namespace l18_picmgmt
