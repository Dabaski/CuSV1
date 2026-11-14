#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "blend.h"
#include "enc_prediction.h"
#include "warped_motion.h"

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

struct Plane16 {
    std::vector<std::uint16_t> buf;
    int stride;
    int w;
    int h;
    Plane16(int w_, int h_, int stride_) : buf((size_t)stride_ * h_, 0), stride(stride_), w(w_), h(h_) {}
    void fill(std::uint16_t v) { std::fill(buf.begin(), buf.end(), v); }
    std::uint16_t& at(int r, int c) { return buf[(size_t)r * stride + c]; }
    std::uint16_t at(int r, int c) const { return buf[(size_t)r * stride + c]; }
};

struct Plane8 {
    std::vector<std::uint8_t> buf;
    int stride;
    int w;
    int h;
    Plane8(int w_, int h_, int stride_) : buf((size_t)stride_ * h_, 0), stride(stride_), w(w_), h(h_) {}
    void fill(std::uint8_t v) { std::fill(buf.begin(), buf.end(), v); }
    std::uint8_t& at(int r, int c) { return buf[(size_t)r * stride + c]; }
    std::uint8_t at(int r, int c) const { return buf[(size_t)r * stride + c]; }
};

// The single-ref sr conv shape (7,7); the compound shape is (3,7).
inter::ConvolveParams convParams(int round0, int round1) {
    inter::ConvolveParams p;
    std::memset(&p, 0, sizeof(p));
    p.round0 = round0;
    p.round1 = round1;
    return p;
}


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


// ---------------------------------------------------------------------------
// A3G3 - the masked-compound chain: build_compound_diffwtd_mask_d16
// (C_DEFAULT/inter_prediction_c.c:15-:43), av1_get_compound_type_mask +
// svt_aom_build_masked_compound_no_round (inter_prediction.c:2343-:2399),
// av1_make_masked_scaled_inter_predictor (enc:77-:195),
// av1_make_masked_warp_inter_predictor (enc:1638-:1713) and
// svt_aom_enc_make_inter_predictor (enc:2509-:2680).
// ---------------------------------------------------------------------------

namespace {

constexpr int kRoundOffsetC37 = (1 << ((8 + 14 - 3) - 7)) + (1 << ((8 + 14 - 3) - 7 - 1)); // 6144

// A staged (3,7) staging value for an 8-bit pixel p: p<<bits + round_offset.
inline int stage8(int p) {
    return p * 16 + kRoundOffsetC37;
}

// The d16 mask oracle: C_DEFAULT/inter_prediction_c.c:15-:28, compact
// mask stride w.
void oracleD16Mask(std::uint8_t* mask, int whichInverse, int maskBase, const std::uint16_t* src0, int src0Stride,
                   const std::uint16_t* src1, int src1Stride, int h, int w, int round0, int round1, int bd) {
    const int round = 2 * 7 - round0 - round1 + (bd - 8);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) {
            int diff = std::abs((int)src0[i * src0Stride + j] - (int)src1[i * src1Stride + j]);
            diff = (diff + ((1 << round) >> 1)) >> round;
            int m = maskBase + diff / 16;
            m = m < 0 ? 0 : (m > 64 ? 64 : m);
            mask[i * w + j] = (std::uint8_t)(whichInverse ? 64 - m : m);
        }
}

Plane16 patternStagePlane(int w, int h, int stride, int seed, int bd) {
    // staging band for the (3,7) shape: [round_offset, round_offset + sat<<4).
    // The two planes use DECORRELATED position multipliers so the per-pixel
    // diffs sweep the full band (the M3 lesson: two same-multiplier planes
    // give a constant diff and the mask builder is unobservable).
    const int lo = (1 << (bd + 4)) + (1 << (bd + 3));
    const int span = (bd == 8 ? 255 : (bd == 10 ? 1023 : 4095)) << 4;
    Plane16 p(w, h, stride);
    const int mulR = seed == 1 ? 211 : 89;
    const int mulC = seed == 1 ? 137 : 61;
    const int add = seed == 1 ? 7 : 13;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) p.at(r, c) = (std::uint16_t)(lo + (r * mulR + c * mulC + add) % span);
    return p;
}

