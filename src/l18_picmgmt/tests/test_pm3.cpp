// PM3: the pic_manager_process.c kernel ref-queue state machine port.
// 1:1 targets: the input-queue slot assignment (:421-:429), the ref-queue
// entry open (:434-:456), the reference-match assignment (:471-:486), the
// feedback mark (:495-:510), the start gate (:536-:570), the B-slice
// reference availability chain (:572-:599), the decode-order heap advance
// (:683-:707), the dec_order_of_last_ref marking (:888-:898) and the
// release sweep (:903-:923). The CHECK_REPORT_ERROR fatal reports map to
// error returns (named deviation); the mutex blocks and the semaphore
// posts are PARKED.
#include <doctest.h>

#include <cstdint>
#include <set>
#include <vector>

#include "picmgr.h"
#include "srm.h"

namespace {

// An independent oracle for the decode-order advance: a set of started
// decode orders defines consecutive = the largest prefix [1..k] fully
// present, advanced one past it.
struct DecOrderOracle {
    std::multiset<std::uint64_t> started;
    std::uint64_t consecutive = 0;
    bool advance(std::uint64_t order) {
        bool restart = false;
        if (order == consecutive + 1) {
            consecutive++;
            restart = true;
            // Consume consecutive values already waiting - the reference
            // drains ONLY while the smallest pending equals the next
            // expected order, so a duplicate min stalls the drain.
            while (!started.empty() && *started.begin() == consecutive + 1) {
                started.erase(started.begin());
                consecutive++;
            }
        } else if (order > consecutive) {
            started.insert(order);
        }
        return restart;
    }
};

l18_picmgmt::RefQueueEntry mkEntry(std::uint64_t picNum, std::uint64_t decOrder, bool valid) {
    l18_picmgmt::RefQueueEntry e{};
    l18_picmgmt::referenceQueueEntryCtor(&e);
    e.pictureNumber = picNum;
    e.decodeOrder = decOrder;
    e.isValid = valid;
    return e;
}

l18_picmgmt::PcsRefInfo mkPcs(std::uint64_t picNum, std::uint64_t decOrder, l18_picmgmt::SliceType slice) {
    l18_picmgmt::PcsRefInfo p{};
    p.pictureNumber = picNum;
    p.decodeOrder = decOrder;
    p.sliceType = slice;
    p.temporalLayerIndex = 0;
    p.isRef = true;
    p.refreshFrameMask = 0x5A;
    for (int i = 0; i < 7; ++i) {
        p.refPocArray[i] = 100 + i;
    }
    return p;
}

} // namespace

// The input-queue slot assignment (pic_manager_process.c:421-:429): the
// FIRST slot with a NULL input_object_ptr wins; a full list reports no slot.
TEST_CASE("inputQueueAssign fills the first empty slot") {
    std::vector<l18_picmgmt::InputQueueEntry> slots(3);
    std::vector<l18_picmgmt::InputQueueEntry*> list = {&slots[0], &slots[1], &slots[2]};
    l18_picmgmt::Wrapper a{}, b{}, c{};
    a.objectPtr = &a;
    b.objectPtr = &b;
    c.objectPtr = &c;

    CHECK(l18_picmgmt::inputQueueAssign(list, &a) == 0);
    CHECK(slots[0].inputObjectPtr == &a);
    CHECK(l18_picmgmt::inputQueueAssign(list, &b) == 1);
    CHECK(l18_picmgmt::inputQueueAssign(list, &c) == 2);
    // Full: the reference's loop just falls through without an assignment.
    l18_picmgmt::Wrapper d{};
    CHECK(l18_picmgmt::inputQueueAssign(list, &d) == -1);
    CHECK(d.nextPtr == nullptr);
    // A middle gap is filled in list order.
    slots[1].inputObjectPtr = nullptr;
    CHECK(l18_picmgmt::inputQueueAssign(list, &d) == 1);
}

