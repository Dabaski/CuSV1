#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <regex>
#include <string>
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
using inter::Mv;

// The inter_prediction.c text + initializer-body parser for the runtime
// table diff-verify (the RC1 precedent; the test_inter.cpp twins live in
// that TU's anon namespace).
std::string referenceTextIp() {
    std::ifstream f(REPO_ROOT "/third_party/SVT-AV1/Source/Lib/Codec/inter_prediction.c", std::ios::binary);
    REQUIRE(f.good());
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

std::string tableBodyIp(const std::string& text, const std::string& name) {
    const std::size_t decl = text.find(name);
    REQUIRE_MESSAGE(decl != std::string::npos, name.c_str());
    const std::size_t open = text.find("= {", decl);
    REQUIRE_MESSAGE(open != std::string::npos, name.c_str());
    const std::size_t close = text.find("};", open);
    REQUIRE_MESSAGE(close != std::string::npos, name.c_str());
    return text.substr(open + 3, close - open - 3);
}

std::vector<int> bodyIntsIp(const std::string& body) {
    std::vector<int> out;
    const std::regex numRe(R"(-?\d+)");
    for (auto n = std::sregex_iterator(body.begin(), body.end(), numRe); n != std::sregex_iterator(); ++n)
        out.push_back(std::atoi(n->str().c_str()));
    return out;
}

// AOM_BLEND_A64 oracle (definitions.h:1248-:1251).
int blendA64(int a, int v0, int v1) {
    return (a * v0 + (64 - a) * v1 + 32) >> 6;
}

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
            // get_conv_params_no_round asserts !(doAverage && !isCompound);
            // the old doAverage=1 for the single-pred grid tripped it in Debug.
            // Use the allowed pair (compound -> doAverage 1, single -> 0).
            const int doAverage = isCompound ? 1 : 0;
            inter::ConvolveParams out = inter::getConvParamsNoRound(doAverage, dstMem, 4, isCompound, bd);
            // convolve.h:45-:47
            CHECK_EQ(out.doAverage, doAverage);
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

TEST_CASE("masked warp predictor 10-bit wedge composes packed ref staging + highbd blend") {
    inter::initWedgeMasks();
    const int bsize = 6; // BLOCK_16X16
    const int w = 16, h = 16;
    const int kOrgStride = 128;
    const int bd = 10;
    const int lo = (1 << (bd + 4)) + (1 << (bd + 3));
    std::vector<std::uint16_t> org((size_t)kOrgStride * h);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            org[(size_t)r * kOrgStride + c] = (std::uint16_t)(lo + ((r * 19 + c * 29) % 16000));

    std::vector<std::uint8_t> ref8(64 * 64), ref2(64 * 64);
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) {
            const std::uint32_t v = ((std::uint32_t)((r * 7 + c * 3 + 1) % 256) << 2) |
                                     (std::uint32_t)((r * 11 + c * 5 + 2) & 3);
            ref8[(size_t)r * 64 + c] = (std::uint8_t)(v >> 2);
            ref2[(size_t)r * 64 + c] = (std::uint8_t)(((v & 3u) << 6) & 0xFFu);
        }

    std::vector<std::uint16_t> dst((size_t)w * h, 0xAA);
    inter::ConvolveParams cp = inter::getConvParamsNoRound(0, org.data(), kOrgStride, 1, bd);
    inter::InterInterCompoundData comp{};
    comp.type = inter::CompoundWedge;
    comp.wedgeIndex = 2;
    comp.wedgeSign = 1;
    std::vector<std::uint8_t> segMask((size_t)w * h, 0x5C);

    l17_inter::WarpedMotionParams wm = makeRotzoomWm();
    REQUIRE(l17_inter::getShearParams(&wm));
    inter::makeMaskedWarpInterPredictor(ref8.data(), ref2.data(), 64, 64, 64,
                                        reinterpret_cast<std::uint8_t*>(dst.data()), 16, bsize, (std::uint8_t)w,
                                        (std::uint8_t)h, &cp, &comp, segMask.data(), (std::uint8_t)bd, 0, 8, 8,
                                        &wm, true);

    std::vector<std::uint16_t> tmpSide((size_t)128 * h, 0);
    std::vector<std::uint16_t> want((size_t)w * h, 0);
    inter::ConvolveParams cpSide = convParams(3, 7);
    cpSide.isCompound = 1;
    cpSide.dst = tmpSide.data();
    cpSide.dstStride = 128;
    l17_inter::highbdWarpPlane(&wm, ref8.data(), ref2.data(), 64, 64, 64,
                                 reinterpret_cast<std::uint8_t*>(tmpSide.data()), 8, 8, w, h, 128, 0, 0, bd,
                                 &cpSide);
    inter::buildMaskedCompoundNoRound(reinterpret_cast<std::uint8_t*>(want.data()), 16, org.data(), kOrgStride,
                                      tmpSide.data(), 128, &comp, segMask.data(), bsize, h, w, &cpSide,
                                      (std::uint8_t)bd, true);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) CHECK_EQ((int)dst[(size_t)i * w + j], (int)want[(size_t)i * w + j]);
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

    // wm 10-bit: routes through the warp dispatcher's highbd arm into a
    // uint16 destination using packed 8-bit + 2-bit reference planes.
    {
        std::vector<std::uint8_t> ref8(64 * 64), ref2(64 * 64);
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < 64; ++c) {
                const std::uint32_t v =
                    ((std::uint32_t)((r * 7 + c * 3 + 1) % 256) << 2) |
                    (std::uint32_t)((r * 11 + c * 5 + 2) & 3);
                ref8[(size_t)r * 64 + c] = (std::uint8_t)(v >> 2);
                ref2[(size_t)r * 64 + c] = (std::uint8_t)(((v & 3u) << 6) & 0xFFu);
            }
        std::vector<std::uint16_t> dst16((size_t)w * h, 0xAA);
        inter::ConvolveParams cp = inter::getConvParamsNoRound(0, nullptr, 0, 0, 10);
        l17_inter::WarpedMotionParams wm = makeRotzoomWm();
        REQUIRE(l17_inter::getShearParams(&wm));
        inter::encMakeInterPredictor(64, ref8.data(), ref2.data(),
                                    reinterpret_cast<std::uint8_t*>(dst16.data()), 8, 8, inter::Mv{0, 0}, &sf, &cp,
                                    filters, nullptr, nullptr, 64, 64, (std::uint8_t)w, (std::uint8_t)h, 6, 0, 0, 0,
                                    0, 64, 16, 0, 0, 0, 10, 0, 0, 1, true, &wm, nullptr);
        std::vector<std::uint16_t> want16((size_t)w * h, 0);
        l17_inter::highbdWarpPlane(&wm, ref8.data(), ref2.data(), 64, 64, 64,
                                     reinterpret_cast<std::uint8_t*>(want16.data()), 8, 8, w, h, 16, 0, 0, 10,
                                     &cp);
        for (int i = 0; i < h; ++i)
            for (int j = 0; j < w; ++j) CHECK_EQ((int)dst16[(size_t)i * w + j], (int)want16[(size_t)i * w + j]);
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

