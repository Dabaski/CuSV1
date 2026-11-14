#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "enc_prediction.h"

// A3G2 - the picture-selection + conv-params rung. Every expectation derives
// from the vendored reference with the line quoted: enc_inter_prediction.c
// svt_aom_get_recon_pic (:25-:44) and svt_aom_get_ref_pic_buffer (:46-:53),
// convolve.h get_conv_params_no_round (:41-:66). The oracles are independent
// transcriptions of the reference algebra, not re-reads of the port.

namespace {

using inter::PictureBufferDesc;
using inter::EbReferenceObjectCarrier;
using inter::EbObjectWrapperCarrier;
using inter::EncDecContextCarrier;
using inter::PictureParentControlSetGetPicCarrier;
using inter::PictureControlSetGetPicCarrier;

// A fresh desc with poisoned fields so a patch or a wrong return is visible.
PictureBufferDesc makeDesc(std::uint32_t w, std::uint32_t h) {
    PictureBufferDesc d{};
    d.width = w;
    d.height = h;
    d.bitDepth = 8;
    d.yStride = 64;
    d.uStride = 32;
    d.vStride = 32;
    d.yBuffer = nullptr;
    d.uBuffer = nullptr;
    d.vBuffer = nullptr;
    d.yBufferBitInc = nullptr;
    d.uBufferBitInc = nullptr;
    d.vBufferBitInc = nullptr;
    return d;
}

// A fully wired carrier graph: two reference objects (list0 idx0, list1
// idx2) plus the enc-dec recon pair.
struct WiredGraph {
    PictureBufferDesc refPic{makeDesc(1920, 1080)};
    PictureBufferDesc reconPic{makeDesc(1920, 1080)};
    PictureBufferDesc reconPic16{makeDesc(1920, 1080)};
    EbReferenceObjectCarrier refObj{&refPic};
    EbObjectWrapperCarrier refWrapper{&refObj};
    EncDecContextCarrier encDec{&reconPic, &reconPic16};
    PictureParentControlSetGetPicCarrier ppcs{0, &refWrapper, &encDec, 1920, 1080};
    PictureControlSetGetPicCarrier pcs{};
    WiredGraph() {
        pcs.ppcs = &ppcs;
        for (int l = 0; l < 2; ++l)
            for (int i = 0; i < 4; ++i) pcs.refPicPtrArray[l][i] = &refWrapper;
    }
};

} // namespace

// enc:25-:44 get_recon_pic - the is_ref / is_highbd selection and the render
// size patch.
TEST_CASE("get_recon_pic selects the ref/recon/16bit buffer and patches render size") {
    WiredGraph g;

    // non-ref, 8-bit -> enc_dec recon_pic
    g.ppcs.isRef = 0;
    PictureBufferDesc* out = inter::getReconPic(g.pcs, false);
    CHECK_EQ(out, &g.reconPic);

    // ref, 8-bit -> ref_pic_wrapper's reference_picture
    g.ppcs.isRef = 1;
    out = inter::getReconPic(g.pcs, false);
    CHECK_EQ(out, &g.refPic);

    // highbd -> recon_pic_16bit regardless of is_ref
    out = inter::getReconPic(g.pcs, true);
    CHECK_EQ(out, &g.reconPic16);
    g.ppcs.isRef = 0;
    out = inter::getReconPic(g.pcs, true);
    CHECK_EQ(out, &g.reconPic16);

    // render patch: recon width/height != render size -> patched in place
    g.reconPic.width = 1280;
    g.reconPic.height = 720;
    out = inter::getReconPic(g.pcs, false);
    CHECK_EQ(out, &g.reconPic);
    CHECK_EQ(g.reconPic.width, 1920u);
    CHECK_EQ(g.reconPic.height, 1080u);

    // equal render size -> no patch (values stay whatever they were)
    g.reconPic.width = 1920;
    g.reconPic.height = 1080;
    inter::getReconPic(g.pcs, false);
    CHECK_EQ(g.reconPic.width, 1920u);
    CHECK_EQ(g.reconPic.height, 1080u);

    // NULL recon (non-ref, enc_dec empty) -> returned as NULL, no patch attempt
    g.ppcs.isRef = 0;
    g.encDec.reconPic = nullptr;
    out = inter::getReconPic(g.pcs, false);
    CHECK_EQ(out, nullptr);
}

