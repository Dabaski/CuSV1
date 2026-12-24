#include <doctest.h>
#include <cstdint>
#include <vector>

#include <cdef_driver.h>
// A8D: the enc_cdef.c / cdef_process.c / rest_process.c driver spans.
// S4: compute_cdef_dist (cdef_process.c:266-:290) and
// svt_pick_cdef_from_qp (enc_cdef.c:823-:873).
// The ac-quant qtx call site (svt_aom_ac_quant_qtx, inv_transforms.c:3484)
// is a wall: the landed table lives in l3_transforms, which l10 does not
// link (the LR3 av1_convolve court-order precedent - no new link lines
// without a court order). It is threaded as the AcQuantQtxFn callback.
// The pick's float quirks pinned below: the SCREEN-CONTENT branch casts
// WITHOUT rounding (:838-:844) while the inter/intra branches roundf
// (:846-:860); clamps y_f1/uv_f1 [0,15], y_f2/uv_f2 [0,3]; pack
// primary * CDEF_SEC_STRENGTHS + secondary.

namespace {

// svt_aom_ac_quant_qtx stand-in: qindex -> 4 * (qindex + 4), a strict
// monotone stand-in with no table behind it (the tests inject it; the
// values they assert are relative to THIS function).
std::int32_t testAcQuantQtx(std::int32_t qIndex, std::int32_t dcOrAc, std::int32_t bitDepth) {
    (void)dcOrAc;
    (void)bitDepth;
    return 4 * (qIndex + 4);
}

} // namespace

// SCREEN branch (truncating casts), q = 100: y_f1 = (int)0.7687... = 0,
// y_f2 = (int)1.4620 = 1, uv_f1 = (int)1.0951 = 1, uv_f2 = (int)1.1674 = 1
// -> pred_y = 0*4+1 = 1, pred_uv = 1*4+1 = 5.
TEST_CASE("pickCdefFromQp screen q=100 truncating pack") {
    l10_filters::cdef_driver::PickQpParams p;
    p.baseQIdx = 21; // testAcQuantQtx(21) = 100
    p.bitDepth = 8;
    p.isKeyFrame = false;
    p.intraOnly = false;
    p.isScreenContent = true;
    p.acQuantQtx = testAcQuantQtx;
    std::int32_t predY = -1, predUv = -1;
    l10_filters::cdef_driver::pickCdefFromQp(p, &predY, &predUv);
    CHECK(predY == 1);
    CHECK(predUv == 5);
}

// INTER branch (roundf), q = 100: y_f1 = roundf(0.6897) = 1, y_f2 =
// roundf(0.1725) = 0, uv_f1 = roundf(0.3481) = 0, uv_f2 = roundf(0.0864) = 0
// -> pred_y = 4, pred_uv = 0.
TEST_CASE("pickCdefFromQp inter q=100 roundf pack") {
    l10_filters::cdef_driver::PickQpParams p;
    p.baseQIdx = 21;
    p.bitDepth = 8;
    p.isKeyFrame = false;
    p.intraOnly = false;
    p.isScreenContent = false;
    p.acQuantQtx = testAcQuantQtx;
    std::int32_t predY = -1, predUv = -1;
    l10_filters::cdef_driver::pickCdefFromQp(p, &predY, &predUv);
    CHECK(predY == 4);
    CHECK(predUv == 0);
}

// INTRA branch (KEY_FRAME), q = 100: y_f1 = roundf(0.8596) = 1, y_f2 =
// roundf(0.3151) = 0, uv_f1 = roundf(1.1510) = 1, uv_f2 = roundf(0.0705) = 0
// -> pred_y = 4, pred_uv = 4.
TEST_CASE("pickCdefFromQp intra q=100 roundf pack") {
    l10_filters::cdef_driver::PickQpParams p;
    p.baseQIdx = 21;
    p.bitDepth = 8;
    p.isKeyFrame = true;
    p.intraOnly = false;
    p.isScreenContent = false;
    p.acQuantQtx = testAcQuantQtx;
    std::int32_t predY = -1, predUv = -1;
    l10_filters::cdef_driver::pickCdefFromQp(p, &predY, &predUv);
    CHECK(predY == 4);
    CHECK(predUv == 4);
}

// INTRA_ONLY_FRAME routes to the intra branch too (the OR gate).
TEST_CASE("pickCdefFromQp intra-only frame uses the intra branch") {
    l10_filters::cdef_driver::PickQpParams p;
    p.baseQIdx = 21;
    p.bitDepth = 8;
    p.isKeyFrame = false;
    p.intraOnly = true;
    p.isScreenContent = false;
    p.acQuantQtx = testAcQuantQtx;
    std::int32_t predY = -1, predUv = -1;
    l10_filters::cdef_driver::pickCdefFromQp(p, &predY, &predUv);
    CHECK(predY == 4);
    CHECK(predUv == 4);
}

// Screen branch q = 3000: y_f1 = (int)71.35 -> clamp 15, y_f2 = (int)-49.5
// -> 0, uv_f1 = (int)-30.2 -> 0, uv_f2 = (int)0.2165 -> 0
// -> pred_y = 15*4 = 60, pred_uv = 0.
TEST_CASE("pickCdefFromQp screen clamps at the AV1 limits") {
    l10_filters::cdef_driver::PickQpParams p;
    p.baseQIdx = 746; // testAcQuantQtx(746) = 3000
    p.bitDepth = 8;
    p.isKeyFrame = false;
    p.intraOnly = false;
    p.isScreenContent = true;
    p.acQuantQtx = testAcQuantQtx;
    std::int32_t predY = -1, predUv = -1;
    l10_filters::cdef_driver::pickCdefFromQp(p, &predY, &predUv);
    CHECK(predY == 60);
    CHECK(predUv == 0);
}

// bd 10: q = acQuantQtx >> 2. Inject 400 (qIndex 96) -> q = 100: the INTER
// branch then matches the q=100 bd-8 case exactly.
TEST_CASE("pickCdefFromQp bd 10 shifts the qtx by bit_depth - 8") {
    l10_filters::cdef_driver::PickQpParams p;
    p.baseQIdx = 96; // testAcQuantQtx(96) = 400
    p.bitDepth = 10;
    p.isKeyFrame = false;
    p.intraOnly = false;
    p.isScreenContent = false;
    p.acQuantQtx = testAcQuantQtx;
    std::int32_t predY = -1, predUv = -1;
    l10_filters::cdef_driver::pickCdefFromQp(p, &predY, &predUv);
    CHECK(predY == 4);
    CHECK(predUv == 0);
}

// compute_cdef_dist (cdef_process.c:266-:290): the is_16bit dispatch over
// the landed 16/8-bit walkers. Widening oracle at bd 8 plus the doffset
// placement (poison elsewhere) - doffset is a PIXEL offset, so the 16-bit
// branch reaches dst16 + doffset (byte offset 2*doffset) and the 8-bit
// branch dst8 + doffset. One dlist block (the {0,0} origin), src packed
// at the BLOCK width (the mse kernels' own layout).
TEST_CASE("computeCdefDist dispatches 16/8-bit with the doffset placement") {
    l10_filters::CdefList dlist[1] = {{0, 0}};
    const std::int32_t stride = 24, off = 5;

    // 8-bit plane: content at (0, off), poison elsewhere
    std::vector<std::uint8_t> p8((8 + 2) * stride + 16, 0xAB);
    for (std::int32_t r = 0; r < 8; ++r)
        for (std::int32_t c = 0; c < 8; ++c) p8[r * stride + off + c] = static_cast<std::uint8_t>(r * 8 + c);
    std::vector<std::uint8_t> s8(8 * 8, 0xCD);
    for (std::int32_t r = 0; r < 8; ++r)
        for (std::int32_t c = 0; c < 8; ++c) s8[r * 8 + c] = static_cast<std::uint8_t>(r * 8 + c);
    const std::uint64_t got8 = l10_filters::cdef_driver::computeCdefDist(p8.data(), off, stride, s8.data(), dlist, 1,
        l10_filters::CdefBlockSize::BLOCK_8X8, 0, 1, false);
    CHECK(got8 == 0);

    // 16-bit plane: same logical content at ELEMENT offset off
    std::vector<std::uint16_t> p16((8 + 2) * stride + 16, 0xBEEF);
    for (std::int32_t r = 0; r < 8; ++r)
        for (std::int32_t c = 0; c < 8; ++c) p16[r * stride + off + c] = static_cast<std::uint16_t>(r * 8 + c);
    std::vector<std::uint16_t> s16(8 * 8, 0x1CE);
    for (std::int32_t r = 0; r < 8; ++r)
        for (std::int32_t c = 0; c < 8; ++c) s16[r * 8 + c] = static_cast<std::uint16_t>(r * 8 + c);
    const std::uint64_t got16 = l10_filters::cdef_driver::computeCdefDist(
        reinterpret_cast<const std::uint8_t*>(p16.data()), off, stride,
        reinterpret_cast<const std::uint8_t*>(s16.data()), dlist, 1, l10_filters::CdefBlockSize::BLOCK_8X8, 0, 1,
        true);
    CHECK(got16 == 0);

    // a nonzero difference flows through both branches identically: the
    // 4x4 path with dst = src + 2 over 16 cells -> 16 * 4; the src packed
    // stride is 4 (the BLOCK_4X4 mse layout)
    for (std::int32_t r = 0; r < 4; ++r)
        for (std::int32_t c = 0; c < 4; ++c) {
            p8[r * stride + off + c] = static_cast<std::uint8_t>(r * 4 + c + 2);
            p16[r * stride + off + c] = static_cast<std::uint16_t>(r * 4 + c + 2);
        }
    std::vector<std::uint8_t> s4(16, 0xCD);
    for (std::int32_t r = 0; r < 4; ++r)
        for (std::int32_t c = 0; c < 4; ++c) s4[r * 4 + c] = static_cast<std::uint8_t>(r * 4 + c);
    std::vector<std::uint16_t> s416(16, 0x1CE);
    for (std::int32_t r = 0; r < 4; ++r)
        for (std::int32_t c = 0; c < 4; ++c) s416[r * 4 + c] = static_cast<std::uint16_t>(r * 4 + c);
    const std::uint64_t d8 = l10_filters::cdef_driver::computeCdefDist(p8.data(), off, stride, s4.data(), dlist, 1,
        l10_filters::CdefBlockSize::BLOCK_4X4, 0, 1, false);
    const std::uint64_t d16 = l10_filters::cdef_driver::computeCdefDist(
        reinterpret_cast<const std::uint8_t*>(p16.data()), off, stride,
        reinterpret_cast<const std::uint8_t*>(s416.data()), dlist, 1, l10_filters::CdefBlockSize::BLOCK_4X4, 0, 1,
        true);
    CHECK(d8 == 16 * 4);
    CHECK(d16 == 16 * 4);
}
namespace {
// BlockSize ordinals (definitions.h:883-:905 order).
constexpr int kBlock64x64 = 12;
constexpr int kBlock64x128 = 13;
constexpr int kBlock128x64 = 14;
constexpr int kBlock128x128 = 15;
} // namespace

// propagate_cdef_strength (enc_cdef.c:875-:895): write the strength at the
// sb_index cell, then the 128-block extensions (the MI_SIZE_64X64 = 16 mi
// step). Enumerated over the four bsize classes on a stride-40 mi grid.
TEST_CASE("propagateCdefStrength bsize classes") {
    const std::int32_t stride = 40;
    for (int bsizeCase = 0; bsizeCase < 4; ++bsizeCase) {
        const int bsize = bsizeCase == 0 ? kBlock128x128
            : bsizeCase == 1            ? kBlock128x64
            : bsizeCase == 2            ? kBlock64x128
                                        : kBlock64x64;
        std::vector<l10_filters::cdef_driver::CdefMb> grid(stride * 28);
        for (auto& mb : grid) {
            mb.bsize = kBlock64x64;
            mb.cdefStrength = -7;
        }
        const std::int32_t sbIndex = 10 * stride + 10;
        l10_filters::cdef_driver::propagateCdefStrength(grid.data(), stride, sbIndex, bsize, 9);

        CHECK(grid[sbIndex].cdefStrength == 9);
        // right neighbor (sb + MI_SIZE_64X64 = 16)
        CHECK(grid[sbIndex + 16].cdefStrength == (bsizeCase == 0 || bsizeCase == 1 ? 9 : -7));
        // below neighbor (sb + MI_SIZE_64X64 * mi_stride)
        CHECK(grid[sbIndex + 16 * stride].cdefStrength == (bsizeCase == 0 || bsizeCase == 2 ? 9 : -7));
        // diagonal neighbor
        CHECK(grid[sbIndex + 16 * stride + 16].cdefStrength == (bsizeCase == 0 ? 9 : -7));
        // untouched cells stay poison (non-16 mi offsets)
        CHECK(grid[sbIndex + 1].cdefStrength == -7);
        CHECK(grid[sbIndex + stride].cdefStrength == -7);
    }
}

