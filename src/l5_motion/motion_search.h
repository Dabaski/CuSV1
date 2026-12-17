#pragma once

// A3M (A3 campaign): the PURE, struct-free motion-search helpers of
// third_party/SVT-AV1/Source/Lib/Codec/av1me.c, motion_estimation.c and
// mcomp.c. Struct-free port: every wall the ported spans consume
// (IntraBcContext / MeContext / PictureControlSet / EbPictureBufferDesc /
// AomVarianceFnPtr) is mirrored as a carrier struct or threaded parameter
// holding ONLY the consumed fields (the RE8A DeblockContext precedent); the
// function bodies are verbatim.
//
// Mv / MvJointType reuse the landed amvp twins (motion::amvp::Mv is mv.h's
// union Mv verbatim); the cost-table carrier is the caller's.

#include <cstdint>

#include "amvp.h"
#include "hash_motion.h"

namespace motion {

using Mv = amvp::Mv;  // mv.h:42-49 union Mv (the landed amvp twin)

// av1me.h:24-29: MAX_MVSEARCH_STEPS / MAX_FULL_PEL_VAL / MAX_FIRST_STEP.
constexpr int kMaxMvSearchSteps = 11;
constexpr int kMaxFullPelVal = (1 << (kMaxMvSearchSteps - 1)) - 1;  // 1023
constexpr int kMaxFirstStep = 1 << (kMaxMvSearchSteps - 1);         // 1024

// cabac_context_model.h:197-199 MV_LOW / MV_UPP.
constexpr int kMvLow = -(1 << 14);
constexpr int kMvUpp = 1 << 14;

// MvLimits (definitions.h:277-283, verbatim).
struct MvLimits {
    int col_min;
    int col_max;
    int row_min;
    int row_max;
};

// ---------------------------------------------------------------------------
// The diamond-search site config (av1me.h)
// ---------------------------------------------------------------------------

// SearchSite (av1me.h:32-35, verbatim).
struct SearchSite {
    Mv mv;
    int offset;
};

// SearchSiteConfig (av1me.h:37-41, verbatim; 8 * 11 + 1 = 89 sites).
struct SearchSiteConfig {
    SearchSite ss[8 * kMaxMvSearchSteps + 1];
    int ssCount;
    int searchesPerStep;
};

// av1me.c:162-188 svt_av1_init3smotion_compensation.
void init3smotionCompensation(SearchSiteConfig* cfg, int stride);

// ---------------------------------------------------------------------------
// MV cost primitives
// ---------------------------------------------------------------------------

// rd_cost.c:47-54 svt_av1_get_mv_joint (the Mv*-form twin; the landed l16_rdo
// getMvJoint travels as the packed as_int form and l5 cannot link l16 - the
// SYM1 wb-trio duplication precedent).
int getMvJoint(const Mv* mv);

// mcomp.h:138-146 svt_mv_cost. jointCost is joint_cost[4]; compCost[0] indexes
// the y row, compCost[1] the x row, each addressed at [MV_LOW] by the caller
// (the mvcost convention).
int mvCost(const Mv* mv, const int* jointCost, const int* const compCost[2]);

// The vtable members the ported spans consume (av1me.h:50-64 typedef shapes;
// the full 8-member AomVarianceFnPtr vtable is not carried - named
// deviation).
using SadFn = std::uint32_t (*)(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride);
using VarianceFn = std::uint32_t (*)(const std::uint8_t* a, int aStride, const std::uint8_t* b, int bStride,
                                     std::uint32_t* sse);
using SubpixVarianceFn = std::uint32_t (*)(const std::uint8_t* a, int aStride, int xOffset, int yOffset,
                                           const std::uint8_t* b, int bStride, std::uint32_t* sse);
using SadMultiDFn = void (*)(const std::uint8_t* a, int aStride, const std::uint8_t* const bArray[], int bStride,
                             std::uint32_t* sadArray);

// S1 (W24): the init_fn_ptr dispatch carrier (av1me.c:26-91). The reference
// fills the global rtcd vtable svt_aom_mefn_ptr[BLOCK_SIZES_ALL]
// (av1me.h:24/:57-67, 8 fn-ptr slots) from aom_dsp_rtcd; the port threads
// the vtable members as explicit dispatch parameters (the precedent above)
// and resolves the three in-layer slots to the port's own instances:
//   sdf    <- motion::sad##w##x##h       (motion.h; uint32_t strides)
//   sdx4df <- motion::sad##w##x##h##x4d (motion.h; uint32_t strides)
//   osdf   <- motion::obmcSad##w##x##h  (motion.h; int stride)
// NAMED GAPS (five slots, left nullptr): all five ARE implemented in
// l9_analysis - vf: analysis's two-buffer variance family (analysis.h:122+,
// 20 of the 22 sizes in the two-buffer shape; 8x8/16x16 are the offs-folded
// instances), vf_hbd_10: packunpack's varianceHighbd (HB1), svf: subpel's
// subPixelVariance family, ovf/osvf: subpel's OBMC_VAR / OBMC_SUBPIX_VAR
// instances (22 each) - but av1_motion links av1_core + av1_gpurt only, so
// l5 cannot wire them; they arrive as caller-supplied dispatch parameters.
// The sdf/sdx4df
// member types carry the port's uint32_t strides - unlike the reference's
// int-stride AomSadFn/AomSadMultiDFn (av1me.h:48/:54-55) - so the wiring is
// pointer-exact against the landed motion.h instances (named deviation from
// the reference typedef shapes).
using ObmcSadFn = std::uint32_t (*)(const std::uint8_t* pred, int predStride, const std::int32_t* wsrc,
                                    const std::int32_t* msk);
// S5 (W24): the OBMC variance member (av1me.h:44-45 AomObmcVarianceFn -
// ObmcSadFn's shape plus the sse out). The ovf instances are l9_analysis's
// OBMC_VAR family (the NAMED GAPS above); l5 cannot link them, so the member
// arrives caller-supplied (Ruling 4) and the l9 variance math is not
// duplicated here.
using OvfFn = std::uint32_t (*)(const std::uint8_t* pred, int predStride, const std::int32_t* wsrc,
                                const std::int32_t* msk, std::uint32_t* sse);
// P2-2: the OBMC subpixel variance member (av1me.h:46-48
// AomObmcSubpixvarianceFn) - the osvf twin of OvfFn; instances arrive
// caller-supplied (l9_analysis, same dispatch rule as ovf).
using ObmcSubpixVarianceFn = std::uint32_t (*)(const std::uint8_t* pred, int predStride, int xOffset, int yOffset,
                                               const std::int32_t* wsrc, const std::int32_t* msk,
                                               std::uint32_t* sse);
// P2-2: the injected upsampled predictor. The reference calls the rtcd
// callable svt_aom_upsampled_pred(xd, cm, mi_row, mi_col, mv, pred, w, h,
// subpel_x_q3, subpel_y_q3, ref, ref_stride, subpel_search_type); the
// predictor-routing context (xd/cm/mi_row/mi_col/mv) is unused by the subpel
// tree arithmetic and drops with the l12 park - l12 owns the real predictor
// and supplies this callable at the driver. The golden generator injects a
// deterministic shim with the same formula as the replay test.
using UpsampledPredFn = void (*)(const std::uint8_t* ref, int refStride, std::uint8_t* pred, int w, int h,
                                 int subpelXQ3, int subpelYQ3, int subpelSearchType);
using SadFnU32 = std::uint32_t (*)(const std::uint8_t* a, std::uint32_t aStride, const std::uint8_t* b,
                                   std::uint32_t bStride);
using SadMultiDFnU32 = void (*)(const std::uint8_t* a, std::uint32_t aStride, const std::uint8_t* const bArray[4],
                                std::uint32_t bStride, std::uint32_t* sadArray);

struct MeFnDispatch {
    SadFnU32 sdf = nullptr;
    SadMultiDFnU32 sdx4df = nullptr;
    ObmcSadFn osdf = nullptr;
};

// av1me.c:26-91 init_fn_ptr: the BLOCK_SIZES_ALL enumeration. The reference
// fills all 22 sizes' eight slots from rtcd (BFP0 :41-62 + OBFP :68-89, the
// same 22-size set); the port resolves the three in-layer dispatch slots for
// one size. Returns false for a size the reference does not enumerate
// (BLOCK_SIZES_ALL / BLOCK_INVALID / out of range).
bool resolveMeFnDispatch(amvp::BlockSize bsize, MeFnDispatch* out);

// The consumed IntraBcContext surface (coding_unit.h:120-145): ONLY the
// fields the ported search spans read. The reference's x travels as this
// struct (the RE8A DeblockContext precedent).
struct SearchCtx {
    const std::uint8_t* srcBuf;     // x->plane[0].src.buf (coding_unit.h:63-66 Buf2D)
    int srcStride;                  // x->plane[0].src.stride
    const std::uint8_t* refBuf;     // x->xdplane[0].pre[0].buf
    int refStride;                  // x->xdplane[0].pre[0].stride
    MvLimits mvLimits;              // x->mv_limits (coding_unit.h:124)
    Mv* secondBestMv;               // x->second_best_mv (written by the searches)
    std::uint8_t approxInterRate;   // x->approx_inter_rate (coding_unit.h:144)
    const int* nmvVecCost;          // x->nmv_vec_cost (coding_unit.h:136)
    const int* const* mvCostStack;  // x->mv_cost_stack (coding_unit.h:137)
    int errorperbit;                // x->errorperbit (coding_unit.h:130)
};

// ---------------------------------------------------------------------------
// The ME/HME carrier surface (me_context.h / pcs.h windows)
// ---------------------------------------------------------------------------

// The EbPictureBufferDesc consumed surface (the y plane only - every ported
// span reads y_buffer / y_stride and check_00_center adds width / height;
// the HME level kernels add border, pic_buffer_desc.h:92 uint16_t).
struct RefPic {
    const std::uint8_t* yBuffer;
    std::uint32_t yStride;
    std::uint32_t width;
    std::uint32_t height;
    std::uint16_t border;
};

// SearchArea / SearchAreaMinMax / SearchInfo / SearchResults
// (me_context.h:306-:334, verbatim shapes).
struct SearchArea {
    std::uint16_t width;
    std::uint16_t height;
};
struct SearchAreaMinMax {
    SearchArea saMin;
    SearchArea saMax;
};
struct SearchInfo {
    SearchArea sa;
    Mv bestMv;
    std::uint64_t sad;
    std::uint8_t valid;
};
struct SearchResults {
    std::uint8_t listI;
    std::uint8_t refI;
    std::int16_t hmeScX;
    std::int16_t hmeScY;
    std::uint64_t hmeSad;
    std::uint8_t doRef;
};

// MeCandidate (me_sb_results.h:30-:36, verbatim bitfields).
struct MeCandidate {
    std::uint8_t direction : 2;
    std::uint8_t refIdxL0 : 2;
    std::uint8_t refIdxL1 : 2;
    std::uint8_t ref0List : 1;
    std::uint8_t ref1List : 1;
};

// The MeSbResults consumed surface (me_sb_results.h:38-:48): the three per-SB
// pools, resolved at sb_index by the caller (the pcs->pa_me_data wall).
struct MeSbResults {
    std::uint8_t* totalMeCandidateIndex;
    MeCandidate* meCandidateArray;
    Mv* meMvArray;
};

// EbMeType (me_context.h:36-44): only the ME_MCTF comparison is consumed.
constexpr int kMeMctf = 1;

// definitions.h:2032-2033 / EbSvtAv1Enc.h:35 / me_sb_results.h:28-30.
constexpr int kMaxNumOfRefPicList = 2;
constexpr int kMaxRefIdx = 4;
constexpr int kRefListMaxDepth = 4;
constexpr int kSquarePuCount = 85;
constexpr int kMaxSb64PuCountNo8x8 = 21;
constexpr int kMaxSb64PuCountWo16x16 = 5;

// motion_estimation.h:63 MAX_SAD_VALUE.
constexpr std::uint32_t kMaxSadValue = 128u * 128u * 255u;


// A3F D4 (pcs.h:52-:57 EbDownScaledBufDescPtrArray): the ME reference
// triplet per (list, ref) - the ME level 0/1/2 planes plus the reference's
// picture number for the dist derivation.
struct MeDsRef {
    RefPic picture;
    RefPic quarterPicture;
    RefPic sixteenthPicture;
    std::uint64_t pictureNumber;
};
// The consumed MeContext surface (me_context.h:331-:493 window). Every
// ported span's reads/writes; the huge MeContext shrinks to this.
struct MeCtx {
    // get_zz_sad / check_00_center / me_static_b64_bypass
    const std::uint8_t* b64SrcPtr;
    std::uint32_t b64SrcStride;
    std::uint32_t meEarlyExitTh;
    std::uint32_t meStaticB64Th;
    std::uint32_t b64Width;
    std::uint32_t b64Height;
    // A3F D1 (me_context.h:367-:387 window): the per-(list,ref) search-tree
    // pointers + scratch the open-loop search-point walkers consume.
    std::uint32_t* pBestSad8x8;
    std::uint32_t* pBestSad16x16;
    std::uint32_t* pBestSad32x32;
    std::uint32_t* pBestSad64x64;
    std::uint32_t* pBestMv8x8;
    std::uint32_t* pBestMv16x16;
    std::uint32_t* pBestMv32x32;
    std::uint32_t* pBestMv64x64;
    std::uint32_t pSad32x32[4];
    std::uint32_t pSad16x16[16];
    std::uint32_t pSad8x8[64];
    std::uint32_t pEightSad32x32[4][8];
    std::uint32_t pEightSad16x16[16][8];
    std::uint32_t pEightSad8x8[64][8];
    // me_context.h:352/:366/:389: the ME_FILTER_TAP-offset base + stride of
    // the integer-resolution search plane, and SUB_SAD_SEARCH(0) /
    // FULL_SAD_SEARCH(1) (definitions.h:1805-:1806).
    std::uint8_t meSearchMethod;
    std::uint32_t interpolatedFullStride[kMaxNumOfRefPicList][kMaxRefIdx];
    const std::uint8_t* integerBufferPtr[kMaxNumOfRefPicList][kMaxRefIdx];
    // A3F D2 (me_context.h:362-:365, :388): the sixteenth-resolution b64
    // source twin and the HME search method (FULL_SAD_SEARCH=1 /
    // SUB_SAD_SEARCH=0, definitions.h:1805-:1806).
    std::uint8_t* sixteenthB64Buffer;
    std::uint32_t sixteenthB64BufferStride;
    std::uint8_t hmeSearchMethod;
    // A3F D3 (me_context.h:362-:363, :408-:409): the quarter-resolution b64
    // source twin and the per-level HME search areas.
    std::uint8_t* quarterB64Buffer;
    std::uint32_t quarterB64BufferStride;
    SearchArea hmeL1Sa;
    SearchArea hmeL2Sa;
    // check_prehme_early_exit
    std::uint32_t zzSad[kMaxNumOfRefPicList][kRefListMaxDepth];
    SearchInfo prehmeData[kMaxNumOfRefPicList][kMaxRefIdx][2];
    std::uint8_t prehmeL1EarlyExit;  // prehme_ctrl.l1_early_exit
    // A3F D4 (me_context.h:323-:328 PreHmeCtrls.skip_search_line): 1 skips
    // every other search region line in the pre-HME sweep.
    std::uint8_t prehmeSkipSearchLine;
    // A3F D5 (me_context.h:324-:325 PreHmeCtrls.enable + prehme_sa_cfg,
    // :440 temporal_layer_index, :270-:271 the phme prune thresholds).
    std::uint8_t prehmeEnable;
    SearchAreaMinMax prehmeSaCfg[2];
    std::uint8_t temporalLayerIndex;
    std::uint32_t phmeSadTh;
    std::uint16_t phmeSadPct;
    // A3F D6 (me_context.h:483): the previous-stage early-exit threshold.
    std::uint32_t prevMeStageBasedExitTh;
    // A3F D4: the me_ds_ref_array (me_context.h:443), per (list, ref).
    MeDsRef meDsRefArray[kMaxNumOfRefPicList][kRefListMaxDepth];
    // me_prune_ref / hme_prune_ref_and_adjust_sr / the construct family
    std::uint8_t numOfListToSearch;
    std::uint8_t numOfRefPicToSearch[kMaxNumOfRefPicList];
    SearchResults searchResults[kMaxNumOfRefPicList][kRefListMaxDepth];
    std::uint32_t pSbBestSad[kMaxNumOfRefPicList][kMaxRefIdx][kSquarePuCount];
    std::uint32_t pSbBestMv[kMaxNumOfRefPicList][kMaxRefIdx][kSquarePuCount];
    std::uint32_t meDistortion[kSquarePuCount];
    bool enableMeHmeRefPruning;
    std::uint16_t pruneRefIfMeSadDevBiggerThanTh;
    std::uint16_t pruneRefIfHmeSadDevBiggerThanTh;
    // hme_prune / get_hme_l0
    std::uint8_t enableMeSrAdjustment;
    std::uint8_t distanceBasedHmeResizing;
    std::uint16_t reduceMeSrBasedOnMvLengthTh;
    std::uint16_t stationaryHmeSadAbsTh;
    std::uint16_t stationaryMeSrDivisor;
    std::uint16_t reduceMeSrBasedOnHmeSadAbsTh;
    std::uint16_t meSrDivisorForLowHmeSad;
    std::uint32_t reduceMeSrDivisor[kMaxNumOfRefPicList][kRefListMaxDepth];
    // get_hme_l0_search_area / get_worst_quadrant / init_me_hme_data
    SearchAreaMinMax hmeL0Sa;
    std::uint16_t numHmeSaW;
    std::uint16_t numHmeSaH;
    std::uint8_t reduceHmeL0SrThMin;
    std::uint8_t reduceHmeL0SrThMax;
    std::int16_t xHmeLevel0SearchCenter[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    std::int16_t yHmeLevel0SearchCenter[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    std::uint64_t hmeLevel0Sad[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    std::int16_t xHmeLevel1SearchCenter[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    std::int16_t yHmeLevel1SearchCenter[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    // A3F D7 (me_context.h:425-:426, :431-:432): the Level-1/2 SAD grids.
    std::uint64_t hmeLevel1Sad[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    std::uint64_t hmeLevel2Sad[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    std::int16_t xHmeLevel2SearchCenter[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    std::int16_t yHmeLevel2SearchCenter[kMaxNumOfRefPicList][kMaxRefIdx][2][2];
    std::uint8_t performedPhme[kMaxNumOfRefPicList][kRefListMaxDepth][2];
    bool enableHmeFlag;
    // A3F D10 (me_context.h:289-:302 Me8x8VarCtrls, :339-:347
    // MvBasedSearchAdj, :401 me_sa, :468 sc_class_me_boost, :442 is_ref).
    struct Me8x8VarCtrls {
        std::uint8_t enabled;
        std::uint32_t meSrDiv4Th;
        std::uint32_t meSrDiv2Th;
        std::uint32_t meSrMult2Th;
    };
    struct MvBasedSearchAdj {
        bool enabled;
        bool nearestRefOnly;
        std::uint16_t mvSizeTh;
        std::uint16_t saMultiplier;
    };
    Me8x8VarCtrls me8x8VarCtrls;
    MvBasedSearchAdj mvBasedSaAdj;
    SearchAreaMinMax meSa;
    std::uint8_t scClassMeBoost;
    bool isRef;
    // A3F D9 (me_context.h:268-:269, :477-:479): the zz prune thresholds,
    // the safe-limit threshold and the TF h/v motion counters.
    std::uint32_t zzSadTh;
    std::uint16_t zzSadPct;
    std::uint32_t meSafeLimitZzTh;
    std::uint32_t tfTotVertBlks;
    std::uint32_t tfTotHorzBlks;
    // A3F D8 (me_context.h:390-:393, :399-:400): the per-level HME enable
    // flags and the best-(list, ref) pick set_final_search_centre_sb
    // writes.
    bool enableHmeLevel0Flag;
    bool enableHmeLevel1Flag;
    bool enableHmeLevel2Flag;
    std::uint8_t bestListIdx;
    std::uint8_t bestRefIdx;
    int meType;  // EbMeType; kMeMctf = 1
    // construct_me_candidate_array
    std::int32_t pruneMeCandidatesTh;
    std::uint8_t useBestUnipredCandOnly;
    // me_static_b64_bypass: me_ds_ref_array[0][0].picture_ptr threaded
    RefPic dsRef00;
    // P2-5: svt_aom_motion_estimation_b64's MCTF early-exit reads/writes
    // (me_context.h:471-472).
    std::uint32_t tfMeExitTh;
    std::uint8_t tfUsePred64x64OnlyTh;
};


// B64Geom (pcs.h:406-:412, verbatim).
struct B64Geom {
    std::uint16_t orgX;
    std::uint16_t orgY;
    std::uint8_t width;
    std::uint8_t height;
    std::uint8_t isCompleteB64;
};

// The consumed PictureControlSet surface (pcs.h:862-:870, :1134-:1135 +
// scs->mrp_ctrls.only_l_bwd definitions.h:134 + scs->input_resolution
// INPUT_SIZE_480p_RANGE=2 definitions.h:1811).
struct PcsCtx {
    std::uint8_t enableMe8x8;
    std::uint8_t enableMe16x16;
    std::uint8_t maxNumberOfPusPerSb;
    std::uint8_t maxCand;
    std::uint8_t maxRefs;
    std::uint8_t maxL0;
    MeSbResults* sbResults;  // pa_me_data->me_results[sb_index], resolved
    bool onlyLBwd;
    const B64Geom* b64Geom;  // pcs->b64_geom, indexed by b64_index
    std::uint32_t* me8x8CostVariance;
    std::uint32_t* rcMeDistortion;
    std::uint32_t* me64x64Distortion;
    std::uint32_t* me32x32Distortion;
    std::uint32_t* me16x16Distortion;
    std::uint32_t* me8x8Distortion;
    bool inputResolution480pOrBelow;
    // P2-5: the GM active-block settings + output (pcs.h: gm_ctrls.enabled and
    // rc_me_allow_gm[]; the reference writes rc_me_allow_gm[sb_index]).
    std::uint8_t* rcMeAllowGm;  // pcs->rc_me_allow_gm, indexed by b64_index
    std::uint8_t gmEnabled;     // pcs->gm_ctrls.enabled
};

// av1me.c:126-132 svt_aom_mv_err_cost_light.
int mvErrCostLight(const Mv* mv, const Mv* ref);

// av1me.c:134-140 mvsad_err_cost_light (static in the reference; exported -
// the cdefSign testability precedent).
int mvsadErrCostLight(const Mv* mv, const Mv* ref);

// av1me.c:142-150 svt_aom_mv_err_cost. The mvcost rows are addressed at
// [MV_LOW] by the caller (the mvcost convention).
int mvErrCost(const Mv* mv, const Mv* ref, const int* mvjcost, const int* const mvcost[2], int errorPerBit);

// av1me.c:152-160 mvsad_err_cost (static in the reference; the x wall
// threaded as SearchCtx).
int mvsadErrCost(const SearchCtx& x, const Mv* mv, const Mv* ref, int sadPerBit);

// av1me.c:195-208 svt_av1_get_mvpred_var (the AomVarianceFnPtr wall threaded
// as its consumed vf member).
int getMvpredVar(const SearchCtx& x, const Mv* bestMv, const Mv* centerMv, VarianceFn vf, int useMvcost);

// ---------------------------------------------------------------------------
// The full-pel search drivers (av1me.c)
// ---------------------------------------------------------------------------

// av1me.c:212-289 exhaustive_mesh_search (static in the reference; the
// fn_ptr wall threaded as its consumed sdf/sdx4df members).
std::uint32_t exhaustiveMeshSearch(SearchCtx& x, Mv* refMv, Mv* bestMv, int range, int step, int sadPerBit,
                                   SadFn sdf, SadMultiDFn sdx4df, const Mv* centerMv);

// av1me.c:291-422 svt_av1_diamond_search_sad_c. NEW_DIAMOND_SEARCH is NOT
// defined in the pinned tree (grep-verified: no definition in Source/), so
// the reference's compiled form has no inner refinement loop.
std::uint32_t diamondSearchSad(SearchCtx& x, const SearchSiteConfig& cfg, Mv* refMv, Mv* bestMv, int searchParam,
                               int sadPerBit, int* num00, SadFn sdf, SadMultiDFn sdx4df, const Mv* centerMv);

// av1me.c:424-487 svt_av1_refining_search_sad (static in the reference; the
// fn_ptr wall threaded as its consumed sdf/sdx4df members).
std::uint32_t refiningSearchSad(SearchCtx& x, Mv* refMv, int errorPerBit, int searchRange, SadFn sdf,
                                SadMultiDFn sdx4df, const Mv* centerMv);

// av1me.c:489-558 full_pixel_diamond (static in the reference; the pcs wall
// threaded as its consumed ss_cfg, the IntraBcContext wall as SearchCtx&, the
// fn_ptr wall as its consumed sdf/sdx4df/vf members, x->best_mv as the Mv*
// bestMv out-param; the reference's unused cost_list - (void)cost_list at
// :494 - is omitted, named deviation).
std::int32_t fullPixelDiamond(SearchCtx& x, const SearchSiteConfig& cfg, Mv* mvpFull, int stepParam, int sadPerBit,
                              int furtherSteps, int doRefine, Mv* bestMv, const Mv* refMv, SadFn sdf,
                              SadMultiDFn sdx4df, VarianceFn vf);

// MAX_MESH_STEP (pcs.h:123) + MeshPattern (pcs.h:125-128, verbatim). The
// l16_rdo twin cannot be linked from l5 (the SYM1 wb-trio precedent), so the
// flat carrier is re-declared here; the caller supplies the kMaxMeshStep-entry
// array (the reference's pcs->ppcs->intrabc_ctrls.mesh_patterns).
constexpr int kMaxMeshStep = 4;
struct MeshPattern {
    int range;
    int interval;
};

// av1me.c:566-619 intrabc_full_pixel_exhaustive (static in the reference; the
// pcs wall threaded as its consumed mesh_patterns carrier, the fn_ptr wall as
// its consumed sdf/sdx4df/vf members; dst_mv is the reference's own out-param
// and is left unwritten when the validation gate rejects).
std::int32_t intrabcFullPixelExhaustive(SearchCtx& x, const MeshPattern* meshPatterns, const Mv* centerMv,
                                        int sadPerBit, const Mv* refMv, Mv* dstMv, SadFn sdf, SadMultiDFn sdx4df,
                                        VarianceFn vf);

// av1me.c:1115-1159 svt_av1_full_pixel_search (the pcs wall threaded as its
// consumed ss_cfg + the intrabc_ctrls scalars/carrier, the IntraBcContext wall
// as SearchCtx&, x->best_mv as the Mv* bestMv, the fn_ptr wall as its consumed
// sdf/sdx4df/vf members; the mi_size log2 LUTs of common_utils.c:211-212 are
// file-local carries in the cpp - the l17/l6/l18 twins cannot be linked from
// l5, the SYM1 wb-trio precedent).
std::int32_t fullPixelSearch(SearchCtx& x, const SearchSiteConfig& cfg, amvp::BlockSize bsize, Mv* mvpFull,
                             int stepParam, int errorPerBit, int* costList, const Mv* refMv, Mv* bestMv,
                             const MeshPattern* meshPatterns, std::uint64_t exhaustiveMeshThresh,
                             std::int32_t meshSearchMvDiffThreshold, SadFn sdf, SadMultiDFn sdx4df, VarianceFn vf);

// av1me.c:723-737 setup_obmc_center_error (static in the reference; the
// AomVarianceFnPtr wall as its consumed ovf member - the OvfFn dispatch type,
// Ruling 4; the l9_analysis OBMC_VAR instances arrive caller-supplied and are
// not duplicated). The mvcost convention: each row addressed at [kMvLow] by
// the caller (the mvCost twin's comment above).
std::uint32_t setupObmcCenterError(const std::int32_t* mask, const Mv* bestmv, const Mv* refMv, int errorPerBit,
                                   OvfFn ovf, const std::int32_t* const wsrc, const std::uint8_t* const y,
                                   int yStride, int offset, int* mvjcost, const int* const mvcost[2],
                                   std::uint32_t* sse1, std::uint8_t useLowPrecisionCostEstimation, int* distortion);

// av1me.c:621-633 get_obmc_mvpred_var (static in the reference, under
// #if CONFIG_ENABLE_OBMC - 1 in the default non-minimal config; the
// AomVarianceFnPtr wall as its consumed ovf member, the OvfFn dispatch type -
// Ruling 4; the ref plane x->xdplane[0].pre[is_second] resolves at the CALLER
// into the flat (refBuf, refStride) params, the S5 ruling: do NOT extend
// SearchCtx). The mv fed to the cost fns is the *8 scaled form
// {{best_mv->x * 8, best_mv->y * 8}}; approx_inter_rate selects the light or
// the full cost; use_mvcost gates the cost add.
int getObmcMvpredVar(const SearchCtx& x, const std::int32_t* wsrc, const std::int32_t* mask, const Mv* bestMv,
                     const Mv* centerMv, OvfFn ovf, int useMvcost, const std::uint8_t* refBuf, int refStride);

// av1me.c:635-671 obmc_refining_search_sad (static in the reference, under
// #if CONFIG_ENABLE_OBMC; the AomVarianceFnPtr wall as its consumed osdf
// member - the ObmcSadFn dispatch type, Ruling 4; the ref plane
// x->xdplane[0].pre[is_second] resolves at the CALLER into the flat
// (refBuf, refStride) params, the S5 ruling). The 8-neighbor diag walk with
// the fcenter >>3 form, the is_mv_in gate, the cost-on-improvement rule and
// the break on best_site == -1; ref_mv is the reference's own in/out param
// (y then x, the reference's update order).
std::uint32_t obmcRefiningSearchSad(SearchCtx& x, const std::int32_t* wsrc, const std::int32_t* mask, Mv* refMv,
                                    int errorPerBit, int searchRange, ObmcSadFn osdf, const Mv* centerMv,
                                    std::uint8_t searchDiag, const std::uint8_t* refBuf, int refStride);

// av1me.c:673-690 svt_av1_obmc_full_pixel_search (under #if CONFIG_ENABLE_OBMC
// in the reference; the ModeDecisionContext wall threads as its consumed
// fields - wsrc_buf/mask_buf arrive as params, obmc_ctrls.fpel_search_range /
// fpel_search_diag / approx_inter_rate as flat scalars; the AomVarianceFnPtr
// wall as its consumed osdf+ovf members; the ref plane
// x->xdplane[0].pre[is_second] resolves at the CALLER into the flat
// (refBuf, refStride) pair, the S5 ruling). The reference's DOUBLE clamp_mv
// is kept verbatim (the second clamp is a no-op after the first - named
// quirk). The driver writes x.approx_inter_rate from the scalar BEFORE the
// refining walk (the walk's cost reads it), then gates the variance fold on
// thissme < INT_MAX.
std::int32_t obmcFullPixelSearch(SearchCtx& x, const std::int32_t* wsrc, const std::int32_t* mask,
                                 const Mv* mvpFull, int sadpb, ObmcSadFn osdf, OvfFn ovf, const Mv* refMv,
                                 Mv* dstMv, int fpelSearchRange, std::uint8_t fpelSearchDiag,
                                 std::uint8_t approxInterRate, const std::uint8_t* refBuf, int refStride);

// av1me.c:1056-1113 svt_av1_intrabc_hash_search (the intrabc hash-search
// driver; the PictureControlSet wall threads as its consumed fields - the
// hash_table carrier, the intrabc_ctrls.max_block_size_hash scalar and the
// scs->seq_header.sb_size_log2 scalar; the IntraBcContext wall threads as
// SearchCtx& (the src plane + mv_limits) plus the MacroBlockD& xd carrier,
// the option (a) ruling; the AomVarianceFnPtr wall as its consumed vf
// member). The count gate is count <= (intra ? 1 : 0); the square-size gate
// is block_width != block_height || block_width > maxBlockSizeHash.
void intrabcHashSearch(SearchCtx& x, amvp::BlockSize bsize, int xPos, int yPos, const Mv* refMv, int intra,
                       VarianceFn vf, int* bestHashCost, Mv* bestHashMv, const HashTable* hashTable,
                       int maxBlockSizeHash, const amvp::MacroBlockD& xd, int sbSizeLog2);

// ---------------------------------------------------------------------------
// The mcomp.c cost surface
// ---------------------------------------------------------------------------

// MV_COST_TYPE (mcomp.h:24-31, verbatim order).
enum MvCostType {
    MV_COST_ENTROPY = 0,  // entropy rate of the mv
    MV_COST_L1_LOWRES,    // l1 norm (<480p)
    MV_COST_L1_MIDRES,    // l1 norm (>=480p)
    MV_COST_L1_HDRES,     // l1 norm (>=720p)
    MV_COST_OPT,
    MV_COST_NONE,
};

// svt_mv_cost_param (mcomp.h:38-49): the fields svt_mv_err_cost_ consumes.
// early_exit_th is read by check_better_fast's MV_COST_OPT early-exit (P2-2);
// full_ref_mv / sad_per_bit remain uncarried (no ported span reads them).
struct MvCostParam {
    const Mv* refMv;       // mv_cost_params->ref_mv
    MvCostType mvCostType;
    const int* mvjcost;
    const int* mvcost[2];  // rows addressed at [MV_LOW] by the caller
    int errorPerBit;
    int earlyExitTh = 0;   // mv_cost_params->early_exit_th (check_better_fast)
};

// mcomp.c:42-72 svt_mv_err_cost (static INLINE in the reference; exported -
// the cdefSign testability precedent).
int mvErrCostMcomp(const Mv* mv, const Mv* refMv, const int* mvjcost, const int* const mvcost[2], int errorPerBit,
                   MvCostType mvCostType);

// mcomp.c:74-97 svt_mv_err_cost_.
int mvErrCostFromParams(const Mv* mv, const MvCostParam* mvCostParams);

// mcomp.c:775-777 svt_aom_fp_mv_err_cost.
int fpMvErrCost(const Mv* mv, const MvCostParam* mvCostParams);

// mcomp.c:248-254 get_best_diag_step (static INLINE in the reference;
// exported - the cdefSign testability precedent).
Mv getBestDiagStep(int stepSize, std::uint32_t leftCost, std::uint32_t rightCost, std::uint32_t upCost,
                   std::uint32_t downCost);

// ---------------------------------------------------------------------------
// The subpel pref-error threading (mcomp.c)
// ---------------------------------------------------------------------------

// mcomp.c:99-104 svt_get_subpel_part.
int subpelPart(int x);

// mcomp.c:106-110 svt_get_buf_from_mv (the svt_buf_2d* wall threaded as the
// buf/stride pair - the struct-free deviation).
const std::uint8_t* subpelBufFromMv(const std::uint8_t* buf, int stride, const Mv& mv);

// SubpelMvLimits (mv.h:33-38, verbatim): the subpel mv bound pair the
// check_better family and the two trees test against.
struct SubpelMvLimits {
    int col_min;
    int col_max;
    int row_min;
    int row_max;
};

// The consumed SUBPEL_SEARCH_VAR_PARAMS + MSBuffers surface
// (mcomp.h:66-85): the vf/svf/ovf/osvf members, the src/ref buffer pairs and
// the block dims / bias / subpel search type the P2-2 helpers read. is_scaled
// is NOT a reference var_params field: it stays an explicit helper parameter
// (mcomp.c:181/:294/:369/:427/:564), as in the reference.
struct SubpelVarParams {
    SubpixVarianceFn svf = nullptr;
    const std::uint8_t* srcBuf = nullptr;
    int srcStride = 0;
    const std::uint8_t* refBuf = nullptr;
    int refStride = 0;
    VarianceFn vf = nullptr;                          // vfp->vf
    OvfFn ovf = nullptr;                              // vfp->ovf
    ObmcSubpixVarianceFn osvf = nullptr;              // vfp->osvf
    int subpelSearchType = 0;                         // subpel_search_type
    int w = 0;                                        // var_params->w
    int h = 0;                                        // var_params->h
    std::int32_t biasFp = 0;                          // var_params->bias_fp
    UpsampledPredFn upsampledPredFn = nullptr;        // injected predictor
};

// mcomp.c:156-174 svt_estimated_pref_error (static INLINE in the reference;
// exported - the cdefSign testability precedent).
int estimatedPrefError(const Mv* thisMv, const SubpelVarParams& varParams, std::uint32_t* sse);

// ---------------------------------------------------------------------------
// The search-range surface (av1me.c)
// ---------------------------------------------------------------------------

// av1me.c:97-122 svt_av1_set_mv_search_range.
void setMvSearchRange(MvLimits* mvLimits, const Mv* mv);

// av1me.c:190-193 is_mv_in (static INLINE in the reference; exported - the
// cdefSign testability precedent).
int isMvIn(const MvLimits* mvLimits, const Mv* mv);

// av1me.c:694-707 set_subpel_mv_search_range (static INLINE under
// CONFIG_ENABLE_OBMC = 1 in the pinned default tree, EbConfigMacros.h:167;
// the four int* outs threaded as the reference's own signature).
void setSubpelMvSearchRange(const MvLimits* mvLimits, int* colMin, int* colMax, int* rowMin, int* rowMax,
                            const Mv* refMv);

// ---------------------------------------------------------------------------
// The ME tier-zero SAD aggregation family (motion_estimation.c)
// ---------------------------------------------------------------------------

// motion_estimation.c:43-69 svt_aom_compute8x4_sad_kernel_c and :71-:98
// compute8x8_sad_kernel_c: the SAME EB_ABS_DIFF loop the landed nxm helper
// (C_DEFAULT/compute_sad_c.c:21, motion::nxmSadKernelHelper / the landed
// sad8x4 / sad8x8 instances) generalizes over (height, width) - the
// ext_sad family's internal calls route to the landed instances (function-
// identity deviation, arithmetic 1:1; grep-verified no separate port).

// motion_estimation.c:100-162 svt_ext_sad_calculation_8x8_16x16_c. The
// four 8x8 quadrants of a 16x16 block: sub_sad recomputes each as an 8x4
// kernel over DOUBLED strides, shifted << 1; best SAD/MV update on strict <.
void extSadCalculation8x8_16x16(const std::uint8_t* src, std::uint32_t srcStride, const std::uint8_t* ref,
                                std::uint32_t refStride, std::uint32_t* pBestSad8x8, std::uint32_t* pBestSad16x16,
                                std::uint32_t* pBestMv8x8, std::uint32_t* pBestMv16x16, std::uint32_t mv,
                                std::uint32_t* pSad16x16, std::uint32_t* pSad8x8, bool subSad);

// motion_estimation.c:164-200 svt_ext_sad_calculation_32x32_64x64_c.
void extSadCalculation32x32_64x64(const std::uint32_t* pSad16x16, std::uint32_t* pBestSad32x32,
                                  std::uint32_t* pBestSad64x64, std::uint32_t* pBestMv32x32,
                                  std::uint32_t* pBestMv64x64, std::uint32_t mv, std::uint32_t* pSad32x32);

// motion_estimation.c:202-316 svt_ext_eight_sad_calculation_8x8_16x16
// (static in the reference; exported - the cdefSign testability
// precedent). The eight search positions are ref[0..7] x-shifts.
void extEightSadCalculation8x8_16x16(const std::uint8_t* src, std::uint32_t srcStride, const std::uint8_t* ref,
                                     std::uint32_t refStride, std::uint32_t mv, std::uint32_t start16x16Pos,
                                     std::uint32_t* pBestSad8x8, std::uint32_t* pBestSad16x16,
                                     std::uint32_t* pBestMv8x8, std::uint32_t* pBestMv16x16,
                                     std::uint32_t pEightSad16x16[16][8], std::uint32_t pEightSad8x8[64][8],
                                     bool subSad);

// motion_estimation.c:318-349 svt_ext_all_sad_calculation_8x8_16x16_c: the
// 4x4 walk of 16x16 blocks over the offsets table.
void extAllSadCalculation8x8_16x16(const std::uint8_t* src, std::uint32_t srcStride, const std::uint8_t* ref,
                                   std::uint32_t refStride, std::uint32_t mv, std::uint32_t* pBestSad8x8,
                                   std::uint32_t* pBestSad16x16, std::uint32_t* pBestMv8x8,
                                   std::uint32_t* pBestMv16x16, std::uint32_t pEightSad16x16[16][8],
                                   std::uint32_t pEightSad8x8[64][8], bool subSad);

// motion_estimation.c:351-406 svt_ext_eight_sad_calculation_32x32_64x64_c.
void extEightSadCalculation32x32_64x64(const std::uint32_t pSad16x16[16][8], std::uint32_t* pBestSad32x32,
                                       std::uint32_t* pBestSad64x64, std::uint32_t* pBestMv32x32,
                                       std::uint32_t* pBestMv64x64, std::uint32_t mv, std::uint32_t pSad32x32[4][8]);

// motion_estimation.c:1152-1160 svt_aom_get_scaled_picture_distance
// (DIVIDE_AND_CEIL(dist * 5, 8), utility.h:97).
std::uint16_t getScaledPictureDistance(std::uint16_t dist);

// motion_estimation.c:1162-1182 apply_me_sa_boost (static in the reference;
// exported - the cdefSign testability precedent) with the
// search_area_multipliers table (motion_estimation.c:1164-:1168).
void applyMeSaBoost(std::int16_t* width, std::int16_t* height, std::uint64_t hmeSad, int scClassMeBoost);

// ---------------------------------------------------------------------------
// The MeCtx-carried helpers (motion_estimation.c)
// ---------------------------------------------------------------------------

// motion_estimation.c:1540-1564 get_zz_sad (static in the reference). The
// nxm SAD of the b64 source vs the ref block at the SB origin over
// (sb_height>>1, sb_width) with both strides doubled, then << 1.
std::uint32_t getZzSad(const RefPic& refPic, const MeCtx& meCtx, std::uint32_t sbOriginX, std::uint32_t sbOriginY,
                       std::uint32_t sbWidth, std::uint32_t sbHeight);

// motion_estimation.c:1060-1126 check_00_center (static in the reference).
// COST_PRECISION = 8 (lambda_rate_tables.h:20).
std::uint64_t check00Center(const RefPic& refPic, const MeCtx& meCtx, std::uint32_t sbOriginX,
                            std::uint32_t sbOriginY, std::uint32_t sbWidth, std::uint32_t sbHeight,
                            std::int16_t* xSearchCenter, std::int16_t* ySearchCenter, std::uint32_t zzSad);

// motion_estimation.c:1566-1592 check_prehme_early_exit (static in the
// reference).
bool checkPrehmeEarlyExit(MeCtx& meCtx, std::uint8_t listI, std::uint8_t refI, std::uint8_t srI);

// motion_estimation.c:1414-1455 me_prune_ref (static in the reference).
// ME_TIER_ZERO_PU_8x8_0 = 21 (me_context.h:54); tab8x8 is
// motion_estimation.h:87-:95.
void mePruneRef(MeCtx& meCtx);

// motion_estimation.c:1736-1766 get_worst_quadrant (static in the
// reference). Named deviation: the svt_aom_assert_err print wall becomes a
// plain early return (outputs untouched on a non-2x2 shape).
void getWorstQuadrant(const MeCtx& meCtx, std::uint32_t listIndex, std::uint32_t refPicIndex, std::uint8_t* bestW,
                      std::uint8_t* bestH);

// motion_estimation.c:2289-2332 hme_prune_ref_and_adjust_sr (static in the
// reference).
void hmePruneRefAndAdjustSr(MeCtx& meCtx);

// motion_estimation.c:1673-1734 get_hme_l0_search_area (static in the
// reference). MUTATES me_ctx->hme_l0_sa in place.
void getHmeL0SearchArea(MeCtx& meCtx, std::uint8_t listIndex, std::uint8_t refPicIndex, std::uint16_t dist,
                        std::int16_t* saWidth, std::int16_t* saHeight);

// definitions.h:2036-2037 _MVXT / _MVYT: the packed-MV component unpack.
std::int16_t mvxt(std::uint32_t mv);
std::int16_t mvyt(std::uint32_t mv);

// coefficients.c:291-303 me_idx_85_8x8_to_16x16_conversion (P2-5
// performGmDetection's 8x8 -> 16x16 candidate mapping).
extern const std::uint8_t meIdx85To16x16Conversion[64];
// coefficients.c:304-310 me_idx_16x16_to_parent_32x32_conversion.
extern const std::uint8_t meIdx16x16ToParent32x32Conversion[16];

// motion_estimation.c:2787-2829 init_me_hme_data (static INLINE in the
// reference).
void initMeHmeData(MeCtx& meCtx);

// motion_estimation.c:2831-2886 me_static_b64_bypass (static in the
// reference). The RASTER_SCAN_CU bands: 64x64 = 0, 32x32 = 1..4,
// 16x16 = 5..20, 8x8 = 21..84 (definitions.h:2068+).
bool meStaticB64Bypass(MeCtx& meCtx, std::uint32_t b64OriginX, std::uint32_t b64OriginY);

// motion_estimation.c:2738-2785 compute_distortion (static in the
// reference). b64Index indexes the PcsCtx output arrays and the b64Geom
// entry.
void computeDistortion(const PcsCtx& pcs, std::uint32_t b64Index, const MeCtx& meCtx);

// motion_estimation.c:2334-2443 construct_me_candidate_array_mrp_off
// (static in the reference). sbIndex is consumed only to resolve
// me_results[sb_index], which the PcsCtx carrier already holds (the named
// sb_index deviation).
void constructMeCandidateArrayMrpOff(PcsCtx& pcs, MeCtx& meCtx, std::uint32_t numOfListToSearch);

// motion_estimation.c:2445-2496 construct_me_candidate_array_single_ref.
void constructMeCandidateArraySingleRef(PcsCtx& pcs, MeCtx& meCtx, std::uint32_t numOfListToSearch);

// motion_estimation.c:2498-2634 construct_me_candidate_array (the MRP-ON
// general form).
void constructMeCandidateArray(PcsCtx& pcs, MeCtx& meCtx, std::uint32_t numOfListToSearch);

}  // namespace motion
