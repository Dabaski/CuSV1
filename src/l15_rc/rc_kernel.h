// l15_rc - the Eb context/kernel scaffolding tail of rc_process.c (W19/A9).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/rc_process.c:143-183
// (free_private_data_list, the RateControlContext ctor/dctor pair) and
// third_party/SVT-AV1/Source/API/EbSvtAv1.h:238-260 (the PrivDataType enum
// and the EbPrivDataNode struct). STRUCT-PARKING (the RE8A DeblockContext
// precedent): EbPrivDataNode threads as a carrier struct; the EB_FREE walls
// thread as a free callback (the restoration.cpp:1152 allocator-callback
// precedent).
#pragma once

#include <cstddef>
#include <cstdint>

namespace l15_rc {

// EbPrivDataNode carrier (API/EbSvtAv1.h:255-260): node_type, data, size,
// next. The port threads node_type as int; the PrivDataType enum values
// (API/EbSvtAv1.h:238-253): PRIVATE_DATA=0, REF_FRAME_SCALING_EVENT=1,
// ROI_MAP_EVENT=2, PRIVATE_DATA_TYPES=12.
struct PrivDataNodeCarrier {
    int nodeType;
    void* data;
    std::uint32_t size;
    PrivDataNodeCarrier* next;
};

// free_private_data_list (rc_process.c:143-154): the p_app_private node-list
// teardown. Reference semantics: walk the chain; EB_FREE(p_node->data) for
// every node whose node_type is NOT PRIVATE_DATA and NOT ROI_MAP_EVENT
// (:146-148); EB_FREE each node itself (:149-151); null the head (:153).
// The head-reference parameter is the carrier form of p->p_app_private.
void freePrivateDataList(PrivDataNodeCarrier*& head, void (*freeMem)(void*));

// --- W19/A9-K2: the RateControlContext ctor wiring (rc_process.c:156-183).

// EbFifo incomplete type (the sys_resource_manager.h:69-92 wall; the
// l14_utility kerneldispatch.h:27-29 forward-declaration precedent): the
// ctor stores and forwards the pointers, never dereferences them.
struct EbFifo;

// EbMuxingQueue minimal carry (the sys_resource_manager.c:329-332 fields):
// process_fifo_ptr_array + process_total_count, what the indexed getter
// touches.
struct MuxingQueueCarrier {
    EbFifo** fifoPtrArray;     // process_fifo_ptr_array
    std::uint32_t totalCount;  // process_total_count
};

// EbSystemResource minimal carry (sys_resource_manager.c:563-569): the two
// muxing-queue pointers the fifo getters deref. The getter routing:
// producer <- empty_queue, consumer <- full_queue.
struct SystemResourceCarrier {
    MuxingQueueCarrier* emptyQueue;
    MuxingQueueCarrier* fullQueue;
};

// EbThreadContext minimal carry (rc_process.c:162-173): priv + dctor, the
// two fields the ctor/dctor pair touches.
struct ThreadContextCarrier {
    void* priv;
    void (*dctor)(void*);
};

// EbEncHandle minimal carry (rc_process.c:175-180): the three resource
// pointers the ctor resolves the fifos from.
struct EncHandleCarrier {
    SystemResourceCarrier* rateControlTasksResource;
    SystemResourceCarrier* rateControlResultsResource;
    SystemResourceCarrier* pictureDecisionResultsResource;
};

// RateControlContext (rc_process.c:156-160), the file-local context
// surfaced for test inspection (the carrier convention).
struct RateControlContextCarrier {
    EbFifo* rateControlInputTasksFifo;
    EbFifo* rateControlOutputResultsFifo;
    EbFifo* pictureDecisionResultsOutputFifo;
    // K2b observability (named deviation): the reference dctor's
    // EB_FREE_ARRAY (svt_malloc.h:212 -> :205-210) lands on the standard
    // heap and is invisible to a test from the reference-shaped 1-param
    // dctor signature; the class-specific operator new/delete count every
    // construction/destruction and forward to the global operators. The
    // reference signatures are untouched; the counter is test plumbing.
    static inline std::int32_t g_allocCalls = 0;
    static inline std::int32_t g_freeCalls = 0;
    static void* operator new(std::size_t s) {
        void* p = ::operator new(s);
        ++g_allocCalls;
        return p;
    }
    static void operator delete(void* p) noexcept {
        ++g_freeCalls;
        ::operator delete(p);
    }
};

// svt_muxing_queue_get_fifo (sys_resource_manager.c:329-332): the indexed
// fifo lookup with the reference's assert. Charged to A10 (the
// sys_resource_manager.c spans), not A9 - the l15 port is the ctor's callee
// closure; the A10 wave must not double-charge (the RE3 merge discipline).
EbFifo* muxingQueueGetFifo(MuxingQueueCarrier* queuePtr, std::uint32_t index);

// svt_system_resource_get_producer_fifo (sys_resource_manager.c:563-565):
// empty_queue at index.
EbFifo* getProducerFifo(const SystemResourceCarrier* resourcePtr, std::uint32_t index);

// svt_system_resource_get_consumer_fifo (sys_resource_manager.c:567-569):
// full_queue at index.
EbFifo* getConsumerFifo(const SystemResourceCarrier* resourcePtr, std::uint32_t index);

// svt_aom_rate_control_context_ctor (rc_process.c:168-183): allocate the
// context, store priv + dctor on the thread carrier (:172-173), resolve the
// three fifos - consumer <- tasks.fullQueue[0] (:175-176), producer <-
// results.emptyQueue[0] (:177-178), producer <-
// decision.emptyQueue[mePortIndex] (:179-180). Named deviations:
// EB_CALLOC_ARRAY -> standard-heap new (the A10P precedent,
// l18_picmgmt srm.h:39-41); the EbErrorType return + OOM path parked (void
// return, the K1 precedent).
void rateControlContextCtor(ThreadContextCarrier* threadCtx, const EncHandleCarrier* encHandle, int mePortIndex);

// rate_control_context_dctor (rc_process.c:162-166), reference-shaped
// (EbPtr p = the thread carrier). K2a stored the pointer (the :173
// contract); K2b landed the free body.
void rateControlContextDctor(void* p);

}  // namespace l15_rc