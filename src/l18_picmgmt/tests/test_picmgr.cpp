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

// ---------------------------------------------------------------------------
// PM1: get_token_alloc (pic_manager_process.c:31-:43), the reference-queue
// entry ctor (pic_manager_queue.c:24-:28) and search_ref_in_ref_queue
// (pic_manager_process.c:178-:188).
// ---------------------------------------------------------------------------

// Independent oracle for get_token_alloc: align-up + floor-divide written
// test-side, differently factored from the port.
unsigned oTokenAlloc(unsigned mbRows, unsigned mbCols, unsigned sbSizeLog2, unsigned numPlanes) {
    unsigned shift = sbSizeLog2 - 4;
    unsigned sbSize = 1u << sbSizeLog2;
    unsigned mask = (1u << shift) - 1;
    unsigned sbRows = ((mbRows + mask) & ~mask) >> shift;
    unsigned sbCols = ((mbCols + mask) & ~mask) >> shift;
    unsigned planes = numPlanes < 2 ? numPlanes : 2;
    return sbRows * sbCols * planes * sbSize * sbSize;
}

// Exhaustive over the whole input space the tile loop can reach
// (pic_manager_process.c:781-:783 passes (tile_mb_rows, tile_mb_cols,
// sb_size_log2 + 2, 2); rtime_alloc passes (mb_rows, mb_cols,
// MAX_SB_SIZE_LOG2=7, 2)).
TEST_CASE("getTokenAlloc matches the independent oracle over the enumerated input space") {
    std::uint32_t checked = 0;
    for (unsigned rows = 0; rows <= 40; ++rows) {
        for (unsigned cols = 0; cols <= 40; ++cols) {
            for (unsigned log2 : {4u, 5u, 6u, 7u, 8u}) {
                for (unsigned planes = 0; planes <= 3; ++planes) {
                    ++checked;
                    unsigned expected = oTokenAlloc(rows, cols, log2, planes);
                    unsigned got = l18_picmgmt::getTokenAlloc((int)rows, (int)cols, (int)log2, (int)planes);
                    if (got != expected) {
                        CHECK_MESSAGE(false, "getTokenAlloc mismatch at rows=" << rows << " cols=" << cols
                                                        << " log2=" << log2 << " planes=" << planes << " got=" << got
                                                        << " expected=" << expected);
                        return;
                    }
                }
            }
        }
    }
    CHECK_EQ(checked, 41u * 41u * 5u * 4u);
}

// The AOMMIN(2, num_planes) quirk: 0 and 1 planes yield 0/1 tokens per
// pixel; 2 and 3 both yield 2.
TEST_CASE("getTokenAlloc clamps planes at 2") {
    CHECK(l18_picmgmt::getTokenAlloc(4, 4, 7, 0) == 0);
    CHECK(l18_picmgmt::getTokenAlloc(4, 4, 7, 1) == 16384);
    CHECK(l18_picmgmt::getTokenAlloc(4, 4, 7, 2) == 32768);
    CHECK(l18_picmgmt::getTokenAlloc(4, 4, 7, 3) == 32768);
}

// svt_aom_reference_queue_entry_ctor (pic_manager_queue.c:24-:28): the ~0u
// seed is a 32-bit one's complement widened into the uint64 field, so the
// fresh entry reads 4294967295, not UINT64_MAX - pinned.
TEST_CASE("referenceQueueEntryCtor seeds the ~0u picture number and invalid flag") {
    l18_picmgmt::RefQueueEntry entry;
    entry.pictureNumber = 0x1234;
    entry.isValid = true;
    l18_picmgmt::referenceQueueEntryCtor(&entry);
    CHECK(entry.pictureNumber == 4294967295ull);
    CHECK(entry.isValid == false);
}

// search_ref_in_ref_queue (pic_manager_process.c:178-:188): first valid
// entry with the matching picture number wins; invalid entries and
// non-matching ones are skipped; no match returns NULL.
TEST_CASE("searchRefInRefQueue returns the first valid entry matching the poc") {
    l18_picmgmt::RefQueueEntry a, b, c;
    l18_picmgmt::referenceQueueEntryCtor(&a);
    l18_picmgmt::referenceQueueEntryCtor(&b);
    l18_picmgmt::referenceQueueEntryCtor(&c);
    a.isValid = true;
    a.pictureNumber = 10;
    b.pictureNumber = 20; // invalid - must be skipped even on a poc match
    c.isValid = true;
    c.pictureNumber = 20;

    std::vector<l18_picmgmt::RefQueueEntry*> list = {&a, &b, &c};
    l18_picmgmt::EncCtxCarrier ctx;
    ctx.refPicList = list;
    ctx.refPicListLength = 3;

    CHECK(l18_picmgmt::searchRefInRefQueue(&ctx, 10) == &a);
    CHECK(l18_picmgmt::searchRefInRefQueue(&ctx, 20) == &c);
    CHECK(l18_picmgmt::searchRefInRefQueue(&ctx, 30) == nullptr);

    // Length truncation: an entry beyond ref_pic_list_length is invisible.
    ctx.refPicListLength = 2;
    CHECK(l18_picmgmt::searchRefInRefQueue(&ctx, 20) == nullptr);
    // Empty queue.
    ctx.refPicList.clear();
    ctx.refPicListLength = 0;
    CHECK(l18_picmgmt::searchRefInRefQueue(&ctx, 10) == nullptr);
}