// ---- S6: copy_recon_enc (cdef_process.c:46-:150) + set_unscaled_input_16bit
// (cdef_process.c:31-:44). The EB_CALLOC_ALIGNED_ARRAY allocation wall is
// threaded as a caller-provided buffer_alloc; the set_unscaled callees
// (svt_aom_copy_buffer_info / svt_aom_convert_pic_8bit_to_16bit /
// svt_aom_pack_2d_pic) are threaded as callbacks (no fakes - the tests
// drive the dispatch, the kernels stay walled).

namespace {
using l10_filters::cdef_driver::CdefPic;
using l10_filters::cdef_driver::CdefScsWalls;

// a poison-initialized src picture, 16x8 content, 4:2:0, border 32
CdefPic makeSrcPic() {
    CdefPic s;
    s.width = 16;
    s.height = 8;
    s.maxWidth = 16;
    s.maxHeight = 8;
    s.border = 32;
    s.bitDepth = 8;
    s.colorFormat = 1;
    s.lumaSize = 4096;
    s.chromaSize = 1024;
    s.packedFlag = true;
    s.stride[0] = 64;
    s.stride[1] = 40;
    s.stride[2] = 40;
    s.strideBitInc[0] = 11;
    s.strideBitInc[1] = 7;
    s.strideBitInc[2] = 5;
    return s;
}

CdefPic makeDstPic() {
    CdefPic d;
    for (int i = 0; i < 3; ++i) {
        d.buffer[i] = nullptr;
        d.stride[i] = 0xEEEE;
        d.strideBitInc[i] = 0xEE;
    }
    d.width = 0xEEEE;
    d.height = 0xEEEE;
    d.maxWidth = 0xEEEE;
    d.maxHeight = 0xEEEE;
    d.border = 0xEEEE;
    d.bitDepth = 0xEE;
    d.colorFormat = 0xEE;
    d.lumaSize = 0xEEEE;
    d.chromaSize = 0xEEEE;
    d.packedFlag = false;
    d.bufferEnableMask = 0xEEEEEEEE;
    d.bufferAlloc = nullptr;
    d.bufferAllocSz = 0xEEEEEEEE;
    return d;
}

struct ScsWalls { /* kept for the initializer shape */
    bool monoChrome = false;
    int subsamplingX = 1;
    int subsamplingY = 1;
    bool is16bitPipeline = false;
};
} // namespace

TEST_CASE("copyReconEnc full-mask field copies + plane setup + copy loop") {
    CdefPic s = makeSrcPic();
    CdefPic d = makeDstPic();
    ScsWalls scsInit;
    CdefScsWalls scs{scsInit.monoChrome, scsInit.subsamplingX, scsInit.subsamplingY, scsInit.is16bitPipeline};
    // plane buffers: src planes carry recognizable rows, dst planes live in
    // a caller-provided alloc
    std::vector<std::uint8_t> srcBuf(8192, 0x55);
    s.buffer[0] = srcBuf.data() + 100;
    s.buffer[1] = srcBuf.data() + 200;
    s.buffer[2] = srcBuf.data() + 300;
    std::vector<std::uint8_t> alloc(8192, 0xAB);
    l10_filters::cdef_driver::copyReconEnc(scs, s, d, 3, false, alloc.data());

    // the 12 header field copies
    CHECK(d.border == 32);
    CHECK(d.width == 16);
    CHECK(d.height == 8);
    CHECK(d.maxWidth == 16);
    CHECK(d.maxHeight == 8);
    CHECK(d.bitDepth == 8);
    CHECK(d.colorFormat == 1);
    CHECK(d.stride[0] == 64);
    CHECK(d.stride[1] == 40);
    CHECK(d.stride[2] == 40);
    CHECK(d.lumaSize == 4096);
    CHECK(d.chromaSize == 1024);
    CHECK(d.packedFlag == true);
    CHECK(d.strideBitInc[0] == 11);
    CHECK(d.strideBitInc[1] == 7);
    CHECK(d.strideBitInc[2] == 5);
    // mono chrome 0 -> FULL mask (7)
    CHECK(d.bufferEnableMask == 7);
    // alloc size = luma + 2 * chroma (bpp 1)
    CHECK(d.bufferAllocSz == 4096 + 2 * 1024);
    // plane pointers: y = alloc + (border + y_stride*border); u = alloc +
    // luma + (border>>1 + u_stride*(border>>1)); v = u + chroma
    CHECK(d.buffer[0] == alloc.data() + (32 + 64 * 32));
    CHECK(d.buffer[1] == alloc.data() + 4096 + (16 + 40 * 16));
    CHECK(d.buffer[2] == alloc.data() + 5120 + (16 + 40 * 16));
    // the copy loop: luma rows 8 x 16 bytes; chroma rows 4 x 8 bytes
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 16; ++c) CHECK(d.buffer[0][r * 64 + c] == 0x55);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 8; ++c) {
            CHECK(d.buffer[1][r * 40 + c] == 0x55);
            CHECK(d.buffer[2][r * 40 + c] == 0x55);
        }
    // beyond the row width: untouched alloc poison
    CHECK(d.buffer[0][16] == 0xAB);
    CHECK(d.buffer[1][8] == 0xAB);
}

TEST_CASE("copyReconEnc mono-chrome mask + null chroma planes") {
    CdefPic s = makeSrcPic();
    CdefPic d = makeDstPic();
    ScsWalls scsInit;
    CdefScsWalls scs{scsInit.monoChrome, scsInit.subsamplingX, scsInit.subsamplingY, scsInit.is16bitPipeline};
    scs.monoChrome = true;
    std::vector<std::uint8_t> srcBuf(8192, 0x55);
    s.buffer[0] = srcBuf.data() + 100;
    std::vector<std::uint8_t> alloc(8192, 0xAB);
    // the real caller passes num_planes = 1 for mono chrome (the copy loop
    // walks num_planes regardless of the enable mask)
    l10_filters::cdef_driver::copyReconEnc(scs, s, d, 1, false, alloc.data());
    CHECK(d.bufferEnableMask == 1);
    CHECK(d.bufferAllocSz == 4096);
    CHECK(d.buffer[0] == alloc.data() + (32 + 64 * 32));
    CHECK(d.buffer[1] == nullptr);
    CHECK(d.buffer[2] == nullptr);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 16; ++c) CHECK(d.buffer[0][r * 64 + c] == 0x55);
}

TEST_CASE("copyReconEnc skip_copy leaves the dst planes poisoned") {
    CdefPic s = makeSrcPic();
    CdefPic d = makeDstPic();
    ScsWalls scsInit;
    CdefScsWalls scs{scsInit.monoChrome, scsInit.subsamplingX, scsInit.subsamplingY, scsInit.is16bitPipeline};
    std::vector<std::uint8_t> alloc(8192, 0xAB);
    l10_filters::cdef_driver::copyReconEnc(scs, s, d, 3, true, alloc.data());
    CHECK(d.buffer[0] == alloc.data() + (32 + 64 * 32));
    CHECK(d.bufferAllocSz == 6144);
    CHECK(d.buffer[0][0] == 0xAB);
    CHECK(d.buffer[1][0] == 0xAB);
}

TEST_CASE("copyReconEnc 16-bit pipeline doubles bytes and offsets") {
    CdefPic s = makeSrcPic();
    CdefPic d = makeDstPic();
    ScsWalls scsInit;
    CdefScsWalls scs{scsInit.monoChrome, scsInit.subsamplingX, scsInit.subsamplingY, scsInit.is16bitPipeline};
    scs.is16bitPipeline = true;
    std::vector<std::uint8_t> srcBuf(16384, 0x55);
    s.buffer[0] = srcBuf.data() + 100;
    s.buffer[1] = srcBuf.data() + 200;
    s.buffer[2] = srcBuf.data() + 300;
    std::vector<std::uint8_t> alloc(16384, 0xAB);
    l10_filters::cdef_driver::copyReconEnc(scs, s, d, 3, false, alloc.data());
    // bpp 2: y offset (32 + 64*32) * 2; u = luma*2 + (16 + 40*16)*2
    CHECK(d.buffer[0] == alloc.data() + (32 + 64 * 32) * 2);
    CHECK(d.buffer[1] == alloc.data() + 8192 + (16 + 40 * 16) * 2);
    CHECK(d.buffer[2] == alloc.data() + 10240 + (16 + 40 * 16) * 2);
    CHECK(d.bufferAllocSz == 8192 + 2 * 2048);
    // copy width: ((16 + sub) >> sub) * 1 << 1 = 32 bytes per luma row;
    // the dst row advance is dst_stride << 1 = 128 bytes = 64 uint16
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 16; ++c) {
            const std::uint16_t got = reinterpret_cast<std::uint16_t*>(d.buffer[0])[r * 64 + c];
            CHECK(got == 0x5555);
        }
}

// set_unscaled_input_16bit (cdef_process.c:31-:44): copy_buffer_info
// always, then the 8-bit->16bit convert OR the pack_2d path.
namespace {
int gCopyInfoCalls, gConvertCalls, gPackCalls;
void testCopyInfo(const CdefPic&, CdefPic&) { ++gCopyInfoCalls; }
void testConvert(const CdefPic&, CdefPic&, int, int) { ++gConvertCalls; }
void testPack(const CdefPic&, CdefPic&) { ++gPackCalls; }
} // namespace

TEST_CASE("setUnscaledInput16bit dispatches on the input bit depth") {
    CdefPic in = makeSrcPic();
    CdefPic out = makeDstPic();
    ScsWalls scsInit;
    CdefScsWalls scs{scsInit.monoChrome, scsInit.subsamplingX, scsInit.subsamplingY, scsInit.is16bitPipeline};
    gCopyInfoCalls = gConvertCalls = gPackCalls = 0;

    in.bitDepth = 8;
    l10_filters::cdef_driver::setUnscaledInput16bit(
        scs, in, out, testCopyInfo, testConvert, testPack);
    CHECK(gCopyInfoCalls == 1);
    CHECK(gConvertCalls == 1);
    CHECK(gPackCalls == 0);

    in.bitDepth = 10;
    l10_filters::cdef_driver::setUnscaledInput16bit(
        scs, in, out, testCopyInfo, testConvert, testPack);
    CHECK(gCopyInfoCalls == 2);
    CHECK(gConvertCalls == 1);
    CHECK(gPackCalls == 1);
}

// ---- S7: cdef_seg_search (cdef_process.c:292-:666) ------------------------
// The fixtures pin the OBSERVABLE structure with deterministic constant
// planes: on a constant recon any CDEF filter returns the recon exactly
// (the constrain of equal diffs is 0 -> y = x), so every gi's tmp_dst is
// the gathered recon and the mse values are hand-derivable:
//   luma  (BLOCK_8X8, 64 blocks x 64 px x (104-100)^2 = 65536, x ss)
//   chroma (BLOCK_4X4, 64 blocks x 16 px x 16 = 16384 each)
//   the V plane FOLDS into the U row (pli < 2 vs else) -> 32768
// The gathered plane identity is pinned through the scratch buffers (the
// final inbuf body is the V plane's gather; in8 has no sentinel reset).

