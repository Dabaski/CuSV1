// l15_rc - the Eb context/kernel scaffolding tail (W19/A9-K1).
// free_private_data_list (rc_process.c:143-154): the MINIMUM first slice
// nulls the head; the conditional payload free (node_type != PRIVATE_DATA
// && node_type != ROI_MAP_EVENT, :146-148) and the per-node EB_FREE
// (:149-151) land in the next nano-cycles as their tests force them.
#include "rc_kernel.h"

namespace l15_rc {

void freePrivateDataList(PrivDataNodeCarrier*& head, void (*freeMem)(void*)) {
    (void)freeMem;
    head = nullptr;
}

}  // namespace l15_rc