// The blend oracle for a staged pair: dst == clip(ROUND((m*s0+(64-m)*s1)>>6 -
// round_offset, round_bits)).
int oracleBlendStaged(int m, int s0, int s1, int roundOffset, int roundBits, int sat) {
    int res = (m * s0 + (64 - m) * s1) >> 6;
    res -= roundOffset;
    int v = (res + ((1 << roundBits) >> 1)) >> roundBits;
    return v < 0 ? 0 : (v > sat ? sat : v);
}

// A rotzoom wm the landed warp fixtures pin as shear-valid.
l17_inter::WarpedMotionParams makeRotzoomWm() {
    l17_inter::WarpedMotionParams wm = l17_inter::defaultWarpParams;
    wm.wmtype = l17_inter::Rotzoom;
    wm.wmmat[2] = 66200;
    wm.wmmat[3] = -524;
    wm.wmmat[4] = -524;
    wm.wmmat[5] = 66200;
    wm.wmmat[0] = 16384;
    wm.wmmat[1] = -8192;
    return wm;
}

} // namespace

// C_DEFAULT inter_prediction_c.c:30-:43 + the static diffwtd_mask_d16 :15-:28.
TEST_CASE("build_compound_diffwtd_mask_d16 matches the C_DEFAULT oracle") {
    const int w = 8, h = 8;
    for (int bd : {8, 10, 12})
        for (int maskType = 0; maskType <= 1; ++maskType) {
            Plane16 src0 = patternStagePlane(w, h, 12, 1, bd);
            Plane16 src1 = patternStagePlane(w, h, 12, 2, bd);
            std::vector<std::uint8_t> mask((size_t)w * h, 0xAB);
            inter::ConvolveParams cp = convParams(3, 7);
            inter::buildCompoundDiffwtdMaskD16(mask.data(), maskType, src0.buf.data(), src0.stride, src1.buf.data(),
                                               src1.stride, h, w, &cp, bd);
            std::vector<std::uint8_t> want((size_t)w * h);
            oracleD16Mask(want.data(), maskType, 38, src0.buf.data(), src0.stride, src1.buf.data(), src1.stride, h, w,
                          3, 7, bd);
            for (int i = 0; i < w * h; ++i) CHECK_EQ((int)mask[(size_t)i], (int)want[(size_t)i]);
        }
}

// inter_prediction.c:2343-:2356 av1_get_compound_type_mask + :2358-:2399
// svt_aom_build_masked_compound_no_round. WEDGE: the mask comes from the
// contiguous soft-mask table; DIFFWTD: seg_mask passthrough.
TEST_CASE("build_masked_compound_no_round routes and blends (8-bit wedge + diffwtd)") {
    inter::initWedgeMasks();
    const int bsize = 6; // BLOCK_16X16
    const int w = 16, h = 16;
    Plane16 src0(w, h, 16);
    Plane16 src1(w, h, 16);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            src0.at(r, c) = (std::uint16_t)stage8((r * 23 + c * 41) % 256);
            src1.at(r, c) = (std::uint16_t)stage8((r * 17 + c * 29 + 7) % 256);
        }
    inter::ConvolveParams cp = convParams(3, 7);
    cp.isCompound = 1;

    // WEDGE path: mask = soft mask (sign 0, index 3)
    Plane8 dst(w, h, 16);
    dst.fill(0xAA);
    inter::InterInterCompoundData comp{};
    comp.type = inter::CompoundWedge;
    comp.wedgeIndex = 3;
    comp.wedgeSign = 0;
    std::vector<std::uint8_t> segMask((size_t)w * h, 0x5C);
    inter::buildMaskedCompoundNoRound(dst.buf.data(), dst.stride, src0.buf.data(), src0.stride, src1.buf.data(),
                                      src1.stride, &comp, segMask.data(), bsize, h, w, &cp, 8, false);
    const std::uint8_t* mask = inter::getContiguousSoftMask(3, 0, bsize);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) {
            const int m = mask[i * 16 + j];
            CHECK_EQ((int)dst.at(i, j),
                     oracleBlendStaged(m, src0.at(i, j), src1.at(i, j), kRoundOffsetC37, 4, 255));
        }

    // getCompoundType_mask identity: WEDGE -> the soft mask pointer; DIFFWTD
    // -> the seg_mask pointer itself.
    CHECK_EQ(inter::getCompoundTypeMask(&comp, segMask.data(), bsize),
             inter::getContiguousSoftMask(3, 0, bsize));

    // DIFFWTD path: seg_mask is the mask; first compute it with the d16
    // builder, then verify the blend consumes THOSE bytes.
    comp.type = inter::CompoundDiffwtd;
    comp.maskType = inter::Diffwtd38Inv;
    CHECK_EQ(inter::getCompoundTypeMask(&comp, segMask.data(), bsize), segMask.data());
    inter::buildCompoundDiffwtdMaskD16(segMask.data(), 1, src0.buf.data(), src0.stride, src1.buf.data(), src1.stride,
                                       h, w, &cp, 8);
    Plane8 dst2(w, h, 16);
    dst2.fill(0xAA);
    inter::buildMaskedCompoundNoRound(dst2.buf.data(), dst2.stride, src0.buf.data(), src0.stride, src1.buf.data(),
                                      src1.stride, &comp, segMask.data(), bsize, h, w, &cp, 8, false);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j)
            CHECK_EQ((int)dst2.at(i, j),
                     oracleBlendStaged(segMask[(size_t)i * w + j], src0.at(i, j), src1.at(i, j), kRoundOffsetC37, 4,
                                       255));
}

