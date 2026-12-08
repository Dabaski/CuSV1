// W22/A11 NM1a - tests for the AomDenoiseAndModel ctor/dctor pair
// (third_party/SVT-AV1/Source/Lib/Codec/noise_model.c:2149-2211 +
// noise_model.h:203-242).
//
// DRAFTED RED STATE (W22 standby, 2026-12-08): the port API does not exist
// yet; the first build of this file fails to compile - the recorded RED
// for the NM1a slice (AGENTS.md: a compile error is a valid RED). NOT
// registered in the l9 CMakeLists yet; registered at the NM1 cycle start.
// NM1b-d (realloc_if_necessary / unpack_2d_pic / denoise_and_model_run)
// follow the lead's pack/unpack seam ruling (l9 cannot link l6, where
// pack2dPic/unpackHighbdPic already landed).
//
// ORACLE - the reference's own semantics, cited line by line (the A3M/A11
// test-side-transcription precedent):
//  - svt_aom_denoise_and_model_ctor (noise_model.c:2161-2211):
//    * use_highbd = SVT_EFFECTIVE_BIT_DEPTH(encoder_bit_depth) > EB_EIGHT_BIT
//      (:2164); with CONFIG_ENABLE_HIGH_BIT_DEPTH the macro is the identity
//      (EbConfigMacros.h:292-293), so use_highbd = (encoder_bit_depth > 8);
//    * chroma_sub_log2[0] = (fmt == EB_YUV444 ? 0 : 1) (:2168),
//      chroma_sub_log2[1] = (fmt >= EB_YUV422 ? 0 : 1) (:2169);
//    * input_size = width * height (:2173); derive_input_resolution
//      (sequence_control_set.c:120-139; thresholds definitions.h:1819-1824:
//      240p_TH 0x28500, 360p_TH 0x4CE00, 480p_TH 0xA1400, 720p_TH 0x16DA00,
//      1080p_TH 0x535200, 4K_TH 0x140A000; ResolutionRange 0..6 at
//      definitions.h:1808-1817);
//    * denoise_block_size = 32; if adaptive_film_grain: res <= 1080p_RANGE
//      -> 8, else res <= 4K_RANGE -> 16, else (8K) stays 32 (:2176-2183).
//      ENUMERATED (rule 6): adaptive {0,1} x res {0..6} = 14 pairs; the
//      ladder: non-adaptive all 32; adaptive res<=4 -> 8, res==5 -> 16,
//      res==6 -> 32;
//    * block_size (:2185); noise_level = (float)(noise_level / 10.0) (:2186);
//      bit_depth = effective > 8 ? 10 : 8 (:2187);
//    * width/height/y_stride/uv_stride passthrough (:2189-2192); NOTE
//      v_stride is NOT consumed by the ctor (:2192 reads u_stride only);
//    * denoised[0] calloc ((y_stride * height) << use_highbd) (:2196);
//      denoised[1]/[2] calloc ((uv_stride * (height >> chroma_sub_log2[0]))
//      << use_highbd) (:2197-2200); packed[0..2] calloc ONLY when use_highbd
//      (:2202-2206), sizes (y_stride*height) / (uv_stride*(height>>sub0))
//      uint16 elements;
//    * denoise_apply passthrough (:2208); dctor = denoise_and_model_dctor
//      (:2171); return EB_ErrorNone - the EB_CHECK_MEM failure branch of
//      EB_CALLOC (svt_malloc.h:194-198) is UNREACHABLE under the port's
//      throwing vectors (the resizePlaneC named deviation);
//  - denoise_and_model_dctor (noise_model.c:2149-2159): frees flat_blocks,
//    denoised[0..2], packed[0..2], then svt_aom_noise_model_free +
//    svt_aom_flat_block_finder_free (both landed, null-safe + zeroing:
//    noise_model.cpp:454-461, :708-721; equationSystemFree :226-234 is
//    vector-based, so the zeroed-struct dctor path is safe);
//  - the ctor sets NEITHER num_blocks_w/h (realloc :2220-2221) NOR
//    noise_psd (realloc :2242-2243) NOR flat_blocks (realloc :2222) - they
//    stay zero/empty after ctor (the EB_CALLOC-zeroing observation).
//
// TOLERANCE: none - exact integer/float comparisons; every enumerated
// noise_level quotient (0, 0.5, 1, 10, 6553.5) is exactly representable in
// float (the quotient's mantissa fits 24 bits), so the float compare is
// exact, not epsilon.

