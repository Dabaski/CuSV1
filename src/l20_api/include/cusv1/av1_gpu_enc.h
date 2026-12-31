/* CuSV1 AV1 encoder C ABI (P4-8).
 *
 * The stable C boundary FFmpeg's native encoder will call (docs/
 * ffmpeg_integration.md "Prerequisite: the encoder-core C contract"): an
 * opaque Av1GpuEnc handle created from an Av1GpuCfg, frames pushed with
 * av1_gpu_enc_send_frame, complete temporal units pulled with
 * av1_gpu_enc_receive_packet, then av1_gpu_enc_destroy.
 *
 * P4-8 + P4-3 surface (single-frame keyframe):
 *   - 64x64 8-bit 4:2:0/monochrome: the pinned l6 decision/keyframe walks
 *     (encodeFrameChromaQ / encodeFrameAuto64x64Q) - the committed 64x64
 *     artifacts stay byte-identical;
 *   - P4-3 generic keyframe tree walk (encodeFrameKeyframeGridQ) for other
 *     geometries, 8-bit 4:2:0 or monochrome: width/height multiples of 8,
 *     max(W,H) <= 4096; 64x64 SB roots with recursive 16x16 and 8x8
 *     partial-edge leaves so every multiple-of-8 dimension is covered for
 *     lossless and lossy keyframes;
 *   - qindex (cfg.qp) 0..255; qp 0 = lossless keyframes and lossless low-delay P
 *     (coded_lossless/all_lossless q0 header, ONLY_4X4 4x4 WHT walk over the
 *     generic keyframe grid geometry including partial-edge 16x16 and 8x8
 *     leaves and multi-tile keyframes);
 *   - Checkpoint 1 4:4:4 slices 1-12: chroma AV1_GPU_CHROMA_444, 8-bit and
 *     10-bit keyframes (lossless and lossy) on the generic keyframe grid,
 *     single-tile and multi-tile (single-frame and all-intra multi-frame);
 *     HIGH profile, subsampling 0/0, C444/C444p10 y4m input; deblock, CDEF and
 *     restoration are wired for lossy 4:4:4 keyframes on the generic grid and
 *     on 64-multiple dimensions.
 *     8-bit and 10-bit low-delay P are wired for 4:4:4 (zero-MV LAST
 *     prediction; lossless WHT4x4 or lossy TX_64X64/TX_32X32 residual with the
 *     full filter chain, 64x64 multi-tile grids). 12-bit 4:4:4 keyframes are
 *     wired (PROFESSIONAL profile, lossless/lossy, single/multi-tile, generic
 *     grid; deblock, CDEF and restoration wired for lossy 12-bit keyframes),
 *     zero-MV low-delay P is wired for 12-bit 4:4:4/4:2:2; 12-bit 4:2:0 and
 *     monochrome keyframes and low-delay P are wired (PROFESSIONAL profile,
 *     8-bit-downshifted P decision for 4:2:0/mono).
 *   - Checkpoint 1 4:2:2 slices 1-10: chroma AV1_GPU_CHROMA_422, 8-bit and
 *     10-bit lossless and lossy keyframes on the generic keyframe grid,
 *     single-tile and multi-tile (single-frame and all-intra multi-frame).
 *     Lossless leaves are 64x64 (BLOCK_8X16 chroma), 16x16 (BLOCK_8X16) and
 *     8x8 (BLOCK_4X8). Lossy leaves are: a 64x64 luma leaf mapping to a 32x64
 *     chroma block coded as two TX_32X32 DCT_DCT TUs; a 16x16 leaf mapping to
 *     an 8x16 chroma block coded as one TX_8X16 TU; and an 8x8 leaf mapping to
 *     a 4x8 chroma block coded as one TX_4X8 TU per plane. Deblock, CDEF and
 *     restoration are wired for lossy 4:2:2 on both the 64-multiple and
 *     partial-edge grids. PROFESSIONAL profile, subsampling 1/0, C422/C422p10
 *     y4m input. 8-bit and 10-bit low-delay P is wired for 4:2:2 (zero-MV
 *     LAST prediction; lossless WHT4x4 or lossy TX_64X64/TX_32X32 residual
 *     with the full filter chain, 64x64 multi-tile grids). 12-bit 4:2:2
 *     keyframes are wired (PROFESSIONAL profile, lossless/lossy, single/multi-
 *     tile, generic grid; 12-bit low-delay P and in-loop filters are refused).
 *   - Checkpoint 1 partial-edge in-loop filters: CDEF builds the forced
 *     keyframe-tree mi-grid (64x64 roots plus 16x16 and 8x8 leaves) and clamps filter
 *     blocks at the frame edge; restoration uses ceil unit counts and a
 *     single search segment covering every unit of each plane. Deblock, CDEF
 *     and restoration are all wired on partial-edge 4:2:0, 4:4:4 and 4:2:2
 *     keyframes at both bit depths. Every multiple-of-8 dimension is covered
 *     via 8x8 partial-edge leaves (width/height residues 8 or 24 mod 64);
 *     lossless CFL is written only for a 4x4 chroma block. Multi-tile
 *     keyframes also accept partial-
 *     edge grids: tile boundaries sit on 64-px SB multiples, the last tile
 *     column/row is clamped to the frame edge, and partial SBs/leaves inside
 *     the last tiles use the same generic walk.
 *   - gop_size == 1: legacy single-frame still_picture=1 session - send_frame
 *     encodes synchronously, receive_packet returns the single complete
 *     temporal unit (TD + SPS + OBU_FRAME) once, then AV1_GPU_ENC_EOF; a
 *     second send_frame is a state error.
 *   - gop_size == 0 (P4-6 F0): multi-frame all-intra session. Every sent frame
 *     is a KEY_FRAME; send_frame encodes it synchronously into its own
 *     temporal unit (TD + SPS + OBU_FRAME, the SPS repeated on every
 *     KEY_FRAME per the reference packetizer, still_picture=0) and queues it;
 *     receive_packet returns one queued TU per call with its pts, then
 *     AV1_GPU_ENC_AGAIN until the caller signals end of stream with
 *     send_frame(enc, NULL, NULL, NULL, NULL, 0), after which the drained
 *     session returns AV1_GPU_ENC_EOF. All-intra KEY_FRAMEs refresh all 8
 *     reference slots (refresh_frame_mask 0xFF), infer primary_ref_frame =
 *     PRIMARY_REF_NONE and reset the CDFs (fresh default EcFrameContext per
 *     frame); the RPS/header state comes from pipeline::pd::generateRpsInfo.
 *   - gop_size > 1 (P4-6 F1): low-delay P session. Every gop_size-th frame is
 *     a KEY_FRAME (refresh_mask 0xFF, primary_ref PRIMARY_REF_NONE, fresh
 *     default CDFs saved with reset counters); the other frames are
 *     single-reference LAST P_SLICE frames (primary_ref_frame 0,
 *     refresh_frame_context BACKWARD, LD-CQP RPS refresh masks cycling
 *     0x02/0x04/0x01, carried adapted CDFs with symbol counters reset between
*     frames, per-tile full-RD searched 64x64 leaves emitted as carried
 *     TX_MODE_SELECT syntax). Same queue/flush/EOF contract as gop_size == 0
 *     (multi-frame: one TU per sent frame, AGAIN until the flush marker, EOF).
 *     F1 surface: 4:2:0 or monochrome, 8-bit, qp 0..255 (q0 = lossless), any
 *     positive fps, level 0..63, power-of-two grids of 64x64 tiles up to 128
 *     tiles, SPS max within the single-tile limits. 8-bit and 10-bit
 *     4:4:4/4:2:2 P frames are also wired (zero-MV LAST prediction; lossless
 *     WHT4x4 or lossy TX_64X64/TX_32X32 residual with the full filter chain).
 *   - P4-4 additive (tile_cols_log2/tile_rows_log2 at the tail): uniform
 *     multi-tile keyframe encoding (reference get_tile_limits / setTileInfo /
 *     write_tile_info / tile group layout). 0/0 keeps the single-tile path
 *     byte-identical. Non-zero log2 values select the multi-tile keyframe
 *     grid walk on the full-SB tile surface (width/height multiples of 64,
 *     power-of-two tile counts satisfying the reference tile limits): each
 *     tile has fresh default CDFs, tile-local partition/NA contexts and
 *     tile-relative prediction availability, and the OBU_FRAME carries the
 *     tile group header + LE tile size-1 prefixes. Single-frame still-picture
*     keyframes (gop_size == 1) and all-intra multi-frame (gop_size == 0);
*     low-delay P (gop_size > 1) uses its internal 64x64 tile grid; explicit
*     tile log2 values must be 0 or match that grid.
 * Reserved (must be 0, refused otherwise): crf, preset. bitrate is wired
 * (P4-12b / P4-12c F0-1): a positive bitrate enables the one-pass CBR keyframe
 * rate control on the 8-bit keyframe surfaces (the l15 RC pick sets base_q_idx)
 * - single-frame still (gop_size == 1) and all-intra multi-frame (gop_size ==
 * 0; the reference's all-intra CBR forces every frame after frame 0 to frame
 * 0's qindex). Low-delay P / 10-bit / lossless with bitrate are refused
 * (named). The
 * FFmpeg target's Av1GpuCfg fields are kept verbatim;
 * chroma/bit_depth/level/max_width/max_height/tile_cols_log2/tile_rows_log2 are additive at the tail.
 */
