/* CuSV1 AV1 encoder C ABI (P4-8; contract refreshed 2026-12-31, P4-12t).
 *
 * The stable C boundary FFmpeg's native encoder will call (docs/
 * ffmpeg_integration.md "Prerequisite: the encoder-core C contract"): an
 * opaque Av1GpuEnc handle created from an Av1GpuCfg, frames pushed with
 * av1_gpu_enc_send_frame, complete temporal units pulled with
 * av1_gpu_enc_receive_packet, then av1_gpu_enc_destroy.
 *
 * Keyframe surface (single-frame still, all-intra multi-frame, multi-tile):
 *   - 64x64 8-bit 4:2:0/monochrome qp != 0 without restoration: the pinned l6
 *     searched intra decision/keyframe walks (encodeFrameChromaQ /
 *     encodeFrameAuto64x64Q) - the committed 64x64 artifacts stay
 *     byte-identical;
 *   - generic keyframe grid walk (encodeFrameKeyframeGridQ /
 *     encodeFrameKeyframeGridHbd10Q) for every other accepted geometry:
 *     width/height multiples of 8, max(W,H) <= 4096; 64x64 SB roots with
 *     recursive 16x16 and 8x8 partial-edge leaves so every multiple-of-8
 *     dimension is covered for lossless and lossy keyframes at 8/10/12-bit
 *     4:2:0, monochrome, 4:4:4 and 4:2:2. The generic grid uses DC_PRED luma
 *     and UV_DC_PRED chroma leaves: the reference-shaped intra mode search is
 *     not wired on the generic grid (named limitation);
 *   - chroma AV1_GPU_CHROMA_420, _MONO, _444 and _422; 8-bit and 10-bit 4:4:4
 *     use HIGH profile, 4:2:2 and 12-bit 4:2:0/4:2:2/4:4:4 use PROFESSIONAL;
 *   - qindex (cfg.qp) 0..255; qp 0 = lossless keyframes and lossless low-delay
 *     P (coded_lossless/all_lossless q0 header, ONLY_4X4 4x4 WHT walk);
 *   - 8/10/12-bit 4:2:0, monochrome, 4:4:4 and 4:2:2 keyframes are wired for
 *     lossless and lossy, single-tile and multi-tile, single-frame and
 *     all-intra multi-frame; lossless uses 4x4 WHT TUs (8x8 partial-edge
 *     leaves included); 64-multiple lossy leaves use TX_64X64 luma and
 *     TX_32X32 chroma TUs (4:4:4: four chroma TUs per plane; 4:2:2: two),
 *     partial-edge 16x16/8x8 leaves use TX_16X16 / TX_8X8 / TX_8X16 / TX_4X8
 *     shapes as documented in docs/layers.md;
 *   - deblock, CDEF and restoration are wired on lossy 8/10/12-bit keyframes
 *     of every accepted chroma format, on both the 64-multiple and the
 *     partial-edge grids, single-tile and multi-tile; lossless frames accept
 *     the flags and bypass the filters; partial-edge CDEF builds the forced
 *     keyframe-tree mi-grid and clamps filter blocks at the frame edge and
 *     restoration uses ceil unit counts over one search segment per plane.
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
 *     frames, per-tile searched 64x64 leaves emitted as carried
 *     TX_MODE_SELECT syntax). Same queue/flush/EOF contract as gop_size == 0
 *     (multi-frame: one TU per sent frame, AGAIN until the flush marker, EOF).
 *     F1 surface: 8/10/12-bit 4:2:0, monochrome, 4:4:4 and 4:2:2; qp 0..255
 *     (q0 = lossless), any positive fps, level 0..63, 64x64 tile grids up to
 *     128 tiles, SPS max within the single-tile limits.
 *     - 8-bit 4:2:0/mono: searched full-RD 64x64 leaves (candidate injection,
 *       full-RD choice, skip and luma TX depth 0/1).
 *     - 10/12-bit 4:2:0/mono: 8-bit-downshifted proxy decision + real
 *       HBD-plane candidate re-rank (HBD prediction, reconstructive HBD
 *       scoring, skip, luma TX depth 0/1; qp 0 uses real-plane WHT bits).
 *     - 8/10/12-bit 4:4:4/4:2:2: searched P leaf; the 4:2:0-proxy candidate
 *       set is re-ranked on the real planes (real 8-bit or HBD plane scoring,
 *       skip, luma TX depth 0/1), prediction/symbols/residual on the real
 *       format.
 *     - lossless leaves code 4x4 WHT TUs; lossy leaves code TX_64X64 luma and
 *       TX_32X32 chroma TUs (TX depth 0/1 for luma), DCT_DCT only (no
 *       multi-type TXT search); deblock, CDEF and restoration are wired on
 *       all low-delay P formats (lossless bypasses the filters).
 *     - frame-level global motion: TRANSLATION on every tile grid; ROTZOOM
 *       when the warped footprint of every 64x64 tile fits its 128-px padded
 *       reference window (8-bit 4:2:0/mono, 8-bit 4:4:4/4:2:2 and 10/12-bit
 *       4:2:0/mono/4:4:4/4:2:2). On ROTZOOM frames every leaf is coded
 *       GLOBALMV at the tile-centre global MV, predicted through the
 *       windowed warp, with skip and luma TX depth decided on the real planes.
 *       AFFINE is not produced by the gm_level 2 estimator. The 64x64 8-bit
 *       4:2:0/mono session without filters keeps the legacy pinned identity-GM
 *       64x64 path.
 *   - P4-4 additive (tile_cols_log2/tile_rows_log2 at the tail): uniform
 *     multi-tile encoding (reference get_tile_limits / setTileInfo /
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
 *   - Rate control: bitrate == 0 uses cfg.qp as the fixed base_q_idx.
 *     bitrate > 0 enables one-pass CBR rate control for 8/10/12-bit
 *     single-frame keyframes (gop_size == 1), all-intra multi-frame
 *     (gop_size == 0; the reference's all-intra CBR forces every frame after
 *     frame 0 to frame 0's qindex) and low-delay P (gop_size > 1; one
 *     stateful RC session across frames, each frame's actual coded bits
 *     folded into the buffer level, P4-12h). The l15 RC pick sets
 *     base_q_idx; min_qp_allowed/max_qp_allowed and the CBR tuning knobs
 *     apply to the CBR pick only. bitrate with lossless (qp == 0) is refused.
 *   - Not wired (refused or documented limitations): crf (needs the TPL r0
 *     state; must be 0), preset (must be 0), two-pass, one-pass VBR, and
 *     explicit tile layouts for low-delay P other than its internal grid.
 *     The FFmpeg target's Av1GpuCfg fields are kept verbatim;
 *     chroma/bit_depth/level/max_width/max_height/tile_cols_log2/tile_rows_log2
 *     are additive at the tail. */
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
    int width, height; /* coded dimensions: width/height multiples of 8 up to 4096 for keyframes
                        * (multiples of 64 for low-delay P); bounded by the level/SPS max limits */
    int fps_num, fps_den; /* timebase; 0/0 defaults to 30/1 */
    int bitrate; /* one-pass CBR rate control (8/10/12-bit single-frame keyframes, all-intra
                  * multi-frame and low-delay P): 0 = off; positive = bits/sec target; the RC pick
                  * replaces qp as base_q_idx; low-delay P carries one stateful CBR session across
                  * frames (P4-12h); conflicts with lossless (qp == 0) */
    int crf; /* reserved (P4-12e: needs the TPL r0 state; not wired); must be 0 */
    int qp; /* base_q_idx 0..255; 0 = lossless keyframes and lossless low-delay P (P4-9) */
    int preset; /* reserved (mode_config conveyor, P4-6); must be 0 */
    int gop_size; /* 1 = single-frame still_picture=1; 0 = multi-frame all-intra; >1 = low-delay P GOP length (F1) */
    int chroma; /* AV1_GPU_CHROMA_420, _MONO, _444 or _422; supported by keyframes and
                 * low-delay P (8-bit and 10-bit 4:4:4 use HIGH profile; 4:2:2 and
                 * 12-bit 4:2:0/4:2:2/4:4:4 use PROFESSIONAL profile) */
    int bit_depth; /* 8, 10 or 12; keyframes and low-delay P. 10/12-bit low-delay P
                    * uses an 8-bit-downshifted proxy decision with a real HBD-plane
                    * re-rank on 4:2:0/mono; 4:4:4/4:2:2 re-rank on the real planes */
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
    /* P5-3b additive: loop deblocking of the recon. 0 = off (every pre-P5-3b
     * stream byte-identical); 1 = pick the filter levels by Q
     * (pickFilterLevelByQ over the frame qindex), deblock the recon in place
     * and declare the picked levels in the frame header.
     * 8/10/12-bit 4:2:0, monochrome, 4:4:4 or 4:2:2 keyframes (gop_size 1 or 0)
     * and low-delay P (gop_size > 1), single-tile or explicit multi-tile
     * keyframes (low-delay P uses its internal 64x64 tile grid), width/height
     * multiples of 64. Lossless frames accept the flag and bypass deblock
     * (coded_lossless disables DLF in the reference).
     */
    int deblock;
    /* P5 CDEF-1b additive: CDEF application on the recon. 0 = off (every
     * pre-CDEF stream byte-identical); 1 = pick the strength by Q
     * (pickCdefFromQp over the frame qindex, the reference use_qp_strength
     * path), filter the recon in place and declare the picked strength in the
     * frame header (SPS enable_cdef = 1).
     * 8/10/12-bit 4:2:0, monochrome, 4:4:4 or 4:2:2 keyframes (gop_size 1 or 0)
     * and low-delay P (gop_size > 1), single-tile or explicit multi-tile
     * keyframes (low-delay P uses its internal 64x64 tile grid), width/height
     * multiples of 64. Lossless frames accept the flag and bypass CDEF
     * (coded_lossless disables CDEF in the reference).
     */
    int cdef;
    /* CDEF-4d R4b-2 additive: loop restoration of the recon. 0 = off (every
     * pre-R4b-2 stream byte-identical); 1 = run the two-pass restoration
     * orchestration (pass 1 builds the recon, restorationDriveFrame searches +
     * filters it, pass 2 emits the restoration coefficients), filter the recon
     * and declare the per-plane restoration type/unit size in the frame header
     * (SPS enable_restoration = 1).
     * Supported for 8/10/12-bit 4:2:0, monochrome, 4:4:4 and 4:2:2 single-frame
     * keyframes and all-intra multi-frame (including explicit multi-tile
     * keyframe/all-intra grids), and for low-delay P (including multi-tile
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

/* Create an encode session (single-frame still, all-intra multi-frame or low-delay
 * P according to cfg->gop_size). Returns NULL on an invalid or unsupported
 * config; av1_gpu_enc_last_create_error() then names the reason (static
 * string, valid until the next create call). */