#include <doctest.h>

#include <analysis.h>

#include <cstdint>
#include <vector>

namespace {

// init-data builder: the given geometry + adaptive flag + bit depth + color
// format; 420 chroma strides (u = v = width/2), noise_level 0, apply 0.
analysis::DenoiseAndModelInitData makeInit(std::uint32_t width, std::uint32_t height,
                                           bool adaptive, std::uint32_t bitDepth = 8,
                                           std::uint32_t colorFormat = 1 /*420*/) {
    analysis::DenoiseAndModelInitData d{};
    d.noiseLevel = 0;
    d.encoderBitDepth = bitDepth;
    d.encoderColorFormat = colorFormat;
    d.width = static_cast<std::uint16_t>(width);
    d.height = static_cast<std::uint16_t>(height);
    d.yStride = static_cast<std::uint16_t>(width);
    d.uStride = static_cast<std::uint16_t>(width / 2);
    d.vStride = static_cast<std::uint16_t>(width / 2);
    d.denoiseApply = 0;
    d.adaptiveFilmGrain = adaptive;
    return d;
}

}  // namespace

TEST_CASE("NM1a ctor block-size ladder over adaptive x resolution range") {
    // The enumerated range (rule 6): adaptive {0,1} x res {0..6}. The
    // geometry per band (product = width*height inside the band):
    //   res 0 (<0x28500):   320x240   =    76800
    //   res 1 (<0x4CE00):   640x360   =   230400
    //   res 2 (<0xA1400):   854x480   =   409920
    //   res 3 (<0x16DA00): 1280x720   =   921600
    //   res 4 (<0x535200): 1920x1080  =  2073600
    //   res 5 (<0x140A000): 3840x2160 =  8294400
    //   res 6 (>=0x140A000 = 21012480): 4896x4320 = 21150720
    const std::uint32_t bandW[7] = {320, 640, 854, 1280, 1920, 3840, 4896};
    const std::uint32_t bandH[7] = {240, 360, 480, 720, 1080, 2160, 4320};
    // Expected ladder (noise_model.c:2176-2183).
    const int expectedAdaptiveOff[7] = {32, 32, 32, 32, 32, 32, 32};
    const int expectedAdaptiveOn[7] = {8, 8, 8, 8, 8, 16, 32};

    for (int res = 0; res < 7; ++res) {
        for (bool adaptive : {false, true}) {
            CAPTURE(res);
            CAPTURE(adaptive);
            analysis::DenoiseAndModelInitData d =
                makeInit(bandW[res], bandH[res], adaptive);
            analysis::AomDenoiseAndModel m{};
            REQUIRE(analysis::denoiseAndModelCtor(&m, &d) == 0);
            CHECK(m.blockSize == (adaptive ? expectedAdaptiveOn[res]
                                           : expectedAdaptiveOff[res]));
            analysis::denoiseAndModelDctor(&m);
        }
    }
}

