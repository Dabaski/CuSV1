// P4-8: the Av1GpuEnc C ABI session over the existing keyframe walk.
//
// The session is the first real consumer of the library boundary
// (docs/ffmpeg_integration.md "Prerequisite: the encoder-core C contract").
// P4-8 wires the single-frame keyframe path only:
//   64x64 4:2:0 q100 (or any qindex 1..255): pipeline::encodeFrameChromaQ
//     (the CS4 chroma walk, lumaB = 64) -> tile -> bitstream::assembleStream
//     (generic P4-1 writer: TD + SPS(still_picture=1) + OBU_FRAME);
//   64x64 monochrome: pipeline::encodeFrameAuto64x64Q (the FS5b mono walk)
//     -> tile -> bitstream::assembleStream with the D1 mono color section.
// The 64x64 walk is the only geometry the landed keyframe drivers carry;
// other geometries need the generic recursive walk (P4-3), multi-frame the
// session loop / slot table (P4-6), lossless P4-9 and 10-bit P4-10.
#include "cusv1/av1_gpu_enc.h"

#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "gpurt.h"
#include "gpu_intra64.h"

// CDEF-4d R4b-2: the restoration search/emission headers. restoration.h MUST
// precede header_symbols.h (pulled by stream_writer.h): entropy.h #defines
// RESTORE_SWITCHABLE_TYPES, which would corrupt restoration.h's RestorationType
// enumerator of the same name (the restoration_emission.h:10-17 precedent). So
// these land before bitstream.h / stream_writer.h / pipeline.h.
#include "restoration_pick.h"
#include "restoration_emission.h"

// Include order matters: l7's inter_symbols.h (via stream_writer.h ->
// header_symbols.h) must precede pipeline.h, which pulls l16_rdo/rate_est.h
// and its SWITCHABLE_FILTERS macro (see inter_rate_bridge.h:13-16).
#include "bitstream.h"
#include "stream_writer.h"
#include "pipeline.h"
#include "deblock_apply.h"
#include "cdef_apply.h"  // P5 CDEF-1b: the CDEF application glue
#include "rc_wiring.h"  // P4-12b: the l15 one-pass CBR keyframe pick entry
#include <pd_driver.h>
#include <forced_inter_driver.h>

namespace {

constexpr int kKeyWidth = 64;
constexpr int kKeyHeight = 64;

std::string& createError() {
    static std::string err;
    return err;
}

// CDEF-4d R4b-2: the l14 mi-size lookup wall for the keyframe restoration
// emission (MiSizeFn: (bsize, is_wide) -> mi step count). The generic keyframe
// grid is built from 64x64 NONE leaves (the uniform grid the deblock/CDEF
// applies also rely on), and a 64x64 block is 64/MI_SIZE = 16 mi units per
// side (MI_SIZE_LOG2 = 2), so the step count is 16 - the same value the
// CDEF-4c-4c wiring oracle proves produces the correct dispatcher bits. Named
// deviation: the reference reads the l16_rdo miSizeWide/miSizeHigh tables per
// bsize; the keyframe grid only ever presents the 64x64 leaf bsize here, so the
// flat 16 is exact for this path (a future non-64 leaf geometry forces the real
// table lookup).
std::int32_t miSizeKeyframeGrid(int bsize, std::int32_t isWide) {
    (void)bsize;
    (void)isWide;
    return 16;
}

}  // namespace

struct Av1GpuEnc {
    Av1GpuCfg cfg{};
    // FFmpeg Phase 1: optional externally-owned CUcontext/CUstream. Adopted
    // per operation on the calling thread (FFmpeg may init/encode/close on
    // different threads; gpurt's adoption stack is thread-local).
    void* externalCudaContext = nullptr;
    void* externalCudaStream = nullptr;
    // P4-12b: the effective qindex the keyframe walk + frame header consume.
    // Rate control off (bitrate == 0): cfg.qp (byte-identical to every
    // pre-P4-12b session). On: the l15 one-pass CBR keyframe pick over the
    // still surface (computed at create; frameNumber 0).
    int effQ = 0;
    bool haveFrame = false;
    bool delivered = false;
    int64_t pts = 0;
    std::string lastError;
    std::vector<std::uint8_t> packet;
    std::vector<std::uint8_t> reconY;
    std::vector<std::uint8_t> reconU;
    std::vector<std::uint8_t> reconV;
    // P4-10a: 10-bit reconstruction (yuv420p10le sample storage; recon()
    // returns these as uint8 byte pointers, 2 bytes/sample LE).
    std::vector<std::uint16_t> reconY16;
    std::vector<std::uint16_t> reconU16;
    std::vector<std::uint16_t> reconV16;
    // P5-3b: the deblock state. deblocked = the recon carries the deblocked
    // pixels (reconY/U/V were filtered in place); deblockLevels = the picked
    // {Y0, Y1, U, V} routed to the frame header's loop-filter params.
    bool deblocked = false;
    std::int32_t deblockLevels[4] = {0, 0, 0, 0};
    // P5 CDEF-1b: the CDEF state. cdefApplied = the recon carries the CDEF
    // filtered pixels (reconY/U/V were filtered in place); cdefStrength = the
    // {y, uv} packed strength pair the frame header declares (encodeCdef).
    bool cdefApplied = false;
    std::int32_t cdefStrength[2] = {0, 0};
    // The CDEF damping the apply used + the header declares (CDEF_DAMPING_FROM_QP
    // = 3 + (effQ >> 6), enc_cdef.c:895) - the same value on both sides.
    std::int32_t cdefDamping = 3;
    // CDEF-4d R4b-2: the restoration state. restorationApplied = the recon
    // carries the restoration-filtered pixels; restorationType / restorationUnitSize
    // are the per-plane {type, unit size} the frame header declares.
    bool restorationApplied = false;
    std::int32_t restorationType[3] = {0, 0, 0};
    std::int32_t restorationUnitSize[3] = {0, 0, 0};
    // P4-6 F0: multi-frame all-intra session state (gop_size == 0): one
    // temporal unit per KEY_FRAME queued at send time; receive pops them in
    // order; a flush call (send_frame with y == u == v == NULL) marks EOS so
    // receive_packet returns AV1_GPU_ENC_EOF once the queue is drained.
    struct QueuedPacket {
        std::vector<std::uint8_t> data;
        int64_t pts;
    };
    std::vector<QueuedPacket> pending;
    std::size_t pendingCursor = 0;
    bool eos = false;
    int framesSent = 0;
    // P4-6 F1: low-delay P session state (gop_size > 1): the l19 carried-CDF
    // chain (8-bit 4:2:0/mono searched full-RD; 10/12-bit 4:2:0/mono
    // 8-bit-downshifted proxy + HBD re-rank; 8/10/12-bit 4:4:4/4:2:2 searched
    // P leaf with real-plane re-rank; frame-level TRANSLATION/ROTZOOM GM;
    // primary_ref 0 + refresh_frame_context BACKWARD + LD-CQP RPS; see
    // forced_inter_driver.h).
    l19_encoder::LowDelayPEncoder* lowDelay = nullptr;
    // P4-12c F1-2: the previous frame's picked qindex, the refBaseQIdx the
    // next P-frame pick threads (LD-CQP single-LAST chain). Initialized to
    // the frame-0 keyframe pick at create; updated per frame. Only meaningful
    // when bitrate != 0 (rate control on).
    int rcLastQIdx = 100;
    // P4-12d-2: the resolved QP bounds (min_qp_allowed/max_qp_allowed after
    // the enc_handle.c:4530-4534 resolution), threaded into the CBR picks.
    // The defaults 4/63 (the reference's MIN_QP_AUTO resolution under rate
    // control) keep every pre-P4-12d stream byte-identical.
    int rcMinQpAllowed = 4;
    int rcMaxQpAllowed = 63;
    // P4-12i: the resolved CBR tuning knobs (undershoot/overshoot percentages,
    // max intra/inter bitrate percentages). 0 in the config resolves to the
    // reference defaults (25 / 25 / 300 / 0).
    int rcUnderShootPct = 25;
    int rcOverShootPct = 25;
    int rcMaxIntraBitratePct = 300;
    int rcMaxInterBitratePct = 0;
    // P4-12h: the stateful one-pass CBR session for low-delay P (gop_size > 1
    // with bitrate != 0). The carried RC state (buffer level, rate-correction
    // factors, q history, rolling/total monitors) is seeded by the keyframe
    // pick at create and updated after every emitted frame with its actual
    // coded bits; the P-frame targets read that carried buffer level.
    l15_rc::CbrSession cbrSession{};
    bool cbrStateful = false;
};