// The ref-queue entry open (pic_manager_process.c:434-:456): the first
// invalid entry is claimed and fully initialized; an all-valid list is the
// EB_ENC_PM_ERROR5 fatal (error return here - the named deviation).
TEST_CASE("refQueueOpenEntry claims the first invalid entry and initializes it") {
    l18_picmgmt::EncCtxCarrier ctx;
    l18_picmgmt::RefQueueEntry e0 = mkEntry(9, 9, true);
    l18_picmgmt::RefQueueEntry e1 = mkEntry(8, 8, false);
    ctx.refPicList = {&e0, &e1};
    ctx.refPicListLength = 2;

    l18_picmgmt::PcsRefInfo p = mkPcs(77, 12, l18_picmgmt::B_SLICE);
    l18_picmgmt::EbError err = l18_picmgmt::EbError::None;
    l18_picmgmt::RefQueueEntry* got = l18_picmgmt::refQueueOpenEntry(&ctx, p, &err);
    CHECK(got == &e1);
    CHECK(err == l18_picmgmt::EbError::None);
    CHECK(got->isValid == true);
    CHECK(got->pictureNumber == 77);
    CHECK(got->decodeOrder == 12);
    CHECK(got->referenceObjectPtr == nullptr);
    CHECK(got->releaseEnable == true);
    CHECK(got->referenceAvailable == false);
    CHECK(got->sliceType == l18_picmgmt::B_SLICE);
    CHECK(got->temporalLayerIndex == 0);
    CHECK(got->frameContextUpdated == false);
    CHECK(got->feedbackArrived == false);
    CHECK(got->isRef == true);
    CHECK(got->isAltRef == false);
    CHECK(got->refreshFrameMask == 0x5A);
    CHECK(got->decOrderOfLastRef == 0xFFFFFFFFFFFFFFFFull);
    CHECK(got->frameEndCdfUpdateRequired == false);

    // All-valid: the reference's CHECK_REPORT_ERROR(EB_ENC_PM_ERROR5) fires
    // on the last entry.
    l18_picmgmt::EncCtxCarrier full;
    full.refPicList = {&e0};
    full.refPicListLength = 1;
    got = l18_picmgmt::refQueueOpenEntry(&full, p, &err);
    CHECK(got == nullptr);
    CHECK(err != l18_picmgmt::EbError::None);
}

// The reference-match assignment (pic_manager_process.c:471-:486).
TEST_CASE("refQueueAssignReference binds the wrapper and marks availability") {
    l18_picmgmt::EncCtxCarrier ctx;
    l18_picmgmt::RefQueueEntry e0 = mkEntry(9, 9, true);
    l18_picmgmt::RefQueueEntry e1 = mkEntry(10, 10, true);
    ctx.refPicList = {&e0, &e1};
    ctx.refPicListLength = 2;

    l18_picmgmt::Wrapper refWrapper{};
    l18_picmgmt::EbError err = l18_picmgmt::EbError::None;
    l18_picmgmt::RefQueueEntry* got = l18_picmgmt::refQueueAssignReference(&ctx, 10, &refWrapper, &err);
    CHECK(got == &e1);
    CHECK(got->referenceObjectPtr == &refWrapper);
    CHECK(got->referenceAvailable == true);
    CHECK(err == l18_picmgmt::EbError::None);

    // No match: the EB_ENC_PM_ERROR5/8 fatal path.
    got = l18_picmgmt::refQueueAssignReference(&ctx, 42, &refWrapper, &err);
    CHECK(got == nullptr);
    CHECK(err != l18_picmgmt::EbError::None);

    // An invalid entry with a matching number is skipped.
    l18_picmgmt::RefQueueEntry inv = mkEntry(42, 0, false);
    ctx.refPicList = {&inv};
    ctx.refPicListLength = 1;
    got = l18_picmgmt::refQueueAssignReference(&ctx, 42, &refWrapper, &err);
    CHECK(got == nullptr);
    CHECK(err != l18_picmgmt::EbError::None);
    CHECK(inv.referenceObjectPtr == nullptr);
}