TEST_CASE("NM1a ctor bit-depth map and the highbd packed allocation") {
    // bit_depth = effective > 8 ? 10 : 8 (:2187); use_highbd = effective > 8
    // (:2164) gates the packed[0..2] allocation (:2202-2206). Enumerated:
    // encoder_bit_depth {8, 10, 12}.
    const std::uint32_t depths[3] = {8, 10, 12};
    const int expectedBitDepth[3] = {8, 10, 10};
    for (int i = 0; i < 3; ++i) {
        CAPTURE(depths[i]);
        analysis::DenoiseAndModelInitData d = makeInit(64, 64, false, depths[i]);
        analysis::AomDenoiseAndModel m{};
        REQUIRE(analysis::denoiseAndModelCtor(&m, &d) == 0);
        CHECK(m.bitDepth == expectedBitDepth[i]);
        const bool highbd = expectedBitDepth[i] > 8;
        // denoised[0] = (y_stride * height) << use_highbd bytes (:2196)
        CHECK(m.denoised[0].size() == ((std::size_t)64 * 64) << (highbd ? 1 : 0));
        // packed[0] = y_stride * height uint16 elements, ONLY when highbd (:2203)
        CHECK(m.packed[0].size() == (highbd ? ((std::size_t)64 * 64) : (std::size_t)0));
        analysis::denoiseAndModelDctor(&m);
    }
}

TEST_CASE("NM1a ctor noise_level scales by one tenth") {
    // noise_level = (float)(init->noise_level / 10.0) (:2186). The
    // enumerated levels are exactly representable after the cast, so the
    // compare is exact (file-header tolerance note).
    const std::uint16_t levels[5] = {0, 5, 10, 100, 65535};
    const float expected[5] = {0.0f, 0.5f, 1.0f, 10.0f, 6553.5f};
    for (int i = 0; i < 5; ++i) {
        CAPTURE(levels[i]);
        analysis::DenoiseAndModelInitData d = makeInit(64, 64, false);
        d.noiseLevel = levels[i];
        analysis::AomDenoiseAndModel m{};
        REQUIRE(analysis::denoiseAndModelCtor(&m, &d) == 0);
        CHECK(m.noiseLevel == expected[i]);
        analysis::denoiseAndModelDctor(&m);
    }
}

TEST_CASE("NM1a ctor chroma subsampling drives the denoised U/V sizes") {
    // denoised[1]/[2] = (uv_stride * (height >> chroma_sub_log2[0])) <<
    // use_highbd (:2197-2200); chroma_sub_log2[0] = (fmt == 444 ? 0 : 1)
    // (:2168). Enumerated: 444 (full-height chroma) vs 422/420/400 (half).
    const std::uint32_t fmts[4] = {3, 2, 1, 0};  // 444/422/420/400
    const int sub0[4] = {0, 1, 1, 1};
    for (int i = 0; i < 4; ++i) {
        CAPTURE(fmts[i]);
        analysis::DenoiseAndModelInitData d = makeInit(64, 64, false, 8, fmts[i]);
        analysis::AomDenoiseAndModel m{};
        REQUIRE(analysis::denoiseAndModelCtor(&m, &d) == 0);
        const std::size_t uvSize = (std::size_t)32 * (64 >> sub0[i]);
        CHECK(m.denoised[1].size() == uvSize);
        CHECK(m.denoised[2].size() == uvSize);
        analysis::denoiseAndModelDctor(&m);
    }
}

TEST_CASE("NM1a ctor passthrough fields, zeroed realloc fields, and dctor") {
    // Passthrough (:2185-2192, :2208): width/height/y_stride/uv_stride
    // (= u_stride, :2192) and denoise_apply. v_stride is NOT consumed by
    // the ctor. The realloc-set fields (num_blocks_w/h :2220-2221,
    // flat_blocks :2222, noise_psd :2242-2243) stay zero/empty after ctor.
    analysis::DenoiseAndModelInitData d = makeInit(128, 96, false);
    d.denoiseApply = 1;
    analysis::AomDenoiseAndModel m{};
    REQUIRE(analysis::denoiseAndModelCtor(&m, &d) == 0);
    CHECK(m.width == 128);
    CHECK(m.height == 96);
    CHECK(m.yStride == 128);
    CHECK(m.uvStride == 64);  // = u_stride (:2192)
    CHECK(m.denoiseApply == 1);
    CHECK(m.dctor != nullptr);  // :2171
    CHECK(m.numBlocksW == 0);
    CHECK(m.numBlocksH == 0);
    CHECK(m.flatBlocks.empty());
    CHECK(m.noisePsd[0] == 0.0f);
    CHECK(m.noisePsd[1] == 0.0f);
    CHECK(m.noisePsd[2] == 0.0f);
    analysis::denoiseAndModelDctor(&m);

    // dctor (noise_model.c:2149-2159): frees flat_blocks + denoised[3] +
    // packed[3], then the landed null-safe noise_model_free +
    // flat_block_finder_free. Highbd so packed is non-empty before.
    analysis::DenoiseAndModelInitData dh = makeInit(64, 64, false, 10);
    analysis::AomDenoiseAndModel mh{};
    REQUIRE(analysis::denoiseAndModelCtor(&mh, &dh) == 0);
    REQUIRE(!mh.denoised[0].empty());
    REQUIRE(!mh.packed[0].empty());
    analysis::denoiseAndModelDctor(&mh);
    for (int i = 0; i < 3; ++i) {
        CHECK(mh.denoised[i].empty());
        CHECK(mh.packed[i].empty());
    }
    CHECK(mh.flatBlocks.empty());
}