// ---------------------------------------------------------------------------
// A3G4 - the OBMC chain: av1_setup_build_prediction_by_above/left_pred
// (enc:773-:793), the four get_single_prediction_for_obmc_* (enc:795-:1122),
// build_prediction_by_above_preds/left_preds (enc:1339-:1428),
// build_obmc_inter_pred_above/left + av1_build_obmc_inter_prediction
// (enc:1442-:1579) and svt_aom_precompute_obmc_data (enc:1822-:1880).
// ---------------------------------------------------------------------------

namespace {

// A wired OBMC fixture: a 32x32 ref plane, a 32x32 prediction plane, a
// poisoned conv staging buffer, and an ObmcXd carrier.
struct ObmcFixture {
    static constexpr int kDim = 32;
    PictureBufferDesc refPic{makeDesc(kDim, kDim)};
    PictureBufferDesc predPic{makeDesc(kDim, kDim)};
    std::vector<std::uint8_t> refBuf{std::vector<std::uint8_t>((size_t)kDim * kDim, 0)};
    std::vector<std::uint8_t> predBuf{std::vector<std::uint8_t>((size_t)kDim * kDim, 0xAA)};
    std::vector<std::uint16_t> convBuf{std::vector<std::uint16_t>(64 * 64, 0xBEEF)};
    ObmcFixture() {
        refPic.yBuffer = refBuf.data();
        refPic.uBuffer = refBuf.data();
        refPic.vBuffer = refBuf.data();
        refPic.yBufferBitInc = nullptr;
        refPic.uBufferBitInc = nullptr;
        refPic.vBufferBitInc = nullptr;
        refPic.bitDepth = 8;
        refPic.yStride = kDim;
        refPic.uStride = kDim;
        refPic.vStride = kDim;
        predPic.yBuffer = predBuf.data();
        predPic.uBuffer = predBuf.data();
        predPic.vBuffer = predBuf.data();
        predPic.bitDepth = 8;
        predPic.yStride = kDim;
        predPic.uStride = kDim;
        predPic.vStride = kDim;
        for (int r = 0; r < kDim; ++r)
            for (int c = 0; c < kDim; ++c) refBuf[(size_t)r * kDim + c] = (std::uint8_t)((r * 11 + c * 7 + 2) % 256);
    }
    inter::ObmcXd makeXd(int bsize, int n4W, int n4H) {
        inter::ObmcXd xd{};
        xd.bsize = bsize;
        xd.n4W = n4W;
        xd.n4H = n4H;
        xd.miStride = 16;
        xd.upAvailable = 1;
        xd.leftAvailable = 1;
        xd.mbToLeftEdge = -1234;
        xd.mbToRightEdge = 5678;
        xd.mbToTopEdge = -111;
        xd.mbToBottomEdge = 999;
        return xd;
    }
};

} // namespace

// enc:773-:783 av1_setup_build_prediction_by_above_pred: the mv/ref pick and
// the left/right edge assignments.
TEST_CASE("setup_build_prediction_by_above_pred picks mv/ref and sets the edges") {
    ObmcFixture f;
    WiredGraph g;
    inter::BuildPredictionCtxt ctxt{};
    ctxt.miCol = 3;
    ctxt.mbToFarEdge = 5678;
    ctxt.pcs = &g.pcs;
    inter::ObmcXd xd = f.makeXd(6 /*BLOCK_16X16*/, 4, 4);
    inter::ObmcNbMi nb{};
    nb.refFrame0 = 1; // LAST_FRAME
    nb.mv0 = inter::Mv{-12, 34};
    nb.interpFilters = 7;
    inter::obmcSetupBuildPredictionByAbovePred(&xd, 2 /*rel_mi_col*/, 3 /*above_mi_width*/, &nb, &ctxt);
    CHECK_EQ(ctxt.mv.x, -12);
    CHECK_EQ(ctxt.mv.y, 34);
    CHECK_EQ(ctxt.refPicList0, &g.refPic); // via the wired ref wrapper
    CHECK_EQ(xd.mbToLeftEdge, 8 * 4 * -5); // 8*MI_SIZE*(-(3+2))
    CHECK_EQ(xd.mbToRightEdge, 5678 + (4 - 2 - 3) * 4 * 8);
}

// enc:785-:793 av1_setup_build_prediction_by_left_pred: the top/bottom twins.
TEST_CASE("setup_build_prediction_by_left_pred picks mv/ref and sets the edges") {
    ObmcFixture f;
    WiredGraph g;
    inter::BuildPredictionCtxt ctxt{};
    ctxt.miRow = 5;
    ctxt.mbToFarEdge = 999;
    ctxt.pcs = &g.pcs;
    inter::ObmcXd xd = f.makeXd(6, 4, 4);
    inter::ObmcNbMi nb{};
    nb.refFrame0 = 5; // BWDREF_FRAME (list 1, idx 0)
    nb.mv0 = inter::Mv{7, -8};
    nb.interpFilters = 3;
    inter::obmcSetupBuildPredictionByLeftPred(&xd, 1 /*rel_mi_row*/, 2 /*left_mi_height*/, &nb, &ctxt);
    CHECK_EQ(ctxt.mv.x, 7);
    CHECK_EQ(ctxt.mv.y, -8);
    CHECK_EQ(ctxt.refPicList0, &g.refPic); // via the wired ref wrapper
    CHECK_EQ(xd.mbToTopEdge, 8 * 4 * -6); // 8*MI_SIZE*(-(5+1))
    CHECK_EQ(xd.mbToBottomEdge, 999 + (4 - 1 - 2) * 4 * 8);
}

// enc:962-:1020 get_single_prediction_for_obmc_luma: the composition equals a
// direct encMakeInterPredictor with the same conv/sf/offsets (fullpel identity
// checked against the ref pixels).
TEST_CASE("single obmc luma prediction composes the landed chain (8-bit)") {
    ObmcFixture f;
    inter::ObmcXd xd = f.makeXd(3 /*BLOCK_8X8*/, 2, 2);
    inter::getSinglePredictionForObmcLuma(64, 0 /*interp_filters*/, xd, inter::Mv{0, 0}, 8, 8, 8, 8, &f.refPic,
                                          &f.predPic, 4, 4, f.convBuf.data(), false);
    // fullpel unscaled: dst[y][x] == ref[8+y][8+x]
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            CHECK_EQ((int)f.predBuf[(size_t)(4 + i) * 32 + (4 + j)],
                     (int)f.refBuf[(size_t)(8 + i) * 32 + (8 + j)]);
    // outside the block, the poisoned pred plane is untouched
    CHECK_EQ((int)f.predBuf[0], 0xAA);
    CHECK_EQ((int)f.predBuf[(size_t)12 * 32 + 12], 0xAA);
}

// enc:1022-:1122 get_single_prediction_for_obmc_chroma: both chroma planes at
// the ROUND_UV chroma origins.
TEST_CASE("single obmc chroma prediction covers u and v planes") {
    ObmcFixture f;
    inter::ObmcXd xd = f.makeXd(3, 2, 2);
    inter::getSinglePredictionForObmcChroma(64, 0, xd, inter::Mv{0, 0}, 8, 8, 8, 8, &f.refPic, &f.predPic, 4, 4, 1, 1,
                                            f.convBuf.data(), false);
    // chroma origins: ROUND_UV(8) = 8 -> >>1 = 4 for the source; the dst
    // origin is ROUND_UV(4) = 0 -> >>1 = 0, so the block lands at (0,0).
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], (int)f.refBuf[(size_t)(4 + i) * 32 + (4 + j)]);
        }
}

