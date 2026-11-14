// l18_picmgmt - sys_resource_manager.c spans (SRM).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/sys_resource_manager.c,
// sys_resource_manager.h. The queue-index/state math is 1:1; the
// mutex/semaphore bodies (svt_fifo_ctor :36-:58, svt_fifo_dctor :27-:31,
// svt_fifo_shutdown :98-:110, the lockout_mutex blocks inside the wrapper
// state machine) are PARKED. The CONFIG_SINGLE_THREAD_KERNEL branches are
// DEAD in the pinned build (the define exists nowhere - grep-verified) and
// are excluded, the NEW_DIAMOND_SEARCH precedent.
#pragma once

#include <cstdint>
#include <vector>

namespace l18_picmgmt {

enum class EbError { None = 0, FifoShutdown = 1, Assert = 2 };

// EB_ObjectWrapperReleasedValue (sys_resource_manager.h:24): ~0u.
constexpr std::uint32_t kObjectWrapperReleasedValue = 0xFFFFFFFFu;

// EbObjectWrapper (sys_resource_manager.h:32-:59), minimal carry: the fields
// the queue math and the live-count state machine touch. dctor /
// object_destroyer / system_resource_ptr are parked (the lifecycle shell).
struct Wrapper {
    void* objectPtr;
    std::uint32_t liveCount;
    bool releaseEnable;
    Wrapper* nextPtr;
};

// EbFifo (sys_resource_manager.h:69-:92), minimal carry: the linked-list
// heads and the quit signal; the semaphore/mutex handles are parked.
struct Fifo {
    Wrapper* firstPtr;
    Wrapper* lastPtr;
    bool quitSignal;
};

// EbCircularBuffer (sys_resource_manager.h:97-:104); array_ptr carries as a
// std::vector the caller sizes to buffer_total_count (the ctor shell
// parked, the A10P standard-heap precedent).
struct CircBuffer {
    std::vector<void*> array;
    std::uint32_t headIndex;
    std::uint32_t tailIndex;
    std::uint32_t bufferTotalCount;
    std::uint32_t currentCount;
};

// svt_fifo_push_back (sys_resource_manager.c:63-:78).
EbError fifoPushBack(Fifo* fifoPtr, Wrapper* wrapperPtr);

// svt_fifo_pop_front (:83-:96). Precondition: the fifo is non-empty - the
// reference derefs first_ptr unconditionally (its callers are
// semaphore-gated); an empty-pop is the reference's own UB and the port
// keeps the same unguarded path (named deviation: no added check).
EbError fifoPopFront(Fifo* fifoPtr, Wrapper** wrapperPtr);

// svt_fifo_peak_front (:906-:913): true when empty.
bool fifoPeekFront(Fifo* fifoPtr);

// svt_circular_buffer_empty_check (:133-:137): head==tail AND
// array[head]==NULL.
bool circEmptyCheck(CircBuffer* bufferPtr);

// svt_circular_buffer_pop_front (:142-:157): hands out array[head], nulls
// the slot, rolls the head, decrements current_count (no underflow guard -
// the semaphore accounting is the reference's guarantee).
EbError circPopFront(CircBuffer* bufferPtr, void** objectPtr);

// svt_circular_buffer_push_back (:162-:176).
EbError circPushBack(CircBuffer* bufferPtr, void* objectPtr);

// svt_circular_buffer_push_front (:181-:195).
EbError circPushFront(CircBuffer* bufferPtr, void* objectPtr);

// EbMuxingQueue (sys_resource_manager.h:109-:124), minimal carry: the two
// circular buffers and the process-fifo array. The lockout_mutex,
// single_thread_mode (dead under the pinned build) and the SRM_REPORT
// counters are parked.
struct MuxingQueue {
    CircBuffer* objectQueue;
    CircBuffer* processQueue;
    std::uint32_t processTotalCount;
    std::vector<Fifo*> processFifoArray;
};

// svt_muxing_queue_assignation (sys_resource_manager.c:265-:301): pair one
// popped process fifo with one popped object until either queue empties.
// The per-pair svt_block_on_mutex/svt_post_semaphore bodies are PARKED.
EbError muxingQueueAssignation(MuxingQueue* queuePtr);

// svt_muxing_queue_object_push_back/front (:306-:327): the circ push plus
// the assignation.
EbError queueObjectPushBack(MuxingQueue* queuePtr, Wrapper* objectPtr);
EbError queueObjectPushFront(MuxingQueue* queuePtr, Wrapper* objectPtr);

// svt_object_release_enable / _disable (:348-:398): the flag writes. The
// empty_queue lockout_mutex blocks are PARKED.
EbError objectReleaseEnable(Wrapper* wrapperPtr);
EbError objectReleaseDisable(Wrapper* wrapperPtr);

// svt_object_inc_live_count (:414-:436). The svt_aom_assert_err on the
// released sentinel maps to EbError::Assert (named deviation: the
// reference's assert exits the process).
EbError objectIncLiveCount(Wrapper* wrapperPtr, std::uint32_t incrementNumber);

// svt_release_object (:653-:697): decrement (clamped at 0), the
// release_enable && live_count==0 recycle through the empty queue's
// push-front, and the sentinel mark. The mutex blocks are PARKED; the
// empty queue is threaded as a parameter instead of through
// wrapper->system_resource_ptr (the carrier-threading deviation).
EbError releaseObject(Wrapper* objectPtr, MuxingQueue* emptyQueue);

// svt_release_dual_object (:699-:745): the SECONDARY is released before
// the primary is marked and pushed.
EbError releaseDualObject(Wrapper* objectPtr, Wrapper* secObjectPtr, MuxingQueue* emptyQueue);

// svt_get_empty_object (:776-:841), post-blocking portion: the fifo pop
// and the live_count/release_enable reset. The release_process /
// block_on_semaphore / block_on_mutex sequence is PARKED.
EbError getEmptyObject(Fifo* emptyFifoPtr, Wrapper** wrapperDblPtr);

// svt_get_full_object (:858-:901), post-blocking portion: the quit_signal
// fork -> EbError::FifoShutdown with a NULL wrapper.
EbError getFullObject(Fifo* fullFifoPtr, Wrapper** wrapperDblPtr);

} // namespace l18_picmgmt