namespace {

void setError(Av1GpuEnc* enc, const std::string& msg) {
    if (enc != nullptr) enc->lastError = msg;
}

bool isPinned64(int w, int h) { return w == kKeyWidth && h == kKeyHeight; }

// P4-3 / P4-3 tail supported geometry surface for the generic keyframe walk:
// delegated to pipeline::keyframeGridGeometryValid, the same forced-tree walk
// the encoder uses (W/H multiples of 8, max(W,H) <= 4096; full 64x64 SB roots
// code PARTITION_NONE, partial SB roots split down to 16x16 leaves, and every
// reached 16x16 leaf must have both halves in frame).
bool genericGeometrySupported(int w, int h, std::string* reason) {
    return pipeline::keyframeGridGeometryValid(w, h, reason);
}

// P4-6: the StreamConfig shared by the legacy single-frame path (stillPicture
// = 1) and the multi-frame all-intra path (stillPicture = 0, one TU per
// KEY_FRAME with the SPS repeated on every KEY_FRAME like the reference
// packetizer).
bitstream::StreamConfig makeStreamConfig(const Av1GpuEnc* enc, int monochrome, int stillPicture) {
    bitstream::StreamConfig sc{};
    sc.width = enc->cfg.width;
    sc.height = enc->cfg.height;
    sc.maxWidth = enc->cfg.max_width > 0 ? enc->cfg.max_width : enc->cfg.width;
    sc.maxHeight = enc->cfg.max_height > 0 ? enc->cfg.max_height : enc->cfg.height;
    sc.stillPicture = stillPicture;
    sc.monochrome = monochrome ? 1 : 0;
    sc.frameRate = (double)enc->cfg.fps_num / (double)enc->cfg.fps_den;
    sc.level = enc->cfg.level;
    // P4-10: 10-bit keyframes ride the same generic stream writer (MAIN
    // profile, 4:2:0 only); 8-bit stays profile 0. Checkpoint 1: 8-bit 4:4:4
    // keyframes use HIGH profile with subsampling 0/0; 8-bit 4:2:2 lossless
    // keyframes use PROFESSIONAL profile with subsampling 1/0.
    sc.encoderBitDepth = enc->cfg.bit_depth;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    sc.chroma444 = chroma444 ? 1 : 0;
    sc.chroma422 = chroma422 ? 1 : 0;
    // 8/10-bit 4:4:4 uses HIGH profile; every 12-bit format and every 4:2:2
    // use PROFESSIONAL profile (the only profile admitting 12-bit).
    sc.profile = (enc->cfg.bit_depth == 12)
                     ? 2
                     : (chroma444 ? 1 : (chroma422 ? 2 : 0));
    // P4-4: uniform tile config carried through StreamConfig (0/0 = single
    // tile, every pre-P4-4 session byte-identical).
    sc.tileColsLog2 = enc->cfg.tile_cols_log2;
    sc.tileRowsLog2 = enc->cfg.tile_rows_log2;
    // P5 CDEF-1b: the SPS enable_cdef gate (the frame header carries the cdef
    // params only when it is 1). 0 keeps every pre-CDEF stream byte-identical.
    sc.cdefLevel = enc->cfg.cdef ? 1 : 0;
    // CDEF-4d R4b-2: the SPS enable_restoration gate (the frame header carries
    // the per-plane restoration mode only when it is 1). 0 keeps every
    // pre-restoration stream byte-identical.
    sc.enableRestoration = enc->cfg.restoration ? 1 : 0;
    return sc;
}

// Low-delay P full-RD lambda for the supported 8-bit IPPP configuration:
// updateLambda for a temporal-layer-0 inter frame (the update type factor is
// 150; at q100 this is 33,847, the committed F1 value).
static std::uint32_t lowDelayPFullLambda(int qindex) {
    const int q = qindex < 0 ? 0 : (qindex > 255 ? 255 : qindex);
    l15_rc::PcsCarrier pcs{};
    pcs.frameType = l15_rc::kInterFrame;
    pcs.updateType = l15_rc::kSvtAv1LfUpdate;
    pcs.temporalLayerIndex = 0;
    pcs.hierarchicalLevels = 0;
    pcs.baseQIdx = static_cast<std::uint8_t>(q);
    pcs.deltaQPresent = false;
    pcs.r0DeltaQpMd = false;
    return l15_rc::computeRdMult(pcs, static_cast<std::uint8_t>(q),
                                  static_cast<std::uint8_t>(q), l15_rc::kEbEightBit,
                                  false, false);
}

// P4-6 F0: append one all-intra KEY_FRAME temporal unit (TD + SPS + OBU_FRAME)
// to the session packet queue. The RPS state for the all-intra sequence comes
// from pipeline::pd::generateRpsInfo (refresh_frame_mask 0xFF, primary_ref
// PRIMARY_REF_NONE) and feeds the l8 FrameConfig. Every KEY_FRAME resets the
// CDFs, so the walk runs with a fresh default EcFrameContext per frame.
bool emitAllIntraFrame(Av1GpuEnc* enc, int monochrome,
                       const std::vector<std::vector<std::uint8_t>>& tiles, int64_t pts,
                       int txModeSelect = 0) {
    pipeline::pd::PdCtx pdCtx{};
    pipeline::pd::initPdContextDefaults(&pdCtx);
    pipeline::pd::RpsPcs pcs{};
    pcs.allintra = 1;
    pcs.slice_type = pipeline::pd::kISlice;
    pcs.frame_type = pipeline::pd::kKeyFrame;
    pcs.picture_number = static_cast<std::uint64_t>(enc->framesSent);
    pcs.temporal_layer_index = 2;
    pcs.hierarchical_levels = 3;
    pcs.pred_structure = pipeline::pd::kPredAllIntra;
    pipeline::pd::SframeEnc sframeEnc{};
    pipeline::pd::generateRpsInfo(pcs, pdCtx, sframeEnc, 0, 0);
    pipeline::pd::RpsHeaderState hs{};
    pipeline::pd::rpsHeaderState(pcs, &hs);
    bitstream::StreamConfig sc = makeStreamConfig(enc, monochrome, 0);
    bitstream::FrameConfig frame{};
    frame.frameType = 0;  // KEY_FRAME
    frame.baseQIdx = enc->effQ;  // P4-12b: the RC-picked qindex when bitrate is on
    frame.txModeSelect = txModeSelect;  // P3-9a: 8-bit generic keyframe grid
    frame.refreshFrameMask = hs.refresh_frame_mask;
    if (enc->deblocked) {
        frame.loopFilterLevel[0] = enc->deblockLevels[0];
        frame.loopFilterLevel[1] = enc->deblockLevels[1];
        frame.loopFilterLevelU = enc->deblockLevels[2];
        frame.loopFilterLevelV = enc->deblockLevels[3];
    }
    if (enc->cdefApplied) {
        frame.cdefDamping = enc->cdefDamping;
        frame.cdefBits = 0;
        frame.nbCdefStrengths = 1;
        frame.cdefYStrength[0] = enc->cdefStrength[0];
        frame.cdefUVStrength[0] = enc->cdefStrength[1];
    }
    if (enc->restorationApplied) {
        for (int p = 0; p < 3; ++p) {
            frame.restorationType[p] = enc->restorationType[p];
            frame.restorationUnitSize[p] = enc->restorationUnitSize[p];
        }
    }
    const int tileCount = static_cast<int>(tiles.size());
    std::vector<const std::uint8_t*> tilePtrs((std::size_t)tileCount);
    std::vector<std::uint32_t> tileSizes((std::size_t)tileCount);
    std::size_t total = 0;
    for (int t = 0; t < tileCount; ++t) {
        tilePtrs[(std::size_t)t] = tiles[(std::size_t)t].data();
        tileSizes[(std::size_t)t] = static_cast<std::uint32_t>(tiles[(std::size_t)t].size());
        total += tileSizes[(std::size_t)t];
    }
    std::vector<std::uint8_t> out(total + 1024, 0);
    std::uint32_t n = 0;
    if (tileCount == 1) {
        n = bitstream::assembleFrameTu(out.data(), sc, frame, tilePtrs[0], tileSizes[0]);
    } else {
        n = bitstream::assembleFrameTilesTu(out.data(), sc, frame, tilePtrs.data(),
                                            tileSizes.data(), tileCount);
    }
    if (n == 0) return false;
    out.resize(n);
    enc->pending.push_back({std::move(out), pts});
    return true;
}

// P4-6 F1: encode one low-delay P frame (gop_size > 1) through the l19
// carried-CDF chain (keyframe on every gop boundary, P frames otherwise) and
// queue its temporal unit. The session config is validated at create to the
// F1 surface (64x64-grid low-delay P; 8/10/12-bit 4:2:0, mono, 4:4:4 and
// 4:2:2; qp 0..255; positive fps, level/max dims threaded); the recon update
// is the frame's decode-
// side reconstruction (most recent frame until the next send).
bool emitLowDelayFrame(Av1GpuEnc* enc, const std::uint8_t* y, const std::uint8_t* u,
                       const std::uint8_t* v, int ys, int us, int vs, int64_t pts) {
    if (enc->lowDelay == nullptr) return false;
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const int cw = chroma444 ? W : W / 2;
    const int ch = (chroma444 || chroma422) ? H : H / 2;
    pixels::Plane srcY(W, H, 8), srcU(cw, ch, 8), srcV(cw, ch, 8);
    pixels::Plane recY(W, H, 8), recU(cw, ch, 8), recV(cw, ch, 8);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col)
            srcY.at(col, row) = y[row * ys + col];
    for (int row = 0; row < ch; ++row)
        for (int col = 0; col < cw; ++col) {
            if (u != nullptr && v != nullptr) {
                srcU.at(col, row) = u[row * us + col];
                srcV.at(col, row) = v[row * vs + col];
            }
        }
    std::vector<std::uint8_t> out;
    out.resize((std::size_t)W * H * 16u + (1u << 20));
    l19_encoder::F1FrameDecision dec{};
    // P4-12c F1-2: per-frame one-pass CBR rate control. Rate control off
    // (bitrate == 0) keeps the committed q100 / full_lambda_md[0] = 33847 path
    // (the lowDelayPEncodeFrame defaults), byte-identical to every pre-F1-2
    // session. On: the frame-0 keyframe pick seeds rcLastQIdx; each P frame
    // picks over the previous frame's qindex (refBaseQIdx) and assigns its MD
    // lambda, both threaded into the l19 encode.
    std::uint8_t frameQIdx = static_cast<std::uint8_t>(enc->cfg.qp);
    std::uint32_t frameLambda = lowDelayPFullLambda(enc->cfg.qp);
    const double fps = (double)enc->cfg.fps_num / (double)enc->cfg.fps_den;
    if (enc->cfg.bitrate != 0) {
        const int frameNumber = enc->framesSent;
        const bool keyframe =
            (frameNumber % static_cast<int>(enc->cfg.gop_size)) == 0;
        if (enc->cbrStateful) {
            // P4-12h: the carried session. The keyframe pick runs over the
            // stream state (frames_since_key, buffer level); P-frame targets
            // read the carried buffer level, which cbrSessionPostEncode below
            // updates with the frame's actual coded bits after each emit.
            if (keyframe) {
                frameQIdx = static_cast<std::uint8_t>(
                    l15_rc::cbrSessionPickKeyframe(enc->cbrSession, frameNumber));
            } else {
                std::uint32_t pickedLambda = 0;
                frameQIdx = static_cast<std::uint8_t>(l15_rc::cbrSessionPickPframe(
                    enc->cbrSession, frameNumber, enc->rcLastQIdx, pickedLambda));
                frameLambda = (enc->cfg.bit_depth >= 10) ? lowDelayPFullLambda(frameQIdx)
                                                         : pickedLambda;
            }
        } else if (keyframe) {
            frameQIdx = static_cast<std::uint8_t>(l15_rc::pickKeyframeQindexCbr(
                enc->cfg.bitrate, enc->cfg.width, enc->cfg.height, enc->cfg.bit_depth, fps,
                frameNumber, enc->rcMinQpAllowed, enc->rcMaxQpAllowed, enc->rcUnderShootPct,
                enc->rcOverShootPct, enc->rcMaxIntraBitratePct, enc->rcMaxInterBitratePct));
        } else {
            std::uint32_t pickedLambda = 0;
            frameQIdx = static_cast<std::uint8_t>(l15_rc::pickPframeQindexAndLambdaCbr(
                enc->cfg.bitrate, enc->cfg.width, enc->cfg.height, enc->cfg.bit_depth, fps,
                frameNumber, enc->rcLastQIdx, pickedLambda, enc->rcMinQpAllowed,
                enc->rcMaxQpAllowed, enc->rcUnderShootPct, enc->rcOverShootPct,
                enc->rcMaxIntraBitratePct, enc->rcMaxInterBitratePct));
            // P4-12g: the 8-bit low-delay P path consumes the pick's MD lambda.
            // The HBD path runs an 8-bit-downshifted proxy decision with
            // in.fullLambda and a qindex-derived HBD re-rank lambda, exactly
            // like the fixed-qp path (lowDelayPFullLambda(frameQIdx)), so the
            // HBD CBR stream is the fixed-qp stream at the picked qindex.
            frameLambda = (enc->cfg.bit_depth >= 10) ? lowDelayPFullLambda(frameQIdx)
                                                     : pickedLambda;
        }
        enc->rcLastQIdx = frameQIdx;
    }
    if (enc->cfg.bit_depth >= 10) {
        const bool mono = enc->cfg.chroma == AV1_GPU_CHROMA_MONO;
        std::vector<std::uint16_t> srcY16((std::size_t)W * H);
        std::vector<std::uint16_t> srcU16((std::size_t)cw * ch);
        std::vector<std::uint16_t> srcV16((std::size_t)cw * ch);
        for (int row = 0; row < H; ++row)
            for (int col = 0; col < W; ++col) {
                const std::size_t off = (std::size_t)row * ys + (std::size_t)col * 2;
                srcY16[(std::size_t)row * W + col] =
                    (std::uint16_t)(y[off] | ((std::uint16_t)y[off + 1] << 8));
            }
        if (!mono) {
            for (int row = 0; row < ch; ++row)
                for (int col = 0; col < cw; ++col) {
                    const std::size_t offU = (std::size_t)row * us + (std::size_t)col * 2;
                    const std::size_t offV = (std::size_t)row * vs + (std::size_t)col * 2;
                    srcU16[(std::size_t)row * cw + col] =
                        (std::uint16_t)(u[offU] | ((std::uint16_t)u[offU + 1] << 8));
                    srcV16[(std::size_t)row * cw + col] =
                        (std::uint16_t)(v[offV] | ((std::uint16_t)v[offV + 1] << 8));
                }
        }
        std::vector<std::uint16_t> recY16((std::size_t)W * H, 0);
        std::vector<std::uint16_t> recU16((std::size_t)cw * ch, 0);
        std::vector<std::uint16_t> recV16((std::size_t)cw * ch, 0);
        const std::uint32_t n10 = l19_encoder::lowDelayPEncodeFrame10(
            enc->lowDelay, srcY16.data(), mono ?
nullptr : srcU16.data(),
            mono ?
nullptr : srcV16.data(), out.data(), static_cast<std::uint32_t>(out.size()),
            recY16.data(), mono ?
nullptr : recU16.data(), mono ?
nullptr : recV16.data(), &dec,
            frameQIdx, frameLambda, fps,
            enc->cfg.max_width > 0 ?
enc->cfg.max_width : enc->cfg.width,
            enc->cfg.max_height > 0 ?
enc->cfg.max_height : enc->cfg.height, enc->cfg.level);
        if (n10 == 0 || n10 > out.size()) return false;
        out.resize(n10);
        if (enc->cbrStateful) {
            const int frameNumber = enc->framesSent;
            const bool keyframe = (frameNumber % static_cast<int>(enc->cfg.gop_size)) == 0;
            l15_rc::cbrSessionPostEncode(enc->cbrSession, keyframe ? 0 : 1, frameQIdx,
                                         static_cast<int>(out.size() * 8u));
        }
        enc->reconY16 = std::move(recY16);
        enc->reconU16 = std::move(recU16);
        enc->reconV16 = std::move(recV16);
        enc->pending.push_back({std::move(out), pts});
        return true;
    }
    const std::uint32_t n = l19_encoder::lowDelayPEncodeFrame(
        enc->lowDelay, srcY, srcU, srcV, out.data(), static_cast<std::uint32_t>(out.size()),
        &recY, &recU, &recV, &dec, frameQIdx, frameLambda, fps,
        enc->cfg.max_width > 0 ? enc->cfg.max_width : enc->cfg.width,
        enc->cfg.max_height > 0 ? enc->cfg.max_height : enc->cfg.height, enc->cfg.level);
    if (n == 0 || n > out.size()) return false;
    out.resize(n);
    if (enc->cbrStateful) {
        const int frameNumber = enc->framesSent;
        const bool keyframe = (frameNumber % static_cast<int>(enc->cfg.gop_size)) == 0;
        l15_rc::cbrSessionPostEncode(enc->cbrSession, keyframe ? 0 : 1, frameQIdx,
                                     static_cast<int>(out.size() * 8u));
    }
    enc->reconY.resize(static_cast<std::size_t>(W) * H);
    enc->reconU.resize(static_cast<std::size_t>(cw) * ch);
    enc->reconV.resize(static_cast<std::size_t>(cw) * ch);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col)
            enc->reconY[(std::size_t)row * W + col] = recY.at(col, row);
    for (int row = 0; row < ch; ++row)
        for (int col = 0; col < cw; ++col) {
            enc->reconU[(std::size_t)row * cw + col] = recU.at(col, row);
            enc->reconV[(std::size_t)row * cw + col] = recV.at(col, row);
        }
    enc->pending.push_back({std::move(out), pts});
    return true;
}

// P5-3b: deblock the encoder's recon in place, in a zero-bordered scratch
// (the reference recon buffer is EB_CALLOC_ALIGNED_ARRAY, so its borders are
// zero at deblock time; the scratch absorbs the edge-tap reads past the
// frame) and copy the filtered frame region back into enc->reconY/U/V. The
// picked {Y0, Y1, U, V} levels are recorded for the assemblers to route to
// the frame header. Called by the pinned 64x64 and the generic grid walks.
// P3-9b: leafTxDepth/leafTxCount carry the keyframe grid walk's chosen luma
// tx depth per leaf so the deblock walk sees the selected transform depth
// (nullptr for the pinned 64x64 path and other fixed-depth callers).
static bool deblockEncRecon(Av1GpuEnc* enc, const int* leafTxDepth = nullptr,
                            int leafTxCount = 0) {
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const int cw = chroma444 ? W : W / 2;
    const int ch = (chroma444 || chroma422) ? H : H / 2;
    const bool monochrome = enc->cfg.chroma == AV1_GPU_CHROMA_MONO;
    constexpr int kBorder = 16;
    const int yStrideS = W + 2 * kBorder;
    const int cStrideS = cw + 2 * kBorder;
    std::vector<std::uint8_t> sY((std::size_t)(H + 2 * kBorder) * yStrideS, 0);
    std::vector<std::uint8_t> sU((std::size_t)(ch + 2 * kBorder) * cStrideS, 0);
    std::vector<std::uint8_t> sV((std::size_t)(ch + 2 * kBorder) * cStrideS, 0);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col)
            sY[(std::size_t)(row + kBorder) * yStrideS + col + kBorder] =
                enc->reconY[(std::size_t)row * W + col];
    if (!monochrome) {
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                sU[(std::size_t)(row + kBorder) * cStrideS + col + kBorder] =
                    enc->reconU[(std::size_t)row * cw + col];
                sV[(std::size_t)(row + kBorder) * cStrideS + col + kBorder] =
                    enc->reconV[(std::size_t)row * cw + col];
            }
    }
    std::int32_t levels[4] = {0, 0, 0, 0};
    if (!pipeline::applyDeblockToRecon8(
            sY.data() + (std::size_t)kBorder * yStrideS + kBorder,
            sU.data() + (std::size_t)kBorder * cStrideS + kBorder,
            sV.data() + (std::size_t)kBorder * cStrideS + kBorder, W, H, yStrideS, cStrideS,
        enc->cfg.qp, levels, nullptr, nullptr, 0, 0, chroma444 ? 1 : 0,
        chroma422 ? 1 : 0, leafTxDepth, leafTxCount))
        return false;
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col)
            enc->reconY[(std::size_t)row * W + col] =
                sY[(std::size_t)(row + kBorder) * yStrideS + col + kBorder];
    if (!monochrome) {
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                enc->reconU[(std::size_t)row * cw + col] =
                    sU[(std::size_t)(row + kBorder) * cStrideS + col + kBorder];
                enc->reconV[(std::size_t)row * cw + col] =
                    sV[(std::size_t)(row + kBorder) * cStrideS + col + kBorder];
            }
    }
    for (int i = 0; i < 4; ++i) enc->deblockLevels[i] = levels[i];
    enc->deblocked = true;
    return true;
}

// P5 CDEF-1b: apply CDEF to the session recon (4:2:0 8-bit, tight stride =
// width from the walk). The strength pick uses the effective base_q_idx
// (effQ); the picked (y, uv) pair is stored for the frame header
// (encodeCdef). applyCdefToRecon8 handles the CDEF halo padding internally.
// Runs AFTER deblock (the reference order: deblock -> CDEF -> restoration),
// so CDEF sees the deblocked recon.
static bool cdefApplyEnc(Av1GpuEnc* enc) {
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const bool monochrome = enc->cfg.chroma == AV1_GPU_CHROMA_MONO;
    std::int32_t strength[2] = {0, 0};
    std::uint8_t* cdefU = nullptr;
    std::uint8_t* cdefV = nullptr;
    if (!monochrome) {
        cdefU = enc->reconU.data();
        cdefV = enc->reconV.data();
    }
    if (!pipeline::applyCdefToRecon8(enc->reconY.data(), cdefU, cdefV, W, H, W,
                                     chroma444 ? W : W / 2, enc->effQ, strength, monochrome,
                                     chroma444, chroma422))
        return false;
    enc->cdefStrength[0] = strength[0];
    enc->cdefStrength[1] = strength[1];
    enc->cdefDamping = pipeline::cdefDampingForQp(enc->effQ);
    enc->cdefApplied = true;
    return true;
}

