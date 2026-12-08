// W19/A9-K1: the Eb context/kernel scaffolding tail of rc_process.c.
// First surface: free_private_data_list (rc_process.c:143-154) - the
// p_app_private node-list teardown. Reference semantics: walk the
// EbPrivDataNode chain (EbSvtAv1.h:255-260); EB_FREE(p_node->data) for
// every node whose node_type is NOT PRIVATE_DATA and NOT ROI_MAP_EVENT
// (:146-148; the PrivDataType enum EbSvtAv1.h:238-253: PRIVATE_DATA=0,
// REF_FRAME_SCALING_EVENT=1, ROI_MAP_EVENT=2); EB_FREE each node itself
// (:149-151); null the head (:153). The EB_FREE walls thread as a free
// callback (the restoration.cpp:1152 allocator-callback precedent).
//
// W19/A9-K2: the RateControlContext ctor wiring (rc_process.c:156-183).
// The ctor (svt_aom_rate_control_context_ctor, :168-183) allocates the
// context, stores priv + dctor on the EbThreadContext (:172-173) and
// resolves three fifos: the CONSUMER fifo of the tasks resource at index
// 0 (:175-176), the PRODUCER fifo of the results resource at index 0
// (:177-178) and the PRODUCER fifo of the picture-decision resource at
// me_port_index (:179-180). The getters route producer -> empty_queue and
// consumer -> full_queue (sys_resource_manager.c:563-569) and index the
// process_fifo_ptr_array (:329-332). Carrier form: EbThreadContext /
// EbEncHandle / EbSystemResource / EbMuxingQueue carry as minimal structs;
// EbFifo stays an incomplete type (the l14_utility kerneldispatch.h:27-29
// forward-declaration precedent) and the test's fifo identities are stack
// sentinels reinterpret_cast to EbFifo* (the test_kerneldispatch.cpp:78-79
// precedent). The dctor symbol stores the pointer contract (:173); its
// free body landed in K2b (the next case pins the dispatch free).
#include "doctest.h"

#include "rc_arith.h"
#include "rc_kernel.h"

#include <cstdint>
#include <vector>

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

namespace {
// The walk-body observability: the free callback records every pointer it
// receives, in order. freeMem is a plain function pointer (the carrier form
// of EB_FREE, the restoration.cpp:1152 allocator-callback precedent), so the
// recorder is file-static.
std::vector<void*> g_walkFreed;
void recordingFree(void* p) {
    g_walkFreed.push_back(p);
}
}  // namespace

TEST_CASE("freePrivateDataList frees the conditional payloads and every node through the callback in reference order") {
    // The three defined PrivDataType values (EbSvtAv1.h:238-253): the payload
    // is freed for every node whose node_type is NEITHER PRIVATE_DATA (0) NOR
    // ROI_MAP_EVENT (2) (rc_process.c:146-148). All three enum values are
    // enumerated, not spot-checked (the range-condition audit rule).
    g_walkFreed.clear();
    std::uint8_t payload0, payload1, payload2;
    void* pPrivate = &payload0;  // node_type 0 (PRIVATE_DATA): payload NOT freed
    void* pRoi     = &payload1;  // node_type 2 (ROI_MAP_EVENT): payload NOT freed
    void* pScaling = &payload2;  // node_type 1 (REF_FRAME_SCALING_EVENT): payload freed

    PrivDataNodeCarrier n2{1, pScaling, 0, nullptr};  // chain tail
    PrivDataNodeCarrier n1{2, pRoi, 0, &n2};
    PrivDataNodeCarrier n0{0, pPrivate, 0, &n1};      // chain head
    PrivDataNodeCarrier* head = &n0;

    freePrivateDataList(head, recordingFree);

    // Reference free order (rc_process.c:145-153): per node the conditional
    // payload free (:147) precedes the node free (:151); the chain walks
    // head -> tail. So: node0 (payload excluded), node1 (payload excluded),
    // node2 payload, node2.
    REQUIRE(g_walkFreed.size() == 4);
    CHECK(g_walkFreed[0] == (void*)&n0);  // :151 EB_FREE(p_tmp), node 0
    CHECK(g_walkFreed[1] == (void*)&n1);  // :151, node 1
    CHECK(g_walkFreed[2] == pScaling);    // :147 EB_FREE(p_node->data), node 2 payload
    CHECK(g_walkFreed[3] == (void*)&n2);  // :151, node 2
    CHECK(head == nullptr);               // :153 p->p_app_private = NULL
}