namespace {
using l10_filters::cdef_driver::CdefSegCtx;
using l10_filters::cdef_driver::CdefSearchControls;
using l10_filters::cdef_driver::CdefMb;
using l10_filters::cdef_driver::CdefFbEntry;
using l10_filters::cdef_driver::CdefDirData;
using l10_filters::cdef_driver::kCdefInbufSize;

struct SegFixture {
    static constexpr std::int32_t kMiStride = 40;
    CdefMb miGrid[kMiStride * kMiStride];
    CdefFbEntry fbList[16];
    CdefDirData dirData[16];
    std::uint8_t skip[16];
    std::vector<std::uint16_t> tmpDst;
    std::vector<std::uint16_t> inbuf;
    std::vector<std::uint8_t> inbuf8;
    std::uint64_t msePlane0[16][l10_filters::kCdefTotalStrengths];
    std::uint64_t msePlane1[16][l10_filters::kCdefTotalStrengths];
    CdefSegCtx ctx;

    // miRows/miCols in mi units; srcConst/refConst per plane (or a column
    // ramp when rampCol)
    SegFixture(std::int32_t miRows, std::int32_t miCols, std::uint16_t srcY, std::uint16_t srcU,
        std::uint16_t refY, std::uint16_t refU, bool rampCol = false, std::int32_t fbPx = 128) {
        for (auto& mb : miGrid) {
            mb.bsize = 12; // BLOCK_64X64
            mb.cdefStrength = 0;
        }
        for (int i = 0; i < 16; ++i) skip[i] = 0xEE;
        tmpDst.assign(1 << 14, 0x7ABC);
        inbuf.assign(kCdefInbufSize, 0x1234);
        inbuf8.assign(kCdefInbufSize, 0xAA);

        const std::int32_t lumaPx = 2 * fbPx, chromaPx = fbPx;
        // the plane buffers are 8-BIT (the native path reads bytes); the
        // 16-bit variant widens them (set16bitMode)
        srcBufY.assign((lumaPx + 8) * (lumaPx + 16), (std::uint8_t) srcY);
        srcBufU.assign((chromaPx + 8) * (chromaPx + 16), (std::uint8_t) srcU);
        srcBufV.assign((chromaPx + 8) * (chromaPx + 16), (std::uint8_t)(srcU + 11));
        refBufY.assign((lumaPx + 8) * (lumaPx + 16), (std::uint8_t) refY);
        refBufU.assign((chromaPx + 8) * (chromaPx + 16), (std::uint8_t) refU);
        refBufV.assign((chromaPx + 8) * (chromaPx + 16), (std::uint8_t)(refU + 11));
        if (rampCol) {
            for (std::int32_t r = 0; r < lumaPx + 8; ++r)
                for (std::int32_t c = 0; c < lumaPx + 16; ++c)
                    srcBufY[r * (lumaPx + 16) + c] = static_cast<std::uint8_t>(c + 1);
        }
        ctx.miGrid = miGrid;
        ctx.miStride = kMiStride;
        ctx.miRows = miRows;
        ctx.miCols = miCols;
        ctx.alignedWidth = miCols * 4;
        ctx.alignedHeight = miRows * 4;
        ctx.cdefSegmentsColumnCount = 1;
        ctx.cdefSegmentsRowCount = 1;
        ctx.sb64 = true;
        ctx.encoderBitDepth = 8;
        ctx.is16bit = false;
        ctx.baseQIdx = 0;
        ctx.src[0] = srcBufY.data();
        ctx.src[1] = srcBufU.data();
        ctx.src[2] = srcBufV.data();
        ctx.ref[0] = refBufY.data();
        ctx.ref[1] = refBufU.data();
        ctx.ref[2] = refBufV.data();
        ctx.strideSrc[0] = lumaPx + 16;
        ctx.strideSrc[1] = ctx.strideSrc[2] = chromaPx + 16;
        ctx.strideRef[0] = lumaPx + 16;
        ctx.strideRef[1] = ctx.strideRef[2] = chromaPx + 16;
        ctx.mseSeg[0] = msePlane0;
        ctx.mseSeg[1] = msePlane1;
        ctx.skipCdefSeg = skip;
        ctx.cdefDirData = dirData;
        ctx.cdefFbList = fbList;
        ctx.scratch.tmpDst = tmpDst.data();
        ctx.scratch.inbuf = inbuf.data();
        ctx.scratch.inbuf8 = inbuf8.data();
        for (int i = 0; i < 16; ++i) fbList[i].cdefCount = -1;
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < l10_filters::kCdefTotalStrengths; ++j) {
                msePlane0[i][j] = 0xAAAAAAAAAAAAAAAAull;
                msePlane1[i][j] = 0xAAAAAAAAAAAAAAAAull;
            }
    }

    std::vector<std::uint8_t> srcBufY, srcBufU, srcBufV, refBufY, refBufU, refBufV;
    std::vector<std::uint16_t> src16Y, src16U, src16V, ref16Y, ref16U, ref16V;

    CdefSearchControls& ctrls() { return ctx.ctrls; }

    // widen the plane buffers and re-point the carrier (for is16bit runs)
    void set16bitMode() {
        auto widen = [](const std::vector<std::uint8_t>& u8, std::vector<std::uint16_t>& u16) {
            u16.resize(u8.size());
            for (std::size_t i = 0; i < u8.size(); ++i) u16[i] = u8[i];
        };
        widen(srcBufY, src16Y);
        widen(srcBufU, src16U);
        widen(srcBufV, src16V);
        widen(refBufY, ref16Y);
        widen(refBufU, ref16U);
        widen(refBufV, ref16V);
        ctx.src[0] = reinterpret_cast<const std::uint8_t*>(src16Y.data());
        ctx.src[1] = reinterpret_cast<const std::uint8_t*>(src16U.data());
        ctx.src[2] = reinterpret_cast<const std::uint8_t*>(src16V.data());
        ctx.ref[0] = reinterpret_cast<const std::uint8_t*>(ref16Y.data());
        ctx.ref[1] = reinterpret_cast<const std::uint8_t*>(ref16U.data());
        ctx.ref[2] = reinterpret_cast<const std::uint8_t*>(ref16V.data());
        ctx.is16bit = true;
    }
};
} // namespace

// ----------------------------------------------------------------------------
// svt_sb_compute_cdef_list (enc_cdef.c:153-:184): the real port of the
// non-skip 8x8-unit walk over a block. Geometry pinned from a hand-built
// grid; the reference stride is `mi_stride`, the cells are CdefMb.
// ----------------------------------------------------------------------------
namespace {
constexpr std::int32_t kCgridStride = 40;
// a flat grid (jagged-safe stride 40); the cells are all non-skip
std::vector<l10_filters::cdef_driver::CdefMb> makeSkipRefGrid(std::int32_t rows, std::int32_t /*cols*/) {
    return std::vector<l10_filters::cdef_driver::CdefMb>(
        kCgridStride * rows,
        {12, 0, false});
}
} // namespace

TEST_CASE("computeCdefList: full 64x64 block, all non-skip") {
    std::vector<l10_filters::cdef_driver::CdefMb> grid = makeSkipRefGrid(32, 32);
    std::vector<l10_filters::CdefList> dlist(64);
    const std::int32_t count = l10_filters::cdef_driver::computeCdefList(grid.data(), kCgridStride, 32, 32,
        0, 0, dlist.data(), 12);
    CHECK(count == 64);
    for (std::int32_t i = 0; i < count; ++i) {
        CHECK(dlist[i].by == static_cast<std::uint8_t>(i / 8));
        CHECK(dlist[i].bx == static_cast<std::uint8_t>(i % 8));
    }
}

TEST_CASE("computeCdefList: all-skip units are dropped") {
    std::vector<l10_filters::cdef_driver::CdefMb> grid = makeSkipRefGrid(4, 4);
    // unit (1,0) = mi rows 2-3, cols 0-1: all skip
    grid[2 * kCgridStride + 0].skip = true; grid[2 * kCgridStride + 1].skip = true;
    grid[3 * kCgridStride + 0].skip = true; grid[3 * kCgridStride + 1].skip = true;
    // unit (1,1) = mi rows 2-3, cols 2-3: partial skip (kept)
    grid[2 * kCgridStride + 2].skip = true; grid[3 * kCgridStride + 2].skip = false;
    grid[2 * kCgridStride + 3].skip = false; grid[3 * kCgridStride + 3].skip = false;
    std::vector<l10_filters::CdefList> dlist(4);
    const std::int32_t count = l10_filters::cdef_driver::computeCdefList(grid.data(), kCgridStride, 4, 4,
        0, 0, dlist.data(), 12);
    // units (0,0), (0,1), (1,1) survive; unit (1,0) dropped
    CHECK(count == 3);
    CHECK(dlist[0].by == 0); CHECK(dlist[0].bx == 0);
    CHECK(dlist[1].by == 0); CHECK(dlist[1].bx == 1);
    CHECK(dlist[2].by == 1); CHECK(dlist[2].bx == 1);
}

TEST_CASE("computeCdefList: maxc/maxr caps by block size") {
    std::vector<l10_filters::cdef_driver::CdefMb> grid = makeSkipRefGrid(24, 24);
    std::vector<l10_filters::CdefList> dlist(32 * 32 / 4);
    // BLOCK_128X128 (15): maxc = maxr = min(24, 32) = 24 -> 12x12 = 144
    CHECK(l10_filters::cdef_driver::computeCdefList(grid.data(), kCgridStride, 24, 24, 0, 0, dlist.data(), 15) == 144);
    // BLOCK_128X64 (14): maxc = 24 <= 32, maxr = min(24, 16) = 16 -> 8x12 = 96
    CHECK(l10_filters::cdef_driver::computeCdefList(grid.data(), kCgridStride, 24, 24, 0, 0, dlist.data(), 14) == 96);
    // BLOCK_64X128 (13): maxc = 16, maxr = 24 -> 12x8 = 96
    CHECK(l10_filters::cdef_driver::computeCdefList(grid.data(), kCgridStride, 24, 24, 0, 0, dlist.data(), 13) == 96);
    // BLOCK_64X64 (12) and any other: maxc = maxr = 16 -> 8x8 = 64
    CHECK(l10_filters::cdef_driver::computeCdefList(grid.data(), kCgridStride, 24, 24, 0, 0, dlist.data(), 12) == 64);
    CHECK(l10_filters::cdef_driver::computeCdefList(grid.data(), kCgridStride, 24, 24, 0, 0, dlist.data(), 4) == 64);
}

TEST_CASE("computeCdefList: partial frame edge + miRow/miCol offsets") {
    std::vector<l10_filters::cdef_driver::CdefMb> grid = makeSkipRefGrid(10, 20);
    std::vector<l10_filters::CdefList> dlist(32);
    // miRows=10, miCols=20, miRow=2, miCol=4: maxc = 16, maxr = 8
    const std::int32_t count = l10_filters::cdef_driver::computeCdefList(grid.data(), kCgridStride, 10, 20,
        2, 4, dlist.data(), 12);
    CHECK(count == 4 * 8);
    CHECK(dlist[0].by == 0); CHECK(dlist[0].bx == 0);
    CHECK(dlist[count - 1].by == 3); CHECK(dlist[count - 1].bx == 7);
}

TEST_CASE("cdefSegSearch constant frame mse structure + fb cache + dir/var") {
    SegFixture f(32, 32, 100, 66, 104, 70); // 128x128 px, 2x2 fbs
    auto& c = f.ctrls();
    c.firstPassFsNum = 1;
    c.defaultSecondPassFsNum = 1;
    for (int i = 0; i < 64; ++i) {
        c.defaultFirstPassFs[i] = 5;
        c.defaultSecondPassFs[i] = 7;
        c.defaultFirstPassFsUv[i] = 0;
        c.defaultSecondPassFsUv[i] = 0;
    }
    c.subsamplingFactor = 1;
    l10_filters::cdef_driver::cdefSegSearch(f.ctx, 0);

    for (std::uint32_t fb = 0; fb < 4; ++fb) {
        // luma: 64 blocks x 64 px x 16 = 65536, x ss 1
        CHECK(f.msePlane0[fb][0] == 65536);
        // chroma U then V folded: 16384 + 16384 = 32768
        CHECK(f.msePlane1[fb][0] == 32768);
        // second pass gi 1: same
        CHECK(f.msePlane0[fb][1] == 65536);
        CHECK(f.msePlane1[fb][1] == 32768);
        // skip flag cleared
        CHECK(f.skip[fb] == 0);
        // the SB=64 dlist cache filled: 64 entries, corners {0,0} and {7,7}
        CHECK(f.fbList[fb].cdefCount == 64);
        CHECK(f.fbList[fb].dlist[0].by == 0);
        CHECK(f.fbList[fb].dlist[0].bx == 0);
        CHECK(f.fbList[fb].dlist[63].by == 7);
        CHECK(f.fbList[fb].dlist[63].bx == 7);
        // dir/var: constant planes -> dir 0, var 0
        CHECK(f.dirData[fb].dir[0][0] == 0);
        CHECK(f.dirData[fb].var[0][0] == 0);
        CHECK(f.dirData[fb].var[7][7] == 0);
    }
    // the fb count equals the mi-grid call count: 4 calls (one per fb)
}

