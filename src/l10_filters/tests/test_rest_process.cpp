#include <doctest.h>
#include <rest_process.h>

#include <cstdint>

// A8E Slice E2: tests for the rest_process.c rest_context ctor/dctor
// (rest_process.c:55-:135) + the kernel-thread loop wrapper (:505-:514).
// The alloc walls thread as callbacks (the CdefContext-ctor class - the
// ctor HAS aligned-alloc walls: EB_NEW picture buffers x2 + EB_MALLOC_ALIGNED
// tmpbuf); the thread_ctx->priv/dctor wiring (:79-:80) + the three
// svt_system_resource FIFO getters (:83-:88) park named (the slice-D dlf ctor
// precedent). coverage-only (W23/A8): nothing wires into the emission path.

namespace {

using namespace l10_filters::rest_process;

// counting stand-in for the EB_NEW svt_picture_buffer_desc_ctor wall
// (rest_process.c:115, :117); each call returns a distinct dummy pointer.
int g_picCtorCalls = 0;
RestPicInitData g_lastPicInit{};

void* testPicBufferCtor(const RestPicInitData* init) {
    g_lastPicInit = *init;
    g_picCtorCalls++;
    return reinterpret_cast<void*>(static_cast<uintptr_t>(0x1000 * g_picCtorCalls));
}

// counting stand-in for the :122/:124 bit_depth override.
int g_setBitDepthCalls = 0;
void* g_lastSetBitDepthPic = nullptr;
std::int32_t g_lastSetBitDepth = -99;

void testSetBitDepth(void* pic, std::int32_t bitDepth) {
    g_setBitDepthCalls++;
    g_lastSetBitDepthPic = pic;
    g_lastSetBitDepth = bitDepth;
}

// counting stand-in for the EB_MALLOC_ALIGNED wall (rest_process.c:130).
int g_allocAlignedCalls = 0;
std::int32_t g_lastAllocSize = -99;

void* testAllocAligned(std::int32_t size) {
    g_allocAlignedCalls++;
    g_lastAllocSize = size;
    return reinterpret_cast<void*>(static_cast<uintptr_t>(0x3000));
}

// counting stand-ins for the EB_DELETE (:58, :62) / EB_FREE_ALIGNED (:64) walls.
int g_picDtorCalls = 0;
void* g_lastPicDtor = nullptr;
int g_freeAlignedCalls = 0;
void* g_lastFreeAligned = nullptr;

void testPicBufferDtor(void* pic) {
    g_picDtorCalls++;
    g_lastPicDtor = pic;
}

void testFreeAligned(void* ptr) {
    g_freeAlignedCalls++;
    g_lastFreeAligned = ptr;
}

// counting stand-in for the parked svt_aom_rest_kernel_iter (:508): returns
// EB_NoErrorFifoShutdown once g_iterCalls reaches g_iterSentinelAt.
int g_iterCalls = 0;
void* g_lastIterPriv = nullptr;
int g_iterSentinelAt = 1;

EbErrorType testRestKernelIter(void* priv) {
    g_iterCalls++;
    g_lastIterPriv = priv;
    return (g_iterCalls >= g_iterSentinelAt) ? EB_NoErrorFifoShutdown : EB_ErrorNone;
}

void resetCounters() {
    g_picCtorCalls = 0;
    g_setBitDepthCalls = 0;
    g_allocAlignedCalls = 0;
    g_picDtorCalls = 0;
    g_freeAlignedCalls = 0;
    g_iterCalls = 0;
    g_lastPicInit = RestPicInitData{};
    g_lastSetBitDepthPic = nullptr;
    g_lastSetBitDepth = -99;
    g_lastAllocSize = -99;
    g_lastPicDtor = nullptr;
    g_lastFreeAligned = nullptr;
    g_lastIterPriv = nullptr;
    g_iterSentinelAt = 1;
}

} // namespace