// enc:77-:195 av1_make_masked_scaled_inter_predictor, 8-bit WEDGE arm: the
// ref1 prediction is staged into tmp_buf16 through the compound copy kernel,
// then dst is overwritten by the blend of (org staging, tmp staging). The
// identity: dst == AOM_BLEND_A64(m, ref0_pred, ref1_src).
TEST_CASE("masked scaled predictor 8-bit wedge composes ref0 staging + ref1 pred") {
    inter::initWedgeMasks();
    const int bsize = 6; // BLOCK_16X16
    const int w = 16, h = 16;
    const int kOrgStride = 128; // the caller's staging stride (tmp_conv_buf)
    std::vector<std::uint16_t> org((size_t)kOrgStride * h);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) org[(size_t)r * kOrgStride + c] = (std::uint16_t)stage8((r * 19 + c * 37) % 256);

    Plane8 src(w + 8, h + 8, w + 8); // ref plane with border for the copy source
    for (int r = 0; r < h + 8; ++r)
        for (int c = 0; c < w + 8; ++c) src.at(r, c) = (std::uint8_t)((r * 13 + c * 11 + 5) % 256);

    Plane8 dst(w, h, 16);
    dst.fill(0xAA);

    inter::ConvolveParams cp = inter::getConvParamsNoRound(0, org.data(), kOrgStride, 1, 8);
    // fullpel + unscaled: xs/ys are SCALE_SUBPEL_SHIFTS (1 << 10 = 1024), NOT
    // SUBPEL_SHIFTS (16) - the M3 lesson from the first red run of this case.
    inter::SubpelParams sp{inter::kScaleSubpelShifts, inter::kScaleSubpelShifts, 0, 0};
    inter::ScaleFactors sf{};
    sf.xScaleFp = inter::kRefNoScale;
    sf.yScaleFp = inter::kRefNoScale;
    inter::InterInterCompoundData comp{};
    comp.type = inter::CompoundWedge;
    comp.wedgeIndex = 5;
    comp.wedgeSign = 0;
    std::vector<std::uint8_t> segMask((size_t)w * h, 0x5C);

    inter::makeMaskedScaledInterPredictor(&src.at(4, 4), nullptr, (std::uint32_t)src.stride, dst.buf.data(),
                                          (std::uint32_t)dst.stride, bsize, (std::uint8_t)w, (std::uint8_t)h,
                                          convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_REGULAR,
                                                                      convolve::InterpFilter::EIGHTTAP_REGULAR),
                                          &sp, &sf, &cp, &comp, segMask.data(), 8, 0, 0, 0, nullptr);

    const std::uint8_t* mask = inter::getContiguousSoftMask(5, 0, bsize);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) {
            const int m = mask[i * 16 + j];
            const int p0 = ((int)org[(size_t)i * kOrgStride + j] - kRoundOffsetC37) >> 4;
            const int p1 = (int)src.at(i + 4, j + 4);
            CHECK_EQ((int)dst.at(i, j),
                     oracleBlendStaged(m, p0 * 16 + kRoundOffsetC37, p1 * 16 + kRoundOffsetC37, kRoundOffsetC37, 4,
                                       255));
        }
}

