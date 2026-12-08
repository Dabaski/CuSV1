// W22/A11 PA1 - tests for the pic_analysis_results.c ctor pair
// (third_party/SVT-AV1/Source/Lib/Codec/pic_analysis_results.c:16-31 +
// pic_analysis_results.h:22-30).
//
// DRAFTED RED STATE (W22 standby protocol, 2026-12-08): the port API does
// not exist yet; the first build of this file fails to compile, which is
// the recorded RED for the PA1 slice (AGENTS.md: a compile error is a
// valid RED). The GREEN step adds the struct + the two functions to
// analysis.h/analysis.cpp.
//
// ORACLE - the reference's own semantics, cited line by line (the A3M/A11
// test-side-transcription precedent):
//  - picture_analysis_result_ctor (pic_analysis_results.c:16-21): voids
//    both parameters, returns EB_ErrorNone (0) - a NO-OP ctor;
//  - svt_aom_picture_analysis_result_creator (:23-31): *object_dbl_ptr =
//    NULL, then EB_NEW(obj, ctor, init_data) (object.h:70-80: EB_CALLOC
//    one ZEROED object of sizeof(*obj), then ctor(obj, init_data); on a
//    ctor error EB_DELETE_UNCHECKED + return err - DEAD here because the
//    ctor never fails, named deviation: the port models the live path
//    only), store obj back into *object_dbl_ptr, return EB_ErrorNone;
//  - EB_CALLOC zeroes (svt_malloc.h:251-254), so the created object's
//    dctor and pcs_wrapper members are null after creation;
//  - the allocation is modeled with new/delete (the resizePlaneC named
//    deviation: EB allocation cannot fail under throwing new).
//
// The EbErrorType return values are ported as std::int32_t with
// EB_ErrorNone == 0 (the wienerDenoise2d int32-return precedent).

#include <doctest.h>

#include <cstdint>
#include <vector>

#include <analysis.h>

// ---------------------------------------------------------------------------
// W22/A11 PA3b: apply_denoise_2d (pic_analysis_process.c:445-469) +
// denoise_estimate_film_grain (:471-486). The seam stand-in below mirrors
// test_denoise_model.cpp's NM1d stand-in (test-side duplication - a separate
// translation unit in an anonymous namespace, so no ODR issue); it records
// every call + the sd it is handed, so an unwired-seam or wrong-callee mutant
// dies (the A3M oracle pattern, NM1d ruling condition iii).
// ---------------------------------------------------------------------------
namespace {

struct SeamRecord {
    int calls = 0;
    analysis::DenoisePicDesc sd{};
    std::uint16_t* packed[3] = {nullptr, nullptr, nullptr};
};
SeamRecord gSeam;

void recordPack2dPic(const analysis::DenoisePicDesc& in, std::uint16_t* packed[3]) {
    ++gSeam.calls;
    gSeam.sd = in;
    gSeam.packed[0] = packed[0];
    gSeam.packed[1] = packed[1];
    gSeam.packed[2] = packed[2];
}

void resetSeam() { gSeam = SeamRecord{}; }

// A 64x64 420 picture fixture: the DenoisePicDesc + its three plane buffers.
// The highbd run path reads the packed planes, not these buffers, so their
// contents are cosmetic; they are allocated + filled 0x40 for realism.
struct PicFixture {
    std::vector<std::uint8_t> y;
    std::vector<std::uint8_t> u;
    std::vector<std::uint8_t> v;
    analysis::DenoisePicDesc desc{};
    PicFixture() {
        y.assign(64 * 64, 0x40);
        u.assign(32 * 32, 0x40);
        v.assign(32 * 32, 0x40);
        desc.yBuffer = y.data();
        desc.uBuffer = u.data();
        desc.vBuffer = v.data();
        desc.yStride = 64;
        desc.uStride = 32;
        desc.vStride = 32;
        desc.width = 64;
        desc.height = 64;
        // The bit-inc fields are read only by unpack2dPic's compressed path,
        // which these tests do not reach; null / zero.
        desc.yBufferBitInc = nullptr;
        desc.uBufferBitInc = nullptr;
        desc.vBufferBitInc = nullptr;
        desc.yStrideBitInc = 0;
        desc.uStrideBitInc = 0;
        desc.vStrideBitInc = 0;
    }
};

}  // namespace

