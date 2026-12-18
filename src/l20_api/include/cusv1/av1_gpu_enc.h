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
 *   - P4-3 generic all-NONE keyframe SB-grid walk (encodeFrameKeyframeGridQ)
 *     for other geometries, 8-bit 4:2:0 or monochrome: width/height multiples
 *     of 8, max(W,H) <= 256, and every 64x64 SB root with both halves in
 *     frame (full or >= 32-px partial edge SBs; 176x168 exercises partial
 *     right/bottom SBs). A partial edge with < 32 px remaining (176x144,
 *     1280x720) forces a partition split and is refused until the recursive
 *     partition tree / 16x16 leaves land;
 *   - qindex (cfg.qp) 1..255; lossless (qp == 0) is P4-9 and is refused;
 *   - one frame per session: send_frame encodes synchronously, receive_packet
 *     returns the single complete temporal unit (TD + SPS + OBU_FRAME) once,
 *     then AV1_GPU_ENC_EOF. The multi-frame loop / slot table / RPS is P4-6.
 * Reserved (must be 0, refused otherwise): bitrate, crf, preset, gop_size
 * (0 or 1 accepted). The FFmpeg target's Av1GpuCfg fields are kept verbatim;
 * chroma/bit_depth/level/max_width/max_height are additive at the tail.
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

typedef struct Av1GpuCfg {
    int width, height; /* coded dimensions; P4-8 keyframe walk: 64x64 only */
    int fps_num, fps_den; /* timebase; 0/0 defaults to 30/1 */
    int bitrate; /* reserved (P4-12); must be 0 in P4-8 */
    int crf; /* reserved (P4-12); must be 0 in P4-8 */
    int qp; /* base_q_idx (qindex) 1..255; 0 = lossless, refused (P4-9) */
    int preset; /* reserved (mode_config conveyor, P4-6); must be 0 */
    int gop_size; /* 0 or 1 = all-intra single frame; >1 refused (P4-6) */
    int chroma; /* AV1_GPU_CHROMA_420 or AV1_GPU_CHROMA_MONO */
    int bit_depth; /* must be 8 in P4-8 (10-bit is P4-10) */
    /* P4-2 additive (not part of the FFmpeg target): level derivation inputs.
     * level is the reference static_config.level encoding: 0 = derive from the
     * SPS max dims + fps (default), 20..63 = explicit major*10+minor. Empty or
     * must be a valid level (major 2..6, minor 0..3); max_width/max_height are
     * the SPS max frame dims, 0 = same as width/height (allowing a larger SPS
     * max than the coded frame, frame_size_override_flag = 1). */
    int level;
    int max_width, max_height;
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
 * (>= the plane width). pts is returned with the packet. P4-8: a second
 * send_frame on one session returns AV1_GPU_ENC_ERR_STATE. Returns
 * AV1_GPU_ENC_OK or a negative error code; av1_gpu_enc_last_error() names
 * the reason. */
int av1_gpu_enc_send_frame(Av1GpuEnc* enc, const void* y, const void* u, const void* v,
                           const int strides[3], int64_t pts);

/* Pull the next complete temporal unit. Returns AV1_GPU_ENC_OK and sets
 * *buf/*size/*pts (the buffer is owned by the encoder and stays valid until
 * the next send_frame/receive_packet/destroy); AV1_GPU_ENC_AGAIN when the
 * encoder has no packet yet (call send_frame first); AV1_GPU_ENC_EOF after
 * the single-frame packet was already returned. */
int av1_gpu_enc_receive_packet(Av1GpuEnc* enc, uint8_t** buf, size_t* size, int64_t* pts);

/* P4-8 additive (not part of the FFmpeg target): after a successful
 * send_frame, the session's reconstructed frame is readable for the
 * content-1:1 / --recon check. *u/*v are NULL for mono. The plane buffers are
 * owned by the encoder and valid until destroy. Returns AV1_GPU_ENC_OK or
 * AV1_GPU_ENC_ERR_STATE when no frame has been encoded yet. */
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