// enc:1638-:1713 av1_make_masked_warp_inter_predictor, 8-bit WEDGE arm: the
// warp stages ref1 through conv_params into tmp_buf16 (stride 128), then the
// blend composes dst. The staging composition is verified against a direct
// warpPlane call on a side buffer.
TEST_CASE("masked warp predictor 8-bit wedge composes org staging + warped staging") {
    inter::initWedgeMasks();
    const int bsize = 6; // BLOCK_16X16
    const int w = 16, h = 16;
    const int kOrgStride = 128;
    std::vector<std::uint16_t> org((size_t)kOrgStride * h);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) org[(size_t)r * kOrgStride + c] = (std::uint16_t)stage8((r * 23 + c * 13) % 256);

    Plane8 refPlane(64, 64, 64);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) refPlane.at(r, c) = (std::uint8_t)((r * 7 + c * 3 + 1) % 256);

    Plane8 dst(w, h, 16);
    dst.fill(0xAA);

    inter::ConvolveParams cp = inter::getConvParamsNoRound(0, org.data(), kOrgStride, 1, 8);
    inter::InterInterCompoundData comp{};
    comp.type = inter::CompoundWedge;
    comp.wedgeIndex = 2;
    comp.wedgeSign = 1;
    std::vector<std::uint8_t> segMask((size_t)w * h, 0x5C);

    l17_inter::WarpedMotionParams wm = makeRotzoomWm();
    REQUIRE(l17_inter::getShearParams(&wm));

    inter::makeMaskedWarpInterPredictor(refPlane.buf.data(), nullptr, (std::uint32_t)refPlane.stride, 64, 64,
                                        dst.buf.data(), (std::uint32_t)dst.stride, bsize, (std::uint8_t)w,
                                        (std::uint8_t)h, &cp, &comp, segMask.data(), 8, 0, 8, 8, &wm, false);

    // Side warp with the same conv shape: the staging the blend must see.
    std::vector<std::uint16_t> tmpSide((size_t)128 * h, 0);
    inter::ConvolveParams cpSide = convParams(3, 7);
    cpSide.isCompound = 1;
    cpSide.dst = tmpSide.data();
    cpSide.dstStride = 128;
    l17_inter::warpPlane(&wm, refPlane.buf.data(), 64, 64, refPlane.stride, nullptr, 8, 8, w, h, 128, 0, 0, &cpSide);

    const std::uint8_t* mask = inter::getContiguousSoftMask(2, 1, bsize);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) {
            const int m = mask[i * 16 + j];
            const int s0 = (int)org[(size_t)i * kOrgStride + j];
            const int s1 = (int)tmpSide[(size_t)i * 128 + j];
            CHECK_EQ((int)dst.at(i, j), oracleBlendStaged(m, s0, s1, kRoundOffsetC37, 4, 255));
        }
}