TEST_CASE("restContextCtor: the !enableRestoration path leaves the context null") {
    // rest_process.c:103 - the whole construction is gated on enable_restoration
    resetCounters();
    RestContextWalls w{};
    w.enableRestoration = false;
    w.enableSg = true; // even with sg on, the gate closes the construction
    w.picBufferCtor = +testPicBufferCtor;
    w.setBitDepth = +testSetBitDepth;
    w.allocAligned = +testAllocAligned;
    CHECK(restContextCtor(w) == EB_ErrorNone);
    CHECK(g_picCtorCalls == 0);
    CHECK(g_setBitDepthCalls == 0);
    CHECK(g_allocAlignedCalls == 0);
    CHECK(w.trialFrameRst == nullptr);
    CHECK(w.orgRecFrame == nullptr);
    CHECK(w.rstTmpbuf == nullptr);
}

TEST_CASE("restContextCtor: the 8-bit no-boundaries no-sg path") {
    // rest_process.c:104-:127: one EB_NEW, the 8-bit bit_depth override (:122),
    // no org_rec_frame (:119), no tmpbuf alloc (:129 gate closed)
    resetCounters();
    RestContextWalls w{};
    w.enableRestoration = true;
    w.enableSg = false;
    w.is16bit = false;
    w.useBoundariesInRestSearch = false;
    w.maxInputLumaWidth = 640;
    w.maxInputLumaHeight = 360;
    w.encoderColorFormat = 3;
    w.picBufferCtor = +testPicBufferCtor;
    w.setBitDepth = +testSetBitDepth;
    w.allocAligned = +testAllocAligned;
    CHECK(restContextCtor(w) == EB_ErrorNone);
    CHECK(g_picCtorCalls == 1);
    CHECK(g_lastPicInit.maxWidth == 640);
    CHECK(g_lastPicInit.maxHeight == 360);
    CHECK(g_lastPicInit.bitDepth == kEbEightBit); // :109 is_16bit ? SIXTEEN : EIGHT
    CHECK(g_lastPicInit.colorFormat == 3);        // :110
    CHECK(g_lastPicInit.is16bitPipeline == false); // :113
    CHECK(w.trialFrameRst == reinterpret_cast<void*>(static_cast<uintptr_t>(0x1000)));
    CHECK(w.orgRecFrame == nullptr); // :119
    CHECK(g_setBitDepthCalls == 1);  // :121-:122 the !is_16bit override
    CHECK(g_lastSetBitDepthPic == w.trialFrameRst);
    CHECK(g_lastSetBitDepth == kEbEightBit);
    CHECK(g_allocAlignedCalls == 0); // :129 enable_sg closed
    CHECK(w.rstTmpbuf == nullptr);   // :127
}

TEST_CASE("restContextCtor: the 16-bit boundaries sg path") {
    // rest_process.c:115-:131: two EB_NEWs, NO bit_depth override (the
    // !is_16bit gate at :121 is closed), the aligned tmpbuf alloc (:130)
    resetCounters();
    RestContextWalls w{};
    w.enableRestoration = true;
    w.enableSg = true;
    w.is16bit = true;
    w.useBoundariesInRestSearch = true;
    w.maxInputLumaWidth = 1920;
    w.maxInputLumaHeight = 1080;
    w.encoderColorFormat = 3;
    w.picBufferCtor = +testPicBufferCtor;
    w.setBitDepth = +testSetBitDepth;
    w.allocAligned = +testAllocAligned;
    CHECK(restContextCtor(w) == EB_ErrorNone);
    CHECK(g_picCtorCalls == 2); // :115 trial + :117 org_rec
    CHECK(g_lastPicInit.maxWidth == 1920);
    CHECK(g_lastPicInit.bitDepth == kEbSixteenBit); // :109
    CHECK(g_lastPicInit.is16bitPipeline == true);   // :113
    CHECK(w.trialFrameRst == reinterpret_cast<void*>(static_cast<uintptr_t>(0x1000)));
    CHECK(w.orgRecFrame == reinterpret_cast<void*>(static_cast<uintptr_t>(0x2000)));
    CHECK(w.trialFrameRst != w.orgRecFrame);
    CHECK(g_setBitDepthCalls == 0); // :121 the !is_16bit gate is closed
    CHECK(g_allocAlignedCalls == 1);
    CHECK(g_lastAllocSize == kRestorationTmpbufSize); // :130 RESTORATION_TMPBUF_SIZE
    CHECK(kRestorationTmpbufSize == 1292704); // 406 * 398 * 2 * sizeof(int32_t)
    CHECK(w.rstTmpbuf == reinterpret_cast<void*>(static_cast<uintptr_t>(0x3000)));
}

