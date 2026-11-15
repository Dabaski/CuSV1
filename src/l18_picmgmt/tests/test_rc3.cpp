// RC3: the resource_coordination_process.c overlay/resize spans port.
// 1:1 targets: copy_frame_buffer_overlay (:479-:560),
// buffer_update_needed (:656-:669), svt_overlay_buffer_header_update
// (:674-:708, dispatching to the landed pic_buffer_desc update twins) and
// retrieve_resize_event (:634-:651).
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "picmgmt.h"
#include "rccoord.h"

namespace {

// A desc over a test-owned byte arena, mimicking the buffer layout the
// copy walk consumes. The six plane buffers sit at DISJOINT offsets so the
// verification memcmps cannot clobber each other.
struct DescFixture {
    std::vector<std::uint8_t> arena;
    l18_picmgmt::PicBufferDesc desc{};

    DescFixture(std::uint16_t width, std::uint16_t height, std::uint16_t border, std::size_t arenaSize,
                std::size_t yOff, std::size_t uOff, std::size_t vOff, std::size_t yIncOff, std::size_t uIncOff,
                std::size_t vIncOff) {
        arena.assign(arenaSize, 0);
        desc.yBuffer = arena.data() + yOff;
        desc.uBuffer = arena.data() + uOff;
        desc.vBuffer = arena.data() + vOff;
        desc.yBufferBitInc = arena.data() + yIncOff;
        desc.uBufferBitInc = arena.data() + uIncOff;
        desc.vBufferBitInc = arena.data() + vIncOff;
        desc.yStride = width + 2 * border;
        desc.uStride = desc.yStride / 2;
        desc.vStride = desc.yStride / 2;
        desc.yStrideBitInc = desc.yStride / 4;
        desc.uStrideBitInc = desc.yStride / 4;
        desc.vStrideBitInc = desc.yStride / 4;
        desc.border = border;
        desc.width = width;
        desc.height = height;
        desc.maxWidth = width;
        desc.maxHeight = height;
        desc.lumaSize = (std::uint32_t)(desc.yStride * (height + 2 * border));
        desc.chromaSize = (std::uint32_t)(desc.uStride * (height + border));
    }
};

} // namespace

// The 8-bit row-walk copy (resource_coordination_process.c:487-:513): the
// dst dims minus the scs pads define the copied region; everything outside
// stays untouched.
TEST_CASE("copyFrameBufferOverlay 8-bit row walk copies the cropped region") {
    // 64-wide, border 0: y@64, u@4160, v@6208, bit-incs parked high.
    DescFixture src(64, 48, 0, 16384, 64, 4160, 6208, 12288, 13312, 14336);
    DescFixture dst(64, 48, 0, 16384, 64, 4160, 6208, 12288, 13312, 14336);
    // Distinct source content; poison the destination.
    for (std::size_t i = 0; i < src.arena.size(); ++i) {
        src.arena[i] = (std::uint8_t)(i & 0xFF);
    }
    std::memset(dst.arena.data(), 0xEE, dst.arena.size());

    l18_picmgmt::RcScs scs{};
    scs.maxInputPadRight = 4;  // crop 4 columns
    scs.maxInputPadBottom = 8; // crop 8 rows

    l18_picmgmt::copyFrameBufferOverlay(&scs, &dst.desc, &src.desc, false);

    // Y: rows 0..(48-8), cols 0..(64-4).
    for (int r = 0; r < 40; ++r) {
        for (int c = 0; c < 60; ++c) {
            CHECK(dst.arena[64 + r * dst.desc.yStride + c] == src.arena[64 + r * src.desc.yStride + c]);
        }
    }
    // The pad region untouched (spot-check the corner row/col).
    CHECK(dst.arena[64 + 39 * dst.desc.yStride + 60] == 0xEE);
    CHECK(dst.arena[64 + 40 * dst.desc.yStride + 0] == 0xEE);
    // U/V: (luma_height >> 1) rows of chroma_width.
    for (int r = 0; r < 20; ++r) {
        for (int c = 0; c < 30; ++c) {
            CHECK(dst.arena[4160 + r * dst.desc.uStride + c] == src.arena[4160 + r * src.desc.uStride + c]);
            CHECK(dst.arena[6208 + r * dst.desc.vStride + c] == src.arena[6208 + r * src.desc.vStride + c]);
        }
    }
    CHECK(dst.arena[4160 + 19 * dst.desc.uStride + 30] == 0xEE);
    // The first row beyond the copied chroma region stays untouched (row 20
    // discriminates a loop bound of lumaHeight instead of lumaHeight >> 1).
    CHECK(dst.arena[4160 + 20 * dst.desc.uStride + 0] == 0xEE);
    CHECK(dst.arena[6208 + 20 * dst.desc.vStride + 0] == 0xEE);
}