TEST_CASE("NM1b realloc sets numBlocks/flatBlocks/noisePsd and inits finder+model") {
    // noise_model.c:2213-2245. The EbPictureBufferDesc wall is threaded as
    // the two fields it consumes (width, height); use_highbd is the third
    // arg (enumerated {0,1}). 100x100 with blockSize 32 exercises the
    // ceil-div: (100 + 32 - 1) / 32 = 4.
    analysis::DenoiseAndModelInitData d = makeInit(100, 100, false, 8, 1);
    d.noiseLevel = 50;  // override: m.noiseLevel = 5.0 (non-zero so y != uv)
    // default(32, 5) = 4 * default(16, 5) (noise_util.cpp:58 scales as
    // blockSize^2), so the y != uv check pins the uv routing.
    const float yPsd = analysis::noisePsdGetDefaultValue(32, 5.0f);
    const float uvPsd = analysis::noisePsdGetDefaultValue(16, 5.0f);
    REQUIRE(yPsd != uvPsd);

    for (int useHighbd : {0, 1}) {
        CAPTURE(useHighbd);
        analysis::AomDenoiseAndModel m{};
        REQUIRE(analysis::denoiseAndModelCtor(&m, &d) == 0);
        REQUIRE(m.blockSize == 32);
        REQUIRE(m.noiseLevel == 5.0f);
        REQUIRE(analysis::denoiseAndModelReallocIfNecessary(&m, 100, 100, useHighbd) == 1);
        CHECK(m.numBlocksW == 4);              // :2220
        CHECK(m.numBlocksH == 4);              // :2221
        CHECK(m.flatBlocks.size() == 16);      // :2222 num_blocks_w * num_blocks_h
        // :2239-2243: y = default(blockSize), uv = default(blockSize >> 1).
        // The hardcoded chroma_sub_log2 {1,1} (:2215) means the uv block is
        // 32 >> 1 = 16 REGARDLESS of color format (field-exact quirk).
        CHECK(m.noisePsd[0] == yPsd);
        CHECK(m.noisePsd[1] == uvPsd);
        CHECK(m.noisePsd[2] == uvPsd);
        CHECK(m.noisePsd[0] != m.noisePsd[1]);  // y != uv pins the routing
        // :2224-2225 finder init; :2230-2232 model init {SQUARE, 3, bd, hb}.
        CHECK(m.flatBlockFinder.blockSize == 32);
        CHECK(m.flatBlockFinder.useHighbd == useHighbd);
        CHECK(m.flatBlockFinder.normalization == 255.0);  // (1 << 8) - 1
        CHECK(m.noiseModel.params.shape == analysis::AomNoiseShape::Square);
        CHECK(m.noiseModel.params.lag == 3);
        CHECK(m.noiseModel.params.bitDepth == 8);
        CHECK(m.noiseModel.params.useHighbd == useHighbd);
        analysis::denoiseAndModelDctor(&m);
    }
}