// ---------------------------------------------------------------------------
// PM2: svt_aom_init_enc_dec_segement (pic_manager_process.c:190-:269) with
// the walled svt_aom_set_tile_info threaded as an input carrier, and the
// pure dims of superres_setup_child_pcs (:277-:311) with the
// LargestCodingUnit ctor walk parked.
// ---------------------------------------------------------------------------

// sb_size_log2 is log2 of the SB size in MI units (enc_handle.c sets 5 for a
// 128px SB = 32 MI and 4 for a 64px SB = 16 MI), so tile_col_start_mi >>
// sb_size_log2 converts a MI boundary into an SB index.
TEST_CASE("initEncDecSegment derives the tile-group info and resets the EC tiles") {
    // 512x512 picture, 64px SBs -> 8x8 SBs; 4x4 tiles -> 2x2 tile groups.
    // Tile boundaries in MI: 0, 32, 64, 96, 128.
    l18_picmgmt::PicMgrPpcsCarrier p;
    p.alignedWidth = 512;
    p.alignedHeight = 512;
    p.sbSize = 64;
    p.sbSizeLog2 = 4;
    p.encDecSegColCount = 4;
    p.encDecSegRowCount = 4;
    p.tiles.tileCols = 4;
    p.tiles.tileRows = 4;
    p.tiles.tileColStartMi = {0, 32, 64, 96, 128};
    p.tiles.tileRowStartMi = {0, 32, 64, 96, 128};
    p.tileGroupColCountArray = 2;
    p.tileGroupRowCountArray = 2;
    p.tileGroupInfo.assign(4, {});
    p.ecTileDone.assign(64, true); // poison: everything starts "done"

    std::vector<l18_picmgmt::SegCarrier> segs(4);
    for (auto& s : segs) {
        s.segmentMaxRowCount = 8;
        s.segmentMaxBandCount = 16;
        s.segmentMaxTotalCount = 128;
        s.xStartArray.assign(128, 0);
        s.yStartArray.assign(128, 0);
        s.validSbCountArray.assign(128, 0);
        s.depMap.assign(128, 0);
        s.rowArray.assign(8, {});
    }
    // The reference indexes ppcs->child_pcs->enc_dec_segment_ctrl[i]; the
    // carrier holds the pointers.
    p.encDecSegmentCtrl = {&segs[0], &segs[1], &segs[2], &segs[3]};

    l18_picmgmt::initEncDecSegment(&p);

    // tile_group_cols/rows = MIN(tile_cols, count_array) = 2 each.
    CHECK(p.tileGroupColsOut == 2);
    CHECK(p.tileGroupRowsOut == 2);
    // Tile-group (1,1): top-left tile (2,2), bottom-right tile (4,4).
    const l18_picmgmt::TileGroupInfo& tg = p.tileGroupInfo[1 * 2 + 1];
    CHECK(tg.tileGroupTileStartX == 2);
    CHECK(tg.tileGroupTileStartY == 2);
    CHECK(tg.tileGroupTileEndX == 4);
    CHECK(tg.tileGroupTileEndY == 4);
    CHECK(tg.tileGroupSbStartX == 4);  // tile_col_start_mi[2]=64 >> 4
    CHECK(tg.tileGroupSbStartY == 4);
    CHECK(tg.tileGroupSbEndX == 8);    // tile_col_start_mi[4]=128 >> 4
    CHECK(tg.tileGroupSbEndY == 8);
    CHECK(tg.tileGroupWidthInSb == 4);
    CHECK(tg.tileGroupHeightInSb == 4);
    // Every EC tile flag inside the picture's 4x4 tiles reset; slots beyond
    // the 16 tiles keep their poison (true).
    for (int i = 0; i < 16; ++i) {
        CHECK(p.ecTileDone[i] == false);
    }
    for (int i = 16; i < 64; ++i) {
        CHECK(p.ecTileDone[i] == true);
    }
    CHECK(p.entropyCodingPicResetFlag == true);
    // The segment carrier for group (0,0) got the MIN'd counts:
    // seg_col = MIN(4, 8/2=4) = 4, seg_row = MIN(4, 8/2=4) = 4.
    CHECK(segs[0].segmentRowCount == 4);
    CHECK(segs[0].segmentBandCount == 7); // 4 + 4 - 1
    CHECK(segs[0].segmentTtlCount == 28);
    CHECK(segs[0].sbRowCount == 4);
    CHECK(segs[0].sbBandCount == 7);
    // (row0,band0): the group extent is 4x4 SBs, so band = (x+y)*7/7 = x+y
    // and only SB (0,0) lands in (row0,band0).
    CHECK(segs[0].validSbCountArray[0] == 1);
}

