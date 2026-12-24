// l16_rdo A4 full-RD parity slice 4 - the md_config_process.c port.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/md_config_process.c
//   :101-:179 svt_av1_build_quantizer (67 nb)
//   :215-:294 svt_av1_qm_init (65 nb)
//   :334-:346 mdc_init_qp_update (9 nb)
//   :352-:376 mode_decision_configuration_context_dctor /
//            svt_aom_mode_decision_configuration_context_ctor (shells - parked)
//   :400-:424 get_block_position (18 nb)
//   :432-:502 motion_field_projection (54 nb)
//   :504-:584 av1_setup_motion_field (66 nb)
//   :589-:621 generate_ibc_data (31 nb)
//   :685-:777 update_cdef_filters_on_ref_info (78 nb)
//   :785-:839 me_based_cdef_skip (48 nb)
//   :869-:1085 svt_aom_mode_decision_configuration_kernel_iter (161 nb - parked)
//   :1087-:1096 svt_aom_mode_decision_configuration_kernel (10 nb - parked)
//
// Carrier design (the RE8A / A4M-14 precedent): the consumed reference
// structs travel as lean carriers with the reference field names; bodies
// verbatim. The ctor/dctor shells and the FIFO kernel are NOT ported: they
// are wall-ish (EB_CALLOC/EB_FREE + system-resource FIFO machinery + the
// enc_mode_config / sig-deriv / scale-references / 3-step-motion / qp-scaling
// walls), and the kernel_iter body is excluded with enc_mode_config.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "md_inject.h"   // OrderHintInfoMd, getRelativeDistMd, aomGetQmlevel, stillGetQmlevel
#include "full_loop.h"   // aomGetAdjustedTxSize, kTxSizesAll, QmVal
#include "hash_motion.h" // motion::HashTable / generateBlock2x2HashValue / generateBlockHashValue / hashWalkAddToHashMap