TEST_CASE("NM1c unpack2dPic unpacks 3 packed planes, chroma dims >>1") {
    // noise_model.c:2247-2279. The packed[3] wall is the u8 denoised storage
    // reinterpret-cast to uint16 (the reference's (uint16_t*)(packed[i])).
    // Luma 8x4, chroma 4x2. Expected: out8b = packed >> 2 (the landed
    // unpackAnd2bCompress 16->8 truncation, packunpack.cpp:97); out2b = the
    // low-2-bit compression (4 px/byte, MSB first, (p0<<6)|(p1<<4)|(p2<<2)|p3).
    // Chroma planes use chroma dims (luma >>1) - the guard rows prove a
    // luma-dims mutant dies.
    const std::uint32_t LW = 8, LH = 4, CW = 4, CH = 2;

    std::vector<std::uint16_t> pY(LW * LH), pU(CW * CH), pV(CW * CH);
    for (std::uint32_t i = 0; i < pY.size(); ++i) pY[i] = static_cast<std::uint16_t>(0x0100 + i * 7);
    for (std::uint32_t i = 0; i < pU.size(); ++i) pU[i] = static_cast<std::uint16_t>(0x0200 + i * 5);
    for (std::uint32_t i = 0; i < pV.size(); ++i) pV[i] = static_cast<std::uint16_t>(0x0300 + i * 3);

    std::vector<std::uint8_t> y8(LW * (LH + 1), 0xA5), u8(CW * (CH + 2), 0xA5), v8(CW * (CH + 2), 0xA5);
    std::vector<std::uint8_t> y2((LW / 4) * (LH + 1), 0x5A), u2((CW / 4) * (CH + 2), 0x5A),
        v2((CW / 4) * (CH + 2), 0x5A);

    analysis::DenoisePicDesc d{};
    d.yBuffer = y8.data();
    d.uBuffer = u8.data();
    d.vBuffer = v8.data();
    d.yStride = LW;
    d.uStride = CW;
    d.vStride = CW;
    d.width = LW;
    d.height = LH;
    d.yBufferBitInc = y2.data();
    d.uBufferBitInc = u2.data();
    d.vBufferBitInc = v2.data();
    // bit-inc stride >>2 must give bytes-per-row: luma 8/4=2, chroma 4/4=1.
    d.yStrideBitInc = 2 << 2;
    d.uStrideBitInc = 1 << 2;
    d.vStrideBitInc = 1 << 2;

    const std::uint8_t* packedPtrs[3] = {reinterpret_cast<const std::uint8_t*>(pY.data()),
                                         reinterpret_cast<const std::uint8_t*>(pU.data()),
                                         reinterpret_cast<const std::uint8_t*>(pV.data())};
    analysis::unpack2dPic(packedPtrs, d);

    // 8-bit planes = packed >> 2 (luma LWxLH, chroma CWxCH).
    for (std::uint32_t r = 0; r < LH; ++r)
        for (std::uint32_t c = 0; c < LW; ++c)
            CHECK(y8[r * LW + c] == static_cast<std::uint8_t>(pY[r * LW + c] >> 2));
    for (std::uint32_t r = 0; r < CH; ++r)
        for (std::uint32_t c = 0; c < CW; ++c) {
            CHECK(u8[r * CW + c] == static_cast<std::uint8_t>(pU[r * CW + c] >> 2));
            CHECK(v8[r * CW + c] == static_cast<std::uint8_t>(pV[r * CW + c] >> 2));
        }
    // Guard rows past chroma height (2) untouched - a luma-height mutant dies.
    for (std::uint32_t r = CH; r < CH + 2; ++r) {
        CHECK(u8[r * CW] == 0xA5);
        CHECK(v8[r * CW] == 0xA5);
    }
    // 2-bit compression: 4 px/byte, MSB first, low 2 bits of each pixel.
    for (std::uint32_t r = 0; r < LH; ++r)
        for (std::uint32_t b = 0; b < LW / 4; ++b) {
            std::uint8_t expect = 0;
            for (std::uint32_t k = 0; k < 4; ++k)
                expect |= static_cast<std::uint8_t>((pY[r * LW + b * 4 + k] & 3) << (6 - 2 * k));
            CHECK(y2[b + r * (LW / 4)] == expect);
        }
    for (std::uint32_t r = 0; r < CH; ++r) {
        std::uint8_t expect = 0;
        for (std::uint32_t k = 0; k < 4; ++k)
            expect |= static_cast<std::uint8_t>((pU[r * CW + k] & 3) << (6 - 2 * k));
        CHECK(u2[r] == expect);
    }
    for (std::uint32_t r = 0; r < CH; ++r) {
        std::uint8_t expect = 0;
        for (std::uint32_t k = 0; k < 4; ++k)
            expect |= static_cast<std::uint8_t>((pV[r * CW + k] & 3) << (6 - 2 * k));
        CHECK(v2[r] == expect);
    }
}