#ifndef CUSV1_AV1_GPU_ENC_H
#define CUSV1_AV1_GPU_ENC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CUSV1_VERSION_MAJOR 0
#define CUSV1_VERSION_MINOR 4
#define CUSV1_VERSION_PATCH 0
#define CUSV1_VERSION_STRING "0.4.0"

/* Result codes: 0 success, negatives errors, 1 = receive "no packet yet". */
#define AV1_GPU_ENC_OK 0
#define AV1_GPU_ENC_AGAIN 1
#define AV1_GPU_ENC_ERR_INVALID (-1)
#define AV1_GPU_ENC_ERR_STATE (-2)
#define AV1_GPU_ENC_ERR_NOMEM (-3)
#define AV1_GPU_ENC_ERR_UNSUPPORTED (-4)
#define AV1_GPU_ENC_EOF (-5)

/* cfg.chroma values. */
#define AV1_GPU_CHROMA_420 0
#define AV1_GPU_CHROMA_MONO 1
#define AV1_GPU_CHROMA_444 2
#define AV1_GPU_CHROMA_422 3

typedef struct Av1GpuCfg {
    int width, height; /* coded dimensions; P4-8 keyframe walk: 64x64 only */
    int fps_num, fps_den; /* timebase; 0/0 defaults to 30/1 */
    int bitrate; /* one-pass CBR keyframe rate control (P4-12b / P4-12c F0-1): 0 = off; positive = bits/sec target (8-bit keyframes; single-frame still gop_size 1 + all-intra multi-frame gop_size 0; low-delay P is F1) */
    int crf; /* reserved (P4-12e); must be 0 */
    int qp; /* base_q_idx (qindex) 0..255; 0 = lossless keyframes (P4-9) */
    int preset; /* reserved (mode_config conveyor, P4-6); must be 0 */
    int gop_size; /* 1 = single-frame still_picture=1; 0 = multi-frame all-intra; >1 = low-delay P GOP length (F1) */
    int chroma; /* AV1_GPU_CHROMA_420, _MONO, _444 or _422 (8-bit and 10-bit
                 * 4:4:4 use HIGH profile; 4:2:2 and 12-bit 4:2:0/4:2:2/4:4:4 use
                 * PROFESSIONAL profile) */
	int bit_depth; /* 8 = P4-8; 10 = P4-10 (keyframes and low-delay P; 4:2:0/mono P decision uses 8-bit downshifted planes, 4:4:4/4:2:2 use zero-MV); 12 = 12-bit 4:2:0/4:2:2/4:4:4/monochrome keyframes and low-delay P (PROFESSIONAL profile, lossless/lossy, deblock/CDEF/restoration; 4:4:4/4:2:2 zero-MV P and 4:2:0/mono 8-bit-downshifted-decision P on 64x64 tile grid) */
    /* P4-2 additive (not part of the FFmpeg target): level derivation inputs.
     * level is the reference static_config.level encoding: 0 = derive from the
     * SPS max dims + fps (default), 20..63 = explicit major*10+minor. Empty or
     * must be a valid level (major 2..6, minor 0..3); max_width/max_height are
     * the SPS max frame dims, 0 = same as width/height (allowing a larger SPS
     * max than the coded frame, frame_size_override_flag = 1). */
    int level;
    int max_width, max_height;
    /* P4-4 additive: uniform tile spacing log2 counts (0 = one tile).
     * 0..6; validated against the reference tile limits on the coded frame
     * dims. Non-zero values require width/height multiples of 64 and are
     * supported for keyframes (gop_size == 1 or 0); low-delay P requires
     * 0/0 or its internal 64x64 tile grid. */
    int tile_cols_log2;
    int tile_rows_log2;
    /* P5-3b additive: loop deblocking of the keyframe recon. 0 = off (every
     * pre-P5-3b stream byte-identical); 1 = pick the filter levels by Q
     * (pickFilterLevelByQ over the frame qindex), deblock the recon in place
     * and declare the picked levels in the frame header.
     * 8/10-bit 4:2:0 or monochrome keyframes (gop_size 1 or 0) and low-delay P
     * (gop_size > 1), single-tile or explicit multi-tile, with width/height
     * multiples of 64. Lossless frames accept the flag and bypass deblock
     * (coded_lossless disables DLF in the reference).
     */
    int deblock;
    /* P5 CDEF-1b additive: CDEF application on the keyframe recon. 0 = off
     * (every pre-CDEF stream byte-identical); 1 = pick the strength by Q
     * (pickCdefFromQp over the frame qindex, the reference use_qp_strength
     * path), filter the recon in place and declare the picked strength in the
     * frame header (SPS enable_cdef = 1).
     * 8/10-bit 4:2:0 or monochrome keyframes (gop_size 1 or 0) and low-delay P
     * (gop_size > 1), single-tile or explicit multi-tile, with width/height
     * multiples of 64. Lossless frames accept the flag and bypass CDEF
     * (coded_lossless disables CDEF in the reference).
     */
    int cdef;
    /* CDEF-4d R4b-2 additive: loop restoration of the keyframe recon. 0 = off
     * (every pre-R4b-2 stream byte-identical); 1 = run the two-pass restoration
     * orchestration (pass 1 builds the recon, restorationDriveFrame searches +
     * filters it, pass 2 emits the restoration coefficients), filter the recon
     * and declare the per-plane restoration type/unit size in the frame header
     * (SPS enable_restoration = 1).
     * Supported for 8/10-bit 4:2:0 or monochrome single-frame keyframes and
     * all-intra multi-frame (including explicit multi-tile keyframe/all-intra
     * grids), and for low-delay P (8-bit and 10-bit, including multi-tile
     * low-delay P grids), with width/height multiples of 64.
     * The 10-bit/12-bit search runs on the real bit-depth planes (highbd
     * Wiener stats, projection error and SSE) and applies the selected
     * coefficients to the real recon.
     * Lossless frames accept the flag and bypass restoration (all_lossless
     * disables frame-level restoration in the reference).
     */
    int restoration;
    /* P4-12d-1 additive: rate-control QP bounds (the reference's
     * min_qp_allowed / max_qp_allowed, EbSvtAv1Enc.h:417/420). 0 = unset
     * (the reference default: min resolves to 4 in rate-control mode per
     * enc_handle.c:4533, max resolves to 63 per enc_settings.c:954);
     * explicit values are 0..63 (create refuses out-of-range / inverted
     * resolved bounds, mirroring enc_settings.c:375-383). The bounds gate
     * the one-pass CBR pick only; the fixed --qp path is not clamped (the
     * reference's fixed-qindex path does not consume them). */
    int min_qp_allowed;
    int max_qp_allowed;
    /* P4-12i additive: one-pass CBR tuning knobs mirroring the reference
     * undershoot-pct / overshoot-pct / max-intra-bitrate-pct /
     * max-inter-bitrate-pct options (enc_settings.c:975-979, :2264-2268).
     * 0 = unset -> the reference-resolved defaults (25 / 25 / 300 / 0).
     * Explicit values: undershoot_pct and overshoot_pct 1..100 (0 is the
     * unset default, so the reference's "disable the tolerance" 0 value is not
     * expressible); max_intra_bitrate_pct 1..1000; max_inter_bitrate_pct
     * 1..100 (0 = the reference default of no inter cap). Tuning options are
     * only meaningful with bitrate != 0: create refuses them when rate
     * control is off, mirroring their CBR-only reference applicability. */
    int undershoot_pct;
    int overshoot_pct;
    int max_intra_bitrate_pct;
    int max_inter_bitrate_pct;
    /* FFmpeg Phase 1: optional externally-owned CUDA context/stream.
     * NULL cuda_context keeps the gpurt self-owned default context (every
     * pre-adoption stream byte-identical). Non-NULL causes each GPU-using
     * encoder operation to adopt the caller's CUcontext on the calling thread
     * for that operation (the caller owns and must keep it alive until
     * av1_gpu_enc_destroy); cuda_stream is the optional CUstream used by
     * async launches and requires cuda_context. This per-operation scope
     * matches FFmpeg, which may call init/encode/close on different threads.
     * Passed as void* so the public header does not include cuda.h. */
    void* cuda_context;
    void* cuda_stream;
    /* C1 experimental 64x64 monochrome all-intra GPU path. 0 = host
     * (default; pre-change streams unchanged); 1 = GPU when this build was
     * compiled with AV1_ENABLE_GPU_64X64 and a CUDA device is available,
     * otherwise the same host path runs. */
    int use_gpu_64x64;
} Av1GpuCfg;