namespace {
// A muxing-queue fixture: the sentinel vector owns the EbFifo* storage the
// carrier points at (the carrier holds the raw array + count, the
// EbMuxingQueue minimal carry shape).
struct QueueFixture {
    std::vector<EbFifo*> arr;
    MuxingQueueCarrier carrier;
    explicit QueueFixture(std::initializer_list<EbFifo*> items) : arr(items) {
        carrier.fifoPtrArray = arr.data();
        carrier.totalCount = static_cast<std::uint32_t>(arr.size());
    }
};
}  // namespace

TEST_CASE("rateControlContextCtor wires priv, dctor and the three resolved fifos") {
    // 13 distinct stack sentinels; every byte has its own address, so every
    // fifo identity below is unique.
    std::uint8_t sentinels[13];
    auto fifoAt = [&](int i) { return reinterpret_cast<EbFifo*>(&sentinels[i]); };

    // Queue layout (sentinel indices):
    //   tasks.full     = {0, 1}     <- consumer reads index 0        -> 0
    //   tasks.empty    = {2, 3}     (not read by the ctor; a producer/
    //                                consumer swap mutant reads this)
    //   results.empty  = {4, 5}     <- producer reads index 0        -> 4
    //   results.full   = {6, 7}     (not read; a swap mutant reads this)
    //   decision.empty = {8, 9, 10} <- producer reads me_port_index=1 -> 9
    //   decision.full  = {11, 12}   (not read)
    QueueFixture tasksFull{fifoAt(0), fifoAt(1)};
    QueueFixture tasksEmpty{fifoAt(2), fifoAt(3)};
    QueueFixture resultsEmpty{fifoAt(4), fifoAt(5)};
    QueueFixture resultsFull{fifoAt(6), fifoAt(7)};
    QueueFixture decisionEmpty{fifoAt(8), fifoAt(9), fifoAt(10)};
    QueueFixture decisionFull{fifoAt(11), fifoAt(12)};

    // SystemResourceCarrier { emptyQueue, fullQueue } (the getter routing:
    // producer <- empty, consumer <- full, sys_resource_manager.c:563-569).
    SystemResourceCarrier tasksRes;
    tasksRes.emptyQueue = &tasksEmpty.carrier;
    tasksRes.fullQueue = &tasksFull.carrier;
    SystemResourceCarrier resultsRes;
    resultsRes.emptyQueue = &resultsEmpty.carrier;
    resultsRes.fullQueue = &resultsFull.carrier;
    SystemResourceCarrier decisionRes;
    decisionRes.emptyQueue = &decisionEmpty.carrier;
    decisionRes.fullQueue = &decisionFull.carrier;

    EncHandleCarrier handle;
    handle.rateControlTasksResource = &tasksRes;
    handle.rateControlResultsResource = &resultsRes;
    handle.pictureDecisionResultsResource = &decisionRes;

    ThreadContextCarrier tc{};
    // me_port_index = 1: the index-threading discriminator - a mutant that
    // ignores me_port_index resolves sentinel 8 instead of 9.
    rateControlContextCtor(&tc, &handle, 1);

    CHECK(tc.priv != nullptr);
    CHECK(tc.dctor == &rateControlContextDctor);
    auto* ctx = static_cast<RateControlContextCarrier*>(tc.priv);
    CHECK(ctx->rateControlInputTasksFifo == fifoAt(0));        // rc_process.c:175-176
    CHECK(ctx->rateControlOutputResultsFifo == fifoAt(4));     // :177-178
    CHECK(ctx->pictureDecisionResultsOutputFifo == fifoAt(9)); // :179-180

    // Free by hand (the l18 convention, test_picmgmt.cpp:401 "the port's
    // dctors are the parked EbDtor walls; free by hand"): this case predates
    // the K2b dctor free body; the manual delete must not leak.
    delete ctx;
    tc.priv = nullptr;
}