// enc:1339-:1382 build_prediction_by_above_preds: the pred_height edge
// adjustment and its restoration; a no-neighbor grid is a no-op.
TEST_CASE("build_prediction_by_above_preds adjusts and restores the bottom edge") {
    ObmcFixture f;
    WiredGraph g;
    inter::ObmcXd xd = f.makeXd(6 /*BLOCK_16X16*/, 4, 4);
    // no up neighbors: overlappable predicate false -> walk is empty but the
    // edge math still runs
    inter::ObmcNbMi grid[64] = {};
    for (int i = 0; i < 64; ++i) grid[i].refFrame0 = 0; // INTRA_FRAME: not overlappable
    xd.mi = grid + 4 * 8 + 3; // grid[mi_row=4][mi_col=3]
    xd.upAvailable = 1;
    const int before = xd.mbToBottomEdge;
    std::uint8_t* tmp[3] = {f.predBuf.data(), f.predBuf.data(), f.predBuf.data()};
    int strides[3] = {32, 32, 32};
    inter::buildPredictionByAbovePreds(inter::kPicBufDescFullMask, 6, &g.pcs, 64, 32, 32, &xd, 4, 3, tmp, strides, 0,
                                       f.convBuf.data(), 8, 8, 0, 0);
    CHECK_EQ(xd.mbToBottomEdge, before + (16 - 8) * 8 - (16 - 8) * 8); // net zero
    CHECK_EQ(xd.mbToLeftEdge, -((3 * 4) * 8));
    CHECK_EQ(xd.mbToRightEdge, 5678);
}

// enc:1442-:1523 build_obmc_inter_pred_above/left: the blend identity against
// the landed vmask/hmask kernels on the same inputs.
TEST_CASE("build_obmc_inter_pred blends the adjacent staging with the obmc mask") {
    ObmcFixture f;
    // separate planes for Y/U/V (the real driver blends three distinct
    // planes; aliasing them would re-blend the luma result)
    std::vector<std::uint8_t> dstU((size_t)32 * 32, 0xAA);
    std::vector<std::uint8_t> dstV((size_t)32 * 32, 0xAA);
    // final dst = the pred plane; adjacent tmp = a second pattern
    std::vector<std::uint8_t> tmpPlane((size_t)32 * 32);
    for (int r = 0; r < 32; ++r)
        for (int c = 0; c < 32; ++c) tmpPlane[(size_t)r * 32 + c] = (std::uint8_t)((r * 5 + c * 13 + 9) % 256);
    std::uint8_t* adjacent[3] = {tmpPlane.data(), tmpPlane.data(), tmpPlane.data()};
    int adjacentStride[3] = {32, 32, 32};
    inter::ObmcInterPredCtxt ctxt{};
    ctxt.adjacent = adjacent;
    ctxt.adjacentStride = adjacentStride;
    ctxt.finalDstPtrY = f.predBuf.data();
    ctxt.finalDstStrideY = 32;
    ctxt.finalDstPtrU = dstU.data();
    ctxt.finalDstStrideU = 32;
    ctxt.finalDstPtrV = dstV.data();
    ctxt.finalDstStrideV = 32;
    ctxt.componentMask = inter::kPicBufDescFullMask;
    inter::ObmcXd xd = f.makeXd(6 /*BLOCK_16X16*/, 4, 4);
    // above neighbor of width 2 mi (8 px): overlap = min(16, 64) >> 1 = 8
    inter::buildObmcInterPredAbove(0, &xd, 1 /*rel_mi_col*/, 2 /*above_mi_width*/, nullptr, &ctxt);
    // luma: bw = 8, bh = 8, plane_col = 4, mask = obmc_mask_8. The pre-blend
    // dst is the fixture's 0xAA fill; the blend is in-place over it.
    const std::uint8_t* mask8 = inter::getObmcMask(8);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j) {
            const int m = mask8[i];
            const int t = (int)tmpPlane[(size_t)i * 32 + (4 + j)];
            const int want = (m * 0xAA + (64 - m) * t + 32) >> 6;
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + (4 + j)], want);
        }
    // rows outside the overlap keep the 0xAA fill
    CHECK_EQ((int)f.predBuf[(size_t)10 * 32 + 4], 0xAA);
}

// enc:1822-:1880 svt_aom_precompute_obmc_data: the 8-bit buffer plumbing and
// the ready-flag updates for the three component masks.
TEST_CASE("precompute_obmc_data fills the obmc buffers and raises the flags") {
    ObmcFixture f;
    WiredGraph g;
    // the walk's ref pic must be a REAL plane: point the wired graph's ref
    // desc at the fixture's ref buffer (32x32, stride 32)
    g.refPic.yBuffer = f.refBuf.data();
    g.refPic.uBuffer = f.refBuf.data();
    g.refPic.vBuffer = f.refBuf.data();
    g.refPic.width = 32;
    g.refPic.height = 32;
    g.refPic.yStride = 32;
    g.refPic.uStride = 32;
    g.refPic.vStride = 32;
    g.ppcs.enhancedPic = &f.predPic; // the tmp staging dims source (32x32)
    // a 2x1 mi grid of overlappable above neighbors + one left neighbor
    inter::ObmcNbMi grid[8 * 8] = {};
    for (int i = 0; i < 64; ++i) {
        grid[i].refFrame0 = 1;
        grid[i].mv0 = inter::Mv{0, 0};
        grid[i].interpFilters = 0;
        grid[i].bsize = 3; // BLOCK_8X8
    }
    inter::PrecomputeObmcCtx ctx{};
    std::vector<std::uint8_t> obmc0((size_t)16 * 16 * 4, 0x11);
    std::vector<std::uint8_t> obmc1((size_t)16 * 16 * 4, 0x22);
    ctx.obmcBuff0 = obmc0.data();
    ctx.obmcBuff1 = obmc1.data();
    ctx.bwidth = 16;
    ctx.bheight = 16;
    ctx.bsize = 6; // BLOCK_16X16
    ctx.hbdMd = 0;
    ctx.blkOrgX = 8;
    ctx.blkOrgY = 8;
    ctx.pcs = &g.pcs;
    ctx.superBlockSize = 64;
    inter::ObmcXd xd = f.makeXd(6, 4, 4);
    xd.mi = grid + 2 * 8 + 2; // grid[mi_row=2][mi_col=2]
    xd.miStride = 8;
    ctx.xd = &xd;
    ctx.obmcConvBuf = f.convBuf.data();
    ctx.miCols = 8;
    ctx.miRows = 8;
    ctx.ssX = 1;
    ctx.ssY = 1;
    inter::precomputeObmcData(ctx, inter::kPicBufDescFullMask);
    // the flags rose for both luma and chroma
    CHECK_EQ(ctx.obmcNeighborLumaPredReady, 1);
    CHECK_EQ(ctx.obmcNeighborChromaPredReady, 1);
    // luma neighbor staging (obmc_buff_0) holds the above predictions: the
    // top-left 16x16 window is written from the walk; with the 2-mi-wide
    // above neighbor at rel 0, the first 8 columns carry ref pixels at the
    // neighbor's mv origin and the poisoned 0x11 remains elsewhere in col 15.
    CHECK_EQ((int)obmc0[0], (int)f.refBuf[(size_t)8 * 32 + 8]); // first staged pixel (fullpel copy)
CHECK_EQ((int)obmc0[(size_t)256], (int)f.refBuf[(size_t)4 * 32 + 4]); // the U staging offset
}