namespace l16_rdo {

// QINDEX_RANGE (definitions.h; the landed quantizer surface uses 256).
constexpr int kQuantizerQIndexRange = 256;

// TOTAL_STRENGTHS (cdef.h:50).
constexpr int kCdefTotalStrengths = 64;

// SliceType (definitions.h:1875-1876).
constexpr std::uint8_t kBSlice = 0;
constexpr std::uint8_t kIntraSlice = 1;

// EbBitDepth (EbSvtAv1Formats.h:102-106).
constexpr int kBitDepthEight = 8;
constexpr int kBitDepthTen = 10;
constexpr int kBitDepthTwelve = 12;

// CLIP3 (utility.h:101).
inline int clip3(int minVal, int maxVal, int a) {
    return a < minVal ? minVal : (a > maxVal ? maxVal : a);
}

// ROUND_POWER_OF_TWO (definitions.h:457).
inline int roundPowerOfTwo(int value, int n) {
    return (value + ((1 << n) >> 1)) >> n;
}

// Quants/Dequants (pcs.h:76-109): 8 SIMD rows per qindex (0: dc, 1: ac,
// 2-7: ac repeated). Carried as flat [qindex][8] arrays.
struct QuantsMd {
    std::int16_t yQuant[kQuantizerQIndexRange][8];
    std::int16_t yQuantShift[kQuantizerQIndexRange][8];
    std::int16_t yZbin[kQuantizerQIndexRange][8];
    std::int16_t yRound[kQuantizerQIndexRange][8];
    std::int16_t yQuantFp[kQuantizerQIndexRange][8];
    std::int16_t yRoundFp[kQuantizerQIndexRange][8];
    std::int16_t uQuant[kQuantizerQIndexRange][8];
    std::int16_t vQuant[kQuantizerQIndexRange][8];
    std::int16_t uQuantShift[kQuantizerQIndexRange][8];
    std::int16_t vQuantShift[kQuantizerQIndexRange][8];
    std::int16_t uZbin[kQuantizerQIndexRange][8];
    std::int16_t vZbin[kQuantizerQIndexRange][8];
    std::int16_t uRound[kQuantizerQIndexRange][8];
    std::int16_t vRound[kQuantizerQIndexRange][8];
    std::int16_t uQuantFp[kQuantizerQIndexRange][8];
    std::int16_t vQuantFp[kQuantizerQIndexRange][8];
    std::int16_t uRoundFp[kQuantizerQIndexRange][8];
    std::int16_t vRoundFp[kQuantizerQIndexRange][8];
};

struct DequantsMd {
    std::int16_t yDequantQtx[kQuantizerQIndexRange][8];
    std::int16_t uDequantQtx[kQuantizerQIndexRange][8];
    std::int16_t vDequantQtx[kQuantizerQIndexRange][8];
};

// svt_av1_build_quantizer (md_config_process.c:101-179). The pcs walls
// (base_q_idx, sharpness) thread as parameters (the RE8A precedent);
// bit_depth is 8/10/12. The deltas fold into the l3 twin's call argument
// (the l3 helpers clamp qindex to [0,255] exactly as the reference's
// clamp(qindex + delta, 0, MAXQ)); sharpness is the named deviation the
// landed l3 twins fold to 0.
void buildQuantizer(std::int32_t baseQIdx, std::int32_t sharpness, int bitDepth,
                    std::int32_t yDcDeltaQ, std::int32_t uDcDeltaQ, std::int32_t uAcDeltaQ,
                    std::int32_t vDcDeltaQ, std::int32_t vAcDeltaQ,
                    QuantsMd& quants, DequantsMd& deq);

// ---------------------------------------------------------------------------
// svt_av1_qm_init (md_config_process.c:215-294).
// ---------------------------------------------------------------------------

// NUM_QM_LEVELS (definitions.h:1649-1650, QM_LEVEL_BITS 4).
constexpr int kNumQmLevels = 16;
// MAX_PLANES (definitions.h:246).
constexpr int kMaxPlanes = 3;

// TUNE_IQ = 3, TUNE_MS_SSIM = 4 (definitions.h:1862-1868). The tune is the
// scs->static_config.tune wall, threaded as the ordinal.
constexpr std::uint8_t kTuneIq = 3;
constexpr std::uint8_t kTuneMsSsim = 4;

// The gqmatrix/giqmatrix face: [level][plane][txsize] pointers. The tables
// are the l3 transforms::qm twins (wt_matrix_ref / iwt_matrix_ref).
struct QmInitOut {
    const QmVal* gqmatrix[kNumQmLevels][kMaxPlanes][kTxSizesAll];
    const QmVal* giqmatrix[kNumQmLevels][kMaxPlanes][kTxSizesAll];
    int qm[3];   // quantization_params.qm[PLANE_Y/U/V]
};

// svt_av1_qm_init (:215-294): the CONFIG_ENABLE_QUANT_MATRIX path. When
// enableQuantMatrix is false, the CONFIG=0 NULL fold (the reference's
// #else arm). The using_qmatrix gate and the tune switch thread as
// parameters (the RE8A precedent).
void qmInit(bool enableQuantMatrix, bool usingQmatrix, std::uint8_t tune,
            std::int32_t minQmLevel, std::int32_t maxQmLevel,
            std::int32_t minChromaQmLevel, std::int32_t maxChromaQmLevel,
            std::int32_t baseQIdx, std::int32_t deltaQAcU, std::int32_t deltaQAcV,
            QmInitOut& out);

// ---------------------------------------------------------------------------
// mdc_init_qp_update (md_config_process.c:334-346).
// ---------------------------------------------------------------------------

// The 4 resets + qm_init + init_frame_rate_tables (landed in md_inject.h).
// set_global_motion_field (:37-:99) is NOT ported: it is not in this slice's
// function list and it is not landed; it threads as the injectable wall.
void mdcInitQpUpdate(int& intraCodedArea, int& skipCodedArea, int& hpCodedArea, int& avgCntZeromv,
                     bool enableQuantMatrix, bool usingQmatrix, std::uint8_t tune,
                     std::int32_t minQmLevel, std::int32_t maxQmLevel,
                     std::int32_t minChromaQmLevel, std::int32_t maxChromaQmLevel,
                     std::int32_t baseQIdx, std::int32_t deltaQAcU, std::int32_t deltaQAcV,
                     QmInitOut& qmOut,
                     void (*setGlobalMotionField)(),
                     void (*initFrameRateTables)());

// ---------------------------------------------------------------------------
// get_block_position (md_config_process.c:400-424).
// ---------------------------------------------------------------------------

// MAX_OFFSET_WIDTH / MAX_OFFSET_HEIGHT (md_config_process.c:33-34).
constexpr int kMaxOffsetWidth = 64;
constexpr int kMaxOffsetHeight = 0;
// MI_SIZE_LOG2 (definitions.h:353).
constexpr int kMiSizeLog2 = 2;

// get_block_position (:400-424): the 8x8 window check over the 32x32
// half-grid; *mi_r/*mi_c written on success. Returns 1 if the projected
// position is valid.
int getBlockPosition(int miRows, int miCols, int blkRow, int blkCol,
                     std::int16_t mvX, std::int16_t mvY, int signBias,
                     int* miR, int* miC);

// ---------------------------------------------------------------------------
// motion_field_projection (md_config_process.c:432-502).
// ---------------------------------------------------------------------------

// REF_FRAMES (definitions.h:1367).
constexpr int kRefFrames = 8;
// INTER_REFS_PER_FRAME = ALTREF_FRAME - LAST_FRAME + 1 (definitions.h:1375).
constexpr int kInterRefsPerFrame = 7;
// MAX_FRAME_DISTANCE (definitions.h:384).
constexpr int kMaxFrameDistance = (1 << 5) - 1;
// MvReferenceFrame ordinals (definitions.h:1358-1367).
constexpr std::int8_t kNoneFrame = -1;
constexpr std::int8_t kIntraFrame = 0;
constexpr std::int8_t kLastFrame = 1;
constexpr std::int8_t kLast2Frame = 2;
constexpr std::int8_t kLast3Frame = 3;
constexpr std::int8_t kGoldenFrame = 4;
constexpr std::int8_t kBwdrefFrame = 5;
constexpr std::int8_t kAltref2Frame = 6;
constexpr std::int8_t kAltrefFrame = 7;

// FrameType (reference_object.h:42).
constexpr std::uint8_t kFrameTypeKey = 0;
constexpr std::uint8_t kFrameTypeIntraOnly = 2;

// INVALID_MV (mv.h:21).
constexpr std::uint32_t kInvalidMv = 0x80008000;

// MV_REF (coding_unit.h:44-47).
struct MvRefMd {
    std::int16_t mvX;
    std::int16_t mvY;
    std::int8_t refFrame;
};

// TPL_MV_REF (coding_unit.h:37-41).
struct TplMvRefMd {
    std::uint32_t mfmv0AsInt;   // Mv (packed: x | y << 16)
    std::uint8_t refFrameOffset;
};

// The reference object walls motion_field_projection and the CDEF reads
// (reference_object.h).
struct RefObjectMd {
    std::uint8_t frameType;              // FrameType
    int32_t miRows;
    int32_t miCols;
    std::uint32_t orderHint;
    std::uint32_t refOrderHint[kRefFrames];
    const MvRefMd* mvs;                  // MV_REF* (NULL-safe)
    std::uint32_t refCdefStrengthsNum;   // ref_cdef_strengths_num (reference_object.h:51)
    std::uint8_t refCdefStrengths[2][kCdefTotalStrengths];  // ref_cdef_strengths[plane][fs] (:52)
    std::int32_t cdefDistDev;            // cdef_dist_dev (reference_object.h:50)
    std::uint8_t tmpLayerIdx;            // tmp_layer_idx (reference_object.h:35)
};

// motion_field_projection (:432-502): projects the start frame's MV into
// the current frame. Returns 1 on success, 0 otherwise. The caller resolves
// the start frame's buffer (via list_idx/ref_idx) and passes it.
int motionFieldProjection(int miRows, int miCols, int miStride,
                          const RefObjectMd* startFrameBuf,
                          const OrderHintInfoMd* orderHintInfo,
                          int curOrderHint, int dir,
                          TplMvRefMd* tplMvsBase);

// ---------------------------------------------------------------------------
// av1_setup_motion_field (md_config_process.c:504-584).
// ---------------------------------------------------------------------------

// MFMV_STACK_SIZE (md_config_process.c:35).
constexpr int kMfmvStackSize = 3;
// MAX_MIB_SIZE (definitions.h:358).
constexpr int kMaxMibSize = 32;

// av1_setup_motion_field (:504-584): the ref_frame_side derivation + the
// projection calls. The tpl_mvs buffer is threaded by pointer; the
// get_list_idx/get_ref_frame_idx walls thread as the caller's resolved
// refBufs array. Writes refFrameSide[ref_frame] and the projection calls
// (last/LAST2 with dir 2, BWDREF/ALTREF2/ALTREF with dir 0).
void av1SetupMotionField(int miRows, int miCols, int miStride, int curOrderHint,
                         bool useRefFrameMvs,
                         const OrderHintInfoMd* orderHintInfo,
                         const RefObjectMd* refBufs[kInterRefsPerFrame],
                         std::int8_t refFrameSide[kRefFrames],
                         TplMvRefMd* tplMvsBase);

// ---------------------------------------------------------------------------
// generate_ibc_data (md_config_process.c:589-621).
// ---------------------------------------------------------------------------

// generate_ibc_data (:589-621): builds the 2x2 hash + the hierarchical
// block hashes + inserts into the hash table. The pic is the 8-bit luma
// plane (aligned width/height, stride = picWidth, the 2x2 2x2 grid).
// The l5 twins thread the Yv12BufferConfig struct as the picture
// (named deviation: raw pic + dims). blockHashValues is [2][pic_width*pic_height].
void generateIbcData(const std::uint8_t* pic, int picWidth, int picHeight, int stride,
                     int maxBlockSizeHash, bool picDisallow4x4,
                     std::uint16_t maxCandPerBucket,
                     std::uint32_t* blockHashValues[2],
                     motion::HashTable* hashTable);

// ---------------------------------------------------------------------------
// update_cdef_filters_on_ref_info (md_config_process.c:685-777).
// ---------------------------------------------------------------------------

// CdefSearchControls (pcs.h:557-592): the fields update_cdef_filters_on_ref_info
// reads and writes.
struct CdefSearchCtrlsMd {
    std::uint8_t firstPassFsNum;
    std::uint8_t defaultFirstPassFs[kCdefTotalStrengths];
    std::uint8_t defaultSecondPassFsNum;
    std::uint8_t defaultSecondPassFs[kCdefTotalStrengths];
    std::int8_t defaultFirstPassFsUv[kCdefTotalStrengths];
    std::int8_t defaultSecondPassFsUv[kCdefTotalStrengths];
    std::int8_t useReferenceCdefFs;
    std::int8_t predYF;
    std::int8_t predUvF;
    std::uint8_t searchBestRefFs;
    std::uint8_t skipTh;
};

// update_cdef_filters_on_ref_info (:685-777). The ref_obj_l0/l1 walls
// thread as pointers; the slice_type and ref_list1_count_try thread as
// parameters. The cdef_level output threads by reference.
void updateCdefFiltersOnRefInfo(CdefSearchCtrlsMd& ctrls, int sliceType,
                                bool refList1CountTry,
                                const RefObjectMd* refObjL0,
                                const RefObjectMd* refObjL1,
                                int& cdefLevel);

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// PACKAGED PARKS (honest, documented) - NOT ported in this slice.
// ---------------------------------------------------------------------------
// mode_decision_configuration_context_dctor (md_config_process.c:352-:357,
//   5 nb) - the ctor/dctor shell: EB_FREE_ARRAY(obj). Wall-ish (the
//   system-resource FIFO/EB_FREE machinery); a ctor/dctor shell with no
//   portable logic. Documented park.
// svt_aom_mode_decision_configuration_context_ctor (:362-:376, 11 nb) - the
//   ctor shell: EB_CALLOC_ARRAY + FIFO consumer/producer pointers.
//   Wall-ish (system-resource FIFO machinery). Documented park.
// svt_aom_mode_decision_configuration_kernel_iter (:869-:1085, 161 nb) - the
//   FIFO driver: EB_GET_FULL_OBJECT + rc_results + the enc_mode_config
//   sig-deriv walls + svt_aom_scale_rec_references + svt_av1_init3smotion_
//   compensation + the qp-based threshold scaling + the FIFO post + the
//   superres recode path. The enc_mode_config / scale-references / 3-step-
//   motion / qp-scaling / FIFO machinery are all out of this slice's
//   partition (enc_mode_config is explicitly excluded). Documented park.
//   The in-scope pieces of the iter's body are ported individually:
//   svt_av1_qm_init, av1_setup_motion_field, generate_ibc_data,
//   me_based_cdef_skip, update_cdef_filters_on_ref_info (all ported above).
// svt_aom_mode_decision_configuration_kernel (:1087-:1096, 10 nb) - the
//   FIFO loop shell: the `for(;;)` calling kernel_iter and returning NULL on
//   EB_NoErrorFifoShutdown. Parked with kernel_iter (its only dependency).
// ---------------------------------------------------------------------------

// me_based_cdef_skip (md_config_process.c:785-839).
// ---------------------------------------------------------------------------

// disable_cdef_th (md_config_process.c:779-782, verbatim).
constexpr std::uint32_t kDisableCdefTh[4][7] = {{0, 0, 0, 0, 0, 0, 0},
                                                {100, 200, 500, 800, 1000, 1000, 1000},
                                                {900, 1000, 2000, 3000, 4000, 4000, 4000},
                                                {6000, 7000, 8000, 9000, 10000, 10000, 10000}};

// CdefReconControls (pcs.h:594-602, the fields me_based_cdef_skip reads).
struct CdefReconCtrlsMd {
    std::uint16_t zeroFsCostBias;
    std::uint8_t zeroFilterStrengthLvl;
    std::uint16_t prevCdefDistTh;
};

// set_cdef_recon_controls (enc_mode_config.c:1208-:1238, 33 nb). The
// reference's assert(0) on the default arm is dropped (named deviation).
void setCdefReconCtrls(CdefReconCtrlsMd& ctrls, std::uint8_t cdefReconLevel);

// The ref_pic_ptr_array wall: a resolver from (list_idx, ref_idx) -> the
// reference object (the caller owns the array; the reference indexes it by
// get_list_idx(rf[0]) / get_ref_frame_idx(rf[0])).
using RefObjResolver = const RefObjectMd* (*)(std::uint8_t listIdx, std::uint8_t refIdx);

// me_based_cdef_skip (:785-839). The isBoosted/isLeaf walls thread as
// parameters (the RE8A precedent); the slice_type (I_SLICE gate), the
// hierarchical_levels flag and the temporal layer index thread as
// parameters.
bool meBasedCdefSkip(int sliceType, std::uint8_t inRes, bool hierarchicalLevels,
                     std::uint8_t temporalLayerIndex, bool isBoosted, bool isLeaf,
                     const CdefReconCtrlsMd& reconCtrls,
                     const std::uint32_t* rcMeDistortion, std::uint16_t b64TotalCount,
                     int totRefFrameTypes, const std::int8_t* refFrameTypeArr,
                     RefObjResolver resolveRefObj);

}  // namespace l16_rdo