TEST_CASE("rateControlContextDctor frees the context exactly once through the stored dispatch") {
    // Lean fixture: the ctor resolves three fifos (tasks.full[0],
    // results.empty[0], decision.empty[0]); the unread queue slots stay
    // null - the getters never deref them. The wiring itself is pinned by
    // the K2a case; this case pins only the dispatch free.
    std::uint8_t sentinels[3];
    auto fifoAt = [&](int i) { return reinterpret_cast<EbFifo*>(&sentinels[i]); };
    EbFifo* tasksFullArr[1] = {fifoAt(0)};
    EbFifo* resultsEmptyArr[1] = {fifoAt(1)};
    EbFifo* decisionEmptyArr[1] = {fifoAt(2)};
    MuxingQueueCarrier tasksFull{tasksFullArr, 1};
    MuxingQueueCarrier resultsEmpty{resultsEmptyArr, 1};
    MuxingQueueCarrier decisionEmpty{decisionEmptyArr, 1};
    SystemResourceCarrier tasksRes{nullptr, &tasksFull};      // consumer <- full
    SystemResourceCarrier resultsRes{&resultsEmpty, nullptr}; // producer <- empty
    SystemResourceCarrier decisionRes{&decisionEmpty, nullptr};
    EncHandleCarrier handle{&tasksRes, &resultsRes, &decisionRes};

    ThreadContextCarrier tc{};
    RateControlContextCarrier::g_allocCalls = 0;
    RateControlContextCarrier::g_freeCalls = 0;
    rateControlContextCtor(&tc, &handle, 0);
    CHECK(RateControlContextCarrier::g_allocCalls == 1);
    auto* priv = tc.priv;
    REQUIRE(priv != nullptr);

    // Dispatch the stored dctor exactly as the reference runtime does:
    // thread_ctx->dctor(thread_ctx) (rc_process.c:162-166).
    tc.dctor(&tc);
    CHECK(RateControlContextCarrier::g_freeCalls == 1);
    // The reference does NOT null priv: EB_FREE_ARRAY (svt_malloc.h:212 ->
    // :205-210) nulls the LOCAL obj (:165); thread_ctx->priv is left
    // dangling. The port keeps the same observable shape.
    CHECK(tc.priv == priv);

    // Heap health after the free (the test_platform.cpp:123-126 pattern):
    // the counters also prove a fresh new/delete pair round-trips.
    auto* probe = new RateControlContextCarrier;
    REQUIRE(probe != nullptr);
    delete probe;
    CHECK(RateControlContextCarrier::g_allocCalls == 2);
    CHECK(RateControlContextCarrier::g_freeCalls == 2);
}

TEST_CASE("initialRateControlContextCtor wires priv, dctor, the two resolved fifos and the LAD queue") {
    // W19/A9-K3a: the initial-RC context ctor (initial_rc_process.c:73-96).
    // 8 distinct stack sentinels; every byte has its own address, so every
    // fifo identity below is unique.
    std::uint8_t sentinels[8];
    auto fifoAt = [&](int i) { return reinterpret_cast<EbFifo*>(&sentinels[i]); };

    // Queue layout (sentinel indices):
    //   me.full   = {0, 1}  <- consumer reads index 0       -> 0  (:80-81)
    //   me.empty  = {2, 3}  (not read; a consumer/producer swap mutant reads this)
    //   irc.empty = {4, 5}  <- producer reads index 0       -> 4  (:82-83)
    //   irc.full  = {6, 7}  (not read; a resource-swap mutant reads this)
    QueueFixture meFull{fifoAt(0), fifoAt(1)};
    QueueFixture meEmpty{fifoAt(2), fifoAt(3)};
    QueueFixture ircEmpty{fifoAt(4), fifoAt(5)};
    QueueFixture ircFull{fifoAt(6), fifoAt(7)};

    // SystemResourceCarrier { emptyQueue, fullQueue }; the getter routing is
    // consumer <- full, producer <- empty (sys_resource_manager.c:563-569).
    SystemResourceCarrier meRes{&meEmpty.carrier, &meFull.carrier};
    SystemResourceCarrier ircRes{&ircEmpty.carrier, &ircFull.carrier};

    InitialRcEncHandleCarrier handle{&meRes, &ircRes};

    ThreadContextCarrier tc{};
    const std::uint32_t ppcsCount = 3;
    initialRateControlContextCtor(&tc, &handle, ppcsCount);

    CHECK(tc.priv != nullptr);                                  // :77
    CHECK(tc.dctor == &initialRateControlContextDctor);         // :78
    auto* ctx = static_cast<InitialRateControlContextCarrier*>(tc.priv);
    CHECK(ctx->meResultsInFifo == fifoAt(0));                   // :80-81
    CHECK(ctx->ircResultsOutFifo == fifoAt(4));                 // :82-83
    REQUIRE(ctx->ladQueue != nullptr);                          // :85
    CHECK(ctx->ladQueue->cirBufSize == ppcsCount);              // :87
    for (std::uint32_t i = 0; i < ppcsCount; ++i) {
        // :90 EB_NEW(lad_queue_entry_ctor): the entry ctor sets pcs = NULL
        // (:46); the A9E collapse threads entry->pcs as the LadPcsView* slot.
        CHECK(ctx->ladQueue->cirBuf[i] == nullptr);
    }

    // Free by hand (the l18 convention, test_picmgmt.cpp:401 "the port's
    // dctors are the parked EbDtor walls; free by hand"): the cirBuf elements
    // are borrowed LadPcsView* (the A9E collapse), so only the array, the
    // queue and the context are deleted here. The K3b case pins the dispatch
    // free through the stored dctor.
    delete[] ctx->ladQueue->cirBuf;
    delete ctx->ladQueue;
    delete ctx;
    tc.priv = nullptr;
}