// ---------------------------------------------------------------------------
// A3G5 - the pd0 / light-PD1 drivers: svt_aom_simple_luma_unipred
// (enc:2682-:2726), av1_inter_prediction_pd0 (enc:2728-:2782),
// av1_inter_prediction_light_pd1 (enc:2787-:2929) and the two
// svt_aom_inter_pu_prediction_av1_pd0 / _light_pd1 wrappers (enc:3731-:3814).
// ---------------------------------------------------------------------------

namespace {

// A 32x32 fixture pair for the pd drivers.
struct PdFixture {
    static constexpr int kDim = 32;
    PictureBufferDesc ref0{makeDesc(kDim, kDim)};
    PictureBufferDesc ref1{makeDesc(kDim, kDim)};
    PictureBufferDesc pred{makeDesc(kDim, kDim)};
    std::vector<std::uint8_t> ref0Buf{std::vector<std::uint8_t>((size_t)kDim * kDim, 0)};
    std::vector<std::uint8_t> ref1Buf{std::vector<std::uint8_t>((size_t)kDim * kDim, 0)};
    std::vector<std::uint8_t> predBuf{std::vector<std::uint8_t>((size_t)kDim * kDim, 0xAA)};
    std::vector<std::uint16_t> convBuf{std::vector<std::uint16_t>(64 * 64 + 32 * 32, 0xBEEF)};
    PdFixture() {
        for (int r = 0; r < kDim; ++r)
            for (int c = 0; c < kDim; ++c) {
                ref0Buf[(size_t)r * kDim + c] = (std::uint8_t)((r * 13 + c * 3 + 1) % 256);
                ref1Buf[(size_t)r * kDim + c] = (std::uint8_t)((r * 7 + c * 29 + 5) % 256);
            }
        for (PictureBufferDesc* d : {&ref0, &ref1, &pred}) {
            d->yBuffer = d == &ref0 ? ref0Buf.data() : d == &ref1 ? ref1Buf.data() : predBuf.data();
            d->uBuffer = d->yBuffer;
            d->vBuffer = d->yBuffer;
            d->yStride = kDim;
            d->uStride = kDim;
            d->vStride = kDim;
            d->bitDepth = 8;
        }
    }
    inter::ObmcXd xdStorage{};
    inter::InterPdCtxCarrier makeCtx(int bsize, int bw, int bh) {
        xdStorage.bsize = bsize;
        xdStorage.n4W = bw / 4;
        xdStorage.n4H = bh / 4;
        xdStorage.miStride = 16;
        xdStorage.upAvailable = 1;
        xdStorage.leftAvailable = 1;
        xdStorage.mbToLeftEdge = 0;
        xdStorage.mbToRightEdge = 0;
        xdStorage.mbToTopEdge = 0;
        xdStorage.mbToBottomEdge = 0;
        inter::InterPdCtxCarrier c{};
        c.bwidth = (std::uint32_t)bw;
        c.bheight = (std::uint32_t)bh;
        c.bwidthUv = (std::uint32_t)bw / 2;
        c.bheightUv = (std::uint32_t)bh / 2;
        c.blkOrgX = 8;
        c.blkOrgY = 8;
        c.tmpConvBuf = convBuf.data();
        c.xd = &xdStorage;
        c.bsize = bsize;
        return c;
    }
    static inter::BlockMiCarrier makeMi(Mv mv0, Mv mv1, std::uint8_t rf1) {
        inter::BlockMiCarrier mi{};
        mi.mv[0] = mv0;
        mi.mv[1] = mv1;
        mi.interpFilters = 0;
        mi.refFrame[0] = 1;
        mi.refFrame[1] = rf1;
        return mi;
    }
};

} // namespace

// enc:2728-:2782 av1_inter_prediction_pd0, single-ref fullpel: dst == ref0 at
// (org + mv>>3).
TEST_CASE("pd0 single-ref fullpel copies the ref block") {
    PdFixture f;
    inter::BlockMiCarrier mi = PdFixture::makeMi(inter::Mv{16, 8}, inter::Mv{0, 0}, 0 /* NONE_FRAME */);
    inter::ScaleFactors sfId{};
    sfId.xScaleFp = inter::kRefNoScale;
    sfId.yScaleFp = inter::kRefNoScale;
    inter::av1InterPredictionPd0(64, f.makeCtx(3 /*BLOCK_8X8*/, 8, 8), mi, &f.ref0, &f.ref1, &f.pred, &sfId,
                                 &sfId);
    // pos = (8 + 2, 8 + 1); dst origin (0,0)
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], (int)f.ref0Buf[(size_t)(9 + i) * 32 + (10 + j)]);
    CHECK_EQ((int)f.predBuf[(size_t)8 * 32], 0xAA); // outside untouched
}

// enc:2728-:2782 av1_inter_prediction_pd0, compound: the rounded average of
// the two fullpel ref blocks.
TEST_CASE("pd0 compound averages the two ref blocks") {
    PdFixture f;
    inter::BlockMiCarrier mi = PdFixture::makeMi(inter::Mv{0, 0}, inter::Mv{0, 0}, 5 /* BWDREF: compound */);
    inter::ScaleFactors sfId{};
    sfId.xScaleFp = inter::kRefNoScale;
    sfId.yScaleFp = inter::kRefNoScale;
    inter::av1InterPredictionPd0(64, f.makeCtx(3, 8, 8), mi, &f.ref0, &f.ref1, &f.pred, &sfId, &sfId);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j) {
            const int p0 = (int)f.ref0Buf[(size_t)(8 + i) * 32 + (8 + j)];
            const int p1 = (int)f.ref1Buf[(size_t)(8 + i) * 32 + (8 + j)];
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], (p0 + p1 + 1) / 2);
        }
}

// enc:2787-:2929 av1_inter_prediction_light_pd1, 8-bit luma fullpel compound:
// the same rounded-average identity through the light-pd1 staging chain.
TEST_CASE("light_pd1 luma compound averages the two ref blocks (8-bit)") {
    PdFixture f;
    inter::BlockMiCarrier mi = PdFixture::makeMi(inter::Mv{0, 0}, inter::Mv{0, 0}, 5);
    inter::ScaleFactors sfId2{};
    sfId2.xScaleFp = inter::kRefNoScale;
    sfId2.yScaleFp = inter::kRefNoScale;
    inter::av1InterPredictionLightPd1(64, f.makeCtx(3, 8, 8), mi, &f.ref0, &f.ref1, &f.pred,
                                      inter::kPicBufDescLumaMask, 0, &sfId2, &sfId2, nullptr);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j) {
            const int p0 = (int)f.ref0Buf[(size_t)(8 + i) * 32 + (8 + j)];
            const int p1 = (int)f.ref1Buf[(size_t)(8 + i) * 32 + (8 + j)];
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], (p0 + p1 + 1) / 2);
        }
}

