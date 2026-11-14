// SRM2: the sys_resource_manager.c wrapper state machine + muxing-queue
// assignation port. 1:1 targets: svt_muxing_queue_assignation (:265-:301),
// svt_muxing_queue_object_push_back/front (:306-:327),
// svt_object_release_enable/disable (:348-:398),
// svt_object_inc_live_count (:414-:436), svt_release_object (:653-:697),
// svt_release_dual_object (:699-:745), svt_get_empty_object (:776-:841,
// post-blocking portion), svt_get_full_object (:858-:901, post-blocking
// portion). The mutex/semaphore bodies and the EB_DELETE/EB_NEW lifecycle
// shells are PARKED.
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "srm.h"

namespace {

l18_picmgmt::Wrapper mkWrapper(std::uint32_t live, bool enable) {
    l18_picmgmt::Wrapper w{};
    w.objectPtr = nullptr;
    w.liveCount = live;
    w.releaseEnable = enable;
    w.nextPtr = nullptr;
    return w;
}

// A muxing queue with test-owned circular buffers and process fifos.
struct QueueFixture {
    l18_picmgmt::CircBuffer objectQueue;
    l18_picmgmt::CircBuffer processQueue;
    std::vector<l18_picmgmt::Fifo> fifos;
    l18_picmgmt::MuxingQueue q;

    QueueFixture(unsigned objects, unsigned processes) {
        objectQueue.bufferTotalCount = objects + 4;
        objectQueue.array.assign(objectQueue.bufferTotalCount, nullptr);
        objectQueue.headIndex = 0;
        objectQueue.tailIndex = 0;
        objectQueue.currentCount = 0;
        processQueue.bufferTotalCount = processes + 4;
        processQueue.array.assign(processQueue.bufferTotalCount, nullptr);
        processQueue.headIndex = 0;
        processQueue.tailIndex = 0;
        processQueue.currentCount = 0;
        for (unsigned i = 0; i < processes; ++i) {
            fifos.push_back(l18_picmgmt::Fifo{nullptr, nullptr, false});
        }
        q.objectQueue = &objectQueue;
        q.processQueue = &processQueue;
        q.processFifoArray.clear();
        for (auto& f : fifos) {
            q.processFifoArray.push_back(&f);
        }
        q.processTotalCount = processes;
    }
};

} // namespace

// svt_muxing_queue_assignation (sys_resource_manager.c:265-:301): pops one
// process fifo and one object per iteration and pushes the object onto that
// fifo, until either queue empties. The per-pair mutex/semaphore bodies are
// parked.
TEST_CASE("muxingQueueAssignation pairs objects with process fifos in order") {
    QueueFixture fx(8, 2);
    std::vector<l18_picmgmt::Wrapper> objs(3);
    for (int i = 0; i < 3; ++i) {
        objs[i].objectPtr = (void*)(std::intptr_t)(i + 1);
    }
    // Two process fifos queued; three objects waiting.
    l18_picmgmt::circPushBack(&fx.processQueue, &fx.fifos[0]);
    l18_picmgmt::circPushBack(&fx.processQueue, &fx.fifos[1]);
    l18_picmgmt::circPushBack(&fx.objectQueue, &objs[0]);
    l18_picmgmt::circPushBack(&fx.objectQueue, &objs[1]);
    l18_picmgmt::circPushBack(&fx.objectQueue, &objs[2]);

    l18_picmgmt::muxingQueueAssignation(&fx.q);

    // Pairing order: obj0->fifo0, obj1->fifo1; obj2 waits (process queue
    // empty).
    CHECK(fx.fifos[0].firstPtr == &objs[0]);
    CHECK(fx.fifos[0].lastPtr == &objs[0]);
    CHECK(fx.fifos[1].firstPtr == &objs[1]);
    CHECK(fx.fifos[1].lastPtr == &objs[1]);
    CHECK(fx.objectQueue.currentCount == 1);
    CHECK(l18_picmgmt::circEmptyCheck(&fx.objectQueue) == false);
    CHECK(l18_picmgmt::circEmptyCheck(&fx.processQueue) == true);
    // FIFO chaining inside each fifo.
    CHECK(objs[0].nextPtr == nullptr);
    CHECK(objs[1].nextPtr == nullptr);

    // A queued fifo is consumed: queue fifo0 again; the leftover obj2
    // APPENDS to fifo0's existing chain (the fifo was not emptied).
    l18_picmgmt::circPushBack(&fx.processQueue, &fx.fifos[0]);
    l18_picmgmt::muxingQueueAssignation(&fx.q);
    CHECK(fx.fifos[0].firstPtr == &objs[0]);
    CHECK(fx.fifos[0].lastPtr == &objs[2]);
    CHECK(objs[0].nextPtr == &objs[2]);
    CHECK(l18_picmgmt::circEmptyCheck(&fx.objectQueue) == true);
    // An object-less fifo queued: the loop body never runs, the fifo stays
    // empty only if it was drained first.
    l18_picmgmt::Wrapper* drained = nullptr;
    l18_picmgmt::fifoPopFront(&fx.fifos[1], &drained);
    CHECK(drained == &objs[1]);
    CHECK(l18_picmgmt::fifoPopFront(&fx.fifos[0], &drained) == l18_picmgmt::EbError::None);
    CHECK(drained == &objs[0]);
    l18_picmgmt::fifoPopFront(&fx.fifos[0], &drained);
    CHECK(drained == &objs[2]);
    l18_picmgmt::circPushBack(&fx.processQueue, &fx.fifos[1]);
    l18_picmgmt::muxingQueueAssignation(&fx.q);
    CHECK(fx.fifos[1].firstPtr == nullptr);
}