TEST_CASE("cdefSegSearch chroma -1 mask gate pins default_mse_uv * 64") {
    SegFixture f(32, 32, 100, 66, 104, 70);
    auto& c = f.ctrls();
    c.firstPassFsNum = 1;
    c.defaultSecondPassFsNum = 1;
    for (int i = 0; i < 64; ++i) {
        c.defaultFirstPassFs[i] = 5;
        c.defaultSecondPassFs[i] = 7;
        c.defaultFirstPassFsUv[i] = -1;
        c.defaultSecondPassFsUv[i] = -1;
    }
    c.subsamplingFactor = 1;
    l10_filters::cdef_driver::cdefSegSearch(f.ctx, 0);

    for (std::uint32_t fb = 0; fb < 4; ++fb) {
        // both chroma gis pinned to default_mse_uv * 64 = 1040400 * 64
        CHECK(f.msePlane1[fb][0] == 1040400ull * 64);
        CHECK(f.msePlane1[fb][1] == 1040400ull * 64);
        // luma still searched
        CHECK(f.msePlane0[fb][0] == 65536);
        CHECK(f.msePlane0[fb][1] == 65536);
    }
}

TEST_CASE("cdefSegSearch 16-bit path matches the native 8-bit path") {
    // identical constant fixture, is16bit on: the widened planes carry the
    // same content and the sentinel gather + cdefFilterFb path must land
    // the same mse values
    SegFixture f(32, 32, 100, 66, 104, 70);
    f.set16bitMode();
    auto& c = f.ctrls();
    c.firstPassFsNum = 1;
    c.defaultSecondPassFsNum = 1;
    for (int i = 0; i < 64; ++i) {
        c.defaultFirstPassFs[i] = 5;
        c.defaultSecondPassFs[i] = 7;
        c.defaultFirstPassFsUv[i] = 0;
        c.defaultSecondPassFsUv[i] = 0;
    }
    c.subsamplingFactor = 1;
    l10_filters::cdef_driver::cdefSegSearch(f.ctx, 0);
    for (std::uint32_t fb = 0; fb < 4; ++fb) {
        CHECK(f.msePlane0[fb][0] == 65536);
        CHECK(f.msePlane1[fb][0] == 32768);
        CHECK(f.msePlane0[fb][1] == 65536);
        CHECK(f.msePlane1[fb][1] == 32768);
    }
}

TEST_CASE("cdefSegSearch 128 block: skip geometry + big-fb list") {
    SegFixture f(32, 32, 100, 66, 104, 70);
    // one 128x128 block: every mi cell bsize 15
    for (auto& mb : f.miGrid) mb.bsize = 15;
    f.ctx.sb64 = false; // SB=128: no dlist cache write
    auto& c = f.ctrls();
    c.firstPassFsNum = 1;
    c.defaultSecondPassFsNum = 1;
    for (int i = 0; i < 64; ++i) {
        c.defaultFirstPassFs[i] = 5;
        c.defaultSecondPassFs[i] = 7;
        c.defaultFirstPassFsUv[i] = 0;
        c.defaultSecondPassFsUv[i] = 0;
    }
    c.subsamplingFactor = 1;
    l10_filters::cdef_driver::cdefSegSearch(f.ctx, 0);

    // fb (0,0) processed: the b64 count = (32/2)*(32/2) = 256 through the
    // test callback; the other three fbs are skipped by the bsize condition
    // BEFORE the flag write, so their flags stay at the fixture poison
    CHECK(f.skip[0] == 0);
    CHECK(f.skip[1] == 0xEE);
    CHECK(f.skip[2] == 0xEE);
    CHECK(f.skip[3] == 0xEE);
    // the fb cache NOT written (sb64 false)
    CHECK(f.fbList[0].cdefCount == -1);
    // luma mse: 256 blocks x 64 px x 16 = 262144 (the 128 fb covers 256
    // 8x8 luma units)
    CHECK(f.msePlane0[0][0] == 262144);
    // chroma: 256 4x4 units x 16 px x 16 = 65536 each, V folds -> 131072
    CHECK(f.msePlane1[0][0] == 131072);
}

TEST_CASE("cdefSegSearch inbuf sentinel reset + V-plane residency") {
    // single 64x64 fb, 16-bit path: the incremental reset zeroes the whole
    // buffer to 0x7F7F, then the gathers write the body; the LAST gather
    // is the V plane (pli 2), so the resident body is the V plane content
    SegFixture f(16, 16, 55, 66, 59, 70);
    f.set16bitMode();
    auto& c = f.ctrls();
    c.firstPassFsNum = 1;
    c.defaultSecondPassFsNum = 1;
    for (int i = 0; i < 64; ++i) {
        c.defaultFirstPassFs[i] = 5;
        c.defaultSecondPassFs[i] = 7;
        c.defaultFirstPassFsUv[i] = 0;
        c.defaultSecondPassFsUv[i] = 0;
    }
    c.subsamplingFactor = 1;
    l10_filters::cdef_driver::cdefSegSearch(f.ctx, 0);

    const std::uint16_t sentinel = 0x7F7F;
    // Geometry for the SINGLE-fb frame (nhfb = nvfb = 1 -> roff = boff = 0,
    // toff = loff = 0): each gather body is (nvb<<miHighL2) x (nhb<<miWideL2)
    // = 32 x 32 chroma / 64 x 64 luma, landing at buffer rows 3.., cols 8..
    // from the in origin (inbuf + 3*144 + 8). Sequence:
    //   pli 0 luma: full reset (134x134 from inbuf[0]) then a 64-wide gather
    //   pli 1 U:    ysize 40 < ysizePrev 72 -> reset AGAIN (72 rows x 64
    //               cols from the in origin - which wipes the whole luma
    //               body), then a 32-wide gather
    //   pli 2 V:    no reset, 32-wide over U
    // Final state at row 3: cols 8..39 = V (77); cols 40+ sentinel.
    CHECK(f.inbuf[0] == sentinel);
    CHECK(f.inbuf[2 * 144 + 100] == sentinel);
    for (int j = 0; j < 32; ++j) {
        CHECK(f.inbuf[3 * 144 + 8 + j] == 77); // srcV = srcU + 11 = 66 + 11
    }
    for (int j = 32; j < 64; ++j) {
        CHECK(f.inbuf[3 * 144 + 8 + j] == sentinel);
    }
    CHECK(f.inbuf[3 * 144 + 8 + 64] == sentinel);
    CHECK(f.inbuf[(3 + 41) * 144 + 20] == sentinel);
}

TEST_CASE("cdefSegSearch native 8-bit in8 gather has NO sentinel reset") {
    SegFixture f(16, 16, 55, 66, 59, 70);
    f.ctx.is16bit = false; // native path
    auto& c = f.ctrls();
    c.firstPassFsNum = 1;
    c.defaultSecondPassFsNum = 1;
    for (int i = 0; i < 64; ++i) {
        c.defaultFirstPassFs[i] = 5;
        c.defaultSecondPassFs[i] = 7;
        c.defaultFirstPassFsUv[i] = 0;
        c.defaultSecondPassFsUv[i] = 0;
    }
    c.subsamplingFactor = 1;
    l10_filters::cdef_driver::cdefSegSearch(f.ctx, 0);

    // in8 is pre-filled 0xAA and the native gather never resets it. With
    // roff = boff = 0 (single fb), the luma gather is 64 wide (rows 3..74,
    // cols 8..71), U and V 32 wide (rows 3..42, cols 8..39); the FINAL
    // body is the V plane content and the luma leftovers survive around
    // it (55); only cells outside BOTH gathers keep the 0xAA pre-fill.
    CHECK(f.inbuf8[3 * 144 + 8] == 77);
    CHECK(f.inbuf8[3 * 144 + 8 + 31] == 77);
    // one col past the 32-wide chroma body: the luma leftover (55)
    CHECK(f.inbuf8[3 * 144 + 8 + 32] == 55);
    CHECK(f.inbuf8[3 * 144 + 8 + 63] == 55);
    // outside the luma gather too: the pre-fill survives
    CHECK(f.inbuf8[0] == 0xAA);
    CHECK(f.inbuf8[(3 + 72) * 144 + 20] == 0xAA);
}

// ---- S8: svt_av1_cdef_frame (enc_cdef.c:300-:697) --------------------------
namespace {
using l10_filters::cdef_driver::CdefFrameCtx;
using l10_filters::cdef_driver::CdefMb;

struct FrameFixture {
    static constexpr std::int32_t kMiStride = 40;
    static constexpr std::int32_t kBorder = 3; // CDEF_VBORDER top/bottom pad
    std::int32_t lumaStride = 0, chromaStride = 0;
    CdefMb miGrid[kMiStride * kMiStride];
    l10_filters::cdef_driver::CdefFbEntry fbList[4];
    l10_filters::cdef_driver::CdefDirData dirData[4];
    std::vector<std::uint8_t> rowCdef;
    std::vector<std::uint16_t> linebuf[3];
    std::vector<std::uint16_t> colbuf[3];
    std::vector<std::uint16_t> src16;
    std::vector<std::uint8_t> src8;
    std::vector<std::uint8_t> recon8;
    std::vector<std::uint16_t> recon16;
    std::vector<std::uint8_t> recon8U, recon8V;
    CdefFrameCtx ctx;

