// P3-4 gate settlement: the four dead-in-pinned-build asserts in the full-loop
// DC_DCT path (src/l6_pipeline/md_core.cpp).
//
// Oracle: the pinned build's own conditions (inter_decision.cpp:2199-:2210):
//   acBias = 0.0 (:2199), acBiasIsISlice = 0 (:2200), acBiasTemporalLayerIndex = 0
//   (:2201), tuneSsimLevel = 0 (:2202; tune = 0, TUNE_VQ), updateSkipCtxDcSignCtx = 0
//   (:2210).
// The four gates:
//   - :5708  assert(effective_ac_bias == 0.0 ...)  (performDctDctTx: ac_bias/psy)
//   - :5710  assert(ctx->tuneSsimLevel == 0 ...)   (performDctDctTx: tune_ssim)
//   - :5873  assert(ssim_level == 0 ...)           (svtAomFullLoopUv: tune_ssim)
//   - :5884  assert(effective_ac_bias == 0.0 ...)  (svtAomFullLoopUv: ac_bias/psy)
// Under the pinned build every condition is always true, so every assert is
// dead-in-pinned-build: the reference's psy-distortion joins
// (product_coding_loop.c:4777-:4789, :4799-:4811; full_loop.c:2228-:2229,
// :2251-:2252, :2427-:2428, :2450-:2451) never fire because effective_ac_bias
// is 0.0, and the ssim full-cost passes never fire because tune_ssim_level is
// SSIM_LVL_0 (product_coding_loop.c:4641-:4645, :4911-:4958;
// full_loop.c:2042-:2045, :2191-:2203, :2390-:2403). They carry documented no-op
// comments, not asserts: a documented no-op is not a port of dead code, and
// a real assert would only punish a condition the pinned build can never
// violate.
//
// The two update_skip_ctx_dc_sign_ctx arms (performDctDctTx:5756,
// svtAomFullLoopUv:5875) stay REAL gates: they guard a missing surface
// (tx neighbour arrays) that this slice does not port, and the tx-type-search
// agent settled only the txTypeSearchDctOnly instance of that arm.
//
// Scoped source pins: each reader spans exactly one function, like the
// tx_type_search gates pin, so the source-text checks cannot match the
// identical assert text in the neighboring functions.
#include <doctest.h>

#include <fstream>
#include <sstream>
#include <string>

#ifndef REPO_ROOT
#define REPO_ROOT "."
#endif

namespace {

std::string readFunctionSpan(const std::string& startMarker, const std::string& endMarker) {
    std::ifstream f(std::string(REPO_ROOT) + "/src/l6_pipeline/md_core.cpp");
    REQUIRE(f.good());
    std::ostringstream ss;
    ss << f.rdbuf();
    const std::string src = ss.str();
    const std::size_t start = src.find(startMarker);
    REQUIRE(start != std::string::npos);
    const std::size_t end = src.find(endMarker, start);
    REQUIRE(end != std::string::npos);
    return src.substr(start, end - start);
}

// product_coding_loop.c:5520-:5845 perform_dct_dct_tx, from the function
// signature to the full_loop_uv comment block.
std::string readPerformDctDctTxSpan() {
    return readFunctionSpan("void performDctDctTx(",
                           "// full_loop.c:2033-:2497 svt_aom_full_loop_uv");
}

// full_loop.c:2033-:2497 svt_aom_full_loop_uv (COMPONENT_CHROMA arm), from the
// function signature to the eb_av1_var_offs_hbd comment block.
std::string readSvtAomFullLoopUvSpan() {
    return readFunctionSpan("void svtAomFullLoopUv(",
                           "// product_coding_loop.c:5931-:5937 eb_av1_var_offs_hbd");
}

TEST_CASE("performDctDctTx: ac_bias/psy and tune_ssim gates are documented no-ops") {
    const std::string src = readPerformDctDctTxSpan();
    // The two dead asserts are gone:
    CHECK(src.find("assert(effective_ac_bias") == std::string::npos);
    CHECK(src.find("assert(ctx->tuneSsimLevel") == std::string::npos);
    // Each settled arm carries a documented no-op comment naming the reference
    // line and the pinned-build deviation:
    CHECK(src.find("effective_ac_bias") != std::string::npos);
    CHECK(src.find("product_coding_loop.c:4777") != std::string::npos);
    CHECK(src.find("tuneSsimLevel") != std::string::npos);
    CHECK(src.find("product_coding_loop.c:4641") != std::string::npos);
    CHECK(src.find("no-op") != std::string::npos);
    // The update_skip_ctx_dc_sign_ctx arm stays a REAL gate:
    CHECK(src.find("assert(ctx->updateSkipCtxDcSignCtx") != std::string::npos);
}

TEST_CASE("svtAomFullLoopUv: tune_ssim and ac_bias/psy gates are documented no-ops") {
    const std::string src = readSvtAomFullLoopUvSpan();
    // The two dead asserts are gone:
    CHECK(src.find("assert(ssim_level == 0") == std::string::npos);
    CHECK(src.find("assert(effective_ac_bias") == std::string::npos);
    // Each settled arm carries a documented no-op comment naming the reference
    // line and the pinned-build deviation:
    CHECK(src.find("ssim_level") != std::string::npos);
    CHECK(src.find("full_loop.c:2042") != std::string::npos);
    CHECK(src.find("effective_ac_bias") != std::string::npos);
    CHECK(src.find("full_loop.c:2055") != std::string::npos);
    CHECK(src.find("no-op") != std::string::npos);
    // The update_skip_ctx_dc_sign_ctx arm stays a REAL gate:
    CHECK(src.find("assert(ctx->updateSkipCtxDcSignCtx") != std::string::npos);
}

}  // namespace