// queueObjectPushBack/Front wrap the circ push + assignation
// (sys_resource_manager.c:306-:327). A push with no process fifo queued
// parks the object in the object queue until a fifo arrives.
TEST_CASE("muxingQueueObjectPushBack/Front dispatch through the assignation") {
    QueueFixture fx(8, 1);
    std::vector<l18_picmgmt::Wrapper> objs(2);
    objs[0].objectPtr = (void*)1;
    objs[1].objectPtr = (void*)2;

    // No fifo queued yet: the object parks.
    l18_picmgmt::queueObjectPushBack(&fx.q, &objs[0]);
    CHECK(fx.fifos[0].firstPtr == nullptr);

    // A fifo arrives: the parked object dispatches to it.
    l18_picmgmt::circPushBack(&fx.processQueue, &fx.fifos[0]);
    l18_picmgmt::muxingQueueAssignation(&fx.q);
    CHECK(fx.fifos[0].firstPtr == &objs[0]);

    // push_front goes to the object queue's FRONT, so it dispatches ahead
    // of anything already parked.
    QueueFixture fx2(8, 1);
    l18_picmgmt::circPushBack(&fx2.processQueue, &fx2.fifos[0]);
    l18_picmgmt::circPushBack(&fx2.objectQueue, &objs[1]); // obj1 parked
    l18_picmgmt::queueObjectPushFront(&fx2.q, &objs[0]);   // obj0 to the front
    CHECK(fx2.fifos[0].firstPtr == &objs[0]);
    // Drain: obj1 follows.
    l18_picmgmt::circPushBack(&fx2.processQueue, &fx2.fifos[0]);
    l18_picmgmt::muxingQueueAssignation(&fx2.q);
    CHECK(fx2.fifos[0].firstPtr == &objs[0]);
    CHECK(fx2.fifos[0].lastPtr == &objs[1]);
    CHECK(objs[0].nextPtr == &objs[1]);
}

// svt_object_inc_live_count (sys_resource_manager.c:414-:436): the assert
// on the released sentinel maps to an error return (named deviation: the
// reference's svt_aom_assert_err exits the process).
TEST_CASE("objectIncLiveCount adds and refuses the released sentinel") {
    l18_picmgmt::Wrapper w = mkWrapper(0, true);
    CHECK(l18_picmgmt::objectIncLiveCount(&w, 3) == l18_picmgmt::EbError::None);
    CHECK(w.liveCount == 3);
    w.liveCount = l18_picmgmt::kObjectWrapperReleasedValue;
    CHECK(l18_picmgmt::objectIncLiveCount(&w, 1) != l18_picmgmt::EbError::None);
    CHECK(w.liveCount == l18_picmgmt::kObjectWrapperReleasedValue);
}

// release_enable/disable (sys_resource_manager.c:348-:398).
TEST_CASE("objectReleaseEnableDisable flip the release flag") {
    l18_picmgmt::Wrapper w = mkWrapper(1, false);
    CHECK(l18_picmgmt::objectReleaseEnable(&w) == l18_picmgmt::EbError::None);
    CHECK(w.releaseEnable == true);
    CHECK(l18_picmgmt::objectReleaseDisable(&w) == l18_picmgmt::EbError::None);
    CHECK(w.releaseEnable == false);
}

