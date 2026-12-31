// P5 CDEF-1: the CDEF-application glue implementation. See cdef_apply.h for
// the contract. The l10 surface (pickCdefFromQp, cdefFrame, CdefFrameCtx) is
// the 1:1 port of enc_cdef.c:823-873 and :300-697; the scratch / padded-recon
// layout mirrors the oracle-tested l10 FrameFixture (test_cdef_driver.cpp
// :777-915: kBorder 3, linebuf 3*lumaStride u16, colbuf (256|128)+6 *8 u16,
// src16/src8 kCdefInbufSize).
#include "cdef_apply.h"
#include "deblock_apply.h"

#include <cdef_driver.h>

#include <rc_arith.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <vector>

namespace pipeline {

int cdefDampingForQp(int qindex) { return 3 + (qindex >> 6); }

namespace {

// AcQuantQtxFn adapter: l15's acQuantQtx returns int16; the l10 seam
// (cdef_driver.h:46) wants int32.
std::int32_t acQuantQtxImpl(std::int32_t qIndex, std::int32_t dcOrAc, std::int32_t bitDepth) {
    return l15_rc::acQuantQtx(qIndex, dcOrAc, bitDepth);
}

// Mark the 16x16 mi cells of every skipped 64x64 block as skip so
// computeCdefList drops those 8x8 units exactly as the decoder does
// (AV1 CDEF excludes units whose four mi cells are all skip). blockSkip is in
// tile order: fbr * nhfb + fbc.
void markSkippedBlocks(std::vector<l10_filters::cdef_driver::CdefMb>& miGrid, int miRows, int miCols,
                       int nhfb, int nvfb, const std::uint8_t* blockSkip) {
    if (blockSkip == nullptr) return;
    constexpr int kMiTile = 16;
    for (int fbr = 0; fbr < nvfb; ++fbr) {
        for (int fbc = 0; fbc < nhfb; ++fbc) {
            if (!blockSkip[static_cast<std::size_t>(fbr) * nhfb + fbc]) continue;
            const int r1 = std::min(miRows, (fbr + 1) * kMiTile);
            const int c1 = std::min(miCols, (fbc + 1) * kMiTile);
            for (int mr = fbr * kMiTile; mr < r1; ++mr)
                for (int mc = fbc * kMiTile; mc < c1; ++mc)
                    miGrid[static_cast<std::size_t>(mr) * miCols + mc].skip = true;
        }
    }
}

}  // namespace

bool applyCdefToRecon8(std::uint8_t* y, std::uint8_t* u, std::uint8_t* v, int width, int height,
                       int yStride, int cStride, int qindex, std::int32_t strengthOut[2],
                       bool monochrome, bool chroma444, bool chroma422, bool isKeyFrame,
                       const std::uint8_t* blockSkip) {
    if (y == nullptr || strengthOut == nullptr) return false;
    if (!monochrome && (u == nullptr || v == nullptr)) return false;
    if (width <= 0 || height <= 0 || (width & 3) || (height & 3)) return false;
    const int cw = chroma444 ? width : width / 2;
    const int chh = (chroma444 || chroma422) ? height : height / 2;
    if (yStride < width || cStride < cw) return false;

    // The reference strength pick: the use_qp_strength path (enc_mode_config.c
    // case 10). q = acQuantQtx(qindex, 0, 8); the branch follows frame_type
    // (enc_cdef.c:835): KEY_FRAME/INTRA_ONLY -> intra formulas, P -> inter.
    l10_filters::cdef_driver::PickQpParams pq{};
    pq.baseQIdx = qindex;
    pq.bitDepth = 8;
    pq.isKeyFrame = isKeyFrame;
    pq.intraOnly = isKeyFrame;
    pq.isScreenContent = false;
    pq.acQuantQtx = &acQuantQtxImpl;
    std::int32_t predY = 0;
    std::int32_t predUv = 0;
    l10_filters::cdef_driver::pickCdefFromQp(pq, &predY, &predUv);
    strengthOut[0] = predY;
    strengthOut[1] = predUv;

    const int miCols = width / 4;
    const int miRows = height / 4;
    const int nhfb = (width + 63) / 64;
    const int nvfb = (height + 63) / 64;
    const int fbCount = nhfb * nvfb;
    const int lumaStride = width + 16;      // the fixture's stride padding
    const int chromaStride = cw + 16;
    const int border = 3;                   // kBorder (CDEF_VBORDER top/bottom)

    // Padded recon: the CDEF top halo reads rows -1..-3 above the content
    // origin (enc_cdef.c:226-232); content sits at +border*stride.
    std::vector<std::uint8_t> padY(static_cast<std::size_t>(height + 2 * border) * lumaStride, 0);
    std::vector<std::uint8_t> padU(static_cast<std::size_t>(chh + 2 * border) * chromaStride, 0);
    std::vector<std::uint8_t> padV(padU.size(), 0);
    for (int r = 0; r < height; ++r)
        std::memcpy(&padY[static_cast<std::size_t>(r + border) * lumaStride], &y[static_cast<std::size_t>(r) * yStride],
                    static_cast<std::size_t>(width));
    if (!monochrome) {
        for (int r = 0; r < chh; ++r) {
            std::memcpy(&padU[static_cast<std::size_t>(r + border) * chromaStride],
                        &u[static_cast<std::size_t>(r) * cStride], static_cast<std::size_t>(cw));
            std::memcpy(&padV[static_cast<std::size_t>(r + border) * chromaStride],
                        &v[static_cast<std::size_t>(r) * cStride], static_cast<std::size_t>(cw));
        }
    }

    // mi-grid: the forced keyframe partition tree's per-MI block size (64x64
    // roots plus 16x16 partial-edge leaves; for 64-aligned frames this is the
    // uniform BLOCK_64X64 grid). cdefStrength 0 (nb=1 -> the driver does not
    // read it), skip=false.
    std::vector<int> bsize;
    keyframeTreeMiBsize(width, height, bsize);
    std::vector<l10_filters::cdef_driver::CdefMb> miGrid(static_cast<std::size_t>(miRows) * miCols);
    for (std::size_t i = 0; i < miGrid.size(); ++i) {
        miGrid[i].bsize = bsize[i];
        miGrid[i].cdefStrength = 0;
    }
    markSkippedBlocks(miGrid, miRows, miCols, nhfb, nvfb, blockSkip);

    // Scratch at the oracle-tested fixture sizes (test_cdef_driver.cpp
    // FrameFixture :801-838), scaled by the fb count.
    const std::size_t rowCdefBytes = static_cast<std::size_t>(std::max(64, (nhfb + 2) * 2));
    std::vector<std::uint8_t> rowCdef(rowCdefBytes, 0);
    std::vector<std::vector<std::uint16_t>> linebuf(3, std::vector<std::uint16_t>(3 * lumaStride, 0));
    std::vector<std::uint16_t> colbuf0(static_cast<std::size_t>((256 + 6) * 8), 0);
    std::vector<std::uint16_t> colbufU(static_cast<std::size_t>((128 + 6) * 8), 0);
    std::vector<std::uint16_t> colbufV(colbufU.size(), 0);
    std::vector<std::uint16_t> src16(l10_filters::cdef_driver::kCdefInbufSize, 0);
    std::vector<std::uint8_t> src8(l10_filters::cdef_driver::kCdefInbufSize, 0);
    std::vector<l10_filters::cdef_driver::CdefFbEntry> fbList(fbCount);
    std::vector<l10_filters::cdef_driver::CdefDirData> dirData(fbCount);
    for (auto& e : fbList) e.cdefCount = -1;

    l10_filters::cdef_driver::CdefFrameCtx ctx{};
    ctx.miGrid = miGrid.data();
    ctx.miStride = miCols;
    ctx.miRows = miRows;
    ctx.miCols = miCols;
    ctx.cdefDamping = cdefDampingForQp(qindex);  // CDEF_DAMPING_FROM_QP (enc_cdef.c:895)
    ctx.nbCdefStrengths = 1;
    ctx.useReferenceCdefFs = false;
    ctx.useQpStrength = true;  // the QP-strength path: dirinit false -> the
                               // direction is derived from the recon
    ctx.sbSize = 64;
    ctx.encoderBitDepth = 8;
    ctx.is16bit = false;
    ctx.numPlanes = 3;
    if (monochrome) ctx.numPlanes = 1;
    ctx.chromaSubsamplingX = chroma444 ? 0 : 1;
    ctx.chromaSubsamplingY = (chroma444 || chroma422) ? 0 : 1;
    ctx.reconBuf[0] = padY.data() + border * lumaStride;
    ctx.reconBuf[1] = padU.data() + border * chromaStride;
    ctx.reconBuf[2] = padV.data() + border * chromaStride;
    ctx.reconStride[0] = static_cast<std::uint32_t>(lumaStride);
    ctx.reconStride[1] = ctx.reconStride[2] = static_cast<std::uint32_t>(chromaStride);
    ctx.rowCdef = rowCdef.data();
    ctx.linebuf[0] = linebuf[0].data();
    ctx.linebuf[1] = linebuf[1].data();
    ctx.linebuf[2] = linebuf[2].data();
    ctx.colbuf[0] = colbuf0.data();
    ctx.colbuf[1] = colbufU.data();
    ctx.colbuf[2] = colbufV.data();
    ctx.cdefFbList = fbList.data();
    ctx.cdefDirData = dirData.data();
    ctx.src16 = src16.data();
    ctx.src8 = src8.data();
    ctx.cdefYStrength[0] = static_cast<std::uint8_t>(predY);
    ctx.cdefUvStrength[0] = static_cast<std::uint8_t>(predUv);

    l10_filters::cdef_driver::cdefFrame(ctx);

    // Copy the filtered content region back.
    for (int r = 0; r < height; ++r)
        std::memcpy(&y[static_cast<std::size_t>(r) * yStride],
                    &padY[static_cast<std::size_t>(r + border) * lumaStride], static_cast<std::size_t>(width));
    if (!monochrome) {
        for (int r = 0; r < chh; ++r) {
            std::memcpy(&u[static_cast<std::size_t>(r) * cStride],
                        &padU[static_cast<std::size_t>(r + border) * chromaStride], static_cast<std::size_t>(cw));
            std::memcpy(&v[static_cast<std::size_t>(r) * cStride],
                        &padV[static_cast<std::size_t>(r + border) * chromaStride], static_cast<std::size_t>(cw));
        }
    }
    return true;
}

bool applyCdefToRecon10(std::uint16_t* y, std::uint16_t* u, std::uint16_t* v, int width,
                        int height, int yStride, int cStride, int qindex,
                        std::int32_t strengthOut[2], bool monochrome, bool chroma444,
                        bool chroma422, int bitDepth, bool isKeyFrame,
                        const std::uint8_t* blockSkip) {
    if (y == nullptr || strengthOut == nullptr) return false;
    if (!monochrome && (u == nullptr || v == nullptr)) return false;
    if (width <= 0 || height <= 0 || (width & 3) || (height & 3)) return false;
    const int cw = chroma444 ? width : width / 2;
    const int chh = (chroma444 || chroma422) ? height : height / 2;
    if (yStride < width || cStride < cw) return false;

    l10_filters::cdef_driver::PickQpParams pq{};
    pq.baseQIdx = qindex;
    pq.bitDepth = bitDepth;
    pq.isKeyFrame = isKeyFrame;
    pq.intraOnly = isKeyFrame;
    pq.isScreenContent = false;
    pq.acQuantQtx = &acQuantQtxImpl;
    std::int32_t predY = 0;
    std::int32_t predUv = 0;
    l10_filters::cdef_driver::pickCdefFromQp(pq, &predY, &predUv);
    strengthOut[0] = predY;
    strengthOut[1] = predUv;

    const int miCols = width / 4;
    const int miRows = height / 4;
    const int nhfb = (width + 63) / 64;
    const int nvfb = (height + 63) / 64;
    const int fbCount = nhfb * nvfb;
    const int lumaStride = width + 16;
    const int chromaStride = cw + 16;
    const int border = 3;

    std::vector<std::uint16_t> padY(static_cast<std::size_t>(height + 2 * border) * lumaStride, 0);
    std::vector<std::uint16_t> padU(static_cast<std::size_t>(chh + 2 * border) * chromaStride, 0);
    std::vector<std::uint16_t> padV(padU.size(), 0);
    for (int r = 0; r < height; ++r)
        for (int c = 0; c < width; ++c)
            padY[static_cast<std::size_t>(r + border) * lumaStride + c] =
                y[static_cast<std::size_t>(r) * yStride + c];
    if (!monochrome) {
        for (int r = 0; r < chh; ++r)
            for (int c = 0; c < cw; ++c) {
                padU[static_cast<std::size_t>(r + border) * chromaStride + c] =
                    u[static_cast<std::size_t>(r) * cStride + c];
                padV[static_cast<std::size_t>(r + border) * chromaStride + c] =
                    v[static_cast<std::size_t>(r) * cStride + c];
            }
    }

    std::vector<int> bsize;
    keyframeTreeMiBsize(width, height, bsize);
    std::vector<l10_filters::cdef_driver::CdefMb> miGrid(static_cast<std::size_t>(miRows) * miCols);
    for (std::size_t i = 0; i < miGrid.size(); ++i) {
        miGrid[i].bsize = bsize[i];
        miGrid[i].cdefStrength = 0;
    }
    markSkippedBlocks(miGrid, miRows, miCols, nhfb, nvfb, blockSkip);

    const std::size_t rowCdefBytes = static_cast<std::size_t>(std::max(64, (nhfb + 2) * 2));
    std::vector<std::uint8_t> rowCdef(rowCdefBytes, 0);
    std::vector<std::vector<std::uint16_t>> linebuf(3, std::vector<std::uint16_t>(3 * lumaStride, 0));
    std::vector<std::uint16_t> colbuf0(static_cast<std::size_t>((256 + 6) * 8), 0);
    std::vector<std::uint16_t> colbufU(static_cast<std::size_t>((128 + 6) * 8), 0);
    std::vector<std::uint16_t> colbufV(colbufU.size(), 0);
    std::vector<std::uint16_t> src16(l10_filters::cdef_driver::kCdefInbufSize, 0);
    std::vector<std::uint8_t> src8(l10_filters::cdef_driver::kCdefInbufSize, 0);
    std::vector<l10_filters::cdef_driver::CdefFbEntry> fbList(fbCount);
    std::vector<l10_filters::cdef_driver::CdefDirData> dirData(fbCount);
    for (auto& e : fbList) e.cdefCount = -1;

    l10_filters::cdef_driver::CdefFrameCtx ctx{};
    ctx.miGrid = miGrid.data();
    ctx.miStride = miCols;
    ctx.miRows = miRows;
    ctx.miCols = miCols;
    ctx.cdefDamping = cdefDampingForQp(qindex);
    ctx.nbCdefStrengths = 1;
    ctx.useReferenceCdefFs = false;
    ctx.useQpStrength = true;
    ctx.sbSize = 64;
    ctx.encoderBitDepth = bitDepth;
    ctx.is16bit = true;
    ctx.numPlanes = monochrome ?
1 : 3;
    ctx.chromaSubsamplingX = chroma444 ? 0 : 1;
    ctx.chromaSubsamplingY = (chroma444 || chroma422) ? 0 : 1;
    ctx.reconBuf[0] = reinterpret_cast<std::uint8_t*>(padY.data() + border * lumaStride);
    ctx.reconBuf[1] = reinterpret_cast<std::uint8_t*>(padU.data() + border * chromaStride);
    ctx.reconBuf[2] = reinterpret_cast<std::uint8_t*>(padV.data() + border * chromaStride);
    ctx.reconStride[0] = static_cast<std::uint32_t>(lumaStride);
    ctx.reconStride[1] = ctx.reconStride[2] = static_cast<std::uint32_t>(chromaStride);
    ctx.rowCdef = rowCdef.data();
    ctx.linebuf[0] = linebuf[0].data();
    ctx.linebuf[1] = linebuf[1].data();
    ctx.linebuf[2] = linebuf[2].data();
    ctx.colbuf[0] = colbuf0.data();
    ctx.colbuf[1] = colbufU.data();
    ctx.colbuf[2] = colbufV.data();
    ctx.cdefFbList = fbList.data();
    ctx.cdefDirData = dirData.data();
    ctx.src16 = src16.data();
    ctx.src8 = src8.data();
    ctx.cdefYStrength[0] = static_cast<std::uint8_t>(predY);
    ctx.cdefUvStrength[0] = static_cast<std::uint8_t>(predUv);

    l10_filters::cdef_driver::cdefFrame(ctx);

    for (int r = 0; r < height; ++r)
        for (int c = 0; c < width; ++c)
            y[static_cast<std::size_t>(r) * yStride + c] =
                padY[static_cast<std::size_t>(r + border) * lumaStride + c];
    if (!monochrome) {
        for (int r = 0; r < chh; ++r)
            for (int c = 0; c < cw; ++c) {
                u[static_cast<std::size_t>(r) * cStride + c] =
                    padU[static_cast<std::size_t>(r + border) * chromaStride + c];
                v[static_cast<std::size_t>(r) * cStride + c] =
                    padV[static_cast<std::size_t>(r + border) * chromaStride + c];
            }
    }
    return true;
}

}  // namespace pipeline
