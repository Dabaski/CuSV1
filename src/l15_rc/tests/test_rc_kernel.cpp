// W19/A9-K1: the Eb context/kernel scaffolding tail of rc_process.c.
// First surface: free_private_data_list (rc_process.c:143-154) - the
// p_app_private node-list teardown. Reference semantics: walk the
// EbPrivDataNode chain (EbSvtAv1.h:255-260); EB_FREE(p_node->data) for
// every node whose node_type is NOT PRIVATE_DATA and NOT ROI_MAP_EVENT
// (:146-148; the PrivDataType enum EbSvtAv1.h:238-253: PRIVATE_DATA=0,
// REF_FRAME_SCALING_EVENT=1, ROI_MAP_EVENT=2); EB_FREE each node itself
// (:149-151); null the head (:153). The EB_FREE walls thread as a free
// callback (the restoration.cpp:1152 allocator-callback precedent).
#include "doctest.h"

#include "rc_kernel.h"

using namespace l15_rc;

namespace {
void countingFree(void* p) {
    (void)p;
}
}  // namespace

TEST_CASE("freePrivateDataList nulls the head") {
    PrivDataNodeCarrier node;
    node.nodeType = 1;  // REF_FRAME_SCALING_EVENT (EbSvtAv1.h:241)
    node.data = nullptr;
    node.size = 0;
    node.next = nullptr;
    PrivDataNodeCarrier* head = &node;
    freePrivateDataList(head, countingFree);
    CHECK(head == nullptr);
}