// ---------------------------------------------------------------------------
// W22/A11 NM1d: svt_aom_denoise_and_model_run
// (third_party/SVT-AV1/Source/Lib/Codec/noise_model.c:2281-2366).
//
// The highbd branch (:2297-2303) calls svt_aom_pack_2d_pic(sd, ctx->packed)
// at :2298. The landed twin is pipeline::pack2dPic (l6 pd_helpers.h:522) and
// l9 cannot link l6, so the call routes through the pack2dPic seam FIELD on
// the carrier (lead NM1d ruling, conditions i-vi). Condition (i), grep-
// verified: the callee is void svt_aom_pack_2d_pic(EbPictureBufferDesc*
// input_picture, uint16_t* packed[3]) (pic_operators.h:92, pic_operators.c
// :481); the reference ctx->packed is uint16_t* packed[3] (noise_model.h:235);
// the call site's sd is EbPictureBufferDesc* (noise_model.c:2281) - carried
// here as DenoisePicDesc (NM1c). The seam stand-in below records every call
// and pins the sd fields + the packed pointer identity (condition iii, the
// A3M oracle pattern), so a wrong-callee mutant (wrong plane, wrong packed
// source, seam skipped) dies.
//
// The reference calls the seam unconditionally; the port does the same - a
// null seam at the highbd branch is a caller-contract violation (condition v,
// named). Both NM1d TEST_CASEs install the stand-in POST-ctor (condition vi:
// the NM1a ctor signature stays as signed off).
//
// use_highbd admits {0, 1} (rule 6): the highbd case routes through the seam,
// the 8-bit case (:2293-2296) points raw_data straight at the picture buffers
// and never calls it.
//
// TOLERANCE: none - pointer identity + exact integers only.
// ---------------------------------------------------------------------------

namespace {

// NM1d seam stand-in: file-scope recording slots (the seam is a plain function
// pointer - it cannot capture). recordPack2dPic copies the sd it is handed and
// the packed pointers it is handed, so the test can pin that run() routed the
// picture + the carrier packed planes through the seam.
struct SeamRecord {
    int calls = 0;
    analysis::DenoisePicDesc sd{};
    std::uint16_t* packed[3] = {nullptr, nullptr, nullptr};
};
SeamRecord gSeam;

void recordPack2dPic(const analysis::DenoisePicDesc& in, std::uint16_t* packed[3]) {
    ++gSeam.calls;
    gSeam.sd = in;  // POD copy
    gSeam.packed[0] = packed[0];
    gSeam.packed[1] = packed[1];
    gSeam.packed[2] = packed[2];
}

void resetSeam() { gSeam = SeamRecord{}; }

}  // namespace