// enc:2787-:2929 light_pd1 chroma flags: Cb-only writes the U plane only.
TEST_CASE("light_pd1 chroma flag routing writes only the requested plane") {
    PdFixture f;
    inter::BlockMiCarrier mi = PdFixture::makeMi(inter::Mv{0, 0}, inter::Mv{0, 0}, 0);
    // Cb only (16x16 luma -> 8x8 chroma at org/2)
    inter::ScaleFactors sfId3{};
    sfId3.xScaleFp = inter::kRefNoScale;
    sfId3.yScaleFp = inter::kRefNoScale;
    inter::av1InterPredictionLightPd1(64, f.makeCtx(6, 16, 16), mi, &f.ref0, &f.ref1, &f.pred,
                                      inter::kPicBufDescCbFlag, 0, &sfId3, &sfId3, nullptr);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], (int)f.ref0Buf[(size_t)(4 + i) * 32 + (4 + j)]);
}

// enc:2682-:2726 svt_aom_simple_luma_unipred: the tf path with the identity
// scale factors; fullpel mv -> the ref block at the pu origin.
TEST_CASE("simple_luma_unipred copies the ref block through the tf predictor") {
    PdFixture f;
    inter::ScaleFactors sfId{};
    sfId.xScaleFp = inter::kRefNoScale;
    sfId.yScaleFp = inter::kRefNoScale;
    inter::simpleLumaUnipred(64, sfId, 0, inter::Mv{0, 0}, 8, 8, 8, 8, &f.ref0, &f.pred, 4, 4, 8, 0, 0, 0, 0, 0);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            CHECK_EQ((int)f.predBuf[(size_t)(4 + i) * 32 + (4 + j)], (int)f.ref0Buf[(size_t)(8 + i) * 32 + (8 + j)]);
}

// enc:3731-:3767 / :3772-:3814 the wrappers: routing through getRefPicBuffer
// and the component-mask mapping (md_stage 0 -> luma; lpd1_chroma_comp
// 1/2/3 -> chroma/Cb/Cr).
TEST_CASE("inter_pu_prediction wrappers route refs and component masks") {
    ObmcFixture f;
    WiredGraph g;
    g.ppcs.enhancedPic = &f.predPic;
    PdFixture pd;
    // wire the graph's refs to the pd fixture planes so the routed refs are
    // observable
    g.refPic = pd.ref0;
    g.refPic.yBuffer = pd.ref0Buf.data();
    g.refPic.uBuffer = pd.ref0Buf.data();
    g.refPic.vBuffer = pd.ref0Buf.data();
    g.refPic.yStride = 32;
    g.refPic.uStride = 32;
    g.refPic.vStride = 32;
    g.ppcs.isNotScaled = 1;
    inter::BlockMiCarrier mi = PdFixture::makeMi(inter::Mv{0, 0}, inter::Mv{0, 0}, 0);
    inter::InterPdCtxCarrier ctx = pd.makeCtx(3, 8, 8);
    inter::ScaleFactors sfIdW{};
    sfIdW.xScaleFp = inter::kRefNoScale;
    sfIdW.yScaleFp = inter::kRefNoScale;
    // pd0 wrapper: the routed ref0 (== pd.ref0) lands at the block
    inter::interPuPredictionAv1Pd0(0, ctx, g.pcs, 64, sfIdW, mi, &pd.pred);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            CHECK_EQ((int)pd.predBuf[(size_t)i * 32 + j], (int)pd.ref0Buf[(size_t)(8 + i) * 32 + (8 + j)]);

    // light wrapper: md_stage 0 -> luma mask; lpd1_chroma_comp 2 -> Cb flag
    inter::interPuPredictionAv1LightPd1(0, ctx, g.pcs, 64, sfIdW, mi, &pd.pred, 0 /* MD_STAGE_0 */, 1);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            CHECK_EQ((int)pd.predBuf[(size_t)i * 32 + j], (int)pd.ref0Buf[(size_t)(8 + i) * 32 + (8 + j)]);
    // re-poison so the Cb-only write is observable on its own; the Cb block
    // is 8x8 chroma, so the carrier must carry the 16x16 luma geometry
    std::fill(pd.predBuf.begin(), pd.predBuf.end(), (std::uint8_t)0xAA);
    inter::InterPdCtxCarrier ctx16 = pd.makeCtx(6, 16, 16);
    inter::interPuPredictionAv1LightPd1(0, ctx16, g.pcs, 64, sfIdW, mi, &pd.pred, 3 /* MD_STAGE_3 */,
                                        2 /* COMPONENT_CHROMA_CB */);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            CHECK_EQ((int)pd.predBuf[(size_t)i * 32 + j], (int)pd.ref0Buf[(size_t)(4 + i) * 32 + (4 + j)]);
}

// ---------------------------------------------------------------------------
// A3G6 - the inter-intra chain: ii_weights1d + ii_size_scales +
// build_smooth_interintra_mask + init_ii_masks/get_ii_mask (inter_prediction
// .c:2228-:2307), svt_aom_combine_interintra (+_highbd) (:2309-:2341,
// :2479-:2509) and inter_intra_prediction (enc:2211-:2392).
// ---------------------------------------------------------------------------

namespace {

// The recording probe for the injectable svt_av1_predict_intra_block: writes
// a deterministic pattern into the recon buffer and records the args (the
// Pack2dFn probe precedent; the intra driver itself is the A2 partition).
struct PredictIntraSeen {
    int bsize;
    int txSize;
    int mode;
    int plane;
    int bitDepth;
    const std::uint8_t* topNeigh;
    const std::uint8_t* leftNeigh;
    std::uint8_t top0;
    std::uint8_t left0;
    std::vector<std::uint8_t> top;
    std::vector<std::uint8_t> left;
};
PredictIntraSeen g_piSeen{};
std::vector<std::uint8_t> g_intraCopy;

void probePredictIntra(void* xd, int bsize, int txSize, int mode, int angleDelta, int usePalette, void* paletteInfo,
                       int filterIntraMode, const std::uint8_t* topNeighArray, const std::uint8_t* leftNeighArray,
                       inter::PictureBufferDesc* reconBuffer, int colOff, int rowOff, int plane, int shape,
                       std::uint32_t dstOffsetX, std::uint32_t dstOffsetY, int bitDepth) {
    (void)xd;
    (void)angleDelta;
    (void)usePalette;
    (void)paletteInfo;
    (void)filterIntraMode;
    (void)colOff;
    (void)rowOff;
    (void)shape;
    (void)dstOffsetX;
    (void)dstOffsetY;
    g_piSeen.bsize = bsize;
    g_piSeen.txSize = txSize;
    g_piSeen.mode = mode;
    g_piSeen.plane = plane;
    g_piSeen.bitDepth = bitDepth;
    g_piSeen.topNeigh = topNeighArray;
    g_piSeen.leftNeigh = leftNeighArray;
    g_piSeen.top0 = topNeighArray[-1]; // the callee sees the +1 offset arrays
    g_piSeen.left0 = leftNeighArray[-1];
    const int w = 8, h = 8;
    g_piSeen.top.assign(topNeighArray, topNeighArray + 2 * w);
    g_piSeen.left.assign(leftNeighArray, leftNeighArray + 2 * h);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            reconBuffer->yBuffer[(size_t)r * reconBuffer->yStride + c] = (std::uint8_t)((r * 3 + c * 17 + 4) % 256);
    g_intraCopy.assign(reconBuffer->yBuffer, reconBuffer->yBuffer + (size_t)reconBuffer->yStride * h);
}

} // namespace