TEST_CASE("initialRateControlContextDctor frees the context and the LAD queue exactly once through the stored dispatch") {
    // W19/A9-K3b: the dctor free body (initial_rc_process.c:60-68) through the
    // stored dispatch. Lean fixture: the ctor resolves two fifos (me.full[0],
    // irc.empty[0]); the unread queue slots stay null - the getters never
    // deref them. The wiring itself is pinned by the K3a case; this case pins
    // only the dispatch free + the alloc/free observability.
    std::uint8_t sentinels[2];
    auto fifoAt = [&](int i) { return reinterpret_cast<EbFifo*>(&sentinels[i]); };
    EbFifo* meFullArr[1] = {fifoAt(0)};
    EbFifo* ircEmptyArr[1] = {fifoAt(1)};
    MuxingQueueCarrier meFull{meFullArr, 1};
    MuxingQueueCarrier ircEmpty{ircEmptyArr, 1};
    SystemResourceCarrier meRes{nullptr, &meFull};      // consumer <- full
    SystemResourceCarrier ircRes{&ircEmpty, nullptr};   // producer <- empty
    InitialRcEncHandleCarrier handle{&meRes, &ircRes};

    ThreadContextCarrier tc{};
    InitialRateControlContextCarrier::g_allocCalls = 0;
    InitialRateControlContextCarrier::g_freeCalls = 0;
    LadQueueCarrier::g_allocCalls = 0;
    LadQueueCarrier::g_freeCalls = 0;
    const std::uint32_t ppcsCount = 2;
    initialRateControlContextCtor(&tc, &handle, ppcsCount);
    CHECK(InitialRateControlContextCarrier::g_allocCalls == 1);  // :76 EB_CALLOC_ARRAY
    CHECK(LadQueueCarrier::g_allocCalls == 1);                   // :85 EB_MALLOC_OBJECT
    auto* priv = tc.priv;
    REQUIRE(priv != nullptr);

    // Dispatch the stored dctor exactly as the reference runtime does:
    // thread_ctx->dctor(thread_ctx) (initial_rc_process.c:60).
    tc.dctor(&tc);
    CHECK(InitialRateControlContextCarrier::g_freeCalls == 1);  // :67 EB_FREE_ARRAY(obj)
    CHECK(LadQueueCarrier::g_freeCalls == 1);                   // :66 EB_FREE(lad_queue)
    // The reference does NOT null priv: EB_FREE_ARRAY (svt_malloc.h:212 ->
    // :205-210) nulls the LOCAL obj; thread_ctx->priv is left dangling. The
    // port keeps the same observable shape (the K2 :153-156 precedent).
    CHECK(tc.priv == priv);

    // Heap health after the free (the test_platform.cpp:123-126 pattern): the
    // counters also prove a fresh new/delete pair round-trips.
    auto* probe = new InitialRateControlContextCarrier;
    REQUIRE(probe != nullptr);
    delete probe;
    CHECK(InitialRateControlContextCarrier::g_allocCalls == 2);
    CHECK(InitialRateControlContextCarrier::g_freeCalls == 2);
}