bool encodeKeyframeTile420(Av1GpuEnc* enc, const std::uint8_t* y, const std::uint8_t* u,
                           const std::uint8_t* v, int ys, int us, int vs,
                           std::vector<std::uint8_t>* tileOut) {
    pixels::Plane srcY(kKeyWidth, kKeyHeight, 8), srcU(kKeyWidth / 2, kKeyHeight / 2, 8),
        srcV(kKeyWidth / 2, kKeyHeight / 2, 8);
    pixels::Plane recY(kKeyWidth, kKeyHeight, 8), recU(kKeyWidth / 2, kKeyHeight / 2, 8),
        recV(kKeyWidth / 2, kKeyHeight / 2, 8);
    for (int row = 0; row < kKeyHeight; ++row)
        for (int col = 0; col < kKeyWidth; ++col)
            srcY.at(col, row) = y[row * ys + col];
    for (int row = 0; row < kKeyHeight / 2; ++row)
        for (int col = 0; col < kKeyWidth / 2; ++col) {
            srcU.at(col, row) = u[row * us + col];
            srcV.at(col, row) = v[row * vs + col];
        }
    std::vector<std::int32_t> coeffsY(4096, 0), coeffsU(1024, 0), coeffsV(1024, 0);
    std::uint8_t modesY[1] = {0}, modesU[1] = {0}, modesV[1] = {0};
    std::uint16_t eobsY[1] = {0}, eobsU[1] = {0}, eobsV[1] = {0};
    std::vector<std::uint8_t> tile(1 << 16, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNa naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = tile.data();
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, recY, recU, recV, coeffsY.data(),
                                 coeffsU.data(), coeffsV.data(), modesY, modesU, modesV, eobsY,
                                 eobsU, eobsV, enc->effQ, 64, &w, &fc, &naY, &naU, &naV);
    if (w.pos == 0 || w.pos > tile.size()) return false;
    tile.resize((std::size_t)w.pos);
    *tileOut = std::move(tile);
    enc->reconY.resize((std::size_t)kKeyWidth * kKeyHeight);
    enc->reconU.resize((std::size_t)(kKeyWidth / 2) * (kKeyHeight / 2));
    enc->reconV.resize((std::size_t)(kKeyWidth / 2) * (kKeyHeight / 2));
    for (int row = 0; row < kKeyHeight; ++row)
        for (int col = 0; col < kKeyWidth; ++col)
            enc->reconY[(std::size_t)row * kKeyWidth + col] = recY.at(col, row);
    for (int row = 0; row < kKeyHeight / 2; ++row)
        for (int col = 0; col < kKeyWidth / 2; ++col) {
            enc->reconU[(std::size_t)row * (kKeyWidth / 2) + col] = recU.at(col, row);
            enc->reconV[(std::size_t)row * (kKeyWidth / 2) + col] = recV.at(col, row);
        }
    // P5-3b: deblock the pinned 64x64 recon when requested.
    if (enc->cfg.deblock && !deblockEncRecon(enc)) return false;
    if (enc->cfg.cdef && !cdefApplyEnc(enc)) return false;
    return true;
}

bool encodeKeyframeTileMono(Av1GpuEnc* enc, const std::uint8_t* y, int ys,
                            std::vector<std::uint8_t>* tileOut) {
    pixels::Plane srcY(kKeyWidth, kKeyHeight, 8), recY(kKeyWidth, kKeyHeight, 8);
    for (int row = 0; row < kKeyHeight; ++row)
        for (int col = 0; col < kKeyWidth; ++col)
            srcY.at(col, row) = y[row * ys + col];
    std::vector<std::int32_t> coeffs(4096, 0);
    std::uint8_t modes[1] = {0};
    std::vector<std::uint8_t> tile(1 << 16, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNa na;
    std::memset(&na, 0xFF, sizeof(na));
    w.ec.buf = tile.data();
    pipeline::encodeFrameAuto64x64QEx(srcY, recY, coeffs.data(), modes, enc->effQ,
                                      enc->cfg.use_gpu_64x64 != 0, &w, &fc, &na);
    if (w.pos == 0 || w.pos > tile.size()) return false;
    tile.resize((std::size_t)w.pos);
    *tileOut = std::move(tile);
    enc->reconY.resize((std::size_t)kKeyWidth * kKeyHeight);
    for (int row = 0; row < kKeyHeight; ++row)
        for (int col = 0; col < kKeyWidth; ++col)
            enc->reconY[(std::size_t)row * kKeyWidth + col] = recY.at(col, row);
    return true;
}

// P4-3: the generic keyframe SB-grid walk behind the same session (all
// geometries other than the pinned 64x64 decision walk; 4:2:0 or mono).
bool encodeKeyframeTileGrid(Av1GpuEnc* enc, const std::uint8_t* y, const std::uint8_t* u,
                            const std::uint8_t* v, int ys, int us, int vs, int monochrome,
                            std::vector<std::uint8_t>* tileOut) {
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const int cw = chroma444 ? W : W / 2;
    const int ch = (chroma444 || chroma422) ? H : H / 2;
    const int leafCount = pipeline::keyframeGridLeafCount(W, H);
    if (leafCount <= 0) return false;
    pixels::Plane srcY(W, H, 8), recY(W, H, 8);
    pixels::Plane srcU(cw, ch, 8), srcV(cw, ch, 8), recU(cw, ch, 8), recV(cw, ch, 8);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col) srcY.at(col, row) = y[row * ys + col];
    if (!monochrome) {
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                srcU.at(col, row) = u[row * us + col];
                srcV.at(col, row) = v[row * vs + col];
            }
    }
    // P3-9b: luma coeff storage is 4096 int32 per leaf (depth 0 compacted 1024;
    // depth 1 four 1024-slot TX_32X32 TUs; depth 2 sixteen 256-slot TX_16X16 TUs).
    std::vector<std::int32_t> coeffsY((std::size_t)leafCount * 4096, 0);
    const std::size_t chromaCoeffs =
        (std::size_t)leafCount * 1024 * (chroma444 ? 4u : (chroma422 ? 2u : 1u));
    std::vector<std::int32_t> coeffsU(chromaCoeffs, 0);
    std::vector<std::int32_t> coeffsV(chromaCoeffs, 0);
    std::vector<std::uint16_t> eobsY(leafCount, 0), eobsU(leafCount, 0), eobsV(leafCount, 0);
    // P3-9b: per-leaf chosen luma tx depth (leaf order) for the deblock walk.
    std::vector<int> leafTxDepth(leafCount, 0);
    // Generous tile buffer (the walk is residual-coded at qindex; W*H*8 + 64K
    // covers the worst measured cell by a wide margin; odEcStopEncode + w.pos
    // bounds the real size).
    std::vector<std::uint8_t> tile((std::size_t)W * H * 8 + 65536, 0);
    const int lossless = enc->cfg.qp == 0 ? 1 : 0;

    // CDEF-4d R4b-2: the two-pass loop-restoration orchestration for the 8-bit
    // path (lossless frames accept the flag and bypass the filters; mono uses
    // the drive's monochrome mode; 4:4:4/4:2:2 and multi-tile grids run
    // through the generic keyframe grid walks; 10/12-bit grids run through
    // encodeKeyframeTileGrid10/encodeKeyframeTilesGrid10).
    // Pass 1 builds the recon with no emission; deblock + CDEF run on it (the
    // reference order deblock -> CDEF -> restoration); the restoration search +
    // apply runs over tight-stride copies of the filtered recon and the source;
    // pass 2 re-runs the walk with the KeyframeRestorationState threaded in so
    // the restoration coefficients are emitted. The final recon is the
    // restoration-FILTERED recon (the decoder applies the same filter to its
    // decode of the unfiltered recon, so encoder recon == decoder recon).
    if (!lossless && enc->cfg.restoration) {
        // Pass 1: build the recon, no emission (a scratch writer is unused).
        {
            std::vector<std::uint8_t> scratch((std::size_t)W * H * 8 + 65536, 0);
            entropy::AomWriter w1{};
            w1.ec.buf = scratch.data();
            entropy::EcFrameContext fc{};
            entropy::DcSignLevelCoeffNaWide naY, naU, naV;
            std::memset(&naY, 0xFF, sizeof(naY));
            std::memset(&naU, 0xFF, sizeof(naU));
            std::memset(&naV, 0xFF, sizeof(naV));
            pipeline::encodeFrameKeyframeGridQ(srcY, srcU, srcV, recY, recU, recV, coeffsY.data(),
                                               coeffsU.data(), coeffsV.data(), eobsY.data(), eobsU.data(),
                                               eobsV.data(), enc->effQ, &w1, &fc, &naY, &naU, &naV,
                                               monochrome, lossless, nullptr, chroma444 ? 1 : 0,
                                               chroma422 ? 1 : 0, 1, 1, nullptr, leafTxDepth.data());
        }
        // The recon into the session buffers, then deblock + CDEF (reference
        // order), exactly as the baseline path does.
        enc->reconY.resize((std::size_t)W * H);
        for (int row = 0; row < H; ++row)
            for (int col = 0; col < W; ++col)
                enc->reconY[(std::size_t)row * W + col] = recY.at(col, row);
        enc->reconU.resize((std::size_t)cw * ch);
        enc->reconV.resize((std::size_t)cw * ch);
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                enc->reconU[(std::size_t)row * cw + col] = recU.at(col, row);
                enc->reconV[(std::size_t)row * cw + col] = recV.at(col, row);
            }
        if (enc->cfg.deblock && !deblockEncRecon(enc, leafTxDepth.data(), leafCount)) return false;
        // Snapshot the deblocked recon (before CDEF) so the restoration drive
        // can save internal boundaries from the deblocked context, matching
        // the reference (dlf_process.c:134 saves BEFORE cdef_process.c runs).
        std::vector<std::uint8_t> preFilteredY, preFilteredU, preFilteredV;
        if (enc->cfg.cdef) {
            preFilteredY.resize((std::size_t)W * H);
            preFilteredU.resize((std::size_t)cw * ch);
            preFilteredV.resize((std::size_t)cw * ch);
            for (int row = 0; row < H; ++row)
                for (int col = 0; col < W; ++col)
                    preFilteredY[(std::size_t)row * W + col] = enc->reconY[(std::size_t)row * W + col];
            for (int row = 0; row < ch; ++row)
                for (int col = 0; col < cw; ++col) {
                    preFilteredU[(std::size_t)row * cw + col] = enc->reconU[(std::size_t)row * cw + col];
                    preFilteredV[(std::size_t)row * cw + col] = enc->reconV[(std::size_t)row * cw + col];
                }
        }
        if (enc->cfg.cdef && !cdefApplyEnc(enc)) return false;
        // Tight-stride copies of the (deblock/CDEF'd) recon + the source for
        // the restoration drive.
        std::vector<std::uint8_t> recBuf((std::size_t)W * H);
        std::vector<std::uint8_t> recUBuf((std::size_t)cw * ch);
        std::vector<std::uint8_t> recVBuf((std::size_t)cw * ch);
        std::vector<std::uint8_t> srcBuf((std::size_t)W * H);
        std::vector<std::uint8_t> srcUBuf((std::size_t)cw * ch);
        std::vector<std::uint8_t> srcVBuf((std::size_t)cw * ch);
        for (int row = 0; row < H; ++row)
            for (int col = 0; col < W; ++col) {
                recBuf[(std::size_t)row * W + col] = enc->reconY[(std::size_t)row * W + col];
                srcBuf[(std::size_t)row * W + col] = srcY.at(col, row);
            }
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                recUBuf[(std::size_t)row * cw + col] = enc->reconU[(std::size_t)row * cw + col];
                recVBuf[(std::size_t)row * cw + col] = enc->reconV[(std::size_t)row * cw + col];
                srcUBuf[(std::size_t)row * cw + col] = srcU.at(col, row);
                srcVBuf[(std::size_t)row * cw + col] = srcV.at(col, row);
            }
        // The restoration search + apply (recBuf is filtered in-place).
        l10_filters::restoration_pick::RestSegPcs pcs{};
        std::int32_t restype[3] = {0, 0, 0};
        l10_filters::restoration::RestorationInfo rsi[3]{};
    const int restUnits = ((W + 63) / 64) * ((H + 63) / 64);
        std::vector<l10_filters::restoration::RestorationUnitInfo> srcUnitInfo(
            (std::size_t)3 * restUnits);
        if (!l10_filters::restoration_pick::restorationDriveFrame(
                recBuf.data(), recUBuf.data(), recVBuf.data(), srcBuf.data(), srcUBuf.data(),
                srcVBuf.data(), W, cw, cw, W, H, &pcs, restype, rsi, srcUnitInfo.data(),
        enc->cfg.cdef ? preFilteredY.data() : nullptr,
        enc->cfg.cdef ? preFilteredU.data() : nullptr,
        enc->cfg.cdef ? preFilteredV.data() : nullptr, monochrome, chroma444 ? 1 : 0,
        chroma422 ? 1 : 0))
            return false;
    // The emission state. The SaverCm is the frame-geometry carrier the
    // emission reads (the drive's internal RestCm is not exported); 8-bit,
    // no superres, matching the drive's subsampling flags.
        l10_filters::restoration::SaverCm cm{};
        cm.frameWidth = static_cast<std::uint16_t>(W);
        cm.frameHeight = static_cast<std::uint16_t>(H);
        cm.superresUpscaledWidth = static_cast<std::uint16_t>(W);
        cm.superresDenominator = 0;
    cm.subsamplingX = chroma444 ? 0 : 1;
    cm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
        cm.bitDepth = 8;
        cm.useHighbd = 0;
        std::vector<entropy::RestorationUnitInfo> dstUnitInfo[3];
        const entropy::RestorationUnitInfo* unitInfoPtrs[3] = {nullptr, nullptr, nullptr};
        for (int p = 0; p < 3; ++p) {
            dstUnitInfo[p].resize((std::size_t)restUnits);
            for (int ui = 0; ui < restUnits; ++ui)
                dstUnitInfo[p][(std::size_t)ui] = pipeline::convertRestorationUnitInfo(
                    srcUnitInfo[(std::size_t)p * restUnits + ui]);
            if (rsi[p].frameRestorationType != l10_filters::restoration::RESTORE_NONE)
                unitInfoPtrs[p] = dstUnitInfo[p].data();
            else
                unitInfoPtrs[p] = nullptr;
        }
        entropy::RestorationRunningRefs refs{};
        // CDEF-4d R6: reset the running refs to the default filter (the
        // reference's svt_av1_reset_loop_restoration, entropy_coding.c:4014,
        // invoked at tile start). Without this the first restoration unit
        // re-centers against zero and the decoder reconstructs offset taps.
        entropy::resetLoopRestoration(&refs);
        pipeline::KeyframeRestorationState rst{};
        rst.cm = &cm;
        rst.rsi = rsi;
        rst.unit_info = unitInfoPtrs;
        rst.refs = &refs;
        rst.mi_size = &miSizeKeyframeGrid;
        // Record the per-plane type + unit size for the frame header.
        for (int p = 0; p < 3; ++p) {
            enc->restorationType[p] = restype[p];
            enc->restorationUnitSize[p] = rsi[p].restorationUnitSize;
        }
        enc->restorationApplied = true;
        // Pass 2: emit with the restoration state (fresh fc + na; KEY_FRAME
        // resets the CDFs).
        entropy::AomWriter w{};
        entropy::EcFrameContext fc{};
        entropy::DcSignLevelCoeffNaWide naY, naU, naV;
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        w.ec.buf = tile.data();
        pipeline::encodeFrameKeyframeGridQ(srcY, srcU, srcV, recY, recU, recV, coeffsY.data(),
                                           coeffsU.data(), coeffsV.data(), eobsY.data(), eobsU.data(),
                                           eobsV.data(), enc->effQ, &w, &fc, &naY, &naU, &naV,
                                           monochrome, lossless, &rst, chroma444 ? 1 : 0,
                                           chroma422 ? 1 : 0, 1, 1, nullptr, leafTxDepth.data());
        if (w.pos == 0 || w.pos > tile.size()) return false;
        tile.resize((std::size_t)w.pos);
        *tileOut = std::move(tile);
        // The final recon is the restoration-FILTERED recon (recBuf), not the
        // pass 2 walk's unfiltered recon.
        enc->reconY = recBuf;
        if (!monochrome) {
            enc->reconU = recUBuf;
            enc->reconV = recVBuf;
        }
        return true;
    }

    // Baseline single pass (no restoration).
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = tile.data();
    pipeline::encodeFrameKeyframeGridQ(srcY, srcU, srcV, recY, recU, recV, coeffsY.data(),
                                       coeffsU.data(), coeffsV.data(), eobsY.data(), eobsU.data(),
                                       eobsV.data(), enc->effQ, &w, &fc, &naY, &naU, &naV,
                                       monochrome, lossless, nullptr,
                                       chroma444 ? 1 : 0, chroma422 ? 1 : 0, 1, 1, nullptr, leafTxDepth.data());
    if (w.pos == 0 || w.pos > tile.size()) return false;
    tile.resize((std::size_t)w.pos);
    *tileOut = std::move(tile);
    enc->reconY.resize((std::size_t)W * H);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col)
            enc->reconY[(std::size_t)row * W + col] = recY.at(col, row);
    if (!monochrome) {
        enc->reconU.resize((std::size_t)cw * ch);
        enc->reconV.resize((std::size_t)cw * ch);
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                enc->reconU[(std::size_t)row * cw + col] = recU.at(col, row);
                enc->reconV[(std::size_t)row * cw + col] = recV.at(col, row);
            }
    }
    // P5-3b: deblock the generic-grid recon when requested (the uniform
    // 64x64 NONE-leaf grid holds for every multiple-of-64 geometry).
    if (!lossless && enc->cfg.deblock && !deblockEncRecon(enc, leafTxDepth.data(), leafCount)) return false;
    if (!lossless && enc->cfg.cdef && !cdefApplyEnc(enc)) return false;
    return true;
}

