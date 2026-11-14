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

// ---------------------------------------------------------------------------
// SRM2: the wrapper state machine + muxing-queue assignation.
// ---------------------------------------------------------------------------

// svt_muxing_queue_assignation (:265-:301).
EbError muxingQueueAssignation(MuxingQueue* queuePtr) {
    // while loop
    while ((circEmptyCheck(queuePtr->objectQueue) == false) && (circEmptyCheck(queuePtr->processQueue) == false)) {
        // Get the next process
        Fifo* processFifoPtr = nullptr;
        circPopFront(queuePtr->processQueue, (void**)&processFifoPtr);

        // Get the next object
        Wrapper* wrapperPtr = nullptr;
        circPopFront(queuePtr->objectQueue, (void**)&wrapperPtr);

        // Block on the Process Fifo's Mutex - PARKED.
        // Put the object on the fifo
        fifoPushBack(processFifoPtr, wrapperPtr);

        // Release the Process Fifo's Mutex - PARKED.
        // Post the semaphore - PARKED.
    }

    return EbError::None;
}

// svt_muxing_queue_object_push_back (:306-:327).
EbError queueObjectPushBack(MuxingQueue* queuePtr, Wrapper* objectPtr) {
    circPushBack(queuePtr->objectQueue, objectPtr);

    muxingQueueAssignation(queuePtr);

    return EbError::None;
}

// svt_muxing_queue_object_push_front (:319-:327).
EbError queueObjectPushFront(MuxingQueue* queuePtr, Wrapper* objectPtr) {
    circPushFront(queuePtr->objectQueue, objectPtr);

    muxingQueueAssignation(queuePtr);

    return EbError::None;
}

// svt_object_release_enable (:348-:365).
EbError objectReleaseEnable(Wrapper* wrapperPtr) {
    wrapperPtr->releaseEnable = true;
    return EbError::None;
}

// svt_object_release_disable (:381-:398).
EbError objectReleaseDisable(Wrapper* wrapperPtr) {
    wrapperPtr->releaseEnable = false;
    return EbError::None;
}

// svt_object_inc_live_count (:414-:436).
EbError objectIncLiveCount(Wrapper* wrapperPtr, std::uint32_t incrementNumber) {
    if (wrapperPtr->liveCount == kObjectWrapperReleasedValue) {
        return EbError::Assert; // the reference asserts: "live_count should
                                // not be EB_ObjectWrapperReleasedValue when inc"
    }

    wrapperPtr->liveCount += incrementNumber;

    return EbError::None;
}

// svt_release_object (:653-:697).
EbError releaseObject(Wrapper* objectPtr, MuxingQueue* emptyQueue) {
    if (objectPtr->liveCount == kObjectWrapperReleasedValue) {
        return EbError::Assert; // "live_count should not be
                                // EB_ObjectWrapperReleasedValue when release"
    }

    // Decrement live_count
    objectPtr->liveCount = (objectPtr->liveCount == 0) ? objectPtr->liveCount : objectPtr->liveCount - 1;

    if ((objectPtr->releaseEnable == true) && (objectPtr->liveCount == 0)) {
        // Set live_count to EB_ObjectWrapperReleasedValue
        objectPtr->liveCount = kObjectWrapperReleasedValue;

        queueObjectPushFront(emptyQueue, objectPtr);
    }

    return EbError::None;
}

// svt_release_dual_object (:699-:745).
EbError releaseDualObject(Wrapper* objectPtr, Wrapper* secObjectPtr, MuxingQueue* emptyQueue) {
    if (objectPtr->liveCount == kObjectWrapperReleasedValue) {
        return EbError::Assert;
    }

    // Decrement live_count
    objectPtr->liveCount = (objectPtr->liveCount == 0) ? objectPtr->liveCount : objectPtr->liveCount - 1;

    if ((objectPtr->releaseEnable == true) && (objectPtr->liveCount == 0)) {
        // release the second object
        releaseObject(secObjectPtr, emptyQueue);

        // Set live_count to EB_ObjectWrapperReleasedValue
        objectPtr->liveCount = kObjectWrapperReleasedValue;

        queueObjectPushFront(emptyQueue, objectPtr);
    }

    return EbError::None;
}

// svt_get_empty_object (:776-:841), post-blocking portion.
EbError getEmptyObject(Fifo* emptyFifoPtr, Wrapper** wrapperDblPtr) {
    // Queue the Fifo requesting the empty fifo - PARKED.
    // Block on the counting Semaphore - PARKED.
    // Acquire lockout Mutex - PARKED.

    // Get the empty object
    fifoPopFront(emptyFifoPtr, wrapperDblPtr);

    // Reset the wrapper's live_count
    (*wrapperDblPtr)->liveCount = 0;

    // Object release enable
    (*wrapperDblPtr)->releaseEnable = true;

    // Release Mutex - PARKED.

    return EbError::None;
}

// svt_get_full_object (:858-:901), post-blocking portion.
EbError getFullObject(Fifo* fullFifoPtr, Wrapper** wrapperDblPtr) {
    // Queue the Fifo requesting the full fifo - PARKED.
    // Block on the counting Semaphore - PARKED.
    // Acquire lockout Mutex - PARKED.

    if (!fullFifoPtr->quitSignal) {
        fifoPopFront(fullFifoPtr, wrapperDblPtr);
    } else {
        *wrapperDblPtr = nullptr;
        return EbError::FifoShutdown;
    }

    // Release Mutex - PARKED.

    return EbError::None;
}

} // namespace l18_picmgmt