typedef struct Av1GpuEnc Av1GpuEnc;

typedef struct Av1GpuPacket {
    uint8_t* data; /* complete temporal unit (OBU sequence); owned by the encoder */
    size_t size;
    int64_t pts;
    int keyframe;
} Av1GpuPacket;

/* Create a single-frame keyframe encode session. Returns NULL on an invalid
 * or unsupported config; av1_gpu_enc_last_create_error() then names the
 * reason (static string, valid until the next create call). */
Av1GpuEnc* av1_gpu_enc_create(const Av1GpuCfg* cfg);

/* Queue and encode one host frame. y is width*height bytes; u/v are
 * (width/2)*(height/2) bytes for 4:2:0 and must be NULL for mono. strides is
 * either NULL (tightly packed) or {y_stride, u_stride, v_stride} in bytes
 * (>= the plane width). pts is returned with the packet. gop_size == 1: a
 * second send_frame on one session returns AV1_GPU_ENC_ERR_STATE. gop_size
 * == 0 or > 1: any number of frames may be sent; send_frame(enc, NULL, NULL,
 * NULL, NULL, 0) is the end-of-stream flush marker. Returns AV1_GPU_ENC_OK
 * or a negative error code; av1_gpu_enc_last_error() names the reason. */
int av1_gpu_enc_send_frame(Av1GpuEnc* enc, const void* y, const void* u, const void* v,
                           const int strides[3], int64_t pts);