TEST_CASE("NM1d run routes the highbd pack through the pack2dPic seam") {
    resetSeam();
    analysis::DenoiseAndModelInitData d = makeInit(64, 64, false, /*bitDepth=*/10);
    analysis::AomDenoiseAndModel ctx{};
    REQUIRE(analysis::denoiseAndModelCtor(&ctx, &d) == 0);
    // highbd: the ctor allocated the packed planes (:2202-2206).
    CHECK(ctx.packed[0].size() == (std::size_t)64 * 64);

    // A 64x64 luma / 32x32 chroma (420) picture for the seam to pack.
    std::vector<std::uint8_t> yBuf((std::size_t)64 * 64, 0x40);
    std::vector<std::uint8_t> uBuf((std::size_t)32 * 32, 0x40);
    std::vector<std::uint8_t> vBuf((std::size_t)32 * 32, 0x40);
    analysis::DenoisePicDesc sd{};
    sd.yBuffer = yBuf.data();
    sd.uBuffer = uBuf.data();
    sd.vBuffer = vBuf.data();
    sd.yStride = 64;
    sd.uStride = 32;
    sd.vStride = 32;
    sd.width = 64;
    sd.height = 64;
    // The bit-inc fields stay null: denoiseApply = 0 keeps run() off the
    // unpack branch (:2348-2358).

    analysis::AomFilmGrain filmGrain{};
    ctx.pack2dPic = &recordPack2dPic;  // post-ctor (condition vi)

    // The pipeline succeeds at blockSize 32 (noiseTxMalloc case 32,
    // noise_util.cpp:89-92; getHalfCosWindow case 32, window_tables.cpp:666)
    // and getGrainParameters gates only on lag > 3 (noise_model.cpp:1113-1115;
    // realloc pins lag 3, :1544) - so run() returns 1 (:2365).
    REQUIRE(analysis::denoiseAndModelRun(&ctx, sd, &filmGrain, 1) == 1);

    // The seam fired exactly once with the picture + the carrier packed planes.
    CHECK(gSeam.calls == 1);
    CHECK(gSeam.sd.yBuffer == sd.yBuffer);
    CHECK(gSeam.sd.uBuffer == sd.uBuffer);
    CHECK(gSeam.sd.vBuffer == sd.vBuffer);
    CHECK(gSeam.sd.yStride == 64);
    CHECK(gSeam.sd.uStride == 32);
    CHECK(gSeam.sd.vStride == 32);
    CHECK(gSeam.sd.width == 64);
    CHECK(gSeam.sd.height == 64);
    CHECK(gSeam.packed[0] == ctx.packed[0].data());
    CHECK(gSeam.packed[1] == ctx.packed[1].data());
    CHECK(gSeam.packed[2] == ctx.packed[2].data());
    // The :2360-2363 teardown ran: flat_blocks freed (vector clear here).
    CHECK(ctx.flatBlocks.empty());

    analysis::denoiseAndModelDctor(&ctx);
}

TEST_CASE("NM1d run 8-bit path bypasses the seam") {
    // use_highbd = 0 (:2293-2296): raw_data points straight at the picture
    // buffers; the seam (:2298) is NOT called - a mutant that packs
    // unconditionally dies here.
    resetSeam();
    analysis::DenoiseAndModelInitData d = makeInit(64, 64, false, /*bitDepth=*/8);
    analysis::AomDenoiseAndModel ctx{};
    REQUIRE(analysis::denoiseAndModelCtor(&ctx, &d) == 0);
    CHECK(ctx.packed[0].empty());  // 8-bit: the ctor does NOT allocate packed

    std::vector<std::uint8_t> yBuf((std::size_t)64 * 64, 0x40);
    std::vector<std::uint8_t> uBuf((std::size_t)32 * 32, 0x40);
    std::vector<std::uint8_t> vBuf((std::size_t)32 * 32, 0x40);
    analysis::DenoisePicDesc sd{};
    sd.yBuffer = yBuf.data();
    sd.uBuffer = uBuf.data();
    sd.vBuffer = vBuf.data();
    sd.yStride = 64;
    sd.uStride = 32;
    sd.vStride = 32;
    sd.width = 64;
    sd.height = 64;

    analysis::AomFilmGrain filmGrain{};
    ctx.pack2dPic = &recordPack2dPic;  // installed, must stay untouched

    REQUIRE(analysis::denoiseAndModelRun(&ctx, sd, &filmGrain, 0) == 1);
    CHECK(gSeam.calls == 0);
    CHECK(ctx.flatBlocks.empty());

    analysis::denoiseAndModelDctor(&ctx);
}