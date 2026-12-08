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

#include <analysis.h>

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