// l18_picmgmt - sys_resource_manager.c port. See srm.h for the span map.
#include "srm.h"

namespace l18_picmgmt {

// svt_fifo_push_back (sys_resource_manager.c:63-:78).
EbError fifoPushBack(Fifo* fifoPtr, Wrapper* wrapperPtr) {
    // If FIFO is empty
    if (fifoPtr->firstPtr == nullptr) {
        fifoPtr->firstPtr = wrapperPtr;
        fifoPtr->lastPtr = wrapperPtr;
    } else {
        fifoPtr->lastPtr->nextPtr = wrapperPtr;
        fifoPtr->lastPtr = wrapperPtr;
    }

    fifoPtr->lastPtr->nextPtr = nullptr;

    return EbError::None;
}

// svt_fifo_pop_front (:83-:96).
EbError fifoPopFront(Fifo* fifoPtr, Wrapper** wrapperPtr) {
    // Set wrapper_ptr to head of BufferPool
    *wrapperPtr = fifoPtr->firstPtr;

    // Update tail of BufferPool if the BufferPool is now empty
    fifoPtr->lastPtr = (fifoPtr->firstPtr == fifoPtr->lastPtr) ? nullptr : fifoPtr->lastPtr;

    // Update head of BufferPool
    fifoPtr->firstPtr = fifoPtr->firstPtr->nextPtr;

    return EbError::None;
}

// svt_fifo_peak_front (:906-:913).
bool fifoPeekFront(Fifo* fifoPtr) {
    if (fifoPtr->firstPtr == nullptr) {
        return true;
    } else {
        return false;
    }
}

// svt_circular_buffer_empty_check (:133-:137).
bool circEmptyCheck(CircBuffer* bufferPtr) {
    return ((bufferPtr->headIndex == bufferPtr->tailIndex) && (bufferPtr->array[bufferPtr->headIndex] == nullptr))
        ? true
        : false;
}

// svt_circular_buffer_pop_front (:142-:157).
EbError circPopFront(CircBuffer* bufferPtr, void** objectPtr) {
    // Copy the head of the buffer into the object_ptr
    *objectPtr = bufferPtr->array[bufferPtr->headIndex];
    bufferPtr->array[bufferPtr->headIndex] = nullptr;

    // Increment the head & check for rollover
    bufferPtr->headIndex = (bufferPtr->headIndex == bufferPtr->bufferTotalCount - 1)
        ? 0
        : bufferPtr->headIndex + 1;

    // Decrement the Current Count
    --bufferPtr->currentCount;

    return EbError::None;
}

// svt_circular_buffer_push_back (:162-:176).
EbError circPushBack(CircBuffer* bufferPtr, void* objectPtr) {
    // Copy the pointer into the array
    bufferPtr->array[bufferPtr->tailIndex] = objectPtr;

    // Increment the tail & check for rollover
    bufferPtr->tailIndex = (bufferPtr->tailIndex == bufferPtr->bufferTotalCount - 1)
        ? 0
        : bufferPtr->tailIndex + 1;

    // Increment the Current Count
    ++bufferPtr->currentCount;

    return EbError::None;
}

// svt_circular_buffer_push_front (:181-:195).
EbError circPushFront(CircBuffer* bufferPtr, void* objectPtr) {
    // Decrement the head_index
    bufferPtr->headIndex = (bufferPtr->headIndex == 0) ? bufferPtr->bufferTotalCount - 1
                                                       : bufferPtr->headIndex - 1;

    // Copy the pointer into the array
    bufferPtr->array[bufferPtr->headIndex] = objectPtr;

    // Increment the Current Count
    ++bufferPtr->currentCount;

    return EbError::None;
}

} // namespace l18_picmgmt
