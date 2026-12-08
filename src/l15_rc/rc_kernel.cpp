// l15_rc - the Eb context/kernel scaffolding tail (W19/A9).
// free_private_data_list (rc_process.c:143-154): the MINIMUM first slice
// nulls the head; the conditional payload free (node_type != PRIVATE_DATA
// && node_type != ROI_MAP_EVENT, :146-148) and the per-node EB_FREE
// (:149-151) land in the next nano-cycles as their tests force them.
//
// W19/A9-K2 (rc_process.c:156-183): the RateControlContext ctor wiring -
// the getter trio (sys_resource_manager.c:329-332, :563-569, charged to
// A10 as the ctor's callee closure) + the ctor's priv/dctor/three-fifo
// contract. The dctor symbol exists for the stored-pointer contract; its
// free body lands in K2b as its test forces it.
#include "rc_kernel.h"

#include <cassert>

namespace l15_rc {

void freePrivateDataList(PrivDataNodeCarrier*& head, void (*freeMem)(void*)) {
    (void)freeMem;
    head = nullptr;
}

// --- W19/A9-K2.

EbFifo* muxingQueueGetFifo(MuxingQueueCarrier* queuePtr, std::uint32_t index) {
    assert(queuePtr->fifoPtrArray && (queuePtr->totalCount > index));
    return queuePtr->fifoPtrArray[index];
}

EbFifo* getProducerFifo(const SystemResourceCarrier* resourcePtr, std::uint32_t index) {
    return muxingQueueGetFifo(resourcePtr->emptyQueue, index);
}

EbFifo* getConsumerFifo(const SystemResourceCarrier* resourcePtr, std::uint32_t index) {
    return muxingQueueGetFifo(resourcePtr->fullQueue, index);
}

void rateControlContextDctor(void* p) {
    (void)p;  // K2b forces the free body (rc_process.c:164-165).
}

void rateControlContextCtor(ThreadContextCarrier* threadCtx, const EncHandleCarrier* encHandle, int mePortIndex) {
    auto* contextPtr = new RateControlContextCarrier;  // EB_CALLOC_ARRAY deviation (A10P precedent)
    threadCtx->priv = contextPtr;                      // rc_process.c:172
    threadCtx->dctor = rateControlContextDctor;        // :173
    contextPtr->rateControlInputTasksFifo =
        getConsumerFifo(encHandle->rateControlTasksResource, 0);              // :175-176
    contextPtr->rateControlOutputResultsFifo =
        getProducerFifo(encHandle->rateControlResultsResource, 0);            // :177-178
    contextPtr->pictureDecisionResultsOutputFifo =
        getProducerFifo(encHandle->pictureDecisionResultsResource, mePortIndex);  // :179-180
}

}  // namespace l15_rc