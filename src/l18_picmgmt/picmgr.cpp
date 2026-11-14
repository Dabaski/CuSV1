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

} // namespace l18_picmgmt