// P4-10a: 10-bit 4:2:0 keyframe walk. The C ABI carries 10-bit planes as
// yuv420p10le bytes (2 bytes/sample little-endian) with strides in bytes;
// this converts to planar uint16 samples, runs the l6 HBD walk and keeps the
// 16-bit reconstruction for recon()/CLI --recon (2 bytes/sample LE).
static bool keyframeDeblock10(Av1GpuEnc* enc, std::uint16_t* y, std::uint16_t* u,
                              std::uint16_t* v) {
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const int cw = chroma444 ? W : W / 2;
    const int ch = (chroma444 || chroma422) ? H : H / 2;
    const bool monochrome = enc->cfg.chroma == AV1_GPU_CHROMA_MONO;
    constexpr int kBorder = 16;
    const int yStrideS = W + 2 * kBorder;
    const int cStrideS = cw + 2 * kBorder;
    std::vector<std::uint16_t> sY((std::size_t)(H + 2 * kBorder) * yStrideS, 0);
    std::vector<std::uint16_t> sU((std::size_t)(ch + 2 * kBorder) * cStrideS, 0);
    std::vector<std::uint16_t> sV((std::size_t)(ch + 2 * kBorder) * cStrideS, 0);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col)
            sY[(std::size_t)(row + kBorder) * yStrideS + col + kBorder] =
                y[(std::size_t)row * W + col];
    if (!monochrome) {
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                sU[(std::size_t)(row + kBorder) * cStrideS + col + kBorder] =
                    u[(std::size_t)row * cw + col];
                sV[(std::size_t)(row + kBorder) * cStrideS + col + kBorder] =
                    v[(std::size_t)row * cw + col];
            }
    }
    std::int32_t levels[4] = {0, 0, 0, 0};
    if (!pipeline::applyDeblockToRecon10(
            sY.data() + (std::size_t)kBorder * yStrideS + kBorder,
            sU.data() + (std::size_t)kBorder * cStrideS + kBorder,
            sV.data() + (std::size_t)kBorder * cStrideS + kBorder, W, H, yStrideS,
        cStrideS, enc->cfg.qp, levels, nullptr, 0, 0, chroma444 ? 1 : 0,
        chroma422 ? 1 : 0, enc->cfg.bit_depth))
        return false;
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col)
            y[(std::size_t)row * W + col] =
                sY[(std::size_t)(row + kBorder) * yStrideS + col + kBorder];
    if (!monochrome) {
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                u[(std::size_t)row * cw + col] =
                    sU[(std::size_t)(row + kBorder) * cStrideS + col + kBorder];
                v[(std::size_t)row * cw + col] =
                    sV[(std::size_t)(row + kBorder) * cStrideS + col + kBorder];
            }
    }
    for (int i = 0; i < 4; ++i) enc->deblockLevels[i] = levels[i];
    enc->deblocked = true;
    return true;
}

static bool keyframeCdef10(Av1GpuEnc* enc, std::uint16_t* y, std::uint16_t* u,
                           std::uint16_t* v) {
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const bool monochrome = enc->cfg.chroma == AV1_GPU_CHROMA_MONO;
    std::uint16_t* cdefU = nullptr;
    std::uint16_t* cdefV = nullptr;
    if (!monochrome) {
        cdefU = u;
        cdefV = v;
    }
    std::int32_t strength[2] = {0, 0};
    if (!pipeline::applyCdefToRecon10(y, cdefU, cdefV, enc->cfg.width, enc->cfg.height,
                                      enc->cfg.width, chroma444 ? enc->cfg.width : enc->cfg.width / 2,
                                      enc->effQ, strength, monochrome, chroma444, chroma422,
                                      enc->cfg.bit_depth))
        return false;
    enc->cdefStrength[0] = strength[0];
    enc->cdefStrength[1] = strength[1];
    enc->cdefDamping = pipeline::cdefDampingForQp(enc->effQ);
    enc->cdefApplied = true;
    return true;
}

