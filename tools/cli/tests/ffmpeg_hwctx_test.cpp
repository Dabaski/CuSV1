// Optional FFmpeg Phase 1 probe: create a CUDA device context with FFmpeg's
// libavutil hwcontext, hand its CUcontext/CUstream to Av1GpuEnc, and verify
// the adopted context is active for the handle lifetime.
//
// Built only when AV1_FFMPEG_SHARED_DIR points at an FFmpeg shared build
// (see tools/cli/CMakeLists.txt). This is a verification tool, not a CTest
// gate for the normal build.
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include <cusv1/av1_gpu_enc.h>
extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_cuda.h>
#include <libavutil/log.h>
}

#include "gpurt.h"

int main() {
    av_log_set_level(AV_LOG_ERROR);
    AVBufferRef* deviceRef = nullptr;
    const int rc = av_hwdevice_ctx_create(&deviceRef, AV_HWDEVICE_TYPE_CUDA, "0", nullptr, 0);
    if (rc < 0 || deviceRef == nullptr) {
        std::printf("FAIL: av_hwdevice_ctx_create rc=%d\n", rc);
        return 2;
    }
    AVHWDeviceContext* device = reinterpret_cast<AVHWDeviceContext*>(deviceRef->data);
    AVCUDADeviceContext* cuda = reinterpret_cast<AVCUDADeviceContext*>(device->hwctx);
    if (cuda == nullptr || cuda->cuda_ctx == nullptr) {
        std::printf("FAIL: FFmpeg CUDA hwcontext has no CUcontext\n");
        av_buffer_unref(&deviceRef);
        return 3;
    }
    std::printf("ffmpeg_hwcontext cuda_ctx=%p stream=%p\n", (void*)cuda->cuda_ctx,
                (void*)cuda->stream);

    Av1GpuCfg cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.width = 64;
    cfg.height = 64;
    cfg.fps_num = 30;
    cfg.fps_den = 1;
    cfg.qp = 100;
    cfg.gop_size = 1;
    cfg.chroma = AV1_GPU_CHROMA_420;
    cfg.bit_depth = 8;
    cfg.cuda_context = (void*)cuda->cuda_ctx;
    cfg.cuda_stream = (void*)cuda->stream;

    Av1GpuEnc* enc = av1_gpu_enc_create(&cfg);
    if (enc == nullptr) {
        std::printf("FAIL: av1_gpu_enc_create: %s\n", av1_gpu_enc_last_create_error());
        av_buffer_unref(&deviceRef);
        return 4;
    }

    std::vector<std::uint8_t> y(64 * 64), u(32 * 32, 128), v(32 * 32, 128);
    for (int i = 0; i < 64 * 64; ++i) y[i] = (std::uint8_t)((i * 37 + 11) % 256);
    const int strides[3] = {64, 32, 32};
    int send = -1;
    int recv = -1;
    std::size_t packetSize = 0;
    // FFmpeg may run encode/close on a different thread than init: exercise
    // the per-operation adoption and teardown from a worker thread.
    std::thread worker([&]() {
        send = av1_gpu_enc_send_frame(enc, y.data(), u.data(), v.data(), strides, 0);
        if (send == AV1_GPU_ENC_OK) {
            std::uint8_t* packet = nullptr;
            int64_t pts = 0;
            recv = av1_gpu_enc_receive_packet(enc, &packet, &packetSize, &pts);
        }
        av1_gpu_enc_destroy(enc);
    });
    worker.join();
    std::printf("adopted=per-operation send=%d recv=%d packet_bytes=%zu\n", send, recv, packetSize);
    av_buffer_unref(&deviceRef);
    if (send != AV1_GPU_ENC_OK || recv != AV1_GPU_ENC_OK || packetSize == 0) {
        std::printf("FAIL: encode under adopted FFmpeg context did not produce a packet\n");
        return 7;
    }
    std::printf("PASS: Av1GpuEnc adopted FFmpeg CUDA hwcontext and encoded a keyframe\n");
    return 0;
}