// The feedback mark (pic_manager_process.c:495-:510): a match sets both
// flags; an absent entry is NOT an error (the delayed-I drop comment).
TEST_CASE("refQueueMarkFeedback sets the flags or reports absence silently") {
    l18_picmgmt::EncCtxCarrier ctx;
    l18_picmgmt::RefQueueEntry e0 = mkEntry(5, 5, true);
    ctx.refPicList = {&e0};
    ctx.refPicListLength = 1;

    CHECK(l18_picmgmt::refQueueMarkFeedback(&ctx, 5) == &e0);
    CHECK(e0.feedbackArrived == true);
    CHECK(e0.frameContextUpdated == true);

    // Absent: no error, nothing written.
    CHECK(l18_picmgmt::refQueueMarkFeedback(&ctx, 6) == nullptr);
    // Invalid entries are invisible.
    l18_picmgmt::RefQueueEntry inv = mkEntry(6, 6, false);
    ctx.refPicList = {&inv};
    CHECK(l18_picmgmt::refQueueMarkFeedback(&ctx, 6) == nullptr);
    CHECK(inv.feedbackArrived == false);
}

// The B-slice reference availability chain (pic_manager_process.c:572-:599):
// every ref in LAST..ALT must pass the four-way ternary.
TEST_CASE("refsAvailableForStart evaluates the four-way chain for every ref") {
    l18_picmgmt::EncCtxCarrier ctx;
    l18_picmgmt::RefQueueEntry refs[7];
    for (int i = 0; i < 7; ++i) {
        refs[i] = mkEntry(100 + i, i, true);
        refs[i].referenceAvailable = true;
        refs[i].feedbackArrived = false;
        refs[i].frameContextUpdated = true;
    }
    std::vector<l18_picmgmt::RefQueueEntry*> list;
    for (auto& r : refs) {
        list.push_back(&r);
    }
    ctx.refPicList = list;
    ctx.refPicListLength = 7;

    l18_picmgmt::PcsRefInfo p = mkPcs(50, 5, l18_picmgmt::B_SLICE);
    l18_picmgmt::ScsPmCarrier scs{};
    scs.rateControlMode = false;
    scs.terminatingSequenceFlagReceived = false;
    p.frameEndCdfUpdateMode = false;

    // All refs available: true.
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == true);

    // One ref unavailable: false.
    refs[3].referenceAvailable = false;
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == false);
    refs[3].referenceAvailable = true;

    // rate_control_mode && temporal_layer_index == 0 && !feedback_arrived
    // && !terminating: false even though the reference is available - the
    // gate is PER-REF, so every ref must have fed back.
    scs.rateControlMode = true;
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == false);
    // ...all refs fed back: true again.
    for (auto& r : refs) {
        r.feedbackArrived = true;
    }
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == true);
    // ...and with terminating_sequence_flag_received the feedback gate
    // opens regardless.
    for (auto& r : refs) {
        r.feedbackArrived = false;
    }
    scs.terminatingSequenceFlagReceived = true;
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == true);
    scs.terminatingSequenceFlagReceived = false;
    scs.rateControlMode = false;

    // frame_end_cdf_update_mode && !frame_context_updated: false.
    p.frameEndCdfUpdateMode = true;
    refs[5].frameContextUpdated = false;
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == false);
    refs[5].frameContextUpdated = true;
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == true);
    p.frameEndCdfUpdateMode = false;

    // A missing ref in the queue: false.
    refs[6].isValid = false;
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == false);
    refs[6].isValid = true;

    // The overlay hardcode: the entry's OWN picture number is the ref poc
    // for EVERY ref (pic_manager_process.c:580-:581), so a single poc-50
    // entry satisfies the whole loop.
    l18_picmgmt::RefQueueEntry overlayRef = mkEntry(50, 1, true);
    overlayRef.referenceAvailable = true;
    ctx.refPicList = {&overlayRef};
    ctx.refPicListLength = 1;
    p.isOverlay = true;
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == true);
    // The non-overlay path needs pocs 100..106, which this list lacks.
    p.isOverlay = false;
    CHECK(l18_picmgmt::refsAvailableForStart(&ctx, p, scs) == false);
}