// enc:2509-:2680 svt_aom_enc_make_inter_predictor route matrix. The plain
// 8-bit arm is the sr copy (dst == src); the masked arm forces do_average = 0
// and lands the blend; the wm arm warps; the is16bit/no-2b arm runs the hbd
// staging chain.
TEST_CASE("enc_make_inter_predictor routes plain / masked / wm / 16-bit arms") {
    const int w = 16, h = 16;
    Plane8 src(w + 8, h + 8, w + 8);
    for (int r = 0; r < h + 8; ++r)
        for (int c = 0; c < w + 8; ++c) src.at(r, c) = (std::uint8_t)((r * 29 + c * 5 + 3) % 256);
    inter::ScaleFactors sf{};
    sf.xScaleFp = inter::kRefNoScale;
    sf.yScaleFp = inter::kRefNoScale;
    const std::uint32_t filters = convolve::makeInterpFilters(convolve::InterpFilter::EIGHTTAP_REGULAR,
                                                              convolve::InterpFilter::EIGHTTAP_REGULAR);

    // plain 8-bit, fullpel mv=0: dst == src (the sr copy identity)
    {
        Plane8 dst(w, h, 16);
        dst.fill(0xAA);
        inter::ConvolveParams cp = inter::getConvParamsNoRound(0, nullptr, 0, 0, 8);
        inter::encMakeInterPredictor(64, src.buf.data(), nullptr, dst.buf.data(), 4, 4, inter::Mv{0, 0}, &sf, &cp,
                                     filters, nullptr, nullptr, 64, 64, (std::uint8_t)w, (std::uint8_t)h, 6, 0, 0, 0,
                                     0, src.stride, dst.stride, 0, 0, 0, 8, 0, 0, 0, false, nullptr, nullptr);
        for (int i = 0; i < h; ++i)
            for (int j = 0; j < w; ++j) CHECK_EQ((int)dst.at(i, j), (int)src.at(i + 4, j + 4));
    }

    // plain 8-bit, fractional mv {3,-2}: == the landed convolve2dSr at the
    // subpel/pos the landed computeSubpelParams derives (composition oracle).
    {
        Plane8 dst(w, h, 16);
        dst.fill(0xAA);
        inter::ConvolveParams cp = inter::getConvParamsNoRound(0, nullptr, 0, 0, 8);
        inter::encMakeInterPredictor(64, src.buf.data(), nullptr, dst.buf.data(), 4, 4, inter::Mv{3, -2}, &sf, &cp,
                                     filters, nullptr, nullptr, 64, 64, (std::uint8_t)w, (std::uint8_t)h, 6, 0, 0, 0,
                                     0, src.stride, dst.stride, 0, 0, 0, 8, 0, 0, 0, false, nullptr, nullptr);
        inter::SubpelParams sp;
        std::int32_t posY, posX;
        inter::computeSubpelParams(64, 4, 4, inter::Mv{3, -2}, &sf, 64, 64, (std::uint8_t)w, (std::uint8_t)h, 0, 0, 0,
                                   0, 0, 0, &sp, &posY, &posX);
        inter::revertScaleExtraBits(&sp); // the sr kernels consume Q4 subpel
        inter::InterpFilterParams fx, fy;
        convolve::getConvolveFilterParams(filters, &fx, &fy, w, h);
        Plane8 want(w, h, 16);
        want.fill(0xAA);
        inter::convolve2dSr(src.buf.data() + posX + posY * src.stride, src.stride, want.buf.data(), want.stride, w, h,
                            &fx, &fy, sp.subpelX, sp.subpelY, &cp);
        for (int i = 0; i < h; ++i)
            for (int j = 0; j < w; ++j) CHECK_EQ((int)dst.at(i, j), (int)want.at(i, j));
    }

    // masked 8-bit: the do_average=0 quirk + the blend result
    {
        inter::initWedgeMasks();
        const int kOrgStride = 128;
        std::vector<std::uint16_t> org((size_t)kOrgStride * h);
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c) org[(size_t)r * kOrgStride + c] = (std::uint16_t)stage8((r * 31 + c * 7) % 256);
        Plane8 dst(w, h, 16);
        dst.fill(0xAA);
        inter::ConvolveParams cp = inter::getConvParamsNoRound(0, org.data(), kOrgStride, 1, 8);
        cp.doAverage = 1; // the masked arm must force this back to 0
        inter::InterInterCompoundData comp{};
        comp.type = inter::CompoundWedge;
        comp.wedgeIndex = 1;
        comp.wedgeSign = 0;
        std::vector<std::uint8_t> segMask((size_t)w * h, 0x5C);
        inter::encMakeInterPredictor(64, src.buf.data(), nullptr, dst.buf.data(), 4, 4, inter::Mv{0, 0}, &sf, &cp,
                                     filters, &comp, segMask.data(), 64, 64, (std::uint8_t)w, (std::uint8_t)h, 6, 0, 0,
                                     0, 0, src.stride, dst.stride, 0, 0, 0, 8, 0, 1, 0, false, nullptr, nullptr);
        CHECK_EQ(cp.doAverage, 0);
        const std::uint8_t* mask = inter::getContiguousSoftMask(1, 0, 6);
        for (int i = 0; i < h; ++i)
            for (int j = 0; j < w; ++j) {
                const int m = mask[i * 16 + j];
                const int p0 = ((int)org[(size_t)i * kOrgStride + j] - kRoundOffsetC37) >> 4;
                const int p1 = (int)src.at(i + 4, j + 4);
                CHECK_EQ((int)dst.at(i, j),
                         oracleBlendStaged(m, p0 * 16 + kRoundOffsetC37, p1 * 16 + kRoundOffsetC37, kRoundOffsetC37, 4,
                                           255));
            }
    }

    // wm 8-bit: routes through the warp dispatcher's 8-bit arm into dst8
    {
        Plane8 refPlane(64, 64, 64);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) refPlane.at(r, c) = (std::uint8_t)((r * 7 + c * 3 + 1) % 256);
        Plane8 dst(w, h, 16);
        dst.fill(0xAA);
        inter::ConvolveParams cp = inter::getConvParamsNoRound(0, nullptr, 0, 0, 8);
        l17_inter::WarpedMotionParams wm = makeRotzoomWm();
        REQUIRE(l17_inter::getShearParams(&wm));
        inter::encMakeInterPredictor(64, refPlane.buf.data(), nullptr, dst.buf.data(), 8, 8, inter::Mv{0, 0}, &sf, &cp,
                                     filters, nullptr, nullptr, 64, 64, (std::uint8_t)w, (std::uint8_t)h, 6, 0, 0, 0, 0,
                                     refPlane.stride, dst.stride, 0, 0, 0, 8, 0, 0, 0, true, &wm, nullptr);
        // dst == the direct 8-bit warp with the same conv shape
        Plane8 want(w, h, 16);
        l17_inter::warpPlane(&wm, refPlane.buf.data(), 64, 64, refPlane.stride, want.buf.data(), 8, 8, w, h, 16, 0, 0,
                             &cp);
        for (int i = 0; i < h; ++i)
            for (int j = 0; j < w; ++j) CHECK_EQ((int)dst.at(i, j), (int)want.at(i, j));
    }

    // 16-bit, no 2b plane: staging chain via the hbd copy kernel + the highbd
    // blend; the identity dst == AOM_BLEND_A64(m, p0, p1) clipped at bd
    {
        inter::initWedgeMasks();
        const int bd = 10;
        const int kOrgStride = 128;
        const int lo = (1 << (bd + 4)) + (1 << (bd + 3));
        std::vector<std::uint16_t> org((size_t)kOrgStride * h);
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c)
                org[(size_t)r * kOrgStride + c] = (std::uint16_t)(lo + ((r * 19 + c * 29) % 16000));
        alignas(16) std::uint16_t src16[(w + 8) * (h + 8)];
        for (int r = 0; r < h + 8; ++r)
            for (int c = 0; c < w + 8; ++c) src16[r * (w + 8) + c] = (std::uint16_t)(100 + ((r * 11 + c * 3) % 900));
        alignas(16) std::uint16_t dst16[(size_t)16 * h];
        std::memset(dst16, 0xAB, sizeof(dst16));
        inter::ConvolveParams cp = inter::getConvParamsNoRound(0, org.data(), kOrgStride, 1, bd);
        inter::InterInterCompoundData comp{};
        comp.type = inter::CompoundWedge;
        comp.wedgeIndex = 0;
        comp.wedgeSign = 0;
        std::vector<std::uint8_t> segMask((size_t)w * h, 0x5C);
        inter::encMakeInterPredictor(64, (const std::uint8_t*)src16, nullptr,
                                     (std::uint8_t*)dst16, 4, 4, inter::Mv{0, 0}, &sf, &cp, filters, &comp,
                                     segMask.data(), 64, 64, (std::uint8_t)w, (std::uint8_t)h, 6, 0, 0, 0, 0, w + 8, 16,
                                     0, 0, 0, bd, 0, 1, 1, false, nullptr, nullptr);
        const std::uint8_t* mask = inter::getContiguousSoftMask(0, 0, 6);
        const int roundOffset = (1 << ((bd + 14 - 3) - 7)) + (1 << ((bd + 14 - 3) - 7 - 1));
        for (int i = 0; i < h; ++i)
            for (int j = 0; j < w; ++j) {
                const int m = mask[i * 16 + j];
                const int s0 = (int)org[(size_t)i * kOrgStride + j];
                const int p1 = (int)src16[(i + 4) * (w + 8) + (j + 4)];
                const int s1 = p1 * 16 + roundOffset; // the copy-kernel staging
                CHECK_EQ((int)dst16[i * 16 + j], oracleBlendStaged(m, s0, s1, roundOffset, 4, 1023));
            }
    }
}