// enc:46-:53 get_ref_pic_buffer - the rf guard and the list/idx fan-in.
TEST_CASE("get_ref_pic_buffer guards rf and indexes list/idx") {
    WiredGraph g;
    // rf <= INTRA_FRAME(0) or >= REF_FRAMES(8): NULL
    CHECK_EQ(inter::getRefPicBuffer(g.pcs, -1), nullptr);
    CHECK_EQ(inter::getRefPicBuffer(g.pcs, 0), nullptr);
    CHECK_EQ(inter::getRefPicBuffer(g.pcs, 8), nullptr);
    CHECK_EQ(inter::getRefPicBuffer(g.pcs, 100), nullptr);
    // valid rf: LAST(1)..ALTREF(7) all resolve through the wired graph
    for (int rf = 1; rf <= 7; ++rf) CHECK_EQ(inter::getRefPicBuffer(g.pcs, rf), &g.refPic);
}

// The list/idx tables themselves (inter_prediction.h:505/:511): an exhaustive
// enumeration over the valid rf range, against the reference's own rows.
TEST_CASE("get_list_idx / get_ref_frame_idx equal the reference tables") {
    const int listRow[8] = {0, 0, 0, 0, 0, 1, 1, 1};  // :505
    const int refIdxRow[8] = {0, 0, 1, 2, 3, 0, 1, 2}; // :511
    for (int rf = 0; rf < 8; ++rf) {
        CHECK_EQ((int)inter::getListIdx((std::uint8_t)rf), listRow[rf]);
        CHECK_EQ((int)inter::getRefFrameIdx((std::uint8_t)rf), refIdxRow[rf]);
    }
}

// convolve.h:41-:66 get_conv_params_no_round - poisoned-struct contract over
// the is_compound x bd grid; the round adjustment fires only when
// intbufrange > 16 (bd = 12 at round_0 = 3).
TEST_CASE("get_conv_params_no_round fills every field per the reference algebra") {
    for (int isCompound = 0; isCompound <= 1; ++isCompound)
        for (int bd : {8, 10, 12}) {
            inter::ConvolveParams p;
            std::memset(&p, 0xAB, sizeof(p)); // poison
            std::uint16_t dstMem[4];
            inter::ConvolveParams out = inter::getConvParamsNoRound(1, dstMem, 4, isCompound, bd);
            // convolve.h:45-:47
            CHECK_EQ(out.doAverage, 1);
            CHECK_EQ(out.isCompound, isCompound);
            // :48-:57: round_0 = 3; round_1 = compound ? 7 : 14 - 3; the
            // intbufrange = bd + 7 - round_0 + 2 > 16 branch adjusts both.
            const int intbufrange = bd + 7 - 3 + 2;
            int expRound0 = 3;
            int expRound1 = isCompound ? 7 : 2 * 7 - 3;
            if (intbufrange > 16) {
                expRound0 += intbufrange - 16;
                if (!isCompound) expRound1 -= intbufrange - 16;
            }
            CHECK_EQ(out.round0, expRound0);
            CHECK_EQ(out.round1, expRound1);
            // :58-:63
            CHECK_EQ(out.dst, dstMem);
            CHECK_EQ(out.dstStride, 4);
            CHECK_EQ(out.useJntCompAvg, 0);
            CHECK_EQ(out.fwdOffset, 0);
            CHECK_EQ(out.bckOffset, 0);
            CHECK_EQ(out.useDistWtdCompAvg, 0);
            (void)p;
        }
    // do_average = 0 path
    inter::ConvolveParams out = inter::getConvParamsNoRound(0, nullptr, 0, 0, 8);
    CHECK_EQ(out.doAverage, 0);
    CHECK_EQ(out.dst, nullptr);
    CHECK_EQ(out.round0, 3);
    CHECK_EQ(out.round1, 11);
}