// The 16-bit packed path (:514-:557): the whole-buffer memcpys with the
// border offsets and the /4 bit-inc sizes.
TEST_CASE("copyFrameBufferOverlay 16-bit packed path copies the bordered buffers") {
    // 64-wide, border 32 -> yStride 128. Region math (see the offsets):
    //   y   back 32+32*128=4128, size 128*112=14336 -> y@4500 (372..14708)
    //   u/v back 16+16*64=1040, size 64*80=5120 -> u@22000, v@32000
    //   yInc back (32+32*32)>>2=264, size 14336>>2=3584 -> yInc@16000
    //   uInc/vInc back (16+16*32)>>2=132, size 5120>>2=1280 -> @40000/@50000
    DescFixture src(64, 48, 32, 65536, 4500, 22000, 32000, 16000, 40000, 50000);
    DescFixture dst(64, 48, 32, 65536, 4500, 22000, 32000, 16000, 40000, 50000);
    for (std::size_t i = 0; i < src.arena.size(); ++i) {
        src.arena[i] = (std::uint8_t)((i * 7) & 0xFF);
    }
    std::memset(dst.arena.data(), 0xEE, dst.arena.size());

    l18_picmgmt::RcScs scs{};
    l18_picmgmt::copyFrameBufferOverlay(&scs, &dst.desc, &src.desc, true);

    // Y: the whole bordered luma, offset -(border + border*y_stride).
    int yOff = 32 + 32 * src.desc.yStride;
    CHECK(std::memcmp(dst.arena.data() + 4500 - yOff, src.arena.data() + 4500 - yOff, src.desc.lumaSize) == 0);
    // Chroma: offset -((border>>1) + (border>>1)*u_stride), size chroma_size.
    int cOff = 16 + 16 * src.desc.uStride;
    CHECK(std::memcmp(dst.arena.data() + 22000 - cOff, src.arena.data() + 22000 - cOff, src.desc.chromaSize) == 0);
    CHECK(std::memcmp(dst.arena.data() + 32000 - cOff, src.arena.data() + 32000 - cOff, src.desc.chromaSize) == 0);
    // Bit-inc: offset >> 2, size >> 2.
    int yIncOff = (32 + 32 * src.desc.yStrideBitInc) >> 2;
    CHECK(std::memcmp(dst.arena.data() + 16000 - yIncOff, src.arena.data() + 16000 - yIncOff,
                      src.desc.lumaSize >> 2) == 0);
    int cIncOff = (16 + 16 * src.desc.uStrideBitInc) >> 2;
    CHECK(std::memcmp(dst.arena.data() + 40000 - cIncOff, src.arena.data() + 40000 - cIncOff,
                      src.desc.chromaSize >> 2) == 0);
    CHECK(std::memcmp(dst.arena.data() + 50000 - cIncOff, src.arena.data() + 50000 - cIncOff,
                      src.desc.chromaSize >> 2) == 0);
}

// buffer_update_needed (:656-:669): the %8 round-up against the desc's
// max dims, enumerated over widths/heights 0..40.
TEST_CASE("bufferUpdateNeeded compares the 8-aligned max dims") {
    for (int w = 0; w <= 40; ++w) {
        for (int h = 0; h <= 40; ++h) {
            l18_picmgmt::RcScs scs{};
            scs.maxInputLumaWidth = (std::uint16_t)w;
            scs.maxInputLumaHeight = (std::uint16_t)h;
            l18_picmgmt::PicBufferDesc desc{};
            std::uint32_t mw = !(w % 8) ? (std::uint32_t)w : (std::uint32_t)(w + (w % 8));
            std::uint32_t mh = !(h % 8) ? (std::uint32_t)h : (std::uint32_t)(h + (h % 8));
            desc.maxWidth = (std::uint16_t)mw;
            desc.maxHeight = (std::uint16_t)mh;
            CHECK(l18_picmgmt::bufferUpdateNeeded(&desc, &scs) == false);
            // Any mismatch reports true.
            desc.maxHeight = (std::uint16_t)(mh + 1);
            CHECK(l18_picmgmt::bufferUpdateNeeded(&desc, &scs) == true);
            desc.maxHeight = (std::uint16_t)mh;
            desc.maxWidth = (std::uint16_t)(mw - 1);
            CHECK(l18_picmgmt::bufferUpdateNeeded(&desc, &scs) == true);
        }
    }
}