// The start gate (pic_manager_process.c:536-:570): the four skip
// conditions, incl. the reference-picture-buffer arithmetic
// decode_order > consecutive + count - REF_FRAMES(8).
TEST_CASE("canStartEntry applies the four skip conditions") {
    l18_picmgmt::PcsRefInfo p = mkPcs(5, 20, l18_picmgmt::B_SLICE);
    l18_picmgmt::ScsPmCarrier scs{};
    scs.enableDecOrder = false;
    scs.enablePicMgrDecOrder = false;
    scs.referencePictureBufferInitCount = 8;

    // Real slots: an empty one and an occupied one.
    l18_picmgmt::InputQueueEntry emptySlot{};
    emptySlot.inputObjectPtr = nullptr;
    l18_picmgmt::InputQueueEntry filledSlot{};
    filledSlot.inputObjectPtr = (l18_picmgmt::Wrapper*)1; // non-null sentinel

    // Slot empty -> skip.
    CHECK(l18_picmgmt::canStartEntry(&emptySlot, p, scs, 20, 19, 20) == false);
    // Baseline: decode_order 20 <= consecutive(20) + 8 - 8 = 20; the
    // decode-order gates are off.
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, p, scs, 20, 19, 20) == true);

    // enable_dec_order + decode_order mismatch -> skip.
    scs.enableDecOrder = true;
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, p, scs, 21, 19, 20) == false);
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, p, scs, 20, 19, 20) == true);
    scs.enableDecOrder = false;

    // enable_pic_mgr_dec_order: picture_number 0 bypasses; others must be
    // pmgr_dec_order + 1.
    scs.enablePicMgrDecOrder = true;
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, p, scs, 20, 18, 20) == false);
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, p, scs, 20, 19, 20) == true);
    l18_picmgmt::PcsRefInfo first = p;
    first.pictureNumber = 0;
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, first, scs, 20, 3, 20) == true);
    scs.enablePicMgrDecOrder = false;

    // The buffer-bound arithmetic: decode_order must satisfy
    // decode_order <= consecutive + count - REF_FRAMES.
    scs.referencePictureBufferInitCount = 12;
    // consecutive=4: bound = 4 + 12 - 8 = 8. decode_order 8 passes, 9 skips.
    p.decodeOrder = 8;
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, p, scs, 3, 3, 4) == true);
    p.decodeOrder = 9;
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, p, scs, 3, 3, 4) == false);
    // With enable_dec_order the bound is bypassed entirely.
    scs.enableDecOrder = true;
    CHECK(l18_picmgmt::canStartEntry(&filledSlot, p, scs, 9, 3, 4) == true);
}
TEST_CASE("advanceDecOrder mirrors the set oracle over enumerated sequences") {
    const std::vector<std::uint64_t> orders = {1, 2, 3, 4, 5, 6, 7, 2};
    // All 4-step sequences (8^4 = 4096).
    unsigned long long failMask = 0xFFFFFFFFFFFFFFFFull;
    for (unsigned long long mask = 0; mask < 4096; ++mask) {
        unsigned long long m = mask;
        std::vector<l18_picmgmt::DecOrderState> st(1);
        st[0].heap.assign(8, 0xEEEE);
        st[0].count = 0;
        st[0].capacity = 8;
        st[0].consecutiveDecOrder = 0;
        DecOrderOracle oracle;
        bool ok = true;
        for (int i = 0; i < 4; ++i) {
            std::uint64_t order = orders[(int)(m % orders.size())];
            m /= orders.size();
            bool restart = false;
            l18_picmgmt::advanceDecOrder(&st[0], order, &restart);
            bool oracleRestart = oracle.advance(order);
            if (restart != oracleRestart) {
                ok = false;
            }
            if (st[0].consecutiveDecOrder != oracle.consecutive) {
                ok = false;
            }
            // The heap multiset must equal the oracle's pending set.
            std::multiset<std::uint64_t> got;
            for (int k = 0; k < st[0].count; ++k) {
                got.insert(st[0].heap[k]);
            }
            if (got != std::multiset<std::uint64_t>(oracle.started.begin(), oracle.started.end())) {
                ok = false;
            }
        }
        if (!ok && failMask == 0xFFFFFFFFFFFFFFFFull) {
            failMask = mask;
        }
        CHECK(ok);
    }
    CHECK_MESSAGE(failMask == 0xFFFFFFFFFFFFFFFFull, "first failing mask=" << failMask);
}