// The ii tables, diff-verified against the reference file text (the RC1
// precedent) plus the size-scale semantics.
TEST_CASE("ii weights and size scales match the reference tables") {
    const std::string text = referenceTextIp();
    const auto weights = bodyIntsIp(tableBodyIp(text, "ii_weights1d[MAX_SB_SIZE]"));
    const auto scales = bodyIntsIp(tableBodyIp(text, "ii_size_scales[BLOCK_SIZES_ALL]"));
    REQUIRE(weights.size() == 128);
    REQUIRE(scales.size() == 22);
    for (int i = 0; i < 128; ++i) CHECK_EQ((int)inter::iiWeights1d()[i], weights[(size_t)i]);
    for (int i = 0; i < 22; ++i) CHECK_EQ((int)inter::iiSizeScales()[i], scales[(size_t)i]);
}

// inter_prediction.c:2244-:2283 build_smooth_interintra_mask over every
// allowed bsize and all four II modes, against the per-mode oracle.
TEST_CASE("init_ii_masks builds the smooth masks per the mode oracle") {
    inter::initIiMasks();
    for (int bsize = 0; bsize <= 9; ++bsize) { // BLOCK_4X4 .. BLOCK_32X32
        const int bw = inter::kBlockSizeWide[bsize];
        const int bh = inter::kBlockSizeHigh[bsize];
        const int scale = inter::iiSizeScales()[bsize];
        for (int mode = 0; mode < 4; ++mode) {
            const std::uint8_t* mask = inter::getIiMask(bsize, mode);
            REQUIRE(mask != nullptr);
            for (int i = 0; i < bh; ++i)
                for (int j = 0; j < bw; ++j) {
                    int want;
                    switch (mode) {
                    case 1: want = inter::iiWeights1d()[i * scale]; break; // II_V_PRED
                    case 2: want = inter::iiWeights1d()[j * scale]; break; // II_H_PRED
                    case 3: want = inter::iiWeights1d()[(i < j ? i : j) * scale]; break; // II_SMOOTH_PRED
                    default: want = 32; break; // II_DC_PRED
                    }
                    CHECK_EQ((int)mask[(size_t)i * bw + j], want);
                }
        }
    }
    // bsize > BLOCK_32X32 has no ii mask (smooth_ii_masks stays null)
    CHECK_EQ(inter::getIiMask(12 /*BLOCK_64X64*/, 0), nullptr);
}

// inter_prediction.c:2479-:2509 svt_aom_combine_interintra: the wedge path
// blends with the soft mask; the non-wedge path with the ii mask; the
// wedge-not-used gate is a no-op.
TEST_CASE("combine_interintra blends via the wedge or the ii mask") {
    const int bsize = 6; // BLOCK_16X16
    const int w = 16, h = 16;
    Plane8 inter_(w, h, 16);
    Plane8 intra(w, h, 16);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            inter_.at(r, c) = (std::uint8_t)((r * 7 + c * 11) % 256);
            intra.at(r, c) = (std::uint8_t)((r * 13 + c * 5 + 3) % 256);
        }
    inter::initWedgeMasks();
    inter::initIiMasks();

    // wedge path: mask = soft mask, comppred = blend(intra, inter)
    Plane8 dst(w, h, 16);
    dst.fill(0x5A);
    std::memcpy(dst.buf.data(), inter_.buf.data(), (size_t)w * h);
    inter::combineInterintra(1 /*II_V_PRED*/, 1 /*use_wedge*/, 4, 0, bsize, bsize, dst.buf.data(), dst.stride,
                             dst.buf.data(), dst.stride, intra.buf.data(), intra.stride);
    const std::uint8_t* wmask = inter::getContiguousSoftMask(4, 0, bsize);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j)
            CHECK_EQ((int)dst.at(i, j),
                     blendA64(wmask[i * 16 + j], intra.at(i, j), inter_.at(i, j)));

    // non-wedge path: mask = the ii mask (stride = plane width)
    Plane8 dst2(w, h, 16);
    std::memcpy(dst2.buf.data(), inter_.buf.data(), (size_t)w * h);
    inter::combineInterintra(2 /*II_H_PRED*/, 0, 0, 0, bsize, bsize, dst2.buf.data(), dst2.stride, dst2.buf.data(),
                             dst2.stride, intra.buf.data(), intra.stride);
    const std::uint8_t* imask = inter::getIiMask(bsize, 2);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j)
            CHECK_EQ((int)dst2.at(i, j), blendA64(imask[i * 16 + j], intra.at(i, j), inter_.at(i, j)));
}

// enc:2211-:2392 inter_intra_prediction, luma plane only: the neighbor
// gather, the injectable intra predictor's view, and the final blend.
TEST_CASE("inter_intra_prediction gathers neighbors and blends (luma, wedge)") {
    const int bsize = 3; // BLOCK_8X8
    const int w = 8, h = 8;
    Plane8 pred(w, h, 16);
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) pred.at(r, c) = (std::uint8_t)((r * 19 + c * 3) % 256);
    // neighbor arrays: the gather reads top_array + pu_origin_x (2*bwidth
    // bytes), left_array + pu_origin_y (bheight*multiplier bytes) and
    // top_left_array[left_array_size + x - y]; the arrays are filled
    // DIRECTLY at those index spaces.
    std::vector<std::uint8_t> topArr(256, 0x77), leftArr(256, 0x88), tlArr(256, 0x99);
    for (int i = 0; i < 128; ++i) {
        topArr[(size_t)i] = (std::uint8_t)(i * 2 + 1);
        leftArr[(size_t)i] = (std::uint8_t)(i * 2 + 2);
    }
    inter::NaUnitCarrier na{topArr.data(), leftArr.data(), tlArr.data(), 65 /*left_array_size*/};
    inter::initWedgeMasks();
    inter::initIiMasks();
    Plane8 dst(w, h, 16);
    std::memcpy(dst.buf.data(), pred.buf.data(), (size_t)dst.stride * h); // full plane

    g_piSeen = PredictIntraSeen{};
    inter::PictureBufferDesc predDesc{};
    predDesc.yBuffer = dst.buf.data();
    predDesc.uBuffer = dst.buf.data();
    predDesc.vBuffer = dst.buf.data();
    predDesc.yStride = dst.stride;
    predDesc.uStride = dst.stride / 2;
    predDesc.vStride = dst.stride / 2;
    inter::interIntraPrediction(64 /*sb_size*/, 0 /*has_uv*/, nullptr /*intrapred_buf*/, false /*use_precomputed*/,
                                &predDesc, 1 /*II_V_PRED*/, 1 /*use_wedge*/, 2, &na, nullptr, nullptr,
                                nullptr /*xd*/, bsize, 0 /*shape*/, 8, 8, 0, 0, inter::kPicBufDescLumaMask, 8, 0,
                                probePredictIntra);
    // the probe saw the gathered neighbors at its +1 offset arrays
    CHECK_EQ(g_piSeen.mode, 1); // interintra_to_intra_mode[II_V_PRED] = V_PRED
    CHECK_EQ(g_piSeen.top0, 0x99); // the top-left corner byte
    CHECK_EQ((int)g_piSeen.top[0], (int)topArr[(size_t)8]); // top_array + pu_origin_x
    CHECK_EQ((int)g_piSeen.left[0], (int)leftArr[(size_t)8]); // left_array + pu_origin_y
    // the blend: dst == AOM_BLEND_A64(wedge mask, intra pattern, inter pred)
    const std::uint8_t* wmask = inter::getContiguousSoftMask(2, inter::kInterintraWedgeSign, bsize);
    for (int i = 0; i < h; ++i)
        for (int j = 0; j < w; ++j) {
            const int m = wmask[i * 8 + j];
            const int intra = (i * 3 + j * 17 + 4) % 256;
            CHECK_EQ((int)dst.at(i, j), blendA64(m, intra, pred.at(i, j)));
        }
}