// svt_overlay_buffer_header_update (:674-:708): the init data is derived
// from the scs + config and dispatched to the landed update twins; the
// noy8b fork decides which twin runs (the noy8b twin also writes
// bit_depth/color_format/packed_flag/mask, the plain one does not).
TEST_CASE("overlayBufferHeaderUpdate derives the init data and forks the twins") {
    l18_picmgmt::RcScs scs{};
    scs.maxInputLumaWidth = 67;  // w + (w %% 8) = 70, the reference's literal formula
    scs.maxInputLumaHeight = 50; // 50 + 2 = 52
    scs.border = 32;
    scs.encoderBitDepth = 10; // > 8 -> split_mode true
    scs.encoderColorFormat = l18_picmgmt::EB_YUV420;

    l18_picmgmt::PicBufferDesc desc{};
    desc.bitDepth = l18_picmgmt::EB_EIGHT_BIT;
    desc.colorFormat = l18_picmgmt::EB_YUV400;
    desc.packedFlag = true;

    // noy8b = true: the noy8b twin runs and writes the desc's format fields.
    l18_picmgmt::overlayBufferHeaderUpdate(&scs, &desc, true);
    CHECK(desc.maxWidth == 70);
    CHECK(desc.maxHeight == 52);
    CHECK(desc.border == 32);
    CHECK(desc.bitDepth == l18_picmgmt::EB_TEN_BIT);
    CHECK(desc.colorFormat == l18_picmgmt::EB_YUV420);
    CHECK(desc.packedFlag == false);
    CHECK(desc.bufferEnableMask == l18_picmgmt::PICTURE_BUFFER_DESC_FULL_MASK);
    // split_mode true (10-bit input) sets the bit-inc strides to full.
    CHECK(desc.yStrideBitInc == desc.yStride);
    CHECK(desc.uStrideBitInc == desc.uStride);

    // noy8b = false: the plain twin runs and does NOT touch the format
    // fields.
    l18_picmgmt::PicBufferDesc desc2{};
    desc2.bitDepth = l18_picmgmt::EB_EIGHT_BIT;
    desc2.colorFormat = l18_picmgmt::EB_YUV400;
    desc2.packedFlag = true;
    l18_picmgmt::overlayBufferHeaderUpdate(&scs, &desc2, false);
    CHECK(desc2.maxWidth == 70);
    CHECK(desc2.maxHeight == 52);
    CHECK(desc2.border == 32);
    CHECK(desc2.bitDepth == l18_picmgmt::EB_EIGHT_BIT); // untouched
    CHECK(desc2.colorFormat == l18_picmgmt::EB_YUV400); // untouched
    CHECK(desc2.packedFlag == true);                    // untouched
}

// retrieve_resize_event (:634-:651): only RESIZE_RANDOM_ACCESS scans; a
// matching pic_num sets the fixed event + the rc-reset flag; the default
// denom is 8 when the array is null.
TEST_CASE("retrieveResizeEvent scans only in random-access mode") {
    l18_picmgmt::RcScs scs{};
    scs.resizeMode = l18_picmgmt::RESIZE_RANDOM_ACCESS_;
    std::int64_t starts[3] = {10, 20, 30};
    std::uint32_t denoms[3] = {4, 6, 12};
    std::uint32_t kfDenoms[3] = {2, 3, 5};
    scs.frameScaleEvts.evtNum = 3;
    scs.frameScaleEvts.startFrameNums = starts;
    scs.frameScaleEvts.resizeDenoms = denoms;
    scs.frameScaleEvts.resizeKfDenoms = kfDenoms;
    l18_picmgmt::ResizeEvtCarrier evt{};
    bool rcReset = false;

    l18_picmgmt::retrieveResizeEvent(&scs, 20, &rcReset, &evt);
    CHECK(rcReset == true);
    CHECK(evt.scaleMode == l18_picmgmt::RESIZE_FIXED_);
    CHECK(evt.scaleDenom == 6);
    CHECK(evt.scaleKfDenom == 3);

    // No match: no reset, no event write.
    rcReset = false;
    l18_picmgmt::retrieveResizeEvent(&scs, 25, &rcReset, &evt);
    CHECK(rcReset == false);
    CHECK(evt.scaleDenom == 6); // untouched

    // Null arrays: the default 8 denominators.
    scs.frameScaleEvts.resizeDenoms = nullptr;
    scs.frameScaleEvts.resizeKfDenoms = nullptr;
    rcReset = false;
    l18_picmgmt::retrieveResizeEvent(&scs, 10, &rcReset, &evt);
    CHECK(rcReset == true);
    CHECK(evt.scaleDenom == 8);
    CHECK(evt.scaleKfDenom == 8);

    // Not random-access: an early return even on a matching number.
    scs.resizeMode = l18_picmgmt::RESIZE_NONE_;
    rcReset = false;
    evt.scaleDenom = 99;
    l18_picmgmt::retrieveResizeEvent(&scs, 10, &rcReset, &evt);
    CHECK(rcReset == false);
    CHECK(evt.scaleDenom == 99);
}