TEST_CASE("PA1 pictureAnalysisResultCreator zero-allocates and returns EB_ErrorNone") {
    // pic_analysis_results.c:23-31. The init-data pointer is threaded but
    // unused by the ctor (:17-18 void it), so any value is admitted; the
    // reference's PictureAnalysisResultInitData is the { int32_t junk; }
    // struct (pic_analysis_results.h:27-29). The out-param starts at a
    // non-null sentinel: the reference writes NULL at :26 BEFORE the EB_NEW
    // and the real object back at :28, so a port that skipped the initial
    // NULL write would still pass a single-call test - the sentinel pins
    // the post-call state only, which is what the creator guarantees.
    analysis::PictureAnalysisResults* out =
        reinterpret_cast<analysis::PictureAnalysisResults*>(0x1);
    REQUIRE(analysis::pictureAnalysisResultCreator(&out, nullptr) == 0);
    REQUIRE(out != nullptr);
    // EB_CALLOC zeroing (object.h:74 + svt_malloc.h:251-254): both members
    // of PictureAnalysisResults (pic_analysis_results.h:22-25: EbDctor
    // dctor; EbObjectWrapper* pcs_wrapper) are null after creation.
    CHECK(out->dctor == nullptr);
    CHECK(out->pcsWrapper == nullptr);
    delete out;
}

TEST_CASE("PA1 pictureAnalysisResultCtor is the no-op the reference declares") {
    // pic_analysis_results.c:16-21: (void)object_ptr; (void)
    // object_init_data_ptr; return EB_ErrorNone. The port mirrors the
    // no-op: the object is untouched and the return is 0. The sentinel
    // fields below are what a wrong implementation (one that sets dctor or
    // clears members) would change - the slice mutation check kills exactly
    // that mutation.
    analysis::PictureAnalysisResults obj{};
    obj.dctor = reinterpret_cast<void (*)(void*)>(0x2);
    obj.pcsWrapper = reinterpret_cast<void*>(0x3);
    REQUIRE(analysis::pictureAnalysisResultCtor(&obj, nullptr) == 0);
    CHECK(reinterpret_cast<uintptr_t>(obj.dctor) == 0x2);
    CHECK(reinterpret_cast<uintptr_t>(obj.pcsWrapper) == 0x3);
}

TEST_CASE("PA3a applyFilmGrainTable copies the table, restores the seed, sets apply_grain + present") {
    // pic_analysis_process.c:488-502. dstGrain = &pcs->frm_hdr.film_grain_params,
    // srcGrain = scs->static_config.fgs_table, present = &scs->seq_header
    // .film_grain_params_present (uint8_t, av1_structs.h:265). The seed is read
    // BEFORE the memcpy (:491) and restored AFTER it (:498); apply_grain is
    // forced to 1 (:497) after the copy overwrote it. The port threads the
    // SequenceControlSet/PictureParentControlSet/FrameHeader walls as the two
    // AomFilmGrain pointers + the present flag (struct-free convention).
    analysis::AomFilmGrain dst{}, src{};
    dst.apply_grain = 0;
    dst.random_seed = 0x1234;   // the seed saved at :491
    dst.scaling_shift = 99;     // pre-call; the memcpy must overwrite it
    dst.cb_mult = 99;
    src.apply_grain = 5;        // the memcpy would copy 5; :497 forces 1
    src.random_seed = 0x5678;   // the memcpy would copy; :498 restores 0x1234
    src.scaling_shift = 7;
    src.cb_mult = 11;
    src.cb_luma_mult = 13;
    src.cb_offset = 17;
    src.cr_mult = 19;
    src.overlap_flag = 1;
    src.bit_depth = 10;
    src.grain_scale_shift = 3;
    src.ignore_ref = 1;

    std::uint8_t present = 0;
    REQUIRE(analysis::applyFilmGrainTable(&dst, &src, &present) == 0);  // :501

    CHECK(dst.apply_grain == 1);                    // :497 (not src's 5)
    CHECK(dst.random_seed == 0x1234);               // :491+:498 (not src's 0x5678)
    // :495 memcpy copied src's values into dst verbatim; each field is
    // pinned against the exact value src held in the fixture, so the
    // expected output is explicit per field.
    CHECK(dst.scaling_shift == 7);
    CHECK(dst.cb_mult == 11);
    CHECK(dst.cb_luma_mult == 13);
    CHECK(dst.cb_offset == 17);
    CHECK(dst.cr_mult == 19);
    CHECK(dst.overlap_flag == 1);
    CHECK(dst.bit_depth == 10);
    CHECK(dst.grain_scale_shift == 3);
    CHECK(dst.ignore_ref == 1);
    CHECK(present == 1);                            // :499
}