    // miRows/miCols in mi; mono unless planes = 3; recon noise from a
    // small LCG; stride 144 luma / 80 chroma; border poison 0x5A
    FrameFixture(std::int32_t miRows, std::int32_t miCols, int planes, bool sixteenBit) {
        for (auto& mb : miGrid) {
            mb.bsize = 12;
            mb.cdefStrength = 0;
        }
        rowCdef.assign(64, 0xEE);
        const std::int32_t lumaPx = miCols * 4, lumaRows = miRows * 4;
        const std::int32_t chromaPx = lumaPx / 2, chromaRows = lumaRows / 2;
        lumaStride = lumaPx + 16;
        chromaStride = chromaPx + 16;
        // The reference's recon buffer is PADDED: the CDEF top halo reads
        // rows -1..-3 above the content origin (enc_cdef.c:226-232). The
        // fixture must provide that border, or the port's correct read is an
        // OOB (ASan: heap-buffer-overflow, 128 B before the vector).
        recon8.assign((lumaRows + 2 * kBorder) * lumaStride, 0x5A);
        recon8U.assign((chromaRows + 2 * kBorder) * chromaStride, 0x5A);
        recon8V.assign((chromaRows + 2 * kBorder) * chromaStride, 0x5A);
        recon16.assign((lumaRows + 2 * kBorder) * lumaStride, 0x5A5A);
        // deterministic noise in the content region
        std::uint32_t s = 12345;
        for (std::int32_t r = 0; r < lumaRows; ++r)
            for (std::int32_t c = 0; c < lumaPx; ++c) {
                s = s * 1664525u + 1013904223u;
                recon8[(r + kBorder) * lumaStride + c] = static_cast<std::uint8_t>((s >> 16) & 0xFF);
                recon16[(r + kBorder) * lumaStride + c] = static_cast<std::uint16_t>((s >> 16) & 0xFF);
            }
        for (std::int32_t r = 0; r < chromaRows; ++r)
            for (std::int32_t c = 0; c < chromaPx; ++c) {
                s = s * 1664525u + 1013904223u;
                recon8U[(r + kBorder) * chromaStride + c] = static_cast<std::uint8_t>((s >> 16) & 0xFF);
                recon8V[(r + kBorder) * chromaStride + c] = static_cast<std::uint8_t>((s >> 16) & 0xFF);
            }
        src16.assign(l10_filters::cdef_driver::kCdefInbufSize, 0x1111);
        src8.assign(l10_filters::cdef_driver::kCdefInbufSize, 0x11);
        // halo buffers at the reference's alloc sizes (uint16 elements)
        const std::int32_t stride = lumaStride;
        for (int p = 0; p < 3; ++p) {
            linebuf[p].assign(3 * stride, 0x2222);
            // The reference sizes colbuf for a full 64x64 CDEF block, not the
            // frame: ((CDEF_BLOCKSIZE << mi_high_l2) + 2*CDEF_VBORDER) *
            // CDEF_HBORDER uint16 (enc_cdef.c:362-363). The old 64/32-row
            // fixture was undersized and the right-halo write ran past it.
            colbuf[p].assign(((p == 0 ? 256 : 128) + 6) * 8, 0x3333);
        }
        for (int i = 0; i < 4; ++i) {
            fbList[i].cdefCount = -1;
            for (int r = 0; r < l10_filters::kCdefNblocks; ++r) {
                dirData[i].dir[r][r] = 0;
                dirData[i].var[r][r] = 0;
                for (int c2 = 0; c2 < l10_filters::kCdefNblocks; ++c2) {
                    dirData[i].dir[r][c2] = 0;
                    dirData[i].var[r][c2] = 0;
                }
            }
        }
        ctx.miGrid = miGrid;
        ctx.miStride = kMiStride;
        ctx.miRows = miRows;
        ctx.miCols = miCols;
        ctx.cdefDamping = 3;
        ctx.nbCdefStrengths = 1;
        ctx.useReferenceCdefFs = false;
        ctx.useQpStrength = false;
        ctx.sbSize = 64;
        ctx.encoderBitDepth = 8;
        ctx.is16bit = sixteenBit;
        ctx.numPlanes = planes;
        if (sixteenBit) {
            ctx.reconBuf[0] = reinterpret_cast<std::uint8_t*>(recon16.data() + kBorder * lumaStride);
        } else {
            ctx.reconBuf[0] = recon8.data() + kBorder * lumaStride;
        }
        ctx.reconBuf[1] = planes > 1 ? recon8U.data() + kBorder * chromaStride : nullptr;
        ctx.reconBuf[2] = planes > 1 ? recon8V.data() + kBorder * chromaStride : nullptr;
        ctx.reconStride[0] = lumaStride;
        ctx.reconStride[1] = ctx.reconStride[2] = chromaStride;
        ctx.rowCdef = rowCdef.data();
        for (int p = 0; p < 3; ++p) {
            ctx.linebuf[p] = linebuf[p].data();
            ctx.colbuf[p] = colbuf[p].data();
        }
        ctx.cdefFbList = fbList;
        ctx.cdefDirData = dirData;
        ctx.src16 = src16.data();
        ctx.src8 = src8.data();
    }

    void fillDlistCache() {
        for (int i = 0; i < 4; ++i) {
            fbList[i].cdefCount = 64;
            for (std::int32_t r = 0; r < 16; r += 2)
                for (std::int32_t c = 0; c < 16; c += 2) {
                    fbList[i].dlist[(r / 2) * 8 + (c / 2)].by = static_cast<std::uint8_t>(r >> 1);
                    fbList[i].dlist[(r / 2) * 8 + (c / 2)].bx = static_cast<std::uint8_t>(c >> 1);
                }
        }
    }
};
} // namespace

TEST_CASE("cdefFrame zero strengths skip everything + row flags") {
    FrameFixture f(32, 32, 1, false);
    for (int i = 0; i < l10_filters::cdef_driver::kCdefMaxStrengths; ++i) {
        f.ctx.cdefYStrength[i] = 0;
        f.ctx.cdefUvStrength[i] = 0;
    }
    std::vector<std::uint8_t> before = f.recon8;
    l10_filters::cdef_driver::cdefFrame(f.ctx);
    CHECK(f.recon8 == before);
    // the final prev row holds the last written flags: [1],[2] = 0
    CHECK(f.rowCdef[1] == 0);
    CHECK(f.rowCdef[2] == 0);
    CHECK(f.rowCdef[0] == 1);
}

TEST_CASE("cdefFrame 8-bit filtering matches the composed cdefApplyFb") {
    FrameFixture f(16, 16, 1, false);
    f.fillDlistCache();
    f.ctx.cdefYStrength[0] = 47;
    f.ctx.cdefUvStrength[0] = 0;
    const std::vector<std::uint8_t> before = f.recon8; // the pre-call noise
    l10_filters::cdef_driver::cdefFrame(f.ctx);
    CHECK(f.fbList[0].cdefCount == 64); // read from the cache, untouched
    CHECK(f.rowCdef[1] == 1);
    CHECK(f.recon8 != before); // the luma was actually filtered

    // the composed comparison: the same inputs through the landed
    // cdefApplyFb on a fresh recon copy
    FrameFixture g(16, 16, 1, false);
    g.recon8 = before; // the pre-call noise
    l10_filters::CdefList dlist[64];
    for (std::int32_t r = 0; r < 16; r += 2)
        for (std::int32_t c = 0; c < 16; c += 2) {
            dlist[(r / 2) * 8 + (c / 2)].by = static_cast<std::uint8_t>(r >> 1);
            dlist[(r / 2) * 8 + (c / 2)].bx = static_cast<std::uint8_t>(c >> 1);
        }
    std::uint8_t rowFlags[8] = {1, 1, 1, 1, 1, 1, 1, 1}; // the memset(1) state
    std::uint8_t dir[16][16] = {};
    std::int32_t var[16][16] = {};
    int dirinit = 1;
    std::vector<std::uint8_t> src8(l10_filters::cdef_driver::kCdefInbufSize, 0x11);
    std::vector<std::uint16_t> linebuf(3 * g.lumaStride, 0x2222);
    std::vector<std::uint16_t> colbuf((256 + 6) * 8, 0x3333);
    l10_filters::cdefApplyFb(g.recon8.data() + FrameFixture::kBorder * g.lumaStride, g.lumaStride, src8.data(),
        reinterpret_cast<std::uint8_t*>(linebuf.data()),
        reinterpret_cast<std::uint8_t*>(colbuf.data()), rowFlags + 1, 0, 0, 1, 1, 0, 2, 2, 16, 16, g.lumaStride, 64, 64, 0, 1, dir,
        &dirinit, var, 0, dlist, 64, 47, 3, 0, 0, 0, 1, 1, 1, 1);
    CHECK(f.recon8 == g.recon8);
}

TEST_CASE("cdefFrame qp-strength gate bypasses the dlist cache + dirinit 0") {
    FrameFixture f(16, 16, 1, false);
    f.ctx.useQpStrength = true;
    f.ctx.cdefYStrength[0] = 47;
    l10_filters::cdef_driver::cdefFrame(f.ctx);
    // the non-cache path computed the dlist from the grid (a 16x16 mi
    // single-fb frame -> 64 units, all non-skip): the cache is neither
    // written nor read (the fixture poison stays)
    CHECK(f.fbList[0].cdefCount == -1);
    CHECK(f.rowCdef[1] == 1);
    // the noise recon was actually filtered (it differs from a no-op copy)
    FrameFixture g(16, 16, 1, false);
    CHECK(f.recon8 != g.recon8);
}

TEST_CASE("cdefFrame 16-bit sentinel path fills the frame-edge halos") {
    FrameFixture f(16, 16, 1, true);
    f.ctx.cdefYStrength[0] = 47;
    f.fillDlistCache();
    l10_filters::cdef_driver::cdefFrame(f.ctx);
    CHECK(f.rowCdef[1] == 1);
    const std::uint16_t sentinel = 0x7F7F;
    // row 0 of the buffer is never written (the top halo lives at rows
    // 1-2); the frameTop fill covers cols 6..hsize+9 of rows 1-2 and the
    // frameLeft fill rows 1..vsize+5 of cols 6-7
    CHECK(f.src16[0] == 0x1111);
    CHECK(f.src16[1 * l10_filters::kCdefBstride + 6] == sentinel);
    CHECK(f.src16[2 * l10_filters::kCdefBstride + 6] == sentinel);
    // the body origin (row 3, col 8) carries the widened recon content;
    // the body is eRbot x (eCright - eCs) = 64 x 64 recon cells
    CHECK(f.src16[3 * l10_filters::kCdefBstride + 8] == f.recon16[FrameFixture::kBorder * f.lumaStride + 0]);
    CHECK(f.src16[3 * l10_filters::kCdefBstride + 8 + 63] == f.recon16[FrameFixture::kBorder * f.lumaStride + 63]);
    // col 72 (past the body) is inside the frameRight fill -> sentinel
    CHECK(f.src16[3 * l10_filters::kCdefBstride + 72] == sentinel);
    // the recon was written through the dst16 path (uint16 cells changed)
    FrameFixture g(16, 16, 1, true);
    CHECK(f.recon16 != g.recon16);
    CHECK(f.recon16[FrameFixture::kBorder * f.lumaStride + 0] <= 255); // clipped to the 8-bit range by the filter
}

TEST_CASE("cdefFrame chroma_filter_off skips the UV planes") {
    FrameFixture f(32, 32, 3, false);
    f.fillDlistCache();
    for (int i = 0; i < l10_filters::cdef_driver::kCdefMaxStrengths; ++i) {
        f.ctx.cdefYStrength[i] = 47;
        f.ctx.cdefUvStrength[i] = 0;
    }
    std::vector<std::uint8_t> beforeU = f.recon8U;
    std::vector<std::uint8_t> beforeV = f.recon8V;
    l10_filters::cdef_driver::cdefFrame(f.ctx);
    CHECK(f.recon8U == beforeU);
    CHECK(f.recon8V == beforeV);
    // the luma WAS filtered
    FrameFixture g(32, 32, 3, false);
    CHECK(f.recon8 != g.recon8);
}

// ---- S9: finish_cdef_search (enc_cdef.c:897-:1094) -------------------------
namespace {
using l10_filters::cdef_driver::CdefFinishCtx;
using l10_filters::cdef_driver::CdefMb;
using l10_filters::cdef_driver::CdefSearchControls;

struct FinishFixture {
    // 2 fbs in one fb row (mi 16x32), stride 40
    static constexpr std::int32_t kMiStride = 40;
    CdefMb miGrid[kMiStride * 4];
    std::uint8_t skip[4] = {0, 0, 0, 0};
    std::int32_t sbIndex[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    std::uint64_t msePlane0[4][l10_filters::kCdefTotalStrengths];
    std::uint64_t msePlane1[4][l10_filters::kCdefTotalStrengths];
    std::uint64_t* mseRows0[8];
    std::uint64_t* mseRows1[8];
    std::uint64_t** sbMsePtrStorage[2] = {nullptr, nullptr};
    CdefFinishCtx ctx;

    FinishFixture() {
        for (auto& mb : miGrid) {
            mb.bsize = 12;
            mb.cdefStrength = -9;
        }
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < l10_filters::kCdefTotalStrengths; ++j) {
                msePlane0[i][j] = 0xAAAAAAAAAAAAAAAAull;
                msePlane1[i][j] = 0xAAAAAAAAAAAAAAAAull;
            }
        for (int i = 0; i < 8; ++i) {
            mseRows0[i] = msePlane0[i / 2] + (i % 2) * 0; // overwritten below
            mseRows1[i] = msePlane1[i / 2];
        }
        sbMsePtrStorage[0] = mseRows0;
        sbMsePtrStorage[1] = mseRows1;
        ctx.cdefBits = 0xEE;
        ctx.cdefDamping = 0xEE;
        for (int i = 0; i < l10_filters::cdef_driver::kCdefMaxStrengths; ++i) {
            ctx.cdefYStrength[i] = 0xEE;
            ctx.cdefUvStrength[i] = 0xEE;
        }
        ctx.nbCdefStrengths = -1;
        ctx.baseQIdx = 0;
        ctx.allintra = false;
        ctx.scClass1 = 0;
        ctx.scClass5 = 1;
        ctx.zeroFsCostBias = 0;
        ctx.is16bitPipeline = false;
        ctx.qpIsKeyFrame = false;
        ctx.qpIntraOnly = false;
        ctx.acQuantQtx = testAcQuantQtx;
        ctx.miGrid = miGrid;
        ctx.miStride = kMiStride;
        ctx.miRows = 16;
        ctx.miCols = 32;
        ctx.skipCdefSeg = skip;
        ctx.sbIndex = sbIndex;
        ctx.mseSeg[0] = msePlane0;
        ctx.mseSeg[1] = msePlane1;
        ctx.sbMsePtr[0] = mseRows0;
        ctx.sbMsePtr[1] = mseRows1;
        ctx.cdefDistDev = -12345;
        ctx.fullLambda = 1000;
        CdefSearchControls& c = ctx.ctrls;
        c.firstPassFsNum = 2;
        c.defaultSecondPassFsNum = 2;
        for (int i = 0; i < l10_filters::kCdefTotalStrengths; ++i) {
            c.defaultFirstPassFs[i] = 10;
            c.defaultSecondPassFs[i] = 12;
            c.defaultFirstPassFsUv[i] = 0;
            c.defaultSecondPassFsUv[i] = 0;
        }
        c.defaultFirstPassFs[0] = 10;
        c.defaultFirstPassFs[1] = 11;
        c.defaultSecondPassFs[0] = 12;
        c.defaultSecondPassFs[1] = 13;
        c.useReferenceCdefFs = 0;
        c.predYF = 4;
        c.predUvF = 9;
        c.uvFromY = false;
        c.useQpStrength = false;
    }