TEST_CASE("restContextDctor: frees what the ctor allocated, null-safe like EB_DELETE") {
    // rest_process.c:55-:66
    // (a) everything allocated: two EB_DELETEs + one EB_FREE_ALIGNED
    resetCounters();
    {
        RestContextWalls w{};
        w.trialFrameRst = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1000));
        w.orgRecFrame = reinterpret_cast<void*>(static_cast<uintptr_t>(0x2000));
        w.rstTmpbuf = reinterpret_cast<void*>(static_cast<uintptr_t>(0x3000));
        w.picBufferDtor = +testPicBufferDtor;
        w.freeAligned = +testFreeAligned;
        restContextDctor(w);
        CHECK(g_picDtorCalls == 2); // :58 trial + :62 org
        CHECK(g_lastPicDtor == w.orgRecFrame); // the org_rec delete is last
        CHECK(g_freeAlignedCalls == 1);        // :64
        CHECK(g_lastFreeAligned == w.rstTmpbuf);
    }
    // (b) the no-boundaries / no-sg shape: one EB_DELETE; EB_FREE_ALIGNED is
    // still called (the reference's _aligned_free(NULL) is a no-op, :64)
    resetCounters();
    {
        RestContextWalls w{};
        w.trialFrameRst = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1000));
        w.orgRecFrame = nullptr;
        w.rstTmpbuf = nullptr;
        w.picBufferDtor = +testPicBufferDtor;
        w.freeAligned = +testFreeAligned;
        restContextDctor(w);
        CHECK(g_picDtorCalls == 1); // :61-:63 the org_rec gate is closed
        CHECK(g_lastPicDtor == w.trialFrameRst);
        CHECK(g_freeAlignedCalls == 1); // :64 unconditional, null-safe
        CHECK(g_lastFreeAligned == nullptr);
    }
    // (c) the !enableRestoration shape: EB_DELETE's null guard (object.h:84)
    // keeps the picture dtor away entirely
    resetCounters();
    {
        RestContextWalls w{};
        w.trialFrameRst = nullptr;
        w.orgRecFrame = nullptr;
        w.rstTmpbuf = nullptr;
        w.picBufferDtor = +testPicBufferDtor;
        w.freeAligned = +testFreeAligned;
        restContextDctor(w);
        CHECK(g_picDtorCalls == 0);
        CHECK(g_freeAlignedCalls == 1); // :64 still runs (null-safe)
    }
}

TEST_CASE("restKernelLoop: stops on EB_NoErrorFifoShutdown") {
    // rest_process.c:505-:514: the for(;;) calls the iter until the sentinel
    // (the cdefKernelLoop/dlfKernelLoop precedent); the trailing return NULL
    // at :513 is unreachable (the loop only exits via the sentinel return)
    // (a) the sentinel on the first call: exactly one dispatch, priv passed
    resetCounters();
    {
        int privSlot = 0;
        g_iterSentinelAt = 1;
        restKernelLoop(+testRestKernelIter, &privSlot);
        CHECK(g_iterCalls == 1);
        CHECK(g_lastIterPriv == &privSlot);
    }
    // (b) the sentinel on the third call: three dispatches, priv stable
    resetCounters();
    {
        int privSlot = 0;
        g_iterSentinelAt = 3;
        restKernelLoop(+testRestKernelIter, &privSlot);
        CHECK(g_iterCalls == 3);
        CHECK(g_lastIterPriv == &privSlot);
    }
}