// A late/duplicate arrival (decode_order <= consecutive) is a no-op:
// neither advanced nor queued (pic_manager_process.c:704's else-if).
TEST_CASE("advanceDecOrder ignores arrivals at or below consecutive") {
    l18_picmgmt::DecOrderState st{};
    st.heap.assign(8, 0xEEEE);
    st.capacity = 8;
    bool restart = true;
    l18_picmgmt::advanceDecOrder(&st, 1, &restart); // 0 -> 1
    CHECK(st.consecutiveDecOrder == 1);
    CHECK(restart == true);
    // The kernel resets restart_list at the top of its loop; the duplicate
    // arrival writes nothing.
    restart = false;
    l18_picmgmt::advanceDecOrder(&st, 1, &restart); // duplicate: no-op
    CHECK(st.consecutiveDecOrder == 1);
    CHECK(restart == false);
    CHECK(st.count == 0);
    l18_picmgmt::advanceDecOrder(&st, 0, &restart); // below: no-op
    CHECK(st.consecutiveDecOrder == 1);
    CHECK(st.count == 0);
}

// The dec_order_of_last_ref marking (pic_manager_process.c:888-:898).
TEST_CASE("markDecOrderOfLastRef stamps matching valid entries") {
    l18_picmgmt::EncCtxCarrier ctx;
    l18_picmgmt::RefQueueEntry a = mkEntry(1, 10, true);
    a.decOrderOfLastRef = 0xFFFFFFFFFFFFFFFFull;
    l18_picmgmt::RefQueueEntry b = mkEntry(2, 11, false); // invalid: skipped
    b.decOrderOfLastRef = 0xFFFFFFFFFFFFFFFFull;
    ctx.refPicList = {&a, &b};
    ctx.refPicListLength = 2;

    l18_picmgmt::PcsRefInfo p = mkPcs(9, 50, l18_picmgmt::I_SLICE);
    p.releasedPics[0] = 10;
    p.releasedPics[1] = 77; // matches nothing
    p.releasedPicsCount = 2;

    l18_picmgmt::markDecOrderOfLastRef(&ctx, p);
    CHECK(a.decOrderOfLastRef == 50);
    CHECK(b.decOrderOfLastRef == 0xFFFFFFFFFFFFFFFFull);

    // No released pics: no stamping.
    l18_picmgmt::PcsRefInfo none = p;
    none.releasedPicsCount = 0;
    a.decOrderOfLastRef = 0xFFFFFFFFFFFFFFFFull;
    l18_picmgmt::markDecOrderOfLastRef(&ctx, none);
    CHECK(a.decOrderOfLastRef == 0xFFFFFFFFFFFFFFFFull);
}

