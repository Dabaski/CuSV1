// l15_rc - the Eb context/kernel scaffolding tail of rc_process.c (W19/A9).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/rc_process.c:143-183
// (free_private_data_list, the RateControlContext ctor/dctor pair) and
// third_party/SVT-AV1/Source/API/EbSvtAv1.h:238-260 (the PrivDataType enum
// and the EbPrivDataNode struct). STRUCT-PARKING (the RE8A DeblockContext
// precedent): EbPrivDataNode threads as a carrier struct; the EB_FREE walls
// thread as a free callback (the restoration.cpp:1152 allocator-callback
// precedent).
#pragma once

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

}  // namespace l15_rc