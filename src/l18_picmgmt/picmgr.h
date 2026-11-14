// l18_picmgmt - pic_manager_process.c spans (PICMGR).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/pic_manager_process.c,
// pic_manager_queue.h. Struct-free carrier pattern (the RE8A DeblockContext
// precedent): the reference pokes EncodeContext / PictureParentControlSet /
// PictureControlSet; the carriers below hold EXACTLY the fields each ported
// span consumes. The EB_GET_FULL_OBJECT / svt_get_empty_object /
// svt_block_on_mutex walls thread as parameters or are parked.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "picmgmt.h" // miSizeLog2 (MI_SIZE_LOG2, definitions.h:353)
#include "segments.h" // SegCarrier (the per-tile-group segment state)
#include "srm.h" // Wrapper / MuxingQueue (the SRM2 state machine)

namespace l18_picmgmt {

// ---------------------------------------------------------------------------
// pic_manager_process.c spans.
// ---------------------------------------------------------------------------

// The min-heap family (pic_manager_process.c:64-:131), file-local static in
// the reference; exported for direct testability (named deviation, the A10P
// file-local precedent). heapSwap is consumed by both sifts and stays a
// twin of :64-:68.

// heap_swap (:64-:68).
void heapSwap(std::uint64_t* heap, int i, int j);

// heap_sift_up (:71-:80).
void heapSiftUp(std::uint64_t* heap, int index);

// heap_sift_down (:83-:103).
void heapSiftDown(std::uint64_t* heap, int count, int index);

// heap_min (:106-:108): UINT64_MAX on an empty heap.
std::uint64_t heapMin(const std::uint64_t* heap, int count);

// heap_pop_min (:111-:118).
std::uint64_t heapPopMin(std::uint64_t* heap, int* countIo);

// heap_push (:122-:131): false when the heap is full, no growth.
bool heapPush(std::uint64_t* heap, int* countIo, int capacity, std::uint64_t value);

// ---------------------------------------------------------------------------
// pic_manager_queue.h carriers + pic_manager_process.c / pic_manager_queue.c
// spans.
// ---------------------------------------------------------------------------

// SliceType values the ref-queue entry carries (definitions.h:1694-:1700):
// only the enum identity is consumed by the ported spans.
enum SliceType { I_SLICE = 0, P_SLICE = 1, B_SLICE = 2 };

// ReferenceQueueEntry (pic_manager_queue.h:41-:62), verbatim fields; the
// dctor pointer is parked (the reference's is a no-op, :20-:22).
struct RefQueueEntry {
    std::uint64_t pictureNumber;
    std::uint64_t decodeOrder;
    Wrapper* referenceObjectPtr; // EbObjectWrapper* in the reference
    bool releaseEnable;
    bool referenceAvailable;
    bool isRef;
    std::uint64_t rcGroupIndex;
    bool isAltRef;
    bool feedbackArrived;
    SliceType sliceType;
    std::uint8_t temporalLayerIndex;
    bool frameContextUpdated;
    std::uint8_t refreshFrameMask;
    std::uint64_t decOrderOfLastRef;
    bool frameEndCdfUpdateRequired;
    bool isValid;
};

// EncodeContext, minimal carry: only the ref-queue surface
// search_ref_in_ref_queue consumes (encode_context.h). The mutex is parked.
struct EncCtxCarrier {
    std::vector<RefQueueEntry*> refPicList;
    std::uint32_t refPicListLength;
};

// svt_aom_reference_queue_entry_ctor (pic_manager_queue.c:24-:28): the ~0u
// seed widened into the uint64 field and the invalid flag.
void referenceQueueEntryCtor(RefQueueEntry* entry);

// search_ref_in_ref_queue (pic_manager_process.c:178-:188): the first valid
// entry whose picture_number matches ref_poc, else NULL.
RefQueueEntry* searchRefInRefQueue(EncCtxCarrier* encCtx, std::uint64_t refPoc);

// get_token_alloc (pic_manager_process.c:31-:43): the palette-token budget.
// ALIGN_POWER_OF_TWO (definitions.h:996) and AOMMIN folded testably.
unsigned getTokenAlloc(int mbRows, int mbCols, int sbSizeLog2, int numPlanes);

// ---------------------------------------------------------------------------
// PM2: svt_aom_init_enc_dec_segement (pic_manager_process.c:190-:269) and
// the pure dims of superres_setup_child_pcs (:277-:311).
// ---------------------------------------------------------------------------

// TileGroupInfo (pcs.h), the fields the walk writes.
struct TileGroupInfo {
    std::uint16_t tileGroupTileStartX;
    std::uint16_t tileGroupTileEndX;
    std::uint16_t tileGroupTileStartY;
    std::uint16_t tileGroupTileEndY;
    std::uint16_t tileGroupSbStartX;
    std::uint16_t tileGroupSbStartY;
    std::uint16_t tileGroupSbEndX;
    std::uint16_t tileGroupSbEndY;
    std::uint16_t tileGroupHeightInSb;
    std::uint16_t tileGroupWidthInSb;
};

// Av1Common::TileInfoData (av1_structs.h), minimal carry: the tile counts
// and the MI-unit start boundaries the walk reads. The set_tile_info
// computation that derives them is PARKED (the walled svt_aom_set_tile_info
// call at pic_manager_process.c:194).
struct TilesInfoCarrier {
    int tileCols;
    int tileRows;
    std::vector<int> tileColStartMi; // size tileCols + 1
    std::vector<int> tileRowStartMi; // size tileRows + 1
};

// PictureParentControlSet + child PictureControlSet, minimal carry for the
// init walk. The child_pcs indirection flattens onto the carrier (named
// deviation, the A10P carrier precedent): enc_dec_segment_ctrl[i] are the
// per-tile-group SegCarrier pointers; ec_info[i] flattens to the
// entropy_coding_tile_done flags. The av1_cm/frm_hdr walls are not carried.
struct PicMgrPpcsCarrier {
    std::uint32_t alignedWidth;
    std::uint32_t alignedHeight;
    std::uint32_t sbSize;
    int sbSizeLog2;                     // scs->seq_header.sb_size_log2
    std::uint32_t encDecSegColCount;    // scs->enc_dec_segment_col_count_array
    std::uint32_t encDecSegRowCount;    // scs->enc_dec_segment_row_count_array
    TilesInfoCarrier tiles;             // ppcs->av1_cm->tiles_info (set_tile_info parked)
    std::uint8_t tileGroupColCountArray; // scs->tile_group_col_count_array
    std::uint8_t tileGroupRowCountArray; // scs->tile_group_row_count_array