// The release sweep (pic_manager_process.c:903-:923): the five-way
// predicate, the release through the SRM releaseObject, and the field
// resets.
TEST_CASE("releaseReadyRefEntries releases only fully-spent entries") {
    l18_picmgmt::EncCtxCarrier ctx;
    l18_picmgmt::CircBuffer objectQueue;
    objectQueue.bufferTotalCount = 16;
    objectQueue.array.assign(16, nullptr);
    objectQueue.headIndex = 0;
    objectQueue.tailIndex = 0;
    objectQueue.currentCount = 0;
    l18_picmgmt::CircBuffer processQueue; // empty: the assignation loop no-ops
    processQueue.bufferTotalCount = 4;
    processQueue.array.assign(4, nullptr);
    processQueue.headIndex = 0;
    processQueue.tailIndex = 0;
    processQueue.currentCount = 0;
    l18_picmgmt::MuxingQueue emptyQueue{};
    emptyQueue.objectQueue = &objectQueue;
    emptyQueue.processQueue = &processQueue;
    emptyQueue.processTotalCount = 0;

    auto mk = [&](std::uint64_t decOrder, std::uint64_t lastRef, bool valid, bool available,
                  l18_picmgmt::Wrapper* obj, bool cdfRequired, bool cdfUpdated, bool releaseEnable, bool isRef) {
        l18_picmgmt::RefQueueEntry e = mkEntry(0, decOrder, valid);
        e.decOrderOfLastRef = lastRef;
        e.referenceAvailable = available;
        e.referenceObjectPtr = obj;
        e.frameEndCdfUpdateRequired = cdfRequired;
        e.frameContextUpdated = cdfUpdated;
        e.releaseEnable = releaseEnable;
        e.isRef = isRef;
        return e;
    };

    l18_picmgmt::Wrapper obj1{}, obj2{}, obj3{}, obj4{};
    obj1.liveCount = 1;
    obj1.releaseEnable = true;
    obj2.liveCount = 1;
    obj2.releaseEnable = true;
    obj3.liveCount = 1;
    obj3.releaseEnable = true;
    obj4.liveCount = 1;
    obj4.releaseEnable = true;

    l18_picmgmt::RefQueueEntry ready = mk(5, 4, true, true, &obj1, false, false, true, true);
    // dec_order_of_last_ref > consecutive: kept.
    l18_picmgmt::RefQueueEntry future = mk(6, 9, true, true, &obj2, false, false, true, true);
    // cdf required but not updated: kept.
    l18_picmgmt::RefQueueEntry cdfPending = mk(7, 4, true, true, &obj3, true, false, true, true);
    // no reference object bound: kept.
    l18_picmgmt::RefQueueEntry noObj = mk(8, 4, true, true, nullptr, false, false, true, true);
    // release disabled: kept.
    l18_picmgmt::RefQueueEntry disabled = mk(9, 4, true, true, &obj4, false, false, false, true);

    ctx.refPicList = {&ready, &future, &cdfPending, &noObj, &disabled};
    ctx.refPicListLength = 5;

    int released = l18_picmgmt::releaseReadyRefEntries(&ctx, 4, &emptyQueue);
    CHECK(released == 1);
    CHECK(ready.isValid == false);
    CHECK(ready.referenceObjectPtr == nullptr);
    CHECK(ready.referenceAvailable == false);
    CHECK(ready.isRef == false);
    CHECK(ready.frameContextUpdated == false);
    CHECK(ready.feedbackArrived == false);
    // The reference object went through the SRM release: live_count 1 ->
    // 0, recycled to the empty queue.
    CHECK(obj1.liveCount == l18_picmgmt::kObjectWrapperReleasedValue);
    // All kept entries untouched.
    CHECK(future.isValid == true);
    CHECK(future.referenceObjectPtr == &obj2);
    CHECK(cdfPending.isValid == true);
    CHECK(noObj.isValid == true);
    CHECK(disabled.isValid == true);
    CHECK(obj2.liveCount == 1);
    CHECK(obj3.liveCount == 1);
    CHECK(obj4.liveCount == 1);
}