    void setMse(int fb, const std::uint64_t luma[4], const std::uint64_t chroma[4]) {
        for (int s = 0; s < 4; ++s) {
            msePlane0[fb][s] = luma[s];
            msePlane1[fb][s] = chroma[s];
        }
    }
};
} // namespace

TEST_CASE("finishCdefSearch use_qp_strength path") {
    FinishFixture f;
    f.ctx.ctrls.useQpStrength = true;
    f.ctx.baseQIdx = 21; // testAcQuantQtx -> q = 100
    f.ctx.qpIsKeyFrame = false;
    f.ctx.qpIntraOnly = false;
    // screen content: sc = scClass1 = 0 -> isScreenContent false -> the
    // inter roundf branch (q = 100 -> y 4/0, uv 0/0)
    l10_filters::cdef_driver::finishCdefSearch(f.ctx);
    CHECK(f.ctx.cdefBits == 0);
    CHECK(f.ctx.nbCdefStrengths == 1);
    CHECK(f.ctx.cdefYStrength[0] == 4);
    CHECK(f.ctx.cdefUvStrength[0] == 0);
    CHECK(f.ctx.cdefDamping == 3 + (21 >> 6));
}

TEST_CASE("finishCdefSearch use_reference_cdef_fs early return") {
    FinishFixture f;
    f.ctx.ctrls.predYF = 4;
    f.ctx.ctrls.predUvF = 9;
    f.ctx.ctrls.useReferenceCdefFs = 1;
    l10_filters::cdef_driver::finishCdefSearch(f.ctx);
    CHECK(f.ctx.cdefBits == 0);
    CHECK(f.ctx.nbCdefStrengths == 1);
    CHECK(f.ctx.cdefYStrength[0] == 4);
    CHECK(f.ctx.cdefUvStrength[0] == 9);
    CHECK(f.ctx.cdefDamping == 3);
    CHECK(f.ctx.cdefDistDev == -12345); // untouched (the early return)
}

TEST_CASE("finishCdefSearch single-pair RDO + propagate + filter_map") {
    FinishFixture f;
    const std::uint64_t luma[2][4] = {{100, 200, 50, 300}, {100, 200, 50, 300}};
    const std::uint64_t chroma[2][4] = {{100, 20, 400, 10}, {100, 20, 400, 10}};
    f.setMse(0, luma[0], chroma[0]);
    f.setMse(1, luma[1], chroma[1]);
    l10_filters::cdef_driver::finishCdefSearch(f.ctx);

    // the RDO: nb=1 gives tot 120 (= 2*(50+10)); its cost beats nb=2 (the
    // second pair cannot improve, and 12 extra signalling bits + the
    // second pair cost more) -> nb_bits 0, nb 1
    CHECK(f.ctx.cdefBits == 0);
    CHECK(f.ctx.nbCdefStrengths == 1);
    // the winning pair is (lev0, lev1) = (2, 3) -> filter_map[2] = 12,
    // filter_map[3] = 13 (uv_from_y false)
    CHECK(f.ctx.cdefYStrength[0] == 12);
    CHECK(f.ctx.cdefUvStrength[0] == 13);
    // the damping rewrite
    CHECK(f.ctx.cdefDamping == 3);
    // the per-SB propagation: both fbs take gi 0 -> strength 0
    CHECK(f.miGrid[0].cdefStrength == 0);
    CHECK(f.miGrid[16].cdefStrength == 0);
    // sbIndex filled in raster order
    CHECK(f.sbIndex[0] == 0);
    CHECK(f.sbIndex[1] == 16);
    // cdef_dist_dev: zero_cost = RDCOST(1000, 12<<9, 400<<4) where the
    // rate is av1_cost_literal(12) = 12 << 9 = 6144:
    //   RPOT(6144*1000, 9) = 12000; 6400 << 7 = 819200 -> 831200
    // best cost = RDCOST(1000, 6144, 120*16 = 1920):
    //   RPOT(6144*1000, 9) = 12000; 1920 << 7 = 245760 -> 257760
    // cdef_dist_dev = 1000 - 257760000/831200 = 1000 - 310 = 690
    CHECK(f.ctx.cdefDistDev == 690);
}

TEST_CASE("finishCdefSearch two-pair RDO with opposite per-fb optima") {
    FinishFixture f;
    const std::uint64_t luma0[4] = {100, 100, 10, 100};
    const std::uint64_t chroma0[4] = {100, 100, 10, 100};
    const std::uint64_t luma1[4] = {100, 100, 100, 10};
    const std::uint64_t chroma1[4] = {100, 100, 100, 10};
    f.setMse(0, luma0, chroma0);
    f.setMse(1, luma1, chroma1);
    l10_filters::cdef_driver::finishCdefSearch(f.ctx);

    // nb=2 wins (the two fbs want different pairs; tot 40 beats the
    // single-pair 220)
    CHECK(f.ctx.cdefBits == 1);
    CHECK(f.ctx.nbCdefStrengths == 2);
    // pairs (2,2) and (3,3) -> remap: y/uv = {filter_map[2], filter_map[3]}
    CHECK(f.ctx.cdefYStrength[0] == 12);
    CHECK(f.ctx.cdefYStrength[1] == 13);
    CHECK(f.ctx.cdefUvStrength[0] == 12);
    CHECK(f.ctx.cdefUvStrength[1] == 13);
    // the per-SB best gi: fb0 -> gi 0 (pair (2,2)), fb1 -> gi 1 (pair (3,3))
    CHECK(f.miGrid[0].cdefStrength == 0);
    CHECK(f.miGrid[16].cdefStrength == 1);
}

TEST_CASE("finishCdefSearch zero_fs_cost_bias 8-bit in-place scaling") {
    FinishFixture f;
    const std::uint64_t luma0[4] = {8000, 8000, 8000, 8000};
    const std::uint64_t chroma0[4] = {1000, 1000, 1000, 1000};
    f.setMse(0, luma0, chroma0);
    f.ctx.zeroFsCostBias = 64;
    // the 8-bit branch: luma 8000 is in (10000... no: the 8-bit branch has
    // NO below-10000 adjustment - only >25000 (+2) and >10000 (+1). 8000
    // hits neither -> factor stays 64 -> (64*8000)>>6 = 8000 (no-op).
    l10_filters::cdef_driver::finishCdefSearch(f.ctx);
    CHECK(f.msePlane0[0][0] == 8000);
    CHECK(f.msePlane1[0][0] == 1000);

    // the 16-bit branch adjusts BELOW: <5000 -> min(bias-10, 64);
    // <10000 -> min(bias-5, 64). luma 8000 -> 59 -> (59*8000)>>6 = 7375;
    // chroma 1000 -> 54 -> (54*1000)>>6 = 843.
    FinishFixture g;
    g.setMse(0, luma0, chroma0);
    g.ctx.zeroFsCostBias = 64;
    g.ctx.is16bitPipeline = true;
    l10_filters::cdef_driver::finishCdefSearch(g.ctx);
    CHECK(g.msePlane0[0][0] == (59 * 8000) >> 6);
    CHECK(g.msePlane1[0][0] == (54 * 1000) >> 6);
}

TEST_CASE("finishCdefSearch skip_cdef_seg + 128-block gather skips") {
    FinishFixture f;
    // fb 1 is 128x64 at fbc 1 (odd) -> skipped by the bsize condition; fb 2
    // marked skip_cdef_seg
    f.miGrid[16].bsize = 14; // BLOCK_128X64
    f.skip[2] = 1;
    const std::uint64_t luma0[4] = {100, 200, 50, 300};
    const std::uint64_t chroma0[4] = {100, 20, 400, 10};
    f.setMse(0, luma0, chroma0);
    f.setMse(1, luma0, chroma0);
    l10_filters::cdef_driver::finishCdefSearch(f.ctx);
    // only fb 0 survived the gather: sbCount 1
    CHECK(f.sbIndex[0] == 0);
    CHECK(f.sbIndex[1] == -1);
    // the single-sb RDO with fb0's tables: nb=1 pair (2,3) tot 120
    CHECK(f.ctx.cdefYStrength[0] == 12);
    CHECK(f.ctx.cdefUvStrength[0] == 13);
    CHECK(f.miGrid[0].cdefStrength == 0);
    // fb1's mi cell untouched (propagate never ran for it)
    CHECK(f.miGrid[16].cdefStrength == -9);
}

// ---- S10: rest_process.c get_own_recon + copy_statistics_to_ref_obj_ect
namespace {
using l10_filters::cdef_driver::CdefPic;
using l10_filters::cdef_driver::CdefScsWalls;
using l10_filters::cdef_driver::RestHdr;
using l10_filters::cdef_driver::RestCmWalls;
using l10_filters::cdef_driver::RestPcsWalls;
using l10_filters::cdef_driver::RestRefStat;
using l10_filters::cdef_driver::RestUnitInfo;

CdefPic makeRestPic(std::uint8_t fill, std::uint16_t w, std::uint16_t h, std::uint16_t str) {
    CdefPic p;
    p.width = w;
    p.height = h;
    p.stride[0] = str;
    p.stride[1] = str / 2 + 8;
    p.stride[2] = str / 2 + 8;
    // sized for the 16-bit variant too (the row step doubles there)
    p.buf0.assign((h + 2) * str * 2 + 32, fill);
    p.buf1.assign((h + 2) * p.stride[1] * 2 + 32, fill ^ 0x3C);
    p.buf2.assign((h + 2) * p.stride[2] * 2 + 32, fill ^ 0xC3);
    p.buffer[0] = p.buf0.data() + str + 4;
    p.buffer[1] = p.buf1.data() + p.stride[1] + 2;
    p.buffer[2] = p.buf2.data() + p.stride[2] + 2;
    return p;
}

void fillRestPic(CdefPic& p, std::uint8_t y, std::uint8_t cb, std::uint8_t cr) {
    for (int r = 0; r < p.height; ++r)
        for (int c = 0; c < p.width; ++c) p.buffer[0][r * p.stride[0] + c] = y;
    for (int r = 0; r < p.height / 2; ++r)
        for (int c = 0; c < p.width / 2; ++c) {
            p.buffer[1][r * p.stride[1] + c] = cb;
            p.buffer[2][r * p.stride[2] + c] = cr;
        }
}
} // namespace

TEST_CASE("getOwnRecon no-boundary returns the input pic") {
    CdefPic recon = makeRestPic(0x11, 32, 16, 64);
    CdefPic org = makeRestPic(0xEE, 32, 16, 64);
    CdefScsWalls scs{false, 1, 1, false};
    CdefPic got = l10_filters::cdef_driver::getOwnRecon(scs, recon, org, false, false);
    CHECK(got.buffer[0] == recon.buffer[0]);
    // no copies happened: the org poison stays
    CHECK(org.buffer[0][0] == 0xEE);
}