bool encodeKeyframeTileGrid10(Av1GpuEnc* enc, const std::uint8_t* y, const std::uint8_t* u,
                              const std::uint8_t* v, int ysB, int usB, int vsB,
                              std::vector<std::uint8_t>* tileOut) {
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const int cw = chroma444 ? W : W / 2;
    const int ch = (chroma444 || chroma422) ? H : H / 2;
    auto load10 = [](const std::uint8_t* p, int strideBytes, int w, int h,
                     std::vector<std::uint16_t>* out) {
        out->resize((std::size_t)w * h);
        for (int r = 0; r < h; ++r) {
            for (int c = 0; c < w; ++c) {
                const std::size_t off = (std::size_t)r * strideBytes + (std::size_t)c * 2;
                (*out)[(std::size_t)r * w + c] =
                    (std::uint16_t)((std::uint16_t)p[off] | ((std::uint16_t)p[off + 1] << 8));
            }
        }
    };
    const bool monochrome = enc->cfg.chroma == AV1_GPU_CHROMA_MONO;
    std::vector<std::uint16_t> srcY, srcU, srcV, recY, recU, recV;
    load10(y, ysB, W, H, &srcY);
    if (!monochrome) {
        load10(u, usB, cw, ch, &srcU);
        load10(v, vsB, cw, ch, &srcV);
    }
    recY.assign((std::size_t)W * H, 0);
    recU.assign((std::size_t)cw * ch, 0);
    recV.assign((std::size_t)cw * ch, 0);
    const std::size_t tileCap = (std::size_t)W * H * 8 + 65536;
    std::vector<std::uint8_t> tile(tileCap, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = tile.data();
    pipeline::encodeFrameKeyframeGridHbd10Q(
        srcY.data(), recY.data(), monochrome ?
nullptr : srcU.data(),
        monochrome ?
nullptr : srcV.data(), monochrome ?
nullptr : recU.data(),
        monochrome ?
nullptr : recV.data(), W, H, enc->effQ, &w, &fc, &naY, &naU, &naV,
        monochrome ?
1 : 0, nullptr, chroma444 ? 1 : 0, chroma422 ? 1 : 0, enc->cfg.bit_depth);
    std::vector<std::uint16_t> preFilteredY, preFilteredU, preFilteredV;
    const bool lossless10 = enc->effQ == 0;
    if (!lossless10 && enc->cfg.deblock &&
        !keyframeDeblock10(enc, recY.data(), recU.data(), recV.data()))
        return false;
    if (!lossless10 && enc->cfg.cdef) {
        if (enc->cfg.restoration) {
            preFilteredY = recY;
            preFilteredU = recU;
            preFilteredV = recV;
        }
        if (!keyframeCdef10(enc, recY.data(), recU.data(), recV.data())) return false;
    }
    if (!lossless10 && enc->cfg.restoration) {
    const int restUnits = ((W + 63) / 64) * ((H + 63) / 64);
        l10_filters::restoration_pick::RestSegPcs restPc{};
        std::int32_t restype[3] = {0, 0, 0};
        l10_filters::restoration::RestorationInfo rsi[3]{};
        std::vector<l10_filters::restoration::RestorationUnitInfo> srcUnitInfo(
            (std::size_t)3 * restUnits);
        const std::uint16_t* restPreY = nullptr;
        const std::uint16_t* restPreU = nullptr;
        const std::uint16_t* restPreV = nullptr;
        if (!preFilteredY.empty()) {
            restPreY = preFilteredY.data();
            restPreU = preFilteredU.data();
            restPreV = preFilteredV.data();
        }
    if (!l10_filters::restoration_pick::restorationDriveFrameHighbd(
                recY.data(), monochrome ?
nullptr : recU.data(),
                monochrome ?
nullptr : recV.data(), srcY.data(),
                monochrome ?
nullptr : srcU.data(), monochrome ?
nullptr : srcV.data(),
                W, cw, cw, W, H, &restPc, restype, rsi, srcUnitInfo.data(),
                monochrome ?
        1 : 0, restPreY, restPreU, restPreV, chroma444 ? 1 : 0, chroma422 ? 1 : 0,
        enc->cfg.bit_depth)) {
            return false;
        }
        std::vector<std::uint16_t> filteredY = recY;
        std::vector<std::uint16_t> filteredU = recU;
        std::vector<std::uint16_t> filteredV = recV;
        std::vector<entropy::RestorationUnitInfo> dstUnitInfo[3];
        const entropy::RestorationUnitInfo* unitInfoPtrs[3] = {nullptr, nullptr, nullptr};
        for (int p = 0; p < 3; ++p) {
            dstUnitInfo[p].resize((std::size_t)restUnits);
            for (int ui = 0; ui < restUnits; ++ui)
                dstUnitInfo[p][(std::size_t)ui] = pipeline::convertRestorationUnitInfo(
                    srcUnitInfo[(std::size_t)p * restUnits + ui]);
            if (rsi[p].frameRestorationType != l10_filters::restoration::RESTORE_NONE)
                unitInfoPtrs[p] = dstUnitInfo[p].data();
            else
                unitInfoPtrs[p] = nullptr;
        }
        l10_filters::restoration::SaverCm cm{};
        cm.frameWidth = static_cast<std::uint16_t>(W);
        cm.frameHeight = static_cast<std::uint16_t>(H);
        cm.superresUpscaledWidth = static_cast<std::uint16_t>(W);
        cm.superresDenominator = 0;
    cm.subsamplingX = chroma444 ? 0 : 1;
    cm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
        cm.bitDepth = 10;
        cm.useHighbd = 1;
        entropy::RestorationRunningRefs refs{};
        entropy::resetLoopRestoration(&refs);
        pipeline::KeyframeRestorationState rst{};
        rst.cm = &cm;
        rst.rsi = rsi;
        rst.unit_info = unitInfoPtrs;
        rst.refs = &refs;
        rst.mi_size = &miSizeKeyframeGrid;
        tile.assign(tileCap, 0);
        w = entropy::AomWriter{};
        w.ec.buf = tile.data();
        fc = entropy::EcFrameContext{};
        std::memset(&naY, 0xFF, sizeof(naY));
        std::memset(&naU, 0xFF, sizeof(naU));
        std::memset(&naV, 0xFF, sizeof(naV));
        pipeline::encodeFrameKeyframeGridHbd10Q(
            srcY.data(), recY.data(), monochrome ?
nullptr : srcU.data(),
            monochrome ?
nullptr : srcV.data(), monochrome ?
nullptr : recU.data(),
            monochrome ?
nullptr : recV.data(), W, H, enc->effQ, &w, &fc, &naY, &naU, &naV,
            monochrome ?
1 : 0, &rst, chroma444 ? 1 : 0, chroma422 ? 1 : 0, enc->cfg.bit_depth);
        recY = std::move(filteredY);
        recU = std::move(filteredU);
        recV = std::move(filteredV);
        for (int p = 0; p < 3; ++p) {
            enc->restorationType[p] = restype[p];
            enc->restorationUnitSize[p] = rsi[p].restorationUnitSize;
        }
        enc->restorationApplied = true;
    }
    if (w.pos == 0 || w.pos > tile.size()) return false;
    tile.resize((std::size_t)w.pos);
    *tileOut = std::move(tile);
    enc->reconY16 = std::move(recY);
    enc->reconU16 = std::move(recU);
    enc->reconV16 = std::move(recV);
    return true;
}

bool encodeKeyframeTilesGrid10(Av1GpuEnc* enc, const std::uint8_t* y,
                                const std::uint8_t* u, const std::uint8_t* v,
                                int ysB, int usB, int vsB,
                                std::vector<std::vector<std::uint8_t>>* tileOut) {
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const int cw = chroma444 ? W : W / 2;
    const int ch = (chroma444 || chroma422) ? H : H / 2;
    auto load10 = [](const std::uint8_t* p, int strideBytes, int w, int h,
                     std::vector<std::uint16_t>* out) {
        out->resize((std::size_t)w * h);
        for (int r = 0; r < h; ++r) {
            for (int c = 0; c < w; ++c) {
                const std::size_t off = (std::size_t)r * strideBytes + (std::size_t)c * 2;
                (*out)[(std::size_t)r * w + c] =
                    (std::uint16_t)((std::uint16_t)p[off] | ((std::uint16_t)p[off + 1] << 8));
            }
        }
    };
    const bool monochrome = enc->cfg.chroma == AV1_GPU_CHROMA_MONO;
    std::vector<std::uint16_t> srcY, srcU, srcV;
    load10(y, ysB, W, H, &srcY);
    if (!monochrome) {
        load10(u, usB, cw, ch, &srcU);
        load10(v, vsB, cw, ch, &srcV);
    }
    std::vector<std::uint16_t> recY((std::size_t)W * H, 0);
    std::vector<std::uint16_t> recU((std::size_t)cw * ch, 0);
    std::vector<std::uint16_t> recV((std::size_t)cw * ch, 0);

    int cols = 0, rows = 0;
    int cs[65], ce[65], rs[65], re[65];
    const int tileCount = pipeline::keyframeUniformTiles(W, H, enc->cfg.tile_cols_log2,
                                                        enc->cfg.tile_rows_log2, &cols, &rows,
                                                        cs, ce, rs, re);
    if (tileCount <= 0) return false;

    std::vector<std::uint16_t> preFilteredY, preFilteredU, preFilteredV;
    auto encodeTiles = [&](const pipeline::KeyframeRestorationState* rstBase,
                             entropy::RestorationRunningRefs* const* refsPerTile,
                             bool writeRecon) -> bool {
        tileOut->assign((std::size_t)tileCount, {});
        int t = 0;
        for (int tr = 0; tr < rows; ++tr) {
            for (int tc = 0; tc < cols; ++tc, ++t) {
                const int x0 = cs[tc], y0 = rs[tr];
                const int tw = ce[tc] - x0, th = re[tr] - y0;
                if (tw <= 0 || th <= 0) return false;
                const int tcw = chroma444 ? tw : tw / 2;
                const int tch = (chroma444 || chroma422) ? th : th / 2;
                std::vector<std::uint16_t> ty((std::size_t)tw * th);
                std::vector<std::uint16_t> tu((std::size_t)tcw * tch);
                std::vector<std::uint16_t> tv((std::size_t)tcw * tch);
                for (int r = 0; r < th; ++r)
                    for (int c = 0; c < tw; ++c)
                        ty[(std::size_t)r * tw + c] = srcY[(std::size_t)(y0 + r) * W + x0 + c];
                if (!monochrome) {
                    for (int r = 0; r < tch; ++r)
                        for (int c = 0; c < tcw; ++c) {
                            tu[(std::size_t)r * tcw + c] =
                                srcU[(std::size_t)(((chroma444 || chroma422) ? y0 : y0 / 2) + r) * cw +
                                     (chroma444 ? x0 : x0 / 2) + c];
                            tv[(std::size_t)r * tcw + c] =
                                srcV[(std::size_t)(((chroma444 || chroma422) ? y0 : y0 / 2) + r) * cw +
                                     (chroma444 ? x0 : x0 / 2) + c];
                        }
                }
                std::vector<std::uint16_t> tryY((std::size_t)tw * th, 0);
                std::vector<std::uint16_t> tryU((std::size_t)tcw * tch, 0);
                std::vector<std::uint16_t> tryV((std::size_t)tcw * tch, 0);
                std::vector<std::uint8_t> buf((std::size_t)tw * th * 8 + 65536, 0);
                entropy::AomWriter tileWriter{};
                tileWriter.ec.buf = buf.data();
                entropy::EcFrameContext tileFc{};
                entropy::DcSignLevelCoeffNaWide naY, naU, naV;
                std::memset(&naY, 0xFF, sizeof(naY));
                std::memset(&naU, 0xFF, sizeof(naU));
                std::memset(&naV, 0xFF, sizeof(naV));
                pipeline::KeyframeRestorationState tileRst{};
                const pipeline::KeyframeRestorationState* passRst = nullptr;
                if (rstBase != nullptr && refsPerTile != nullptr) {
                    tileRst = *rstBase;
                    tileRst.refs = refsPerTile[t];
                    tileRst.miRow = y0 / 4;
                    tileRst.miCol = x0 / 4;
                    passRst = &tileRst;
                }
                pipeline::encodeFrameKeyframeGridHbd10Q(
                    ty.data(), tryY.data(), monochrome ?
nullptr : tu.data(),
                    monochrome ?
nullptr : tv.data(), monochrome ?
nullptr : tryU.data(),
                    monochrome ?
nullptr : tryV.data(), tw, th, enc->effQ, &tileWriter, &tileFc,
                    &naY, &naU, &naV, monochrome ?
1 : 0, passRst, chroma444 ? 1 : 0, chroma422 ? 1 : 0, enc->cfg.bit_depth);
                if (tileWriter.pos == 0 || tileWriter.pos > buf.size()) return false;
                if (writeRecon) {
                    for (int r = 0; r < th; ++r)
                        for (int c = 0; c < tw; ++c)
                            recY[(std::size_t)(y0 + r) * W + x0 + c] =
                                tryY[(std::size_t)r * tw + c];
                    if (!monochrome) {
                        for (int r = 0; r < tch; ++r)
                            for (int c = 0; c < tcw; ++c) {
                                recU[(std::size_t)(((chroma444 || chroma422) ? y0 : y0 / 2) + r) * cw +
                                     (chroma444 ? x0 : x0 / 2) + c] =
                                    tryU[(std::size_t)r * tcw + c];
                                recV[(std::size_t)(((chroma444 || chroma422) ? y0 : y0 / 2) + r) * cw +
                                     (chroma444 ? x0 : x0 / 2) + c] =
                                    tryV[(std::size_t)r * tcw + c];
                            }
                    }
                }
                (*tileOut)[t].assign(buf.begin(), buf.begin() + tileWriter.pos);
            }
        }
        return true;
    };

    if (!encodeTiles(nullptr, nullptr, true)) return false;
    const bool lossless10 = enc->effQ == 0;
    if (!lossless10 && enc->cfg.deblock &&
        !keyframeDeblock10(enc, recY.data(), recU.data(), recV.data()))
        return false;
    if (!lossless10 && enc->cfg.cdef) {
        if (enc->cfg.restoration) {
            preFilteredY = recY;
            preFilteredU = recU;
            preFilteredV = recV;
        }
        if (!keyframeCdef10(enc, recY.data(), recU.data(), recV.data())) return false;
    }
    if (!lossless10 && enc->cfg.restoration) {
    const int restUnits = ((W + 63) / 64) * ((H + 63) / 64);
        l10_filters::restoration_pick::RestSegPcs restPc{};
        std::int32_t restype[3] = {0, 0, 0};
        l10_filters::restoration::RestorationInfo rsi[3]{};
        std::vector<l10_filters::restoration::RestorationUnitInfo> srcUnitInfo(
            (std::size_t)3 * restUnits);
        const std::uint16_t* restPreY = nullptr;
        const std::uint16_t* restPreU = nullptr;
        const std::uint16_t* restPreV = nullptr;
        if (!preFilteredY.empty()) {
            restPreY = preFilteredY.data();
            restPreU = preFilteredU.data();
            restPreV = preFilteredV.data();
        }
    if (!l10_filters::restoration_pick::restorationDriveFrameHighbd(
                recY.data(), monochrome ?
nullptr : recU.data(),
                monochrome ?
nullptr : recV.data(), srcY.data(),
                monochrome ?
nullptr : srcU.data(), monochrome ?
nullptr : srcV.data(),
                W, cw, cw, W, H, &restPc, restype, rsi, srcUnitInfo.data(),
                monochrome ?
        1 : 0, restPreY, restPreU, restPreV, chroma444 ? 1 : 0, chroma422 ? 1 : 0,
        enc->cfg.bit_depth)) {
            return false;
        }
        std::vector<entropy::RestorationUnitInfo> dstUnitInfo[3];
        const entropy::RestorationUnitInfo* unitInfoPtrs[3] = {nullptr, nullptr, nullptr};
        for (int p = 0; p < 3; ++p) {
            dstUnitInfo[p].resize((std::size_t)restUnits);
            for (int ui = 0; ui < restUnits; ++ui)
                dstUnitInfo[p][(std::size_t)ui] = pipeline::convertRestorationUnitInfo(
                    srcUnitInfo[(std::size_t)p * restUnits + ui]);
            if (rsi[p].frameRestorationType != l10_filters::restoration::RESTORE_NONE)
                unitInfoPtrs[p] = dstUnitInfo[p].data();
            else
                unitInfoPtrs[p] = nullptr;
        }
        l10_filters::restoration::SaverCm cm{};
        cm.frameWidth = static_cast<std::uint16_t>(W);
        cm.frameHeight = static_cast<std::uint16_t>(H);
        cm.superresUpscaledWidth = static_cast<std::uint16_t>(W);
        cm.superresDenominator = 0;
    cm.subsamplingX = chroma444 ? 0 : 1;
    cm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
        cm.bitDepth = 10;
        cm.useHighbd = 1;
        std::vector<entropy::RestorationRunningRefs> refs((std::size_t)tileCount);
        std::vector<entropy::RestorationRunningRefs*> refsPerTile((std::size_t)tileCount);
        for (int ti = 0; ti < tileCount; ++ti) {
            entropy::resetLoopRestoration(&refs[(std::size_t)ti]);
            refsPerTile[(std::size_t)ti] = &refs[(std::size_t)ti];
        }
        pipeline::KeyframeRestorationState rstBase{};
        rstBase.cm = &cm;
        rstBase.rsi = rsi;
        rstBase.unit_info = unitInfoPtrs;
        rstBase.mi_size = &miSizeKeyframeGrid;
        if (!encodeTiles(&rstBase, refsPerTile.data(), false)) return false;
        for (int p = 0; p < 3; ++p) {
            enc->restorationType[p] = restype[p];
            enc->restorationUnitSize[p] = rsi[p].restorationUnitSize;
        }
        enc->restorationApplied = true;
    }
    enc->reconY16 = std::move(recY);
    enc->reconU16 = std::move(recU);
    enc->reconV16 = std::move(recV);
    return true;
}

// P4-4: the multi-tile keyframe walk (uniform tiles, full-SB tile surface).
// Every tile is encoded with its own writer/CDF context by
// pipeline::encodeFrameKeyframeTilesQ; the recon is the full frame. The tile
// buffers are returned in raster order for the OBU_FRAME tile-group assembly.
bool encodeKeyframeTilesGrid(Av1GpuEnc* enc, const std::uint8_t* y, const std::uint8_t* u,
                             const std::uint8_t* v, int ys, int us, int vs, int monochrome,
                             std::vector<std::vector<std::uint8_t>>* tileOut) {
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool chroma444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    const bool chroma422 = enc->cfg.chroma == AV1_GPU_CHROMA_422;
    const int cw = chroma444 ? W : W / 2;
    const int ch = (chroma444 || chroma422) ? H : H / 2;
    int cols = 0, rows = 0;
    int cs[65], ce[65], rs[65], re[65];
    const int tileCount = pipeline::keyframeUniformTiles(W, H, enc->cfg.tile_cols_log2,
                                                         enc->cfg.tile_rows_log2, &cols, &rows,
                                                         cs, ce, rs, re);
    if (tileCount <= 0) return false;
    const int leafCount = pipeline::keyframeGridLeafCount(W, H);
    if (leafCount <= 0) return false;
    pixels::Plane srcY(W, H, 8), recY(W, H, 8);
    pixels::Plane srcU(cw, ch, 8), srcV(cw, ch, 8), recU(cw, ch, 8), recV(cw, ch, 8);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col) srcY.at(col, row) = y[row * ys + col];
    if (!monochrome) {
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                srcU.at(col, row) = u[row * us + col];
                srcV.at(col, row) = v[row * vs + col];
            }
    }
    // P3-9b: luma coeff storage is 4096 int32 per leaf (depth 0 compacted 1024;
    // depth 1 four 1024-slot TX_32X32 TUs; depth 2 sixteen 256-slot TX_16X16 TUs).
    std::vector<std::int32_t> coeffsY((std::size_t)leafCount * 4096, 0);
    const std::size_t chromaCoeffs =
        (std::size_t)leafCount * 1024 * (chroma444 ? 4u : (chroma422 ? 2u : 1u));
    std::vector<std::int32_t> coeffsU(chromaCoeffs, 0);
    std::vector<std::int32_t> coeffsV(chromaCoeffs, 0);
    std::vector<std::uint16_t> eobsY(leafCount, 0), eobsU(leafCount, 0), eobsV(leafCount, 0);
    // P3-9b: per-leaf chosen luma tx depth (leaf order) for the deblock walk.
    std::vector<int> leafTxDepth(leafCount, 0);
    // Per-tile arithmetic-coder buffers: worst case 4 bytes/pixel for the
    // tile plus slack (tile pixels <= W*H/4 for >=4 tiles; a 2-tile split has
    // at most W*H/2, so W*H*8 + 64K per tile is a generous bound measured on
    // the committed cells).
    std::vector<std::vector<std::uint8_t>> bufs((std::size_t)tileCount);
    std::vector<entropy::AomWriter> writers((std::size_t)tileCount);
    std::vector<entropy::EcFrameContext> cdfs((std::size_t)tileCount);
    int t = 0;
    for (int tr = 0; tr < rows; ++tr) {
        for (int tc = 0; tc < cols; ++tc, ++t) {
            const int tw = ce[tc] - cs[tc], th = re[tr] - rs[tr];
            bufs[(std::size_t)t].assign((std::size_t)tw * th * 8 + 65536, 0);
            writers[(std::size_t)t].ec.buf = bufs[(std::size_t)t].data();
        }
    }
    entropy::DcSignLevelCoeffNaWide naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    const int losslessFlag = enc->effQ == 0 ? 1 : 0;
    int leaves = pipeline::encodeFrameKeyframeTilesQ(
        srcY, srcU, srcV, recY, recU, recV, coeffsY.data(), coeffsU.data(), coeffsV.data(),
        eobsY.data(), eobsU.data(), eobsV.data(), enc->effQ, writers.data(), cdfs.data(),
        &naY, &naU, &naV, monochrome, enc->cfg.tile_cols_log2, enc->cfg.tile_rows_log2,
        losslessFlag, nullptr, nullptr, chroma444 ? 1 : 0, chroma422 ? 1 : 0, 1, 1, nullptr, leafTxDepth.data());
    if (leaves != leafCount) return false;
    const bool preRestorationFilters =
        !losslessFlag && (enc->cfg.deblock != 0 || enc->cfg.cdef != 0);
    std::vector<std::uint8_t> preFilteredY, preFilteredU, preFilteredV;
    if (preRestorationFilters) {
        enc->reconY.resize((std::size_t)W * H);
        enc->reconU.resize((std::size_t)cw * ch);
        enc->reconV.resize((std::size_t)cw * ch);
        for (int row = 0; row < H; ++row)
            for (int col = 0; col < W; ++col)
                enc->reconY[(std::size_t)row * W + col] = recY.at(col, row);
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                enc->reconU[(std::size_t)row * cw + col] = recU.at(col, row);
                enc->reconV[(std::size_t)row * cw + col] = recV.at(col, row);
            }
        if (enc->cfg.deblock && !deblockEncRecon(enc, leafTxDepth.data(), leafCount)) return false;
        if (enc->cfg.cdef) {
            preFilteredY = enc->reconY;
            preFilteredU = enc->reconU;
            preFilteredV = enc->reconV;
            if (!cdefApplyEnc(enc)) return false;
        }
    }
    if (!losslessFlag && enc->cfg.restoration) {
    const int restUnits = ((W + 63) / 64) * ((H + 63) / 64);
        std::vector<std::uint8_t> recBuf((std::size_t)W * H);
        std::vector<std::uint8_t> recUBuf((std::size_t)cw * ch);
        std::vector<std::uint8_t> recVBuf((std::size_t)cw * ch);
        std::vector<std::uint8_t> srcBuf((std::size_t)W * H);
        std::vector<std::uint8_t> srcUBuf((std::size_t)cw * ch);
        std::vector<std::uint8_t> srcVBuf((std::size_t)cw * ch);
        if (preRestorationFilters) {
            recBuf = enc->reconY;
            recUBuf = enc->reconU;
            recVBuf = enc->reconV;
        } else {
            for (int row = 0; row < H; ++row)
                for (int col = 0; col < W; ++col)
                    recBuf[(std::size_t)row * W + col] = recY.at(col, row);
            for (int row = 0; row < ch; ++row)
                for (int col = 0; col < cw; ++col) {
                    recUBuf[(std::size_t)row * cw + col] = recU.at(col, row);
                    recVBuf[(std::size_t)row * cw + col] = recV.at(col, row);
                }
        }
        for (int row = 0; row < H; ++row)
            for (int col = 0; col < W; ++col)
                srcBuf[(std::size_t)row * W + col] = srcY.at(col, row);
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                srcUBuf[(std::size_t)row * cw + col] = srcU.at(col, row);
                srcVBuf[(std::size_t)row * cw + col] = srcV.at(col, row);
            }
        l10_filters::restoration_pick::RestSegPcs restPc{};
        std::int32_t restype[3] = {0, 0, 0};
        l10_filters::restoration::RestorationInfo rsi[3]{};
        std::vector<l10_filters::restoration::RestorationUnitInfo> srcUnitInfo(
            (std::size_t)3 * restUnits);
        const std::uint8_t* restPreY = nullptr;
        const std::uint8_t* restPreU = nullptr;
        const std::uint8_t* restPreV = nullptr;
        if (!preFilteredY.empty()) restPreY = preFilteredY.data();
        if (!preFilteredU.empty()) restPreU = preFilteredU.data();
        if (!preFilteredV.empty()) restPreV = preFilteredV.data();
    if (!l10_filters::restoration_pick::restorationDriveFrame(
        recBuf.data(), recUBuf.data(), recVBuf.data(), srcBuf.data(), srcUBuf.data(),
        srcVBuf.data(), W, cw, cw, W, H, &restPc, restype, rsi, srcUnitInfo.data(),
        restPreY, restPreU, restPreV, monochrome, chroma444 ? 1 : 0, chroma422 ? 1 : 0)) {
            return false;
        }
        std::vector<entropy::RestorationUnitInfo> dstUnitInfo[3];
        const entropy::RestorationUnitInfo* unitInfoPtrs[3] = {nullptr, nullptr, nullptr};
        for (int p = 0; p < 3; ++p) {
            dstUnitInfo[p].resize((std::size_t)restUnits);
            for (int ui = 0; ui < restUnits; ++ui)
                dstUnitInfo[p][(std::size_t)ui] = pipeline::convertRestorationUnitInfo(
                    srcUnitInfo[(std::size_t)p * restUnits + ui]);
            if (rsi[p].frameRestorationType != l10_filters::restoration::RESTORE_NONE)
                unitInfoPtrs[p] = dstUnitInfo[p].data();
            else
                unitInfoPtrs[p] = nullptr;
        }
        l10_filters::restoration::SaverCm cm{};
        cm.frameWidth = static_cast<std::uint16_t>(W);
        cm.frameHeight = static_cast<std::uint16_t>(H);
        cm.superresUpscaledWidth = static_cast<std::uint16_t>(W);
        cm.superresDenominator = 0;
    cm.subsamplingX = chroma444 ? 0 : 1;
    cm.subsamplingY = (chroma444 || chroma422) ? 0 : 1;
        cm.bitDepth = 8;
        cm.useHighbd = 0;
        std::vector<entropy::RestorationRunningRefs> refs((std::size_t)tileCount);
        std::vector<entropy::RestorationRunningRefs*> refsPerTile((std::size_t)tileCount);
        for (int ti = 0; ti < tileCount; ++ti) {
            entropy::resetLoopRestoration(&refs[(std::size_t)ti]);
            refsPerTile[(std::size_t)ti] = &refs[(std::size_t)ti];
        }
        pipeline::KeyframeRestorationState rstBase{};
        rstBase.cm = &cm;
        rstBase.rsi = rsi;
        rstBase.unit_info = unitInfoPtrs;
        rstBase.mi_size = &miSizeKeyframeGrid;
        for (int tr = 0; tr < rows; ++tr) {
            for (int tc = 0; tc < cols; ++tc) {
                const int ti = tr * cols + tc;
                const int tw = ce[tc] - cs[tc], th = re[tr] - rs[tr];
                bufs[(std::size_t)ti].assign((std::size_t)tw * th * 8 + 65536, 0);
                writers[(std::size_t)ti] = entropy::AomWriter{};
                writers[(std::size_t)ti].ec.buf = bufs[(std::size_t)ti].data();
                cdfs[(std::size_t)ti] = entropy::EcFrameContext{};
            }
        }
        leaves = pipeline::encodeFrameKeyframeTilesQ(
            srcY, srcU, srcV, recY, recU, recV, coeffsY.data(), coeffsU.data(),
            coeffsV.data(), eobsY.data(), eobsU.data(), eobsV.data(), enc->effQ,
            writers.data(), cdfs.data(), &naY, &naU, &naV, monochrome,
            enc->cfg.tile_cols_log2, enc->cfg.tile_rows_log2, losslessFlag, &rstBase,
            refsPerTile.data(), chroma444 ? 1 : 0, chroma422 ? 1 : 0, 1, 1, nullptr, leafTxDepth.data());
        if (leaves != leafCount) return false;
        for (int row = 0; row < H; ++row)
            for (int col = 0; col < W; ++col)
                recY.at(col, row) = recBuf[(std::size_t)row * W + col];
        if (!monochrome) {
            for (int row = 0; row < ch; ++row)
                for (int col = 0; col < cw; ++col) {
                    recU.at(col, row) = recUBuf[(std::size_t)row * cw + col];
                    recV.at(col, row) = recVBuf[(std::size_t)row * cw + col];
                }
        }
        for (int p = 0; p < 3; ++p) {
            enc->restorationType[p] = restype[p];
            enc->restorationUnitSize[p] = rsi[p].restorationUnitSize;
        }
        enc->restorationApplied = true;
    }
    tileOut->resize((std::size_t)tileCount);
    t = 0;
    for (int tr = 0; tr < rows; ++tr) {
        for (int tc = 0; tc < cols; ++tc, ++t) {
            const int tw = ce[tc] - cs[tc], th = re[tr] - rs[tr];
            const std::uint32_t pos = writers[(std::size_t)t].pos;
            const std::size_t cap = (std::size_t)tw * th * 8 + 65536;
            if (pos == 0 || pos > cap) return false;
            (*tileOut)[(std::size_t)t].assign(bufs[(std::size_t)t].begin(),
                                               bufs[(std::size_t)t].begin() + pos);
        }
    }
    if (!preRestorationFilters || enc->cfg.restoration) {
        enc->reconY.resize((std::size_t)W * H);
        for (int row = 0; row < H; ++row)
            for (int col = 0; col < W; ++col)
                enc->reconY[(std::size_t)row * W + col] = recY.at(col, row);
        if (!monochrome) {
            enc->reconU.resize((std::size_t)cw * ch);
            enc->reconV.resize((std::size_t)cw * ch);
            for (int row = 0; row < ch; ++row)
                for (int col = 0; col < cw; ++col) {
                    enc->reconU[(std::size_t)row * cw + col] = recU.at(col, row);
                    enc->reconV[(std::size_t)row * cw + col] = recV.at(col, row);
                }
        }
    }
    return true;
}

