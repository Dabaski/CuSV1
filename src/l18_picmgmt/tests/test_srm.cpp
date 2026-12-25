// SRM1: the sys_resource_manager.c queue-index math port.
// 1:1 targets: svt_fifo_push_back (:63-:78), svt_fifo_pop_front (:83-:96),
// svt_fifo_peak_front (:906-:913), svt_circular_buffer_empty_check
// (:133-:137), svt_circular_buffer_pop_front (:142-:157),
// svt_circular_buffer_push_back (:162-:176), svt_circular_buffer_push_front
// (:181-:195). The mutex/semaphore walls (dctor :27-:31, ctor :36-:58,
// shutdown :98-:110) are PARKED.
#include <doctest.h>

#include <cstdint>
#include <deque>
#include <vector>

#include "srm.h"

namespace {

// Independent oracle: a std::deque over the same wrapper pointers, with the
// circular buffer's emptiness representation checked separately.
struct CircOracle {
    std::deque<void*> items;
    bool empty(const l18_picmgmt::CircBuffer& c) const {
        // Reference representation: head==tail AND array[head]==NULL.
        return c.headIndex == c.tailIndex && c.array[c.headIndex] == nullptr;
    }
};

l18_picmgmt::Wrapper* w(int id, std::vector<l18_picmgmt::Wrapper>& pool) {
    pool.push_back({});
    pool.back().objectPtr = (void*)(std::intptr_t)id;
    pool.back().liveCount = id;
    return &pool.back();
}

} // namespace

// fifo_push_back chains through next_ptr and terminates the tail
// (sys_resource_manager.c:63-:78); fifo_pop_front hands out the head and
// nulls last_ptr when the fifo empties (:83-:96); fifo_peak_front reports
// emptiness without popping (:906-:913).
TEST_CASE("fifo push/pop/peek maintain the linked-list order") {
    std::vector<l18_picmgmt::Wrapper> pool;
    pool.reserve(3); // stable addresses for the three wrappers linked below
    l18_picmgmt::Fifo f{nullptr, nullptr, false};

    CHECK(l18_picmgmt::fifoPeekFront(&f) == true); // empty

    l18_picmgmt::Wrapper* a = w(1, pool);
    l18_picmgmt::Wrapper* b = w(2, pool);
    l18_picmgmt::Wrapper* c = w(3, pool);
    l18_picmgmt::fifoPushBack(&f, a);
    l18_picmgmt::fifoPushBack(&f, b);
    l18_picmgmt::fifoPushBack(&f, c);
    CHECK(l18_picmgmt::fifoPeekFront(&f) == false);
    CHECK(f.firstPtr == a);
    CHECK(f.lastPtr == c);
    CHECK(a->nextPtr == b);
    CHECK(b->nextPtr == c);
    CHECK(c->nextPtr == nullptr);

    l18_picmgmt::Wrapper* out = nullptr;
    CHECK(l18_picmgmt::fifoPopFront(&f, &out) == l18_picmgmt::EbError::None);
    CHECK(out == a);
    CHECK(l18_picmgmt::fifoPopFront(&f, &out) == l18_picmgmt::EbError::None);
    CHECK(out == b);
    // Still one element: last_ptr must NOT be nulled yet.
    CHECK(f.lastPtr == c);
    CHECK(l18_picmgmt::fifoPopFront(&f, &out) == l18_picmgmt::EbError::None);
    CHECK(out == c);
    // Emptied: last_ptr nulled by the (first==last) branch.
    CHECK(f.lastPtr == nullptr);
    CHECK(f.firstPtr == nullptr);
    CHECK(l18_picmgmt::fifoPeekFront(&f) == true);
}