TEST_CASE("getOwnRecon boundary mode copies luma + subsampled chroma") {
    CdefPic recon = makeRestPic(0x11, 32, 16, 64);
    fillRestPic(recon, 0x44, 0x88, 0xCC);
    CdefPic org = makeRestPic(0xEE, 32, 16, 64);
    CdefScsWalls scs{false, 1, 1, false};
    CdefPic got = l10_filters::cdef_driver::getOwnRecon(scs, recon, org, true, false);
    CHECK(got.buffer[0] == org.buffer[0]);
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 32; ++c) CHECK(org.buffer[0][r * 64 + c] == 0x44);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 16; ++c) {
            CHECK(org.buffer[1][r * org.stride[1] + c] == 0x88);
            CHECK(org.buffer[2][r * org.stride[2] + c] == 0xCC);
        }
    // beyond the copy widths: prefill (the chroma prefill is fill ^ 0x3C)
    CHECK(org.buffer[0][32] == 0xEE);
    CHECK(org.buffer[1][16] == 0xD2);
}

TEST_CASE("getOwnRecon 16-bit doubles the strides and widths") {
    CdefPic recon = makeRestPic(0x11, 32, 16, 64);
    CdefPic org = makeRestPic(0xEE, 32, 16, 64);
    CdefScsWalls scs{false, 1, 1, true};
    l10_filters::cdef_driver::getOwnRecon(scs, recon, org, true, true);
    // rec_width = 32 << 1 = 64 bytes; the luma rows step stride << 1 = 128
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 64; ++c) CHECK(org.buffer[0][r * 128 + c] == 0x11);
    CHECK(org.buffer[0][64] == 0xEE);
}

TEST_CASE("copyStatisticsToRefObjEct field copies + sb loop + wn walk") {
    RestHdr hdr;
    hdr.filterLevel[0] = 11;
    hdr.filterLevel[1] = 22;
    hdr.filterLevelU = 33;
    hdr.filterLevelV = 44;
    hdr.useRefFrameMvs = true;
    hdr.allowIntrabc = false;
    hdr.frameType = 3;
    for (int i = 0; i < l10_filters::cdef_driver::kCdefMaxStrengths; ++i) {
        hdr.cdefYStrength[i] = static_cast<std::uint8_t>(50 + i);
        hdr.cdefUvStrength[i] = static_cast<std::uint8_t>(70 + i);
    }
    RestCmWalls cmW{true, true, false};
    std::uint8_t sbIntra[3] = {1, 2, 3};
    std::uint8_t sbSkip[3] = {4, 5, 6};
    std::uint8_t sbMvp[3] = {7, 8, 9};
    std::uint32_t meDist[3] = {10, 20, 30};
    std::uint32_t meVar[3] = {40, 50, 60};
    std::uint8_t sbMin[3] = {70, 80, 90};
    std::uint8_t sbMax[3] = {91, 92, 93};
    std::uint8_t objIntra[3] = {0xEE, 0xEE, 0xEE};
    std::uint8_t objSkip[3] = {0xEE, 0xEE, 0xEE};
    std::uint8_t objMvp[3] = {0xEE, 0xEE, 0xEE};
    std::uint32_t objMeDist[3] = {0xEEEEEEEE, 0xEEEEEEEE, 0xEEEEEEEE};
    std::uint32_t objMeVar[3] = {0xEEEEEEEE, 0xEEEEEEEE, 0xEEEEEEEE};
    std::uint8_t objMin[3] = {0xEE, 0xEE, 0xEE};
    std::uint8_t objMax[3] = {0xEE, 0xEE, 0xEE};
    RestPcsWalls pcs{};
    pcs.intraCodedArea = 257; // truncates to uint8 = 1
    pcs.skipCodedArea = 512;  // 0
    pcs.hpCodedArea = 257;    // 1
    pcs.temporalLayerIndex = 5;
    pcs.b64TotalCount = 3;
    pcs.sliceType = 2;
    pcs.dlfDistDev = -7;
    pcs.cdefDistDev = 99;
    pcs.nbCdefStrengths = 2;
    pcs.enableRestoration = true;
    pcs.sbIntra = sbIntra;
    pcs.sbSkip = sbSkip;
    pcs.sb64x64Mvp = sbMvp;
    pcs.me64x64Distortion = meDist;
    pcs.me8x8CostVariance = meVar;
    pcs.sbMinSqSize = sbMin;
    pcs.sbMaxSqSize = sbMax;
    pcs.sceneChangeFlag = true;
    pcs.isNotScaled = true;
    pcs.curOrderHint = 1234;
    for (int i = 0; i < 7; ++i) pcs.refOrderHint[i] = 100 + i;
    for (int p = 0; p < 3; ++p) {
        pcs.frameRestorationType[p] = l10_filters::restoration::RESTORE_NONE;
        pcs.unitsPerTile[p] = 2;
    }
    RestUnitInfo pcsUnits[3][2];
    for (int p = 0; p < 3; ++p)
        for (int u = 0; u < 2; ++u) {
            pcsUnits[p][u].restorationType = l10_filters::restoration::RESTORE_WIENER;
            pcsUnits[p][u].wienerInfo.hfilter[0] = static_cast<std::int16_t>(p * 10 + u);
        }
    pcs.unitInfo[0] = pcsUnits[0];
    pcs.unitInfo[1] = pcsUnits[1];
    pcs.unitInfo[2] = pcsUnits[2];

    RestUnitInfo objUnits[3][2];
    for (int p = 0; p < 3; ++p)
        for (int u = 0; u < 2; ++u) objUnits[p][u].restorationType = l10_filters::restoration::RESTORE_SGRPROJ;
    RestRefStat obj{};
    obj.sbIntra = objIntra;
    obj.sbSkip = objSkip;
    obj.sb64x64Mvp = objMvp;
    obj.sbMe64x64Dist = objMeDist;
    obj.sbMe8x8CostVar = objMeVar;
    obj.sbMinSqSize = objMin;
    obj.sbMaxSqSize = objMax;
    for (int p = 0; p < 3; ++p) obj.unitInfo[p] = objUnits[p];

    l10_filters::cdef_driver::copyStatisticsToRefObjEct(hdr, cmW, pcs, obj);
    CHECK(obj.intraCodedArea == 1);
    CHECK(obj.skipCodedArea == 0);
    CHECK(obj.hpCodedArea == 1);
    CHECK(obj.isMfmvUsed == 1);
    CHECK(obj.filterLevel[0] == 11);
    CHECK(obj.filterLevel[1] == 22);
    CHECK(obj.filterLevelU == 33);
    CHECK(obj.filterLevelV == 44);
    CHECK(obj.dlfDistDev == -7);
    CHECK(obj.cdefDistDev == 99);
    CHECK(obj.refCdefStrengthsNum == 2);
    CHECK(obj.refCdefStrengths[0][0] == 50);
    CHECK(obj.refCdefStrengths[1][1] == 71);
    // the strengths beyond nb stay untouched (the obj starts zeroed)
    CHECK(obj.refCdefStrengths[0][2] == 0);
    for (int i = 0; i < 3; ++i) {
        CHECK(obj.sbIntra[i] == sbIntra[i]);
        CHECK(obj.sbSkip[i] == sbSkip[i]);
        CHECK(obj.sb64x64Mvp[i] == sbMvp[i]);
        CHECK(obj.sbMe64x64Dist[i] == meDist[i]);
        CHECK(obj.sbMe8x8CostVar[i] == meVar[i]);
        CHECK(obj.sbMinSqSize[i] == sbMin[i]);
        CHECK(obj.sbMaxSqSize[i] == sbMax[i]);
    }
    CHECK(obj.tmpLayerIdx == 5);
    CHECK(obj.isSceneChange == true);
    // the mfmv gate: mfmv_enabled false + is_not_scaled true -> NOT copied
    CHECK(obj.frameType == 0);
    CHECK(obj.orderHint == 0);

    // the wn walk: all planes valid (rest-type NONE but slice != I and
    // enable_restoration && !intrabc) -> the wiener infos forwarded
    for (int p = 0; p < 3; ++p)
        for (int u = 0; u < 2; ++u) {
            CHECK(obj.unitInfo[p][u].restorationType == l10_filters::restoration::RESTORE_WIENER);
            CHECK(obj.unitInfo[p][u].wienerInfo.hfilter[0] == static_cast<std::int16_t>(p * 10 + u));
        }
}

TEST_CASE("copyStatisticsToRefObjEct mfmv gate + wn unit invalidation") {
    RestHdr hdr;
    hdr.allowIntrabc = true; // the intrabc gate kills the wn validity
    hdr.frameType = 7;
    RestCmWalls cmW{true, true, true}; // mfmv enabled
    std::uint8_t dummy[2] = {0, 0};
    std::uint32_t dummy32[2] = {0, 0};
    RestPcsWalls pcs{};
    pcs.b64TotalCount = 2;
    pcs.sliceType = 2;
    pcs.enableRestoration = true;
    pcs.sbIntra = dummy;
    pcs.sbSkip = dummy;
    pcs.sb64x64Mvp = dummy;
    pcs.me64x64Distortion = dummy32;
    pcs.me8x8CostVariance = dummy32;
    pcs.sbMinSqSize = dummy;
    pcs.sbMaxSqSize = dummy;
    pcs.isNotScaled = true;
    pcs.curOrderHint = 777;
    for (int i = 0; i < 7; ++i) pcs.refOrderHint[i] = 200 + i;
    for (int p = 0; p < 3; ++p) {
        pcs.frameRestorationType[p] = l10_filters::restoration::RESTORE_NONE;
        pcs.unitsPerTile[p] = 1;
    }
    RestUnitInfo pcsUnits[3];
    for (int p = 0; p < 3; ++p) {
        pcsUnits[p].restorationType = l10_filters::restoration::RESTORE_WIENER;
        pcsUnits[p].wienerInfo.vfilter[0] = 55;
    }
    for (int p = 0; p < 3; ++p) pcs.unitInfo[p] = &pcsUnits[p];
    RestUnitInfo objUnits[3];
    for (int p = 0; p < 3; ++p) objUnits[p].restorationType = l10_filters::restoration::RESTORE_SWITCHABLE;
    RestRefStat obj{};
    obj.sbIntra = dummy;
    obj.sbSkip = dummy;
    obj.sb64x64Mvp = dummy;
    obj.sbMe64x64Dist = dummy32;
    obj.sbMe8x8CostVar = dummy32;
    obj.sbMinSqSize = dummy;
    obj.sbMaxSqSize = dummy;
    for (int p = 0; p < 3; ++p) obj.unitInfo[p] = &objUnits[p];

    l10_filters::cdef_driver::copyStatisticsToRefObjEct(hdr, cmW, pcs, obj);
    // the mfmv gate: enabled -> the order-hint block copied
    CHECK(obj.frameType == 7);
    CHECK(obj.orderHint == 777);
    CHECK(obj.refOrderHint[6] == 206);
    // the wn walk: intrabc -> the units forced RESTORE_NONE
    for (int p = 0; p < 3; ++p)
        CHECK(obj.unitInfo[p][0].restorationType == l10_filters::restoration::RESTORE_NONE);
}