// svt_release_object (sys_resource_manager.c:653-:697): the decrement, the
// 0-clamp quirk, the ReleasedValue mark and the push-front recycle.
TEST_CASE("releaseObject decrements, clamps at zero and recycles when enabled") {
    // Plain decrement, no recycle while live_count > 0.
    l18_picmgmt::Wrapper w = mkWrapper(2, true);
    QueueFixture fx(8, 0);
    CHECK(l18_picmgmt::releaseObject(&w, &fx.q) == l18_picmgmt::EbError::None);
    CHECK(w.liveCount == 1);
    CHECK(l18_picmgmt::circEmptyCheck(&fx.objectQueue) == true);

    // Last live count: marks the sentinel and pushes the wrapper to the
    // FRONT of the empty queue.
    CHECK(l18_picmgmt::releaseObject(&w, &fx.q) == l18_picmgmt::EbError::None);
    CHECK(w.liveCount == l18_picmgmt::kObjectWrapperReleasedValue);
    CHECK(l18_picmgmt::circEmptyCheck(&fx.objectQueue) == false);
    void* front = nullptr;
    l18_picmgmt::circPopFront(&fx.objectQueue, &front);
    CHECK(front == &w);

    // release_enable = false: the count runs to 0 and stays there, no
    // recycle.
    l18_picmgmt::Wrapper d = mkWrapper(1, false);
    CHECK(l18_picmgmt::releaseObject(&d, &fx.q) == l18_picmgmt::EbError::None);
    CHECK(d.liveCount == 0);
    CHECK(l18_picmgmt::circEmptyCheck(&fx.objectQueue) == true);

    // The 0-clamp quirk: releasing a 0-count enabled wrapper clamps the
    // decrement to 0 and then RECYCLES it (live_count == 0 and enabled).
    l18_picmgmt::Wrapper z = mkWrapper(0, true);
    CHECK(l18_picmgmt::releaseObject(&z, &fx.q) == l18_picmgmt::EbError::None);
    CHECK(z.liveCount == l18_picmgmt::kObjectWrapperReleasedValue);
    CHECK(l18_picmgmt::circEmptyCheck(&fx.objectQueue) == false); // recycled

    // Releasing an already-released wrapper asserts (error return - the
    // named deviation).
    CHECK(l18_picmgmt::releaseObject(&w, &fx.q) != l18_picmgmt::EbError::None);
}

// svt_release_dual_object (sys_resource_manager.c:699-:745): the second
// object is released BEFORE the primary is marked released.
TEST_CASE("releaseDualObject releases the secondary first then the primary") {
    l18_picmgmt::Wrapper primary = mkWrapper(1, true);
    l18_picmgmt::Wrapper sec = mkWrapper(1, true);
    QueueFixture fx(8, 0);

    CHECK(l18_picmgmt::releaseDualObject(&primary, &sec, &fx.q) == l18_picmgmt::EbError::None);
    // Secondary went through its own release first: recycled to the queue.
    CHECK(sec.liveCount == l18_picmgmt::kObjectWrapperReleasedValue);
    CHECK(primary.liveCount == l18_picmgmt::kObjectWrapperReleasedValue);
    // Push-front order: primary pushed AFTER sec's recycle, so the queue
    // front is primary, then sec behind it.
    void* front = nullptr;
    l18_picmgmt::circPopFront(&fx.objectQueue, &front);
    CHECK(front == &primary);
    l18_picmgmt::circPopFront(&fx.objectQueue, &front);
    CHECK(front == &sec);

    // release_enable = false on the primary: NOTHING happens - the count
    // decrements and the secondary stays untouched.
    l18_picmgmt::Wrapper p2 = mkWrapper(1, false);
    l18_picmgmt::Wrapper s2 = mkWrapper(1, true);
    CHECK(l18_picmgmt::releaseDualObject(&p2, &s2, &fx.q) == l18_picmgmt::EbError::None);
    CHECK(p2.liveCount == 0);
    CHECK(s2.liveCount == 1);
    CHECK(l18_picmgmt::circEmptyCheck(&fx.objectQueue) == true);
}

// svt_get_empty_object (sys_resource_manager.c:776-:841) post-blocking
// portion: pop + the live_count/release_enable reset. The
// release_process/block_on_semaphore/mutex sequence is parked.
TEST_CASE("getEmptyObject pops and resets the wrapper state") {
    l18_picmgmt::Wrapper w = mkWrapper(l18_picmgmt::kObjectWrapperReleasedValue, false);
    l18_picmgmt::Fifo f{nullptr, nullptr, false};
    l18_picmgmt::fifoPushBack(&f, &w);

    l18_picmgmt::Wrapper* out = nullptr;
    CHECK(l18_picmgmt::getEmptyObject(&f, &out) == l18_picmgmt::EbError::None);
    CHECK(out == &w);
    CHECK(out->liveCount == 0);
    CHECK(out->releaseEnable == true);
}

// svt_get_full_object (sys_resource_manager.c:858-:901) post-blocking
// portion: the quit_signal fork.
TEST_CASE("getFullObject hands out the head or reports the shutdown") {
    l18_picmgmt::Wrapper w = mkWrapper(0, true);
    l18_picmgmt::Fifo f{nullptr, nullptr, false};
    l18_picmgmt::fifoPushBack(&f, &w);

    l18_picmgmt::Wrapper* out = nullptr;
    CHECK(l18_picmgmt::getFullObject(&f, &out) == l18_picmgmt::EbError::None);
    CHECK(out == &w);

    // Shutdown: quit_signal yields EB_NoErrorFifoShutdown and a NULL
    // wrapper.
    f.quitSignal = true;
    out = (l18_picmgmt::Wrapper*)0x1;
    CHECK(l18_picmgmt::getFullObject(&f, &out) == l18_picmgmt::EbError::FifoShutdown);
    CHECK(out == nullptr);
}
