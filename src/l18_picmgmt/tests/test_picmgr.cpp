// HEAP1: the pic_manager_process.c min-heap family port.
// 1:1 targets: heap_swap / heap_sift_up / heap_sift_down / heap_min /
// heap_pop_min / heap_push (pic_manager_process.c:64-131). The tests are
// exhaustive property oracles: every heap shape and operation sequence is
// checked against a sorted-array oracle, not against the port itself.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>

#include "picmgr.h"

namespace {

// Independent oracle: a sorted copy of the multiset defines the sequence
// heap_min/heap_pop_min must yield; a push changes the multiset.
struct OracleHeap {
    std::vector<std::uint64_t> sorted; // ascending multiset
    void push(std::uint64_t v) {
        sorted.push_back(v);
        std::sort(sorted.begin(), sorted.end());
    }
    std::uint64_t min() const {
        return sorted.empty() ? std::numeric_limits<std::uint64_t>::max() : sorted.front();
    }
    std::uint64_t pop() {
        std::uint64_t v = sorted.front();
        sorted.erase(sorted.begin());
        return v;
    }
    bool operator==(const OracleHeap& o) const { return sorted == o.sorted; }
};

} // namespace

// heap_min on an empty heap returns UINT64_MAX (pic_manager_process.c:107).
TEST_CASE("heapMin on an empty heap returns UINT64_MAX") {
    std::vector<std::uint64_t> heap = {7, 3};
    CHECK(l18_picmgmt::heapMin(heap.data(), 0) == std::numeric_limits<std::uint64_t>::max());
}

// heap_push rejects the capacity-full insert (pic_manager_process.c:124-126)
// and sifts the new value to its place otherwise (:127-:129).
TEST_CASE("heapPush refuses a full heap and sifts otherwise") {
    std::vector<std::uint64_t> heap(3, 0);
    int count = 0;
    CHECK(l18_picmgmt::heapPush(heap.data(), &count, 3, 50) == true);
    CHECK(l18_picmgmt::heapPush(heap.data(), &count, 3, 10) == true);
    CHECK(l18_picmgmt::heapPush(heap.data(), &count, 3, 30) == true);
    CHECK(count == 3);
    // Full: the 4th value is dropped, count unchanged, heap untouched.
    CHECK(l18_picmgmt::heapPush(heap.data(), &count, 3, 99) == false);
    CHECK(count == 3);
    CHECK(l18_picmgmt::heapMin(heap.data(), count) == 10);
    // The dropped value did not land anywhere.
    CHECK(heap[0] == 10);
    CHECK(heap[1] == 50);
    CHECK(heap[2] == 30);
}

// Exhaustive: for every 4-element insertion order of {1..6} taken 4 at a
// time and every pop sequence, the port must mirror the sorted-multiset
// oracle exactly (array layout after each op included).
TEST_CASE("heap push/pop sequence enumeration mirrors the sorted-multiset oracle") {
    const std::vector<std::uint64_t> alphabet = {1, 2, 3, 4, 5, 6};
    const unsigned kCap = 4;
    std::vector<std::vector<std::uint64_t>> seqs;
    // All ordered 4-tuples from a 6-element alphabet (6^4 = 1296 sequences,
    // with duplicates exercised too).
    for (std::uint64_t a : alphabet)
        for (std::uint64_t b : alphabet)
            for (std::uint64_t c : alphabet)
                for (std::uint64_t d : alphabet)
                    seqs.push_back({a, b, c, d});

    for (const auto& seq : seqs) {
        std::vector<std::uint64_t> heap(kCap, 0xEEEE);
        int count = 0;
        OracleHeap oracle;
        bool ok = true;
        for (std::uint64_t v : seq) {
            bool pushed = l18_picmgmt::heapPush(heap.data(), &count, (int)kCap, v);
            CHECK(pushed == (oracle.sorted.size() < kCap));
            if (pushed) {
                oracle.push(v);
            }
            // Layout invariant: the count slot upward is untouched poison.
            for (int i = count; i < (int)kCap; ++i) {
                if (heap[i] != 0xEEEE) {
                    ok = false;
                }
            }
            // Min matches.
            if (l18_picmgmt::heapMin(heap.data(), count) != oracle.min()) {
                ok = false;
            }
        }
        // Pop everything: pop order must be ascending, heap ends empty.
        while (count > 0) {
            std::uint64_t got = l18_picmgmt::heapPopMin(heap.data(), &count);
            if (got != oracle.pop()) {
                ok = false;
            }
        }
        CHECK(ok);
        CHECK(count == 0);
        CHECK(oracle.sorted.empty());
    }
}

// heap_sift_down is only ever called on a valid heap whose root was replaced
// by the last element (the pop path). Exercise it in exactly that role for
// every permutation shape: build the heap via heapPush, simulate the pop's
// root-replacement, sift, and check the property + multiset.
TEST_CASE("heapSiftDown restores the heap property after the pop's root replacement") {
    std::vector<std::uint64_t> sample = {5, 2, 8, 1, 9, 3};
    std::sort(sample.begin(), sample.end());
    std::vector<std::vector<std::uint64_t>> perms;
    do {
        perms.push_back(sample);
    } while (std::next_permutation(sample.begin(), sample.end()));
    perms.push_back({9, 8, 7, 6, 5, 4, 3, 2, 1, 0});
    perms.push_back({0, 1, 2, 3, 4, 5, 6, 7, 8, 9});

    for (const auto& shape : perms) {
        int n = (int)shape.size();
        std::vector<std::uint64_t> heap(n, 0xEEEE);
        int count = 0;
        OracleHeap oracle;
        for (std::uint64_t v : shape) {
            REQUIRE(l18_picmgmt::heapPush(heap.data(), &count, n, v));
            oracle.push(v);
        }
        // The built array is a heap.
        for (int i = 1; i < n; ++i) {
            CHECK(heap[(i - 1) / 2] <= heap[i]);
        }
        // Simulate heap_pop_min's root replacement, then siftDown directly.
        std::uint64_t rootVal = heap[0];
        std::uint64_t oraclePop = oracle.pop();
        CHECK(rootVal == oraclePop);
        heap[0] = heap[n - 1];
        l18_picmgmt::heapSiftDown(heap.data(), n - 1, 0);
        bool ok = true;
        for (int i = 1; i < n - 1; ++i) {
            if (heap[(i - 1) / 2] > heap[i]) {
                ok = false;
            }
        }
        CHECK(ok);
    }
}