// ---------------------------------------------------------------------------
// A3G7 - the dispatcher: svt_aom_inter_prediction (enc:3211-:3543),
// inter_chroma_4xn_pred (enc:3030-:3208), av1_inter_prediction_obmc
// (enc:2932-:3023) and the svt_aom_inter_pu_prediction_av1_obmc wrapper
// (enc:3882-:3912).
// ---------------------------------------------------------------------------

namespace {

// The dispatcher's fully wired carrier: 64x64 enhanced, unscaled, order hints
// off (the dist-wtd assign is skipped), 4x4 chroma subsampling. The ref
// wrappers wire at first use (wireRef).
struct DispCarrier {
    PictureControlSetGetPicCarrier pcs{};
    PictureParentControlSetGetPicCarrier ppcs{};
    inter::EbReferenceObjectCarrier refObj{nullptr};
    inter::EbObjectWrapperCarrier refWrapper{&refObj};
    inter::InterPredictionCarrier c{};
    DispCarrier() {
        pcs.ppcs = &ppcs;
        ppcs.isRef = 0;
        ppcs.isNotScaled = 1;
        ppcs.renderWidth = 64;
        ppcs.renderHeight = 64;
        for (int l = 0; l < 2; ++l)
            for (int i = 0; i < 4; ++i) pcs.refPicPtrArray[l][i] = &refWrapper;
        c.pcs = &pcs;
        c.superBlockSize = 64;
        c.sfIdentity.xScaleFp = inter::kRefNoScale;
        c.sfIdentity.yScaleFp = inter::kRefNoScale;
        c.enableOrderHint = false;
        c.orderHintBits = 7;
        c.isNotScaled = 1;
        c.miCols = 16;
        c.miRows = 16;
        c.ssX = 1;
        c.ssY = 1;
        c.hasUv = 1;
    }
    void wireRef(inter::PictureBufferDesc* ref) { refObj.referencePicture = ref; }
};

// A pair of 32x32 refs + a 32x32 pred with real planes (the PdFixture shape).
struct DispFixture {
    static constexpr int kDim = 32;
    PictureBufferDesc ref0{makeDesc(kDim, kDim)};
    PictureBufferDesc ref1{makeDesc(kDim, kDim)};
    PictureBufferDesc pred{makeDesc(kDim, kDim)};
    std::vector<std::uint8_t> ref0Buf{std::vector<std::uint8_t>((size_t)kDim * kDim, 0)};
    std::vector<std::uint8_t> ref1Buf{std::vector<std::uint8_t>((size_t)kDim * kDim, 0)};
    std::vector<std::uint8_t> predBuf{std::vector<std::uint8_t>((size_t)kDim * kDim, 0xAA)};
    std::vector<std::uint16_t> convBuf{std::vector<std::uint16_t>(128 * 128 + 64 * 64, 0xBEEF)};
    std::vector<std::uint8_t> segMask{std::vector<std::uint8_t>(128 * 128, 0x5C)};
    DispFixture() {
        for (int r = 0; r < kDim; ++r)
            for (int c = 0; c < kDim; ++c) {
                ref0Buf[(size_t)r * kDim + c] = (std::uint8_t)((r * 13 + c * 3 + 1) % 256);
                ref1Buf[(size_t)r * kDim + c] = (std::uint8_t)((r * 7 + c * 29 + 5) % 256);
            }
        for (PictureBufferDesc* d : {&ref0, &ref1, &pred}) {
            d->yBuffer = d == &ref0 ? ref0Buf.data() : d == &ref1 ? ref1Buf.data() : predBuf.data();
            d->uBuffer = d->yBuffer;
            d->vBuffer = d->yBuffer;
            d->yStride = kDim;
            d->uStride = kDim;
            d->vStride = kDim;
            d->bitDepth = 8;
        }
    }
    inter::BlockMiCarrier mi(std::uint8_t rf1) const {
        inter::BlockMiCarrier m{};
        m.mv[0] = Mv{0, 0};
        m.mv[1] = Mv{0, 0};
        m.interpFilters = 0;
        m.refFrame[0] = 1;
        m.refFrame[1] = rf1;
        m.mode = 4 /*NEARESTMV*/;
        m.motionMode = 0 /*TRANSLATION*/;
        return m;
    }
};

} // namespace

// enc:3211-:3543 the dispatcher, single-ref plain fullpel: luma + chroma ==
// the ref block at the pu origin.
TEST_CASE("inter_prediction dispatcher single-ref fullpel copies luma+chroma") {
    DispCarrier dc;
    DispFixture f;
    dc.c.tmpConvBuf = f.convBuf.data();
    dc.c.segMaskBuf = f.segMask.data();
    dc.c.obmcBuff0 = nullptr;
    dc.c.obmcBuff1 = nullptr;
    inter::ObmcXd xd{};
    xd.bsize = 3; // BLOCK_8X8
    xd.n4W = 2;
    xd.n4H = 2;
    xd.mbToLeftEdge = -32;
    xd.mbToRightEdge = 32;
    xd.mbToTopEdge = -32;
    xd.mbToBottomEdge = 32;
    inter::interPrediction(dc.c, f.mi(0), nullptr, nullptr, xd, 3, 0, false, false,
                           nullptr, nullptr, nullptr, &f.ref0, nullptr, 8, 8, &f.pred, 4, 4,
                           inter::kPicBufDescFullMask, 8, 0, probePredictIntra, nullptr);
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            // chroma origin ROUND_UV(8)>>1 = 4; dst chroma origin ROUND_UV(4)>>1 = 0
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], (int)f.ref0Buf[(size_t)(4 + i) * 32 + (4 + j)]);
        }
}