// The circular buffer quartet against a deque oracle: exhaustive operation
// sequences over capacity 4, checking head/tail/current_count, slot
// contents and the emptiness representation.
TEST_CASE("circular buffer push/pop/front ops mirror a deque oracle") {
    const unsigned kCap = 4;
    std::vector<l18_picmgmt::Wrapper> pool;
    for (int i = 0; i < 32; ++i) {
        w(i + 1, pool);
    }

    // Enumerate push/pop/front-push sequences: all sequences over ops
    // {PUSH_BACK, PUSH_FRONT, POP_FRONT} of length 8, guarded so pops only
    // run when the oracle is non-empty (the reference relies on the
    // semaphore for that and wraps current_count on an empty pop).
    std::vector<int> ops = {0, 1, 2}; // 0=push_back, 1=push_front, 2=pop_front
    std::vector<int> seq(8, 0);
    unsigned long long processed = 0;
    // Iterate all 3^8 sequences.
    for (unsigned long long mask = 0; mask < 6561; ++mask) {
        unsigned long long m = mask;
        for (int i = 0; i < 8; ++i) {
            seq[i] = (int)(m % 3);
            m /= 3;
        }
        l18_picmgmt::CircBuffer buf;
        buf.bufferTotalCount = kCap;
        buf.array.assign(kCap, nullptr);
        buf.headIndex = 0;
        buf.tailIndex = 0;
        buf.currentCount = 0;
        CircOracle oracle;
        int nextId = 1;
        bool ok = true;
        for (int op : seq) {
            if (op == 0 || op == 1) {
                if (oracle.items.size() == kCap) {
                    continue; // the semaphore guarantees room; skip overflow
                }
                l18_picmgmt::Wrapper* item = &pool[nextId - 1];
                if (op == 0) {
                    l18_picmgmt::circPushBack(&buf, item);
                    oracle.items.push_back(item);
                } else {
                    l18_picmgmt::circPushFront(&buf, item);
                    oracle.items.push_front(item);
                }
                ++nextId;
            } else {
                if (oracle.items.empty()) {
                    continue;
                }
                void* got = nullptr;
                l18_picmgmt::circPopFront(&buf, &got);
                if (got != oracle.items.front()) {
                    ok = false;
                }
                oracle.items.pop_front();
            }
            // State must mirror the oracle.
            if (buf.currentCount != oracle.items.size()) {
                ok = false;
            }
            if (buf.headIndex >= kCap || buf.tailIndex >= kCap) {
                ok = false;
            }
            if (l18_picmgmt::circEmptyCheck(&buf) != oracle.empty(buf)) {
                ok = false;
            }
            // Walk the ring from head and read out the oracle's order.
            unsigned idx = buf.headIndex;
            for (std::size_t k = 0; k < oracle.items.size(); ++k) {
                if (buf.array[idx] != oracle.items[k]) {
                    ok = false;
                }
                idx = (idx == kCap - 1) ? 0 : idx + 1;
            }
        }
        CHECK(ok);
        ++processed;
    }
    CHECK(processed == 6561);
}

// The rollover edges: push_back at the last slot wraps tail to 0
// (:169-:170); push_front at slot 0 wraps head to the last slot
// (:185-:186); pop at the last slot wraps head to 0 (:150-:151).
TEST_CASE("circular buffer rollover edges") {
    l18_picmgmt::CircBuffer buf;
    buf.bufferTotalCount = 3;
    buf.array.assign(3, nullptr);
    buf.headIndex = 0;
    buf.tailIndex = 0;
    buf.currentCount = 0;

    l18_picmgmt::Wrapper a{}, b{}, c{};
    a.objectPtr = &a;
    b.objectPtr = &b;
    c.objectPtr = &c;

    l18_picmgmt::circPushBack(&buf, &a); // tail 0->1
    l18_picmgmt::circPushBack(&buf, &b); // tail 1->2
    l18_picmgmt::circPushBack(&buf, &c); // tail 2->0 (rollover)
    CHECK(buf.tailIndex == 0);
    CHECK(buf.currentCount == 3);
    CHECK(l18_picmgmt::circEmptyCheck(&buf) == false);

    void* out = nullptr;
    l18_picmgmt::circPopFront(&buf, &out);
    CHECK(out == &a);
    CHECK(buf.headIndex == 1);
    l18_picmgmt::circPushFront(&buf, &a); // head 1->0
    CHECK(buf.headIndex == 0);
    CHECK(buf.currentCount == 3);
    l18_picmgmt::circPopFront(&buf, &out);
    CHECK(out == &a); // pushed back to the front
    l18_picmgmt::circPopFront(&buf, &out);
    CHECK(out == &b);
    l18_picmgmt::circPopFront(&buf, &out);
    CHECK(out == &c);
    CHECK(buf.headIndex == 0); // popped the last slot: head wraps 2->0
    CHECK(l18_picmgmt::circEmptyCheck(&buf) == true);
    CHECK(buf.currentCount == 0);
}