// ---------------------------------------------------------------------------
// W22/A11 PA3b tests. DRAFTED RED: applyDenoise2d / denoiseEstimateFilmGrain
// do not exist yet, so the first build of these two TEST_CASEs fails to
// compile (C2039/C3861) - the recorded RED (AGENTS.md: a compile error is a
// valid RED). GREEN adds the pair to analysis.h/analysis.cpp.
// ---------------------------------------------------------------------------

TEST_CASE("PA3b applyDenoise2d runs the denoise lifecycle and routes the highbd seam") {
    // pic_analysis_process.c:445-469. highbd (encoderBitDepth = 10 ->
    // useHighbd = 1, :464 with SVT_EFFECTIVE_BIT_DEPTH the identity,
    // EbConfigMacros.h:293), so run() packs through the seam. The internal
    // ctx is NOT observable, so the packed pointers are checked non-null only
    // (never dereferenced - they point into the internal ctx.packed, which is
    // destroyed at return); the seam call count + the sd fields are what pin
    // the ctor + seam wiring + pic threading through applyDenoise2d -> run.
    resetSeam();
    PicFixture pic;
    analysis::AomFilmGrain filmGrain{};
    REQUIRE(analysis::applyDenoise2d(
                /*noiseLevel=*/5, /*picBitDepth=*/10, analysis::ColorFormat::Yuv420,
                /*denoiseApply=*/0, /*adaptiveFilmGrain=*/false, /*encoderBitDepth=*/10,
                pic.desc, &recordPack2dPic, &filmGrain) == 0);  // :468
    CHECK(gSeam.calls == 1);  // the seam was wired post-ctor + run routed through it
    CHECK(gSeam.sd.yBuffer == pic.desc.yBuffer);  // the pic threaded through
    CHECK(gSeam.sd.uBuffer == pic.desc.uBuffer);
    CHECK(gSeam.sd.vBuffer == pic.desc.vBuffer);
    CHECK(gSeam.sd.yStride == 64);
    CHECK(gSeam.sd.width == 64);
    CHECK(gSeam.sd.height == 64);
    CHECK(gSeam.packed[0] != nullptr);  // packed pointers passed (not deref'd)
    CHECK(gSeam.packed[1] != nullptr);
    CHECK(gSeam.packed[2] != nullptr);
}

TEST_CASE("PA3b denoiseEstimateFilmGrain gates on noise strength and clears apply_grain") {
    // pic_analysis_process.c:471-486. apply_grain cleared at :477; the
    // film_grain_denoise_strength gate :479 admits apply_denoise_2d only when
    // nonzero. Case A (gate closed): the apply_grain sentinel 1 must be
    // cleared to 0 (:477) and the seam NOT called. Case B (gate open): the
    // seam is called once (applyDenoise2d -> run -> pack) and apply_grain
    // stays 0 (run :2340; the uniform 0x40 fixture yields no noise estimate,
    // so getGrainParameters never raises it). The `return 1` branch :481 is
    // DEAD - apply_denoise_2d returns 0 unconditionally (:468) - kept 1:1.
    PicFixture pic;
    // Case A: gate closed (noiseLevel = 0).
    resetSeam();
    analysis::AomFilmGrain filmGrain{};
    filmGrain.apply_grain = 1;  // sentinel: the :477 clear must zero it
    REQUIRE(analysis::denoiseEstimateFilmGrain(
                /*noiseLevel=*/0, /*picBitDepth=*/10, analysis::ColorFormat::Yuv420,
                /*denoiseApply=*/0, /*adaptiveFilmGrain=*/false, /*encoderBitDepth=*/10,
                pic.desc, &recordPack2dPic, &filmGrain) == 0);  // :485
    CHECK(filmGrain.apply_grain == 0);  // :477
    CHECK(gSeam.calls == 0);  // gate closed: applyDenoise2d never ran
    // Case B: gate open (noiseLevel != 0).
    resetSeam();
    filmGrain.apply_grain = 1;  // sentinel again
    REQUIRE(analysis::denoiseEstimateFilmGrain(
                /*noiseLevel=*/5, /*picBitDepth=*/10, analysis::ColorFormat::Yuv420,
                /*denoiseApply=*/0, /*adaptiveFilmGrain=*/false, /*encoderBitDepth=*/10,
                pic.desc, &recordPack2dPic, &filmGrain) == 0);
    CHECK(gSeam.calls == 1);  // gate open -> applyDenoise2d -> run -> seam
    CHECK(filmGrain.apply_grain == 0);  // run :2340, no estimate raised it
}