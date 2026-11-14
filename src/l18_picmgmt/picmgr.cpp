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

} // namespace l18_picmgmt