    std::vector<TileGroupInfo> tileGroupInfo;
    std::vector<SegCarrier*> encDecSegmentCtrl;
    std::vector<bool> ecTileDone;       // child_pcs->ec_info[i]->entropy_coding_tile_done
    bool entropyCodingPicResetFlag;

    std::uint8_t tileGroupColsOut;      // ppcs->tile_group_cols
    std::uint8_t tileGroupRowsOut;      // ppcs->tile_group_rows
};

// svt_aom_init_enc_dec_segement (pic_manager_process.c:190-:269) minus the
// two walls: svt_aom_set_tile_info (:194, PARKED - the tiles_info carrier
// is an input) and the child_pcs indirection (flattened). The segment init
// routes to the landed segInit (SEG1).
void initEncDecSegment(PicMgrPpcsCarrier* ppcs);

// The dims of superres_setup_child_pcs (pic_manager_process.c:277-:311):
// the uint8-truncated SB counts and the mi_stride. The sb_ptr_array
// LargestCodingUnit dctor/ctor walk (:285-:308) is PARKED (the ctor wall);
// the caller composes initEncDecSegment and the tile loop itself, as the
// reference does.
struct SbDims {
    unsigned picWidthInSb;   // superres form: the uint8_t local's value
    unsigned picHeightInSb;
    int sbTotalCount;
    std::uint32_t miStride;
};
SbDims superresDims(std::uint32_t alignedWidth, std::uint32_t alignedHeight, std::uint32_t sbSize);

// The kernel-iter twin (pic_manager_process.c:709-:710, uint16 locals, no
// truncation) plus the mi_stride it writes (:755).
SbDims kernelSbDims(std::uint32_t alignedWidth, std::uint32_t alignedHeight, std::uint32_t sbSize);

// ---------------------------------------------------------------------------
// PM3: the kernel ref-queue state machine (pic_manager_process.c
// :421-:599, :683-:707, :888-:923). The CHECK_REPORT_ERROR fatals map to
// error returns (named deviation: the reference reports and exits); the
// ref_pic_list_mutex blocks and the semaphore posts are PARKED.
// ---------------------------------------------------------------------------

constexpr int kRefFrames = 8; // REF_FRAMES (definitions.h:1367 enum position)
constexpr int kInterRefs = 7; // LAST..ALT (REF_FRAME_MINUS1, pred_structure.h:63)

// InputQueueEntry (pic_manager_queue.h:29-:36), minimal carry: only
// input_object_ptr is read/written by the ported spans.
struct InputQueueEntry {
    Wrapper* inputObjectPtr;
};

// PictureParentControlSet, minimal carry: the fields the kernel's
// ref-queue/availability/release spans read or write.
struct PcsRefInfo {
    std::uint64_t pictureNumber;
    std::uint64_t decodeOrder;
    bool isRef;
    bool isOverlay;
    bool isAltRef;
    SliceType sliceType;
    std::uint8_t temporalLayerIndex;
    std::uint8_t refreshFrameMask; // av1_ref_signal.refresh_frame_mask
    bool frameEndCdfUpdateMode;
    std::uint64_t refPocArray[kInterRefs]; // av1_ref_signal.ref_poc_array
    std::uint64_t releasedPics[kRefFrames + 1]; // pcs.h:807
    std::uint8_t releasedPicsCount;             // pcs.h:808
};

// SequenceControlSet / EncodeContext flags the gate and availability spans
// read. terminating_sequence_flag_received lives in EncodeContext in the
// reference and is threaded here (named deviation).
struct ScsPmCarrier {
    bool enableDecOrder;
    bool enablePicMgrDecOrder;
    std::uint32_t referencePictureBufferInitCount;
    bool rateControlMode; // static_config.rate_control_mode != 0
    bool terminatingSequenceFlagReceived;
};

// The input-queue slot assignment (:421-:429): the first slot whose
// input_object_ptr is NULL takes the wrapper; returns its index, or -1
// when the list is full (the reference falls through without an
// assignment).
int inputQueueAssign(std::vector<InputQueueEntry*>& list, Wrapper* wrapper);

// The ref-queue entry open (:434-:456): the first invalid entry is claimed,
// fully initialized from the pcs fields and returned; an all-valid list is
// the EB_ENC_PM_ERROR5 fatal -> nullptr + *err != None.
RefQueueEntry* refQueueOpenEntry(EncCtxCarrier* encCtx, const PcsRefInfo& pcs, EbError* err);

// The reference-match assignment (:471-:486): the valid entry matching
// pic_num gets the wrapper + reference_available; a miss is the
// EB_ENC_PM_ERROR5/8 fatal -> nullptr + *err != None.
RefQueueEntry* refQueueAssignReference(EncCtxCarrier* encCtx, std::uint64_t picNum, Wrapper* refWrapper,
                                       EbError* err);

// The feedback mark (:495-:506): a match sets feedback_arrived +
// frame_context_updated; an absence is silent (the delayed-I drop note).
RefQueueEntry* refQueueMarkFeedback(EncCtxCarrier* encCtx, std::uint64_t picNum);

// The B-slice availability chain (:572-:599): every ref in LAST..ALT must
// pass the four-way ternary (absent / rc-feedback gate / cdf gate /
// reference_available).
bool refsAvailableForStart(const EncCtxCarrier* encCtx, const PcsRefInfo& entry, const ScsPmCarrier& scs);

// The start gate (:536-:570): the four skip conditions. slotNull means the
// input-queue slot is empty.
bool canStartEntry(const InputQueueEntry* slot, const PcsRefInfo& entry, const ScsPmCarrier& scs,
                   std::uint64_t ctxDecodeOrder, std::uint64_t pmgrDecOrder, std::uint64_t consecutiveDecOrder);

// The decode-order heap state (context_ptr->started_pics_dec_order and the
// counts, pic_manager_process.c:683-:684 + the context fields).
struct DecOrderState {
    std::vector<std::uint64_t> heap;
    int count;
    int capacity;
    std::uint64_t consecutiveDecOrder;
};

// The decode-order advance (:683-:707): an in-order arrival advances the
// consecutive pointer, drains the heap's immediately-following orders and
// reports restart_list; an out-of-order arrival pushes into the heap; an
// at-or-below arrival is a no-op.
void advanceDecOrder(DecOrderState* st, std::uint64_t entryDecodeOrder, bool* restartList);

// The dec_order_of_last_ref marking (:888-:898): every valid entry whose
// decode_order matches one of the pcs's released_pics gets stamped with
// the pcs's decode_order.
void markDecOrderOfLastRef(EncCtxCarrier* encCtx, const PcsRefInfo& entryPpcs);

// The release sweep (:903-:923): every valid entry satisfying the five-way
// predicate (dec_order_of_last_ref <= consecutive && release_enable &&
// reference_available && reference_object_ptr && (!cdf_required ||
// cdf_updated)) releases its reference object through the SRM releaseObject
// (the nominal live_count release), resets its fields and counts. The
// ref_buffer_available_semaphore post is PARKED. Returns the count.
int releaseReadyRefEntries(EncCtxCarrier* encCtx, std::uint64_t consecutiveDecOrder, MuxingQueue* emptyQueue);

} // namespace l18_picmgmt