Av1GpuEnc* av1_gpu_enc_create(const Av1GpuCfg* cfg);

/* Queue and encode one host frame. Plane sizes: Y width*height; U/V are
 * (width/2)*(height/2) for 4:2:0, (width/2)*height for 4:2:2, width*height for
 * 4:4:4 and NULL for monochrome. 8-bit samples are one byte; 10/12-bit samples
 * are two bytes little-endian. strides is either NULL (tightly packed) or
 * {y_stride, u_stride, v_stride} in bytes (>= the plane row bytes). pts is
 * returned with the packet. gop_size == 1: a second send_frame on one session
 * returns AV1_GPU_ENC_ERR_STATE. gop_size == 0 or > 1: any number of frames may
 * be sent; send_frame(enc, NULL, NULL, NULL, NULL, 0) is the end-of-stream flush
 * marker. Returns AV1_GPU_ENC_OK or a negative error code;
 * av1_gpu_enc_last_error() names the reason. */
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
 * the CLI reads it per frame right after each send). The plane sizes match the
 * input: U/V are (width/2)*(height/2) for 4:2:0, (width/2)*height for 4:2:2,
 * width*height for 4:4:4 and NULL for monochrome; 10/12-bit samples are two
 * bytes little-endian. The CLI writes Y then U then V per frame (Y only for
 * mono). The plane buffers are owned by the encoder and valid until destroy.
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
