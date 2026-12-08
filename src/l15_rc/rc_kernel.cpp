// l15_rc - the Eb context/kernel scaffolding tail (W19/A9).
// free_private_data_list (rc_process.c:143-154): the p_app_private node-list
// teardown. The conditional payload free (node_type != PRIVATE_DATA
// && node_type != ROI_MAP_EVENT, :146-148) and the per-node EB_FREE
// (:149-151) landed in K1b as their tests forced them; the head is nulled
// at :153.
//
// W19/A9-K2 (rc_process.c:156-183): the RateControlContext ctor wiring -
// the getter trio (sys_resource_manager.c:329-332, :563-569, charged to
// A10 as the ctor's callee closure) + the ctor's priv/dctor/three-fifo
// contract. The dctor symbol stores the pointer contract (:173); its
// free body landed in K2b as its test forced it.
#include "rc_arith.h"  // LadQueueCarrier / LadPcsView (the K3 ctor dereferences them)
#include "rc_kernel.h"

#include <cassert>

namespace l15_rc {

void freePrivateDataList(PrivDataNodeCarrier*& head, void (*freeMem)(void*)) {
    PrivDataNodeCarrier* p_node = head;
    while (p_node) {
        // Conditional payload free (rc_process.c:146-148): free the payload
        // for every node whose node_type is NEITHER PRIVATE_DATA (0) NOR
        // ROI_MAP_EVENT (2) (the PrivDataType enum, EbSvtAv1.h:238-253).
        if (p_node->nodeType != 0 && p_node->nodeType != 2) {
            freeMem(p_node->data);
        }
        // Per-node free (:149-151): advance, then free the node itself.
        PrivDataNodeCarrier* p_tmp = p_node;
        p_node = p_node->next;
        freeMem(p_tmp);
    }
    head = nullptr;  // :153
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
    auto* threadCtx = static_cast<ThreadContextCarrier*>(p);                  // :163
    auto* obj = static_cast<RateControlContextCarrier*>(threadCtx->priv);     // :164
    // EB_FREE_ARRAY (svt_malloc.h:212): frees and nulls the LOCAL obj (:165);
    // thread_ctx->priv is left dangling exactly as the reference leaves it.
    delete obj;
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

void initialRateControlContextDctor(void* p) {
    auto* threadCtx = static_cast<ThreadContextCarrier*>(p);                       // :61
    auto* obj = static_cast<InitialRateControlContextCarrier*>(threadCtx->priv);   // :62
    // EB_DELETE_PTR_ARRAY (svt_malloc.h): the reference deletes each cir_buf[i]
    // (a LadQueueEntry*) + the array. The port's cirBuf elements are borrowed
    // LadPcsView* (the A9E collapse, rc_arith.h:1356-1362), so only the array
    // is deleted (named deviation).
    delete[] obj->ladQueue->cirBuf;
    obj->ladQueue->cirBufSize = 0;  // :65
    delete obj->ladQueue;           // EB_FREE(lad_queue) :66
    delete obj;                     // EB_FREE_ARRAY(obj) :67; priv left dangling (the K2 :41-43 shape)
}

void initialRateControlContextCtor(ThreadContextCarrier* threadCtx, const InitialRcEncHandleCarrier* encHandle,
                                   std::uint32_t ppcsCount) {
    auto* contextPtr = new InitialRateControlContextCarrier;  // EB_CALLOC_ARRAY deviation (A10P precedent, K2 :47)
    threadCtx->priv = contextPtr;                             // :77
    threadCtx->dctor = initialRateControlContextDctor;        // :78
    contextPtr->meResultsInFifo =
        getConsumerFifo(encHandle->motionEstimationResultsResource, 0);  // :80-81 consumer <- me.full[0]
    contextPtr->ircResultsOutFifo =
        getProducerFifo(encHandle->initialRateControlResultsResource, 0);  // :82-83 producer <- irc.empty[0]
    contextPtr->ladQueue = new LadQueueCarrier;  // EB_MALLOC_OBJECT :85
    contextPtr->ladQueue->cirBufSize = ppcsCount;  // :87
    contextPtr->ladQueue->cirBuf = new LadPcsView*[ppcsCount];  // EB_ALLOC_PTR_ARRAY :88
    for (std::uint32_t pictureIndex = 0; pictureIndex < ppcsCount; ++pictureIndex) {
        // EB_NEW(lad_queue_entry_ctor) :90: the entry ctor sets pcs = NULL (:46);
        // the A9E collapse threads entry->pcs as the LadPcsView* slot.
        contextPtr->ladQueue->cirBuf[pictureIndex] = nullptr;
    }
    // head/tail = 0 (:92-93): not stored - the landed A9E LadQueueCarrier
    // threads head externally (named deviation, rc_kernel.h K3 block).
}

}  // namespace l15_rc