/* Pull the next complete temporal unit. Returns AV1_GPU_ENC_OK and sets
 * *buf/*size/*pts (the buffer is owned by the encoder and stays valid until
 * the next send_frame/receive_packet/destroy); AV1_GPU_ENC_AGAIN when the
 * encoder has no packet yet (call send_frame first; multi-frame gop_size == 0
 * or > 1: after the queue drained but before the flush marker);
 * AV1_GPU_ENC_EOF after the
 * single-frame packet was already returned or after a flushed multi-frame
 * session's queue drained. */
int av1_gpu_enc_receive_packet(Av1GpuEnc* enc, uint8_t** buf, size_t* size, int64_t* pts);

/* P4-8 additive (not part of the FFmpeg target): after a successful
 * send_frame, the session's reconstructed frame is readable for the
 * content-1:1 / --recon check (multi-frame: the most recently sent frame;
 * the CLI reads it per frame right after each send). *u/*v are NULL for mono.
 * For 4:4:4 the U/V planes are full width*height samples (and the CLI writes
 * them full-size after each Y plane).
 * The plane buffers are owned by the encoder and valid until destroy.
 * Returns AV1_GPU_ENC_OK or AV1_GPU_ENC_ERR_STATE when no frame has been
 * encoded yet. */
int av1_gpu_enc_recon(Av1GpuEnc* enc, const uint8_t** y, const uint8_t** u, const uint8_t** v,
                      int* width, int* height);

/* Release the session (NULL is a no-op). */
void av1_gpu_enc_destroy(Av1GpuEnc* enc);

/* Library version string (CUSV1_VERSION_STRING). */
const char* av1_gpu_enc_version(void);

/* Last error message for the most recent failed call on this encoder (or the
 * most recent failed create when enc is NULL). Never returns NULL. */
const char* av1_gpu_enc_last_error(const Av1GpuEnc* enc);

/* Reason of the most recent failed av1_gpu_enc_create. Never NULL. */
const char* av1_gpu_enc_last_create_error(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* CUSV1_AV1_GPU_ENC_H */