// Legacy single-frame session assembly (gop_size == 1): still_picture = 1,
// one TU = TD + SPS + OBU_FRAME. Byte-identical to the P4-8/P4-3 output.
bool assembleLegacySingle(Av1GpuEnc* enc, int monochrome, const std::vector<std::uint8_t>& tile,
                          int txModeSelect = 0) {
    bitstream::StreamConfig sc = makeStreamConfig(enc, monochrome, 1);
    bitstream::FrameConfig frame{};
    frame.frameType = 0;
    frame.baseQIdx = enc->effQ;  // P4-12b: the RC-picked qindex when bitrate is on
    frame.txModeSelect = txModeSelect;  // P3-9a: 8-bit generic keyframe grid
    // P5-3b: route the deblock-picked levels to the frame header so the
    // declared loop-filter params match the applied filter.
    if (enc->deblocked) {
        frame.loopFilterLevel[0] = enc->deblockLevels[0];
        frame.loopFilterLevel[1] = enc->deblockLevels[1];
        frame.loopFilterLevelU = enc->deblockLevels[2];
        frame.loopFilterLevelV = enc->deblockLevels[3];
    }
    // P5 CDEF-1b: declare the applied CDEF (the single QP-derived strength
    // pair, cdef_bits=0 -> no per-SB index) so the declared params match the
    // applied filter (the SPS enable_cdef gate is set in makeStreamConfig).
    if (enc->cdefApplied) {
        frame.cdefDamping = enc->cdefDamping;
        frame.cdefBits = 0;
        frame.nbCdefStrengths = 1;
        frame.cdefYStrength[0] = enc->cdefStrength[0];
        frame.cdefUVStrength[0] = enc->cdefStrength[1];
    }
    // CDEF-4d R4b-2: declare the applied loop restoration (the per-plane type +
    // unit size the search produced) so the declared params match the applied
    // filter (the SPS enable_restoration gate is set in makeStreamConfig).
    if (enc->restorationApplied) {
        for (int p = 0; p < 3; ++p) {
            frame.restorationType[p] = enc->restorationType[p];
            frame.restorationUnitSize[p] = enc->restorationUnitSize[p];
        }
    }
    std::vector<std::uint8_t> out(tile.size() + 512, 0);
    const std::uint8_t* tilePtr = tile.data();
    const std::uint32_t tileSize = static_cast<std::uint32_t>(tile.size());
    const std::uint32_t n =
        bitstream::assembleStream(out.data(), sc, &frame, &tilePtr, &tileSize, 1);
    if (n == 0) return false;
    out.resize(n);
    enc->packet = std::move(out);
    return true;
}

// P4-4: legacy single-frame assembly for a multi-tile frame: still_picture=1,
// one TU = TD + SPS + OBU_FRAME (assembleFrameTilesTu has the same TD + SPS +
// OBU_FRAME shape as assembleStream's single-frame path).
bool assembleLegacyTiles(Av1GpuEnc* enc, int monochrome,
                         const std::vector<std::vector<std::uint8_t>>& tiles,
                         int txModeSelect = 0) {
    bitstream::StreamConfig sc = makeStreamConfig(enc, monochrome, 1);
    bitstream::FrameConfig frame{};
    frame.frameType = 0;
    frame.baseQIdx = enc->effQ;  // P4-12b: the RC-picked qindex when bitrate is on
    frame.txModeSelect = txModeSelect;  // P3-9a: 8-bit generic keyframe grid
    if (enc->deblocked) {
        frame.loopFilterLevel[0] = enc->deblockLevels[0];
        frame.loopFilterLevel[1] = enc->deblockLevels[1];
        frame.loopFilterLevelU = enc->deblockLevels[2];
        frame.loopFilterLevelV = enc->deblockLevels[3];
    }
    if (enc->cdefApplied) {
        frame.cdefDamping = enc->cdefDamping;
        frame.cdefBits = 0;
        frame.nbCdefStrengths = 1;
        frame.cdefYStrength[0] = enc->cdefStrength[0];
        frame.cdefUVStrength[0] = enc->cdefStrength[1];
    }
    if (enc->restorationApplied) {
        for (int p = 0; p < 3; ++p) {
            frame.restorationType[p] = enc->restorationType[p];
            frame.restorationUnitSize[p] = enc->restorationUnitSize[p];
        }
    }
    const int tileCount = static_cast<int>(tiles.size());
    std::vector<const std::uint8_t*> tilePtrs((std::size_t)tileCount);
    std::vector<std::uint32_t> tileSizes((std::size_t)tileCount);
    std::size_t total = 0;
    for (int t = 0; t < tileCount; ++t) {
        tilePtrs[(std::size_t)t] = tiles[(std::size_t)t].data();
        tileSizes[(std::size_t)t] = static_cast<std::uint32_t>(tiles[(std::size_t)t].size());
        total += tileSizes[(std::size_t)t];
    }
    std::vector<std::uint8_t> out(total + 1024, 0);
    std::uint32_t n = 0;
    if (tileCount == 1) {
        n = bitstream::assembleStream(out.data(), sc, &frame, tilePtrs.data(), tileSizes.data(), 1);
    } else {
        n = bitstream::assembleFrameTilesTu(out.data(), sc, frame, tilePtrs.data(),
                                            tileSizes.data(), tileCount);
    }
    if (n == 0) return false;
    out.resize(n);
    enc->packet = std::move(out);
    return true;
}

}  // namespace