// ---- S11: svt_aom_rest_kernel_iter -----------------------------------------
namespace {
using l10_filters::cdef_driver::RestKernelWalls;
using l10_filters::cdef_driver::RestUnitInfo;

struct KernelCounters {
    int segSearchCalls = 0;
    int finishSearchCalls = 0;
    int lrFilterCalls = 0;
    int psnrCalls = 0;
    std::vector<bool> psnrFreeMem;
    int ssimCalls = 0;
    int reconOutCalls = 0;
    int padRefCalls = 0;
    int convertCalls = 0;
    int demuxCalls = 0;
    std::vector<std::pair<int, int>> restPosts;
};

KernelCounters gKc;
void kSegSearch(std::int32_t*, const CdefPic&, const CdefPic&, const CdefPic&, void*, std::uint32_t) {
    ++gKc.segSearchCalls;
}
void kFinish(void*) { ++gKc.finishSearchCalls; }
void kLrFilter(std::int32_t*, void*, void*, std::int32_t) { ++gKc.lrFilterCalls; }
int kPsnr(void*, void*, bool freeMem) {
    ++gKc.psnrCalls;
    gKc.psnrFreeMem.push_back(freeMem);
    return 0;
}
int kSsim(void*, void*, bool) {
    ++gKc.ssimCalls;
    return 0;
}
void kReconOut(void*, void*) { ++gKc.reconOutCalls; }
void kPadRef(void*, void*) { ++gKc.padRefCalls; }
void kConvert(const std::uint16_t*, std::int32_t, std::uint8_t*, std::int32_t, std::int32_t, std::int32_t) {
    ++gKc.convertCalls;
}
void kPostRest(void*, int tr, int tc) { gKc.restPosts.emplace_back(tr, tc); }
void kDemux(void*) { ++gKc.demuxCalls; }

RestKernelWalls makeKernelWalls(int totalSegs, int tileCols, int tileRows) {
    static CdefPic reconPic = makeRestPic(0x11, 32, 16, 64);
    static CdefPic inputPic = makeRestPic(0x22, 32, 16, 64);
    static CdefPic scaledPic = makeRestPic(0x33, 32, 16, 64);
    static CdefPic trialRst = makeRestPic(0x44, 32, 16, 64);
    static CdefPic orgRec = makeRestPic(0x55, 32, 16, 64);
    RestKernelWalls w{};
    w.rstTmpbuf = nullptr;
    w.reconPic = &reconPic;
    w.inputPic = &inputPic;
    w.scaledInputPic = &scaledPic;
    w.trialFrameRst = &trialRst;
    w.orgRecFrame = &orgRec;
    w.totSegSearchedRest = 0;
    w.restSegmentsTotalCount = totalSegs;
    w.segmentIndex = 0;
    w.enableRestoration = true;
    w.allowIntrabc = false;
    w.sliceType = 2;
    w.useBoundariesInRestSearch = false;
    w.is16bit = false;
    w.conv16To8Gate = false;
    w.wnFilterEnabled = false;
    w.wnUsePrevFrameCoeffs = false;
    w.isRef = false;
    w.reconEnabled = false;
    w.statReport = false;
    w.superresRecode = false;
    w.computePsnr = false;
    w.computeSsim = false;
    w.alignedWidth = 64;
    w.alignedHeight = 64;
    w.tileCols = tileCols;
    w.tileRows = tileRows;
    w.refStat = nullptr;
    w.restorationSegSearch = kSegSearch;
    w.restFinishSearch = kFinish;
    w.lrFilterFrame = kLrFilter;
    w.psnrCalculations = kPsnr;
    w.ssimCalculations = kSsim;
    w.reconOutput = kReconOut;
    w.padRefAndSetFlags = kPadRef;
    w.convert16To8 = kConvert;
    w.postRestResults = kPostRest;
    w.postPicDemux = kDemux;
    return w;
}
} // namespace

TEST_CASE("restKernelIter counts segments and completes on the last one") {
    gKc = KernelCounters{};
    RestKernelWalls w = makeKernelWalls(3, 2, 2);
    // segment 1: no completion
    l10_filters::cdef_driver::restKernelIter(w);
    CHECK(w.totSegSearchedRest == 1);
    CHECK(gKc.segSearchCalls == 1);
    CHECK(gKc.finishSearchCalls == 0);
    CHECK(gKc.restPosts.size() == 0);
    // segment 2: still no completion
    l10_filters::cdef_driver::restKernelIter(w);
    CHECK(w.totSegSearchedRest == 2);
    // segment 3: completion -> finish + the 2x2 tile posts
    l10_filters::cdef_driver::restKernelIter(w);
    CHECK(w.totSegSearchedRest == 3);
    CHECK(gKc.finishSearchCalls == 1);
    CHECK(gKc.restPosts.size() == 4);
    CHECK(gKc.restPosts[0] == std::make_pair(0, 0));
    CHECK(gKc.restPosts[3] == std::make_pair(1, 1));
    // the is_lr branch ran for each segment (the search)
    CHECK(gKc.segSearchCalls == 3);

    // an over-run call must NOT re-fire the completion (the counter is
    // ==, not >=)
    l10_filters::cdef_driver::restKernelIter(w);
    CHECK(w.totSegSearchedRest == 4);
    CHECK(gKc.finishSearchCalls == 1);
    CHECK(gKc.restPosts.size() == 4);
}

TEST_CASE("restKernelIter non-lr defaults the rst types + normalizes stats") {
    gKc = KernelCounters{};
    RestKernelWalls w = makeKernelWalls(1, 1, 1);
    w.enableRestoration = false;
    w.frameRestorationType[0] = l10_filters::restoration::RESTORE_WIENER;
    w.frameRestorationType[1] = l10_filters::restoration::RESTORE_SGRPROJ;
    w.frameRestorationType[2] = l10_filters::restoration::RESTORE_SWITCHABLE;
    // the non-I-slice normalization: intra 4096 -> 100*4096/4096 = 100
    w.intraCodedArea = 4096;
    w.skipCodedArea = 2048;
    w.hpCodedArea = 1024;
    w.avgCntZeromv = 512;
    l10_filters::cdef_driver::restKernelIter(w);
    // the rst types forced to RESTORE_NONE
    CHECK(w.frameRestorationType[0] == l10_filters::restoration::RESTORE_NONE);
    CHECK(w.frameRestorationType[1] == l10_filters::restoration::RESTORE_NONE);
    CHECK(w.frameRestorationType[2] == l10_filters::restoration::RESTORE_NONE);
    // 100*x/4096 with C truncation: 2048 -> 50, 1024 -> 25, 512 -> 12
    CHECK(w.intraCodedArea == 100);
    CHECK(w.skipCodedArea == 50);
    CHECK(w.hpCodedArea == 25);
    CHECK(w.avgCntZeromv == 12);
    // no lr calls, no psnr/ssim (compute_psnr off)
    CHECK(gKc.segSearchCalls == 0);
    CHECK(gKc.finishSearchCalls == 0);
    CHECK(gKc.psnrCalls == 0);
    CHECK(gKc.ssimCalls == 0);
}

TEST_CASE("restKernelIter lr gate + the psnr/ssim dispatch") {
    gKc = KernelCounters{};
    RestKernelWalls w = makeKernelWalls(1, 1, 1);
    w.frameRestorationType[0] = l10_filters::restoration::RESTORE_WIENER;
    w.reconEnabled = true; // the lr filter gate needs is_ref/recon/stat
    w.computePsnr = true;
    w.computeSsim = true;
    l10_filters::cdef_driver::restKernelIter(w);
    // the rst types non-NONE + the recon gate -> the filter frame ran
    CHECK(gKc.lrFilterCalls == 1);
    CHECK(gKc.finishSearchCalls == 1);
    // the psnr/free-mem pattern: psnr(!compute_ssim = false) then ssim(true)
    CHECK(gKc.psnrCalls == 1);
    CHECK(gKc.psnrFreeMem[0] == false);
    CHECK(gKc.ssimCalls == 1);
}

TEST_CASE("restKernelIter superres recode path + the recon gates") {
    gKc = KernelCounters{};
    RestKernelWalls w = makeKernelWalls(1, 1, 1);
    w.superresRecode = true;
    w.reconEnabled = true;
    w.isRef = true;
    l10_filters::cdef_driver::restKernelIter(w);
    // superres recode: psnr(false) ONLY (no ssim, no recon, no demux...)
    // wait - the reference runs the demux/recon in the !superres branch
    CHECK(gKc.psnrCalls == 1);
    CHECK(gKc.psnrFreeMem[0] == false);
    CHECK(gKc.ssimCalls == 0);
    CHECK(gKc.reconOutCalls == 0);
    CHECK(gKc.demuxCalls == 0);
    // the pad runs for is_ref BEFORE the psnr block (the reference's own
    // ordering), superres or not
    CHECK(gKc.padRefCalls == 1);
}

TEST_CASE("restKernelIter non-ref 16-to-8 convert + recon output + demux") {
    gKc = KernelCounters{};
    RestKernelWalls w = makeKernelWalls(1, 1, 1);
    w.reconEnabled = true;
    w.isRef = false;
    w.computePsnr = true;
    w.conv16To8Gate = true;
    l10_filters::cdef_driver::restKernelIter(w);
    CHECK(gKc.convertCalls == 3); // Y + U + V
    CHECK(gKc.psnrCalls == 1);
    CHECK(gKc.psnrFreeMem[0] == true); // !compute_ssim
    CHECK(gKc.reconOutCalls == 1);
    CHECK(gKc.demuxCalls == 0); // not ref
    CHECK(gKc.padRefCalls == 0);
}

TEST_CASE("restKernelIter I-slice zero intra area + ref demux post") {
    gKc = KernelCounters{};
    RestKernelWalls w = makeKernelWalls(1, 1, 1);
    w.sliceType = 0; // I_SLICE
    w.intraCodedArea = 4096;
    w.isRef = true;
    w.reconEnabled = false;
    l10_filters::cdef_driver::restKernelIter(w);
    CHECK(w.intraCodedArea == 0); // the I_SLICE zeroing
    CHECK(gKc.padRefCalls == 1);
    CHECK(gKc.demuxCalls == 1);
    CHECK(gKc.reconOutCalls == 0); // recon disabled
}

TEST_CASE("restKernelIter wn prev-frame unit restore") {
    gKc = KernelCounters{};
    RestKernelWalls w = makeKernelWalls(1, 1, 1);
    w.sliceType = 2; // not I_SLICE
    w.wnFilterEnabled = true;
    w.wnUsePrevFrameCoeffs = true;
    RestUnitInfo refUnits[3];
    for (int p = 0; p < 3; ++p) {
        refUnits[p].restorationType = l10_filters::restoration::RESTORE_WIENER;
        refUnits[p].wienerInfo.vfilter[0] = static_cast<std::int16_t>(100 + p);
    }
    for (int p = 0; p < 3; ++p) {
        w.refUnitInfo[p] = &refUnits[p];
        w.unitsPerTile[p] = 1;
    }
    RestUnitInfo pcsUnits[3];
    for (int p = 0; p < 3; ++p) {
        pcsUnits[p].restorationType = l10_filters::restoration::RESTORE_NONE;
        w.unitInfo[p] = &pcsUnits[p];
    }
    l10_filters::cdef_driver::restKernelIter(w);
    for (int p = 0; p < 3; ++p) {
        CHECK(w.unitInfo[p][0].restorationType == l10_filters::restoration::RESTORE_WIENER);
        CHECK(w.unitInfo[p][0].wienerInfo.vfilter[0] == static_cast<std::int16_t>(100 + p));
    }
}

// ---- S12: svt_av1_superres_upscale_frame -----------------------------------
TEST_CASE("superresUpscaleFrame copies the recon to temp + upscales back") {
    CdefScsWalls scs{false, 1, 1, false};
    CdefPic recon = makeRestPic(0x11, 32, 16, 64);
    fillRestPic(recon, 0x66, 0x77, 0x88);
    // the alloc geometry the copyReconEnc pointer arithmetic needs
    recon.border = 32;
    recon.lumaSize = 4096;
    recon.chromaSize = 1024;
    CdefPic temp;
    std::vector<std::uint8_t> tempAlloc(8192, 0xAB);
    // the resize wall: record the per-plane calls, write a marker into the
    // recon (the "upscaled" result)
    struct UpsCalls {
        int n = 0;
        std::vector<int> planes;
    };
    static UpsCalls ups;
    ups = UpsCalls{};
    auto upscale = +[](const std::uint8_t* src, std::int32_t srcStride, std::uint8_t* dst, std::int32_t dstStride,
        std::int32_t height, std::int32_t subX, int bitDepth, bool is16bit) {
        (void)src;
        (void)srcStride;
        (void)dstStride;
        (void)height;
        (void)bitDepth;
        (void)is16bit;
        ++ups.n;
        ups.planes.push_back(subX);
        dst[0] = 0xC7; // the marker write
    };
    l10_filters::cdef_driver::superresUpscaleFrame(scs, recon, temp, 3, tempAlloc.data(), upscale, 8);
    // three plane calls with the 4:2:0 subsampling pattern
    CHECK(ups.n == 3);
    CHECK(ups.planes[0] == 0);
    CHECK(ups.planes[1] == 1);
    CHECK(ups.planes[2] == 1);
    // the temp got the recon copies
    CHECK(temp.width == 32);
    CHECK(temp.height == 16);
    CHECK(temp.buffer[0][0] == 0x66);
    CHECK(temp.buffer[1][0] == 0x77);
    // the recon dst received the upscale marker through the dst pointer
    CHECK(recon.buffer[0][0] == 0xC7);
    CHECK(recon.buffer[1][0] == 0xC7);
    CHECK(recon.buffer[2][0] == 0xC7);
}