// the dispatcher, compound: the rounded average through the jnt staging.
TEST_CASE("inter_prediction dispatcher compound averages the two refs") {
    DispCarrier dc;
    DispFixture f;
    dc.c.tmpConvBuf = f.convBuf.data();
    dc.c.segMaskBuf = f.segMask.data();
    inter::ObmcXd xd{};
    xd.bsize = 3;
    xd.n4W = 2;
    xd.n4H = 2;
    inter::BlockMiCarrier m = f.mi(5); // compound (rf1 > 0)
    m.compoundIdx = 1; // compound_idx 1 = the plain-average selection
    inter::interPrediction(dc.c, m, nullptr, nullptr, xd, 3, 0, false, false,
                           nullptr, nullptr, nullptr, &f.ref0, &f.ref1, 8, 8, &f.pred, 0, 0,
                           inter::kPicBufDescLumaMask, 8, 0, probePredictIntra, nullptr);
    for (int i = 0; i < 1; ++i)
    MESSAGE("dst row0:");
    for (int j = 0; j < 8; ++j)
        MESSAGE("dst[", j, "]=", (int)f.predBuf[j], " stg=", (int)f.convBuf[j], " p1=", (int)f.ref1Buf[8 * 32 + 8 + j]);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j) {
            const int p0 = (int)f.ref0Buf[(size_t)(8 + i) * 32 + (8 + j)];
            const int p1 = (int)f.ref1Buf[(size_t)(8 + i) * 32 + (8 + j)];
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], (p0 + p1 + 1) / 2);
        }
}

// the dispatcher, masked compound (wedge): dst == the blend of the ref0
// staging and the ref1 prediction (the A3G3 identity through the full path).
TEST_CASE("inter_prediction dispatcher masked wedge composes the blend") {
    DispCarrier dc;
    DispFixture f;
    dc.c.tmpConvBuf = f.convBuf.data();
    dc.c.segMaskBuf = f.segMask.data();
    inter::initWedgeMasks();
    inter::ObmcXd xd{};
    xd.bsize = 6; // BLOCK_16X16
    xd.n4W = 4;
    xd.n4H = 4;
    inter::BlockMiCarrier m = f.mi(5);
    m.interinterComp.type = inter::CompoundWedge;
    m.interinterComp.wedgeIndex = 3;
    m.interinterComp.wedgeSign = 0;
    inter::interPrediction(dc.c, m, nullptr, nullptr, xd, 6, 0, false, false,
                           nullptr, nullptr, nullptr, &f.ref0, &f.ref1, 8, 8, &f.pred, 0, 0,
                           inter::kPicBufDescLumaMask, 8, 0, probePredictIntra, nullptr);
    const std::uint8_t* wmask = inter::getContiguousSoftMask(3, 0, 6);
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 16; ++j) {
            const int p0 = (int)f.ref0Buf[(size_t)(8 + i) * 32 + (8 + j)];
            const int p1 = (int)f.ref1Buf[(size_t)(8 + i) * 32 + (8 + j)];
            const int want = (wmask[i * 16 + j] * p0 + (64 - wmask[i * 16 + j]) * p1 + 32) >> 6;
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], want);
        }
}

// the dispatcher, inter-intra hook: single-ref + is_interintra_used -> after
// the inter pred the wedge inter-intra blend with the injectable's pattern.
TEST_CASE("inter_prediction dispatcher hooks the inter-intra blend") {
    DispCarrier dc;
    DispFixture f;
    dc.c.tmpConvBuf = f.convBuf.data();
    dc.c.segMaskBuf = f.segMask.data();
    inter::initWedgeMasks();
    inter::ObmcXd xd{};
    xd.bsize = 3;
    xd.n4W = 2;
    xd.n4H = 2;
    inter::BlockMiCarrier m = f.mi(0);
    m.isInterintraUsed = 1;
    m.interintraMode = 2; // II_H_PRED
    m.useWedgeInterintra = 1;
    m.interintraWedgeIndex = 1;
    // the inter-intra gather needs real neighbor arrays (pu 8,8)
    std::vector<std::uint8_t> naTop(256, 0x77), naLeft(256, 0x88), naTl(256, 0x99);
    inter::NaUnitCarrier na{naTop.data(), naLeft.data(), naTl.data(), 65};
    inter::interPrediction(dc.c, m, nullptr, nullptr, xd, 3, 0, false, false,
                           &na, nullptr, nullptr, &f.ref0, nullptr, 8, 8, &f.pred, 0, 0,
                           inter::kPicBufDescLumaMask, 8, 0, probePredictIntra, nullptr);
    const std::uint8_t* wmask = inter::getContiguousSoftMask(1, inter::kInterintraWedgeSign, 3);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j) {
            const int inter_ = (int)f.ref0Buf[(size_t)(8 + i) * 32 + (8 + j)];
            const int intra = (i * 3 + j * 17 + 4) % 256;
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j],
                     blendA64(wmask[i * 8 + j], intra, inter_));
        }
}

// enc:3030-:3208 inter_chroma_4xn_pred: BLOCK_4X4 luma with the 3x3 mi grid
// of inter neighbors; the chroma walks rows/cols -1..0 and predicts from each
// neighbor's ref at the shared chroma origin.
TEST_CASE("inter_chroma_4xn_pred predicts from the 2x2 mi window") {
    DispCarrier dc;
    DispFixture f;
    dc.wireRef(&f.ref0);
    dc.c.tmpConvBuf = f.convBuf.data();
    dc.c.segMaskBuf = f.segMask.data();
    // the mi grid: 3x3 with the current block at [1][1]; all inter, fullpel,
    // ref 1 (LAST_FRAME), BLOCK_4X4
    inter::ObmcNbMi grid[9] = {};
    for (int i = 0; i < 9; ++i) {
        grid[i].refFrame0 = 1;
        grid[i].mv0 = Mv{0, 0};
        grid[i].interpFilters = 0;
        grid[i].bsize = 0; // BLOCK_4X4
    }
    inter::Chroma4xnXd xd{};
    xd.mi = grid + 4; // mi[0] = the current block (grid[1][1])
    xd.miStride = 3;
    inter::ConvolveParams cpCb = inter::getConvParamsNoRound(0, f.convBuf.data(), 64, 0, 8);
    inter::ConvolveParams cpCr = inter::getConvParamsNoRound(0, f.convBuf.data(), 64, 0, 8);
    const std::uint8_t sub8x8 = inter::interChroma4xnPred(dc.c, xd, f.mi(0), &f.pred, 0, 0, 4, 4, 1, 1,
                                                          0 /*BLOCK_4X4*/, &cpCb, &cpCr, f.segMask.data(), 8,
                                                          nullptr);
    CHECK_EQ(sub8x8, 1);
    // the 2x2 chroma window (b8 = 4) predicts from the grid neighbors: the
    // first neighbor's ref at the chroma origin (pu (4,4) -> ROUND_UV >> 1
    // = (4,4) as ROUND_UV floors to 8), dst chroma origin 0
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j)
            CHECK_EQ((int)f.predBuf[(size_t)i * 32 + j], (int)f.ref0Buf[(size_t)(4 + i) * 32 + (4 + j)]);
}