extern "C" {

const char* av1_gpu_enc_version(void) { return CUSV1_VERSION_STRING; }

const char* av1_gpu_enc_last_create_error(void) { return createError().c_str(); }

const char* av1_gpu_enc_last_error(const Av1GpuEnc* enc) {
    if (enc == nullptr) return createError().c_str();
    return enc->lastError.c_str();
}

Av1GpuEnc* av1_gpu_enc_create(const Av1GpuCfg* cfg) {
    createError().clear();
    if (cfg == nullptr) {
        createError() = "cfg is NULL";
        return nullptr;
    }
    if (cfg->cuda_stream != nullptr && cfg->cuda_context == nullptr) {
        createError() = "cuda_stream requires an external cuda_context";
        return nullptr;
    }
    const bool hbd10 = cfg->bit_depth >= 10;
    const bool chroma444 = cfg->chroma == AV1_GPU_CHROMA_444;
    if (cfg->bit_depth != 8 && cfg->bit_depth != 10 && cfg->bit_depth != 12) {
        createError() = "bit_depth must be 8, 10 or 12";
        return nullptr;
    }
    if (hbd10) {
        // P4-10a: 10-bit MAIN 4:2:0 or monochrome keyframe walk (HBD
        // prediction/transform/quant/emission/recon) on the generic grid
        // (64x64 and 16x16 leaves); 10-bit low-delay P is supported on 64x64 tile grids (up to 128 tiles); all-intra
        // multi-frame (gop_size == 0)
        // reuses the generic multi-frame TU assembly.
        if (!pipeline::keyframeHbdGeometryValid(cfg->width, cfg->height)) {
            createError() =
                "HBD keyframe walk requires a valid generic keyframe grid geometry";
            return nullptr;
        }
    } else if (!isPinned64(cfg->width, cfg->height)) {
        // P4-3: the pinned 64x64 decision walk stays behind the 64x64 config;
        // other geometries route through the generic all-NONE SB-grid walk
        // (genericGeometrySupported). 64x64 is always accepted (the pinned path).
        std::string why;
        if (!genericGeometrySupported(cfg->width, cfg->height, &why)) {
            createError() = why;
            return nullptr;
        }
    }
    if (cfg->chroma != AV1_GPU_CHROMA_420 && cfg->chroma != AV1_GPU_CHROMA_MONO &&
        cfg->chroma != AV1_GPU_CHROMA_444 && cfg->chroma != AV1_GPU_CHROMA_422) {
        createError() =
            "chroma must be AV1_GPU_CHROMA_420, AV1_GPU_CHROMA_MONO, AV1_GPU_CHROMA_444 or AV1_GPU_CHROMA_422";
        return nullptr;
    }
    if (cfg->qp < 0 || cfg->qp > 255) {
        createError() = "qp (base_q_idx) must be 0..255 (0 = lossless)";
        return nullptr;
    }
    if (chroma444) {
        // Checkpoint 1: 8/10/12-bit 4:4:4 lossless and lossy keyframes on the
        // generic grid, single-tile and multi-tile, with deblock, CDEF and
        // restoration wired on lossy frames (8/10-bit HIGH profile, 12-bit
        // PROFESSIONAL). 8/10/12-bit 4:4:4 low-delay P use the searched P leaf
        // with the real-plane re-rank (lossless WHT4x4 or lossy
        // TX_64X64/TX_32X32 residual) and the full filter chain.
    }
    if (cfg->chroma == AV1_GPU_CHROMA_422) {
        // Checkpoint 1: 8/10/12-bit 4:2:2 lossless and lossy keyframes on the
        // generic grid, single-tile and multi-tile (PROFESSIONAL profile,
        // subsampling 1/0): 64-multiple leaves use a 32x64 chroma block coded
        // as two TX_32X32 TUs, 16x16 leaves use TX_8X16 chroma and 8x8 leaves
        // use TX_4X8 chroma. Deblock, CDEF and restoration are wired on lossy
        // frames. 8/10/12-bit 4:2:2 low-delay P use the searched P leaf with
        // the real-plane re-rank (lossless WHT4x4 or lossy TX_64X64/TX_32X32
        // residual) and the full filter chain.
    }
    if (cfg->qp == 0) {
        // P4-9: lossless keyframes (coded_lossless/all_lossless, base_q_idx 0,
        // ONLY_4X4 WHT keyframe walk), including low-delay P on the 64x64 fixture
        // and multi-tile keyframes on the full-SB tile surface.
        if (!pipeline::keyframeLosslessGeometryValid(cfg->width, cfg->height)) {
            createError() =
                "lossless keyframe walk requires a valid generic keyframe grid geometry";
            return nullptr;
        }
    }
    if (cfg->crf != 0) {
        createError() =
            "crf rate control is not wired yet (P4-12e; CQP + one-pass CBR are the landed modes)";
        return nullptr;
    }
    if (cfg->bitrate != 0) {
        // One-pass CBR rate control (P4-12b/F0-1 keyframes, P4-12c F1-2
        // low-delay P, P4-12g every accepted bit depth, P4-12h stateful
        // low-delay P session). Landed surfaces: single-frame still (gop_size
        // == 1), all-intra multi-frame (gop_size == 0; the reference's
        // all-intra CBR forces every frame after frame 0 to frame 0's qindex,
        // so the single effQ is the reference behavior) and low-delay P
        // (gop_size > 1; per-frame pick + lambda live in emitLowDelayFrame:
        // the frame-0 keyframe pick seeds rcLastQIdx, each P frame picks over
        // the previous frame's qindex). The picked qindex replaces cfg.qp as
        // the frame's base_q_idx (enc->effQ for the still/all-intra surfaces).
        if (cfg->bitrate < 0) {
            createError() = "bitrate must be positive (0 = rate control off)";
            return nullptr;
        }
        // P4-12g: one-pass CBR covers every accepted bit depth (8/10/12); the
        // l15 pick entries take the session bit depth. The single effQ below is
        // the frame-0 keyframe pick and is not consumed by the low-delay P
        // path (the per-frame picks live in emitLowDelayFrame; the HBD path
        // uses the qindex-derived HBD lambda lowDelayPFullLambda(frameQIdx)).
        if (cfg->qp == 0) {
            createError() = "bitrate rate control conflicts with lossless (qp 0)";
            return nullptr;
        }
    }
    // P4-12d-1: the QP bounds (the reference's min_qp_allowed /
    // max_qp_allowed). Field range 0..63 with 0 = unset: the port fields
    // are int, so the reference's uint32 cannot-express-negative case needs
    // an explicit negative refusal (MAX_QP_VALUE = 63, enc_settings.c:375-380;
    // the reference validates the RESOLVED values because copy_api_from_app
    // resolves at enc_handle.c:4530-4534 before svt_av1_verify_settings at
    // :4851). Resolution mirrors enc_handle.c:4530-4534: unset min resolves
    // to 4 under rate control (the lossless 0/0 branch is unreachable -
    // bitrate + lossless is refused above); unset max resolves to 63
    // (enc_settings.c:954). The resolved pair must not invert
    // (enc_settings.c:381-383). The bounds gate the one-pass CBR pick only;
    // the fixed --qp path is not clamped (the reference's fixed-qindex path
    // does not consume them).
    if (cfg->min_qp_allowed < 0 || cfg->min_qp_allowed > 63 || cfg->max_qp_allowed < 0 ||
        cfg->max_qp_allowed > 63) {
        createError() = "min_qp_allowed/max_qp_allowed must be 0..63 (0 = unset)";
        return nullptr;
    }
    const int effMinQp = (cfg->min_qp_allowed == 0) ? (cfg->bitrate != 0 ? 4 : 0) : cfg->min_qp_allowed;
    const int effMaxQp = (cfg->max_qp_allowed == 0) ? 63 : cfg->max_qp_allowed;
    if (effMinQp > effMaxQp) {
        createError() = "min_qp_allowed must be <= max_qp_allowed (resolved)";
        return nullptr;
    }
    // P4-12i: the CBR tuning knobs (reference undershoot-pct / overshoot-pct /
    // max-intra-bitrate-pct / max-inter-bitrate-pct; enc_settings.c:975-979).
    // 0 = unset -> the reference-resolved defaults (25 / 25 / 300 / 0); the
    // reference's zero shoot percentages are not expressible (0 is the unset
    // sentinel). They are CBR-only options: refused when rate control is off.
    if (cfg->undershoot_pct < 0 || cfg->undershoot_pct > 100) {
        createError() = "undershoot_pct must be 0..100 (0 = unset -> reference default 25)";
        return nullptr;
    }
    if (cfg->overshoot_pct < 0 || cfg->overshoot_pct > 100) {
        createError() = "overshoot_pct must be 0..100 (0 = unset -> reference default 25)";
        return nullptr;
    }
    if (cfg->max_intra_bitrate_pct < 0 || cfg->max_intra_bitrate_pct > 1000) {
        createError() = "max_intra_bitrate_pct must be 0..1000 (0 = unset -> reference default 300)";
        return nullptr;
    }
    if (cfg->max_inter_bitrate_pct < 0 || cfg->max_inter_bitrate_pct > 100) {
        createError() =
            "max_inter_bitrate_pct must be 0..100 (0 = unset -> reference default: no cap)";
        return nullptr;
    }
    if (cfg->bitrate == 0 && (cfg->undershoot_pct != 0 || cfg->overshoot_pct != 0 ||
                              cfg->max_intra_bitrate_pct != 0 ||
                              cfg->max_inter_bitrate_pct != 0)) {
        createError() =
            "CBR tuning options (undershoot_pct/overshoot_pct/max_intra_bitrate_pct/"
            "max_inter_bitrate_pct) require bitrate (rate control off)";
        return nullptr;
    }
    if (cfg->deblock != 0) {
        // P5-3b: deblock is the 8/10/12-bit keyframe and low-delay P surface
        // (4:2:0, monochrome, 4:4:4 or 4:2:2), width/height multiples of 64,
        // single-tile and multi-tile. Lossless frames accept the flag but
        // bypass deblock: the
        // reference disables dlf_ctrls when coded_lossless
        // (md_config_process.c:1035-1044) and the header writer omits the
        // loop-filter params.
        if (cfg->deblock != 1) {
            createError() = "deblock must be 0 or 1";
            return nullptr;
        }
        if (!pipeline::keyframeGridGeometryValid(cfg->width, cfg->height, nullptr)) {
            createError() =
                "deblock requires a valid keyframe grid geometry (multiples of 8 up to 4096 - "
                "the forced partition tree with 16x16 and 8x8 leaves supplies the deblock mi-grid)";
            return nullptr;
        }
    }
if (cfg->cdef != 0) {
// P5 CDEF-1b: CDEF is the 8/10/12-bit keyframe and low-delay P
// surface (4:2:0, monochrome, 4:4:4 and 4:2:2), single-tile and
// multi-tile. The glue builds the keyframe-tree mi-grid and the CDEF
// driver clamps filter blocks at the frame edge, so partial-edge
// geometries are supported.
// Lossless frames accept the flag but bypass CDEF: the reference clears
// cdef_level when coded_lossless (md_config_process.c:1035-1044).
// The RDO search is CDEF-2.
if (cfg->cdef != 1) {
createError() = "cdef must be 0 or 1";
return nullptr;
}
}
    if (cfg->restoration != 0) {
        // CDEF-4d R10: restoration drives the single-frame keyframe surface
        // (R4b-2), the all-intra multi-frame surface (gop_size == 0) and the
        // low-delay P surface (R8/R9, keyframe + P frames), on 8/10/12-bit
        // 4:2:0, monochrome, 4:4:4 and 4:2:2. Multi-tile keyframes, all-intra
        // frames and low-delay P frames are supported.
        // Lossless frames accept the flag but bypass restoration: the reference
        // clears the frame-level enable_restoration when all_lossless
        // (md_config_process.c:1046-1048) and the header writer omits the
        // restoration mode. The 64-alignment check applies only to lossy
// frames (R4b-11); partial-edge geometries are supported on the generic
// keyframe grid (ceil unit counts, unit blocks clamped at frame edges).
if (cfg->restoration != 1) {
createError() = "restoration must be 0 or 1";
return nullptr;
}
    }
    if (cfg->preset != 0) {
        createError() = "preset is reserved (the mode_config conveyor is P4-6)";
        return nullptr;
    }
    if (cfg->gop_size < 0) {
        createError() = "gop_size must be 0 (all-intra multi), 1 (single still frame) or > 1 (low-delay P)";
        return nullptr;
    }
    if (cfg->gop_size > 1) {
        // Low-delay P uses one 64x64 tile per grid cell; the frame dimensions
        // must be multiples of 64 and the grid at most 128 tiles.
        const int sbCols = cfg->width / 64;
        const int sbRows = cfg->height / 64;
        const bool sizeOk = cfg->width >= 64 && cfg->height >= 64 &&
            (cfg->width % 64) == 0 && (cfg->height % 64) == 0 &&
            sbCols * sbRows <= 128;
        if (!sizeOk) {
            createError() =
                "gop_size > 1 (low-delay P) requires width/height multiples of 64 "
                "with a 64x64 tile grid (at most 128 tiles)";
            return nullptr;
        }
    }
    // P4-2: level derivation surface. level 0 = derive; else static_config.level
    // encoding (major*10+minor). SPS max dims default to the frame dims and may
    // be larger (frame_size_override_flag = 1); the generic writer's single-tile
    // surface bounds them (<= 4096 and <= 2304 SBs of 64x64).
    if (cfg->level != 0) {
        const int major = cfg->level / 10;
        const int minor = cfg->level % 10;
        if (major < 2 || major > 6 || minor < 0 || minor > 3) {
            createError() = "level must be 0 (auto) or 20..63 with major 2..6 and minor 0..3";
            return nullptr;
        }
    }
    if (cfg->max_width < 0 || cfg->max_height < 0) {
        createError() = "max_width/max_height must be non-negative (0 = frame dims)";
        return nullptr;
    }
    if (cfg->max_width != 0 || cfg->max_height != 0) {
        const int mw = cfg->max_width > 0 ? cfg->max_width : cfg->width;
        const int mh = cfg->max_height > 0 ? cfg->max_height : cfg->height;
        if (mw < cfg->width || mh < cfg->height) {
            createError() = "max_width/max_height must be >= width/height";
            return nullptr;
        }
        if (mw > 4096 || mh > 4096) {
            createError() = "SPS max dims above 4096 need multi-tile (P4-4)";
            return nullptr;
        }
        const int sbCols = (mw + 63) / 64;
        const int sbRows = (mh + 63) / 64;
        if (sbCols * sbRows > 2304) {
            createError() = "SPS max dims exceed the single-tile area limit";
            return nullptr;
        }
    }
    // P4-4: uniform tile surface. 0/0 = single tile (all prior sessions
    // unchanged); non-zero log2 requires the full-SB tile surface, a valid
    // reference tile layout and a keyframe-only gop mode.
    if (cfg->tile_cols_log2 < 0 || cfg->tile_cols_log2 > 6 || cfg->tile_rows_log2 < 0 ||
        cfg->tile_rows_log2 > 6) {
        createError() = "tile_cols_log2/tile_rows_log2 must be 0..6";
        return nullptr;
    }
    if (cfg->tile_cols_log2 != 0 || cfg->tile_rows_log2 != 0) {
        if (cfg->gop_size > 1) {
            const int sbCols = cfg->width / 64;
            const int sbRows = cfg->height / 64;
            int dCols = 0, dRows = 0;
            while ((1 << dCols) < sbCols) ++dCols;
            while ((1 << dRows) < sbRows) ++dRows;
            if (cfg->tile_cols_log2 != dCols || cfg->tile_rows_log2 != dRows) {
                createError() =
                    "low-delay P explicit tiles must be 0 or match its internal 64x64 tile grid";
                return nullptr;
            }
        }
        bitstream::StreamConfig sc{};
        sc.width = cfg->width;
        sc.height = cfg->height;
        sc.maxWidth = cfg->max_width > 0 ? cfg->max_width : cfg->width;
        sc.maxHeight = cfg->max_height > 0 ? cfg->max_height : cfg->height;
        sc.tileColsLog2 = cfg->tile_cols_log2;
        sc.tileRowsLog2 = cfg->tile_rows_log2;
        if (!bitstream::validateTileConfig(sc, cfg->tile_cols_log2, cfg->tile_rows_log2)) {
            createError() =
                "tile_cols_log2/tile_rows_log2 invalid for the frame (reference tile limits / "
                "power-of-two uniform layout)";
            return nullptr;
        }
    }
    Av1GpuEnc* enc = new (std::nothrow) Av1GpuEnc();
    if (enc == nullptr) {
        createError() = "out of memory";
        return nullptr;
    }
    enc->cfg = *cfg;
    enc->externalCudaContext = cfg->cuda_context;
    enc->externalCudaStream = cfg->cuda_stream;
    if (cfg->cuda_context != nullptr) {
        try {
            gpurt::GpuContext probe(static_cast<CUcontext>(cfg->cuda_context),
                                    static_cast<CUstream>(cfg->cuda_stream));
            (void)probe;
        } catch (const std::exception& e) {
            createError() = std::string("failed to adopt external CUDA context: ") + e.what();
            delete enc;
            return nullptr;
        }
    }
    // B2: warm the session's GPU kernel PTX at create instead of the first frame.
    // Match encodeKeyframeTileMono's exact eligibility (pinned 64x64, mono,
    // 8-bit, qp != 0, restoration off, single tile).
    const bool gpu64Eligible = enc->cfg.use_gpu_64x64 != 0 &&
        pipeline::gpuIntra64x64Compiled() && gpurt::deviceCount() > 0 &&
        isPinned64(enc->cfg.width, enc->cfg.height) && enc->cfg.qp != 0 &&
        enc->cfg.bit_depth == 8 && enc->cfg.chroma == AV1_GPU_CHROMA_MONO &&
        enc->cfg.restoration == 0 && enc->cfg.tile_cols_log2 == 0 &&
        enc->cfg.tile_rows_log2 == 0;
    if (gpu64Eligible) {
        if (!pipeline::precompileGpuIntra64()) {
            createError() = "failed to precompile GPU64 kernels at encoder create";
            delete enc;
            return nullptr;
        }
    }
    // P4-12d-2: store the resolved QP bounds (validated above) for the picks.
    enc->rcMinQpAllowed = effMinQp;
    enc->rcMaxQpAllowed = effMaxQp;
    // P4-12i: the resolved CBR tuning knobs (0 = unset -> reference defaults).
    enc->rcUnderShootPct = cfg->undershoot_pct == 0 ? 25 : cfg->undershoot_pct;
    enc->rcOverShootPct = cfg->overshoot_pct == 0 ? 25 : cfg->overshoot_pct;
    enc->rcMaxIntraBitratePct =
        cfg->max_intra_bitrate_pct == 0 ? 300 : cfg->max_intra_bitrate_pct;
    enc->rcMaxInterBitratePct = cfg->max_inter_bitrate_pct == 0 ? 0 : cfg->max_inter_bitrate_pct;
    if (enc->cfg.fps_num == 0) enc->cfg.fps_num = 30;
    if (enc->cfg.fps_den == 0) enc->cfg.fps_den = 1;
    if (enc->cfg.fps_num < 0 || enc->cfg.fps_den < 0) {
        createError() = "fps_num/fps_den must be non-negative";
        delete enc;
        return nullptr;
    }
    // P4-12b: the effective qindex. Rate control off: the fixed --qp path.
    // On: the l15 one-pass CBR keyframe pick over the still surface
    // (frameNumber 0; fps is the normalized session rate).
    enc->effQ = enc->cfg.qp;
    if (enc->cfg.bitrate != 0) {
        const double fps = (double)enc->cfg.fps_num / (double)enc->cfg.fps_den;
        if (enc->cfg.gop_size > 1) {
            // P4-12h: low-delay P carries one stateful one-pass CBR session
            // across frames; the keyframe pick seeds it (cbrSessionInitState).
            l15_rc::cbrSessionInit(enc->cbrSession, enc->cfg.bitrate, enc->cfg.width,
                                   enc->cfg.height, enc->cfg.bit_depth, fps, enc->rcMinQpAllowed,
                                   enc->rcMaxQpAllowed, enc->rcUnderShootPct, enc->rcOverShootPct,
                                   enc->rcMaxIntraBitratePct, enc->rcMaxInterBitratePct);
            enc->cbrStateful = true;
            enc->effQ = l15_rc::cbrSessionPickKeyframe(enc->cbrSession, /*frameNumber*/ 0);
        } else {
            enc->effQ = l15_rc::pickKeyframeQindexCbr(
                enc->cfg.bitrate, enc->cfg.width, enc->cfg.height, enc->cfg.bit_depth, fps,
                /*frameNumber*/ 0, enc->rcMinQpAllowed, enc->rcMaxQpAllowed,
                enc->rcUnderShootPct, enc->rcOverShootPct, enc->rcMaxIntraBitratePct,
                enc->rcMaxInterBitratePct);
        }
    }
    if (enc->cfg.gop_size > 1) {
        // CDEF-4d R10: thread the restoration flag through the low-delay P
        // session (R8/R9 wire the keyframe + P-frame two-pass restoration in
        // the l19 walk).
    enc->lowDelay = l19_encoder::lowDelayPCreate(enc->cfg.gop_size,
                                                 enc->cfg.restoration != 0,
                                                 enc->cfg.width, enc->cfg.height,
                                                 enc->cfg.chroma == AV1_GPU_CHROMA_MONO,
                                                 enc->cfg.bit_depth >= 10,
                                                 enc->cfg.deblock != 0,
                                                 enc->cfg.cdef != 0,
                                                 enc->cfg.chroma == AV1_GPU_CHROMA_444,
                                                 enc->cfg.chroma == AV1_GPU_CHROMA_422,
                                                 enc->cfg.bit_depth);
        if (enc->lowDelay == nullptr) {
            createError() = "low-delay P session state allocation failed";
            delete enc;
            return nullptr;
        }
    }
    return enc;
}

int av1_gpu_enc_send_frame(Av1GpuEnc* enc, const void* y, const void* u, const void* v,
                           const int strides[3], int64_t pts) {
    if (enc == nullptr) return AV1_GPU_ENC_ERR_INVALID;
    std::unique_ptr<gpurt::GpuContext> adopted;
    if (enc->externalCudaContext != nullptr) {
        try {
            adopted = std::make_unique<gpurt::GpuContext>(
                static_cast<CUcontext>(enc->externalCudaContext),
                static_cast<CUstream>(enc->externalCudaStream));
        } catch (const std::exception& e) {
            setError(enc, std::string("failed to adopt external CUDA context: ") + e.what());
            return AV1_GPU_ENC_ERR_INVALID;
        }
    }
    const bool allIntraMulti = enc->cfg.gop_size == 0;
    // P4-6 F1: the low-delay P session shares the multi-frame queue/flush
    // contract (one TU queued per frame, AGAIN until the flush marker, EOF).
    const bool multiFrameSession = allIntraMulti || enc->cfg.gop_size > 1;
    // P4-6: flush/EOS marker (send_frame with y == u == v == NULL) on the
    // multi-frame all-intra session; receive_packet returns EOF after the
    // queued per-frame TUs are drained.
    if (multiFrameSession && y == nullptr && u == nullptr && v == nullptr) {
        if (enc->eos) {
            setError(enc, "session already flushed");
            return AV1_GPU_ENC_ERR_STATE;
        }
        enc->eos = true;
        enc->lastError.clear();
        return AV1_GPU_ENC_OK;
    }
    if (enc->eos) {
        setError(enc, "session already flushed");
        return AV1_GPU_ENC_ERR_STATE;
    }
    if (!multiFrameSession && enc->haveFrame) {
        setError(enc, "single-frame session: a frame was already sent");
        return AV1_GPU_ENC_ERR_STATE;
    }
    if (y == nullptr) {
        setError(enc, "y plane is NULL");
        return AV1_GPU_ENC_ERR_INVALID;
    }
    if (enc->cfg.chroma == AV1_GPU_CHROMA_MONO) {
        if (u != nullptr || v != nullptr) {
            setError(enc, "mono frame requires u == v == NULL");
            return AV1_GPU_ENC_ERR_INVALID;
        }
    } else if (u == nullptr || v == nullptr) {
        setError(enc, "4:2:0 frame requires u and v planes");
        return AV1_GPU_ENC_ERR_INVALID;
    }
    const int W = enc->cfg.width, H = enc->cfg.height;
    const bool hbd10 = enc->cfg.bit_depth >= 10;
    const bool is444 = enc->cfg.chroma == AV1_GPU_CHROMA_444;
    // 8-bit: strides are in bytes == samples. 10-bit: strides are in bytes
    // (2 bytes/sample yuv420p10le little-endian).
    int ys = hbd10 ? W * 2 : W,
        us = hbd10 ? (is444 ? W * 2 : (W / 2) * 2) : (is444 ? W : W / 2),
        vs = hbd10 ? (is444 ? W * 2 : (W / 2) * 2) : (is444 ? W : W / 2);
    if (strides != nullptr) {
        ys = strides[0];
        us = strides[1];
        vs = strides[2];
        if (ys < (hbd10 ? W * 2 : W)) {
            setError(enc, "y stride must be >= width");
            return AV1_GPU_ENC_ERR_INVALID;
        }
        const int cwNeed = is444 ? W : W / 2;
        if (enc->cfg.chroma != AV1_GPU_CHROMA_MONO &&
            (us < (hbd10 ? cwNeed * 2 : cwNeed) || vs < (hbd10 ? cwNeed * 2 : cwNeed))) {
            setError(enc, "u/v stride must be >= width/2");
            return AV1_GPU_ENC_ERR_INVALID;
        }
        if (hbd10 && ((ys & 1) != 0 || (us & 1) != 0 || (vs & 1) != 0)) {
            setError(enc, "10-bit strides must be even byte counts (2 bytes/sample)");
            return AV1_GPU_ENC_ERR_INVALID;
        }
    }
    const std::uint8_t* yp = static_cast<const std::uint8_t*>(y);
    if (enc->cfg.gop_size > 1) {
        // P4-6 F1: low-delay P chain (64x64-grid; chroma formats per create).
        if (!emitLowDelayFrame(enc, yp, static_cast<const std::uint8_t*>(u),
                               static_cast<const std::uint8_t*>(v), ys, us, vs, pts)) {
            setError(enc, "low-delay P frame encode failed");
            return AV1_GPU_ENC_ERR_UNSUPPORTED;
        }
        ++enc->framesSent;
        enc->haveFrame = true;
        enc->lastError.clear();
        return AV1_GPU_ENC_OK;
    }
    // P4-9: lossless keyframes use the generic keyframe grid walk (the pinned
    // 64x64 decision walk is the q100 lossy path).
    // CDEF-4d R4b-2: --restoration runs the two-pass orchestration in
    // encodeKeyframeTileGrid (single tile) or encodeKeyframeTilesGrid
    // (multi-tile), so a restoration frame takes the generic-grid path even at
    // 64x64 (the pinned decision walk has no restoration hook yet). The
    // restorationDriveFrame surface covers all 64x64 units of the frame.
    const bool pinned = isPinned64(W, H) && enc->cfg.qp != 0 && !hbd10 &&
                        enc->cfg.restoration == 0 && enc->cfg.chroma != AV1_GPU_CHROMA_444 &&
                        enc->cfg.chroma != AV1_GPU_CHROMA_422;
    const bool multiTile = (enc->cfg.tile_cols_log2 != 0 || enc->cfg.tile_rows_log2 != 0);
    std::vector<std::vector<std::uint8_t>> tiles;
    bool ok = false;
    if (hbd10) {
        if (multiTile) {
            ok = encodeKeyframeTilesGrid10(enc, yp, static_cast<const std::uint8_t*>(u),
                                           static_cast<const std::uint8_t*>(v), ys, us, vs,
                                           &tiles);
        } else {
            std::vector<std::uint8_t> tile;
            ok = encodeKeyframeTileGrid10(enc, yp, static_cast<const std::uint8_t*>(u),
                                          static_cast<const std::uint8_t*>(v), ys, us, vs,
                                          &tile);
            if (ok && !tile.empty()) tiles.push_back(std::move(tile));
        }
    } else if (multiTile) {
        const std::uint8_t* up = static_cast<const std::uint8_t*>(u);
        const std::uint8_t* vp = static_cast<const std::uint8_t*>(v);
        ok = (enc->cfg.chroma == AV1_GPU_CHROMA_MONO)
                 ? encodeKeyframeTilesGrid(enc, yp, nullptr, nullptr, ys, 0, 0, 1, &tiles)
                 : encodeKeyframeTilesGrid(enc, yp, up, vp, ys, us, vs, 0, &tiles);
    } else {
        std::vector<std::uint8_t> tile;
        if (enc->cfg.chroma == AV1_GPU_CHROMA_MONO) {
            ok = pinned ? encodeKeyframeTileMono(enc, yp, ys, &tile)
                        : encodeKeyframeTileGrid(enc, yp, nullptr, nullptr, ys, 0, 0, 1, &tile);
        } else {
            const std::uint8_t* up = static_cast<const std::uint8_t*>(u);
            const std::uint8_t* vp = static_cast<const std::uint8_t*>(v);
            ok = pinned ? encodeKeyframeTile420(enc, yp, up, vp, ys, us, vs, &tile)
                        : encodeKeyframeTileGrid(enc, yp, up, vp, ys, us, vs, 0, &tile);
        }
        if (ok && !tile.empty()) tiles.push_back(std::move(tile));
    }
    if (!ok || tiles.empty() || tiles[0].empty()) {
        setError(enc, "keyframe walk/assembly failed");
        return AV1_GPU_ENC_ERR_UNSUPPORTED;
    }
    const int monochrome = enc->cfg.chroma == AV1_GPU_CHROMA_MONO ? 1 : 0;
    // P3-9a/P3-9b: the 8-bit generic keyframe grid codes TX_MODE_SELECT with
    // the full 64x64-leaf luma transform-depth search (depth 0..2); the pinned
    // 64x64 legacy walk and the HBD grid keep TX_MODE_LARGEST (byte-identical,
    // no tx_size symbols).
    const int kfTxSelect = (!hbd10 && !pinned) ? 1 : 0;
    if (allIntraMulti) {
        if (!emitAllIntraFrame(enc, monochrome, tiles, pts, kfTxSelect)) {
            setError(enc, "multi-frame all-intra TU assembly failed");
            return AV1_GPU_ENC_ERR_UNSUPPORTED;
        }
        ++enc->framesSent;
        enc->haveFrame = true;
    } else {
        const bool asmOk = multiTile
                               ? assembleLegacyTiles(enc, monochrome, tiles, kfTxSelect)
                               : assembleLegacySingle(enc, monochrome, tiles[0], kfTxSelect);
        if (!asmOk) {
            setError(enc, "keyframe assembly failed");
            return AV1_GPU_ENC_ERR_UNSUPPORTED;
        }
        enc->haveFrame = true;
        enc->delivered = false;
        enc->pts = pts;
    }
    enc->lastError.clear();
    return AV1_GPU_ENC_OK;
}

int av1_gpu_enc_receive_packet(Av1GpuEnc* enc, uint8_t** buf, size_t* size, int64_t* pts) {
    if (enc == nullptr || buf == nullptr || size == nullptr) return AV1_GPU_ENC_ERR_INVALID;
    if (enc->cfg.gop_size != 1) {
        // P4-6 multi-frame all-intra: one queued TU per KEY_FRAME, then AGAIN
        // until the flush marker, then EOF.
        if (enc->pendingCursor < enc->pending.size()) {
            Av1GpuEnc::QueuedPacket& q = enc->pending[enc->pendingCursor++];
            enc->packet = std::move(q.data);
            enc->pts = q.pts;
            *buf = enc->packet.data();
            *size = enc->packet.size();
            if (pts != nullptr) *pts = enc->pts;
            if (enc->pendingCursor == enc->pending.size()) {
                enc->pending.clear();
                enc->pendingCursor = 0;
            }
            return AV1_GPU_ENC_OK;
        }
        if (enc->eos) return AV1_GPU_ENC_EOF;
        return AV1_GPU_ENC_AGAIN;
    }
    if (!enc->haveFrame) return AV1_GPU_ENC_AGAIN;
    if (enc->delivered) return AV1_GPU_ENC_EOF;
    enc->delivered = true;
    *buf = enc->packet.data();
    *size = enc->packet.size();
    if (pts != nullptr) *pts = enc->pts;
    return AV1_GPU_ENC_OK;
}

int av1_gpu_enc_recon(Av1GpuEnc* enc, const uint8_t** y, const uint8_t** u, const uint8_t** v,
                      int* width, int* height) {
    if (enc == nullptr || y == nullptr || width == nullptr || height == nullptr)
        return AV1_GPU_ENC_ERR_INVALID;
    if (!enc->haveFrame) {
        setError(enc, "no frame has been encoded yet");
        return AV1_GPU_ENC_ERR_STATE;
    }
    if (enc->cfg.bit_depth >= 10) {
        // P4-10a: 16-bit samples exposed as yuv420p10le bytes (2 bytes/sample
        // little-endian; host byte order is LE on the supported targets).
        *y = reinterpret_cast<const std::uint8_t*>(enc->reconY16.data());
        if (enc->cfg.chroma == AV1_GPU_CHROMA_MONO) {
            if (u != nullptr) *u = nullptr;
            if (v != nullptr) *v = nullptr;
        } else {
            if (u != nullptr) *u = reinterpret_cast<const std::uint8_t*>(enc->reconU16.data());
            if (v != nullptr) *v = reinterpret_cast<const std::uint8_t*>(enc->reconV16.data());
        }
    } else {
        *y = enc->reconY.data();
        if (enc->cfg.chroma == AV1_GPU_CHROMA_MONO) {
            if (u != nullptr) *u = nullptr;
            if (v != nullptr) *v = nullptr;
        } else {
            if (u != nullptr) *u = enc->reconU.data();
            if (v != nullptr) *v = enc->reconV.data();
        }
    }
    *width = enc->cfg.width;
    *height = enc->cfg.height;
    return AV1_GPU_ENC_OK;
}

void av1_gpu_enc_destroy(Av1GpuEnc* enc) {
    if (enc == nullptr) return;
    if (enc->lowDelay != nullptr) l19_encoder::lowDelayPDestroy(enc->lowDelay);
    delete enc;
}

}  // extern "C"