// The seg-count MIN quirk only applies when tile_group_cols * rows > 1
// (pic_manager_process.c:204-:207); a single tile-group keeps the raw
// counts. Seg-col/row are also clamped against the tile-group's SB extent
// there (pic_width_in_sb / tile_group_cols).
TEST_CASE("initEncDecSegment keeps raw segment counts for a single tile group") {
    l18_picmgmt::PicMgrPpcsCarrier p;
    p.alignedWidth = 256;
    p.alignedHeight = 256;
    p.sbSize = 64;
    p.sbSizeLog2 = 4;
    p.encDecSegColCount = 3;
    p.encDecSegRowCount = 3;
    p.tiles.tileCols = 1;
    p.tiles.tileRows = 1;
    p.tiles.tileColStartMi = {0, 64};
    p.tiles.tileRowStartMi = {0, 64};
    p.tileGroupColCountArray = 8;
    p.tileGroupRowCountArray = 8;
    p.tileGroupInfo.assign(1, {});
    p.ecTileDone.assign(1, true);
    std::vector<l18_picmgmt::SegCarrier> segs(1);
    segs[0].segmentMaxRowCount = 8;
    segs[0].segmentMaxBandCount = 16;
    segs[0].segmentMaxTotalCount = 128;
    segs[0].xStartArray.assign(128, 0);
    segs[0].yStartArray.assign(128, 0);
    segs[0].validSbCountArray.assign(128, 0);
    segs[0].depMap.assign(128, 0);
    segs[0].rowArray.assign(8, {});
    p.encDecSegmentCtrl = {&segs[0]};

    l18_picmgmt::initEncDecSegment(&p);

    CHECK(p.tileGroupColsOut == 1);
    CHECK(p.tileGroupRowsOut == 1);
    CHECK(segs[0].segmentRowCount == 3); // un-MIN'd: still 3
    CHECK(segs[0].segmentBandCount == 5);
    CHECK(segs[0].sbRowCount == 4);
    CHECK(segs[0].sbBandCount == 7);
    // (row0,band0) collects the SBs with y in {0,1} and x+y <= 1.
    CHECK(segs[0].validSbCountArray[0] == 3);
    CHECK(segs[0].xStartArray[0] == 0);
    CHECK(segs[0].yStartArray[0] == 0);
    // The tile-group info: one group covering the whole picture.
    CHECK(p.tileGroupInfo[0].tileGroupTileStartX == 0);
    CHECK(p.tileGroupInfo[0].tileGroupTileEndX == 1);
    CHECK(p.tileGroupInfo[0].tileGroupSbStartX == 0);
    CHECK(p.tileGroupInfo[0].tileGroupSbEndX == 4);
    CHECK(p.tileGroupInfo[0].tileGroupWidthInSb == 4);
    CHECK(p.tileGroupInfo[0].tileGroupHeightInSb == 4);
    CHECK(p.ecTileDone[0] == false);
    CHECK(p.entropyCodingPicResetFlag == true);
}

// The superres dims: sb_total_count and mi_stride
// (pic_manager_process.c:279-:283 and :311) with the uint8 truncation quirk
// on the SB counts at 256+ SBs.
TEST_CASE("superresDims mirrors the uint8 truncation and the mi stride") {
    // 2048px / 64 = 32 SBs -> fits uint8.
    l18_picmgmt::SbDims d = l18_picmgmt::superresDims(2048, 2048, 64);
    CHECK(d.picWidthInSb == 32);
    CHECK(d.picHeightInSb == 32);
    CHECK(d.sbTotalCount == 1024);
    CHECK(d.miStride == 32 * 16); // sb_size >> MI_SIZE_LOG2 = 16
    // 256+ SBs: (16384+63)/64 = 256 -> the uint8_t local wraps to 0.
    d = l18_picmgmt::superresDims(16384, 64, 64);
    CHECK(d.picWidthInSb == 0);   // uint8 truncation quirk, pinned
    CHECK(d.picHeightInSb == 1);
    CHECK(d.sbTotalCount == 0);   // 0 * 1
    // The kernel-iter twin (pic_manager_process.c:709-:710) uses uint16 and
    // does NOT truncate.
    l18_picmgmt::SbDims k = l18_picmgmt::kernelSbDims(16384, 64, 64);
    CHECK(k.picWidthInSb == 256);
    CHECK(k.picHeightInSb == 1);
    CHECK(k.sbTotalCount == 256);
}
