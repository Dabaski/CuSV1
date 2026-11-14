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

} // namespace l18_picmgmt
