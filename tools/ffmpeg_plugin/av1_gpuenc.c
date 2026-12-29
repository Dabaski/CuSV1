/*
 * CuSV1 AV1 GPU encoder for FFmpeg 7.1 (in-tree FFCodec adapter)
 *
 * This file is meant to be copied into an FFmpeg source checkout as
 * libavcodec/av1_gpuenc.c. It is our own code (not FFmpeg-vendored code) and
 * calls the public CuSV1 C ABI from cusv1/av1_gpu_enc.h.
 *
 * FFmpeg 7.1 requires the internal FFCodec definition. The public AVCodec
 * struct no longer carries callbacks. See:
 *   libavcodec/codec_internal.h
 *   libavcodec/allcodecs.c
 *   libavcodec/Makefile
 *   configure
 */

#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "libavutil/avutil.h"
#include "libavutil/frame.h"
#include "libavutil/hwcontext.h"
#include "config.h"
#if CONFIG_CUDA
#include "libavutil/hwcontext_cuda.h"
#endif
#include "libavutil/opt.h"
#include "libavutil/pixfmt.h"

#include "codec_internal.h"
#include "encode.h"
#include "hwconfig.h"

#include "cusv1/av1_gpu_enc.h"

#ifdef _MSC_VER
#pragma comment(lib, "av1_analysis.lib")
#pragma comment(lib, "av1_bitstream.lib")
#pragma comment(lib, "av1_convolve.lib")
#pragma comment(lib, "av1_encoder.lib")
#pragma comment(lib, "av1_entropy.lib")
#pragma comment(lib, "av1_filters.lib")
#pragma comment(lib, "av1_gpurt.lib")
#pragma comment(lib, "av1_inter.lib")
#pragma comment(lib, "av1_intra.lib")
#pragma comment(lib, "av1_motion.lib")
#pragma comment(lib, "av1_palette.lib")
#pragma comment(lib, "av1_picmgmt.lib")
#pragma comment(lib, "av1_pipeline.lib")
#pragma comment(lib, "av1_rc.lib")
#pragma comment(lib, "av1_rdo.lib")
#pragma comment(lib, "av1_resize.lib")
#pragma comment(lib, "av1_transforms.lib")
#pragma comment(lib, "av1_utility.lib")
#pragma comment(lib, "av1_api.lib")
#pragma comment(lib, "nvrtc.lib")
#pragma comment(lib, "cudart.lib")
#pragma comment(lib, "cuda.lib")
#endif

#define VE (AV_OPT_FLAG_VIDEO_PARAM | AV_OPT_FLAG_ENCODING_PARAM)

typedef struct Av1GpuEncCtx {
    const AVClass *class;
    Av1GpuEnc *enc;
    int qp;
    int crf;
    int preset;
    int deblock;
    int cdef;
    int restoration;
    int gpu;
    int64_t frameIndex;
    enum AVPixelFormat swFormat;
    int multiFrame;
    int flushed;
} Av1GpuEncCtx;

static const AVOption av1_gpu_options[] = {
    { "qp", "Constant QP (qindex 0..255)", offsetof(Av1GpuEncCtx, qp), AV_OPT_TYPE_INT, { .i64 = 100 }, 0, 255, VE },
    { "crf", "Not supported: reserved (unset = -1)", offsetof(Av1GpuEncCtx, crf), AV_OPT_TYPE_INT, { .i64 = -1 }, -1, 255, VE },
    { "preset", "Not supported: reserved (unset = -1)", offsetof(Av1GpuEncCtx, preset), AV_OPT_TYPE_INT, { .i64 = -1 }, -1, 255, VE },
    { "deblock", "Enable deblocking", offsetof(Av1GpuEncCtx, deblock), AV_OPT_TYPE_BOOL, { .i64 = 0 }, 0, 1, VE },
    { "cdef", "Enable CDEF", offsetof(Av1GpuEncCtx, cdef), AV_OPT_TYPE_BOOL, { .i64 = 0 }, 0, 1, VE },
    { "restoration", "Enable loop restoration", offsetof(Av1GpuEncCtx, restoration), AV_OPT_TYPE_BOOL, { .i64 = 0 }, 0, 1, VE },
    { "gpu", "Use the experimental bit-exact 64x64 mono all-intra GPU path when compiled in (default host)", offsetof(Av1GpuEncCtx, gpu), AV_OPT_TYPE_BOOL, { .i64 = 0 }, 0, 1, VE },
    { NULL }
};

static const AVClass av1_gpu_class = {
    .class_name = "av1_gpu",
    .item_name = av_default_item_name,
    .option = av1_gpu_options,
    .version = LIBAVUTIL_VERSION_INT,
};

static const FFCodecDefault av1_gpu_defaults[] = {
    { "b", "0" },
    { "g", "1" },
    { NULL }
};

#if CONFIG_CUDA
static const AVCodecHWConfigInternal *const av1_gpu_hw_configs[] = {
    HW_CONFIG_ENCODER_FRAMES(CUDA, CUDA),
    HW_CONFIG_ENCODER_DEVICE(NONE, CUDA),
    NULL,
};
#endif

static av_cold int av1_gpu_init(AVCodecContext *avctx)
{
    Av1GpuEncCtx *ctx = avctx->priv_data;
    Av1GpuCfg cfg;
    int chroma;
    enum AVPixelFormat srcFormat = avctx->pix_fmt;

    memset(&cfg, 0, sizeof(cfg));
    if (ctx->crf >= 0) {
        av_log(avctx, AV_LOG_ERROR, "av1_gpu: crf is not supported by this C ABI; use qp or bitrate\n");
        return AVERROR(EINVAL);
    }
    if (ctx->preset >= 0) {
        av_log(avctx, AV_LOG_ERROR, "av1_gpu: preset is reserved and not supported by this C ABI\n");
        return AVERROR(EINVAL);
    }
    if (avctx->bit_rate < 0 || avctx->bit_rate > INT_MAX) {
        av_log(avctx, AV_LOG_ERROR, "av1_gpu: bit_rate out of range\n");
        return AVERROR(EINVAL);
    }
    if (avctx->width <= 0 || avctx->height <= 0) {
        av_log(avctx, AV_LOG_ERROR, "av1_gpu: width and height must be positive\n");
        return AVERROR(EINVAL);
    }

    cfg.width = avctx->width;
    cfg.height = avctx->height;
    if (avctx->framerate.num > 0 && avctx->framerate.den > 0) {
        cfg.fps_num = avctx->framerate.num;
        cfg.fps_den = avctx->framerate.den;
    } else if (avctx->time_base.num > 0 && avctx->time_base.den > 0) {
        cfg.fps_num = avctx->time_base.den;
        cfg.fps_den = avctx->time_base.num;
    } else {
        cfg.fps_num = 30;
        cfg.fps_den = 1;
    }
    cfg.qp = ctx->qp;
    cfg.bitrate = (int)avctx->bit_rate;
    if (avctx->gop_size == 0) {
        cfg.gop_size = 0; // all-intra multi-frame
    } else if (avctx->gop_size > 1) {
        cfg.gop_size = avctx->gop_size; // low-delay P
    } else {
        cfg.gop_size = 1; // single-frame still
    }
    cfg.max_width = avctx->width;
    cfg.max_height = avctx->height;
    cfg.deblock = ctx->deblock;
    cfg.cdef = ctx->cdef;
    cfg.restoration = ctx->restoration;
    cfg.use_gpu_64x64 = ctx->gpu;

#if CONFIG_CUDA
    if (avctx->pix_fmt == AV_PIX_FMT_CUDA) {
        if (avctx->hw_device_ctx != NULL) {
            AVHWDeviceContext *device = (AVHWDeviceContext *)avctx->hw_device_ctx->data;
            if (device->type == AV_HWDEVICE_TYPE_CUDA) {
                AVCUDADeviceContext *cuda = (AVCUDADeviceContext *)device->hwctx;
                cfg.cuda_context = (void *)cuda->cuda_ctx;
                cfg.cuda_stream = (void *)cuda->stream;
            }
        } else if (avctx->hw_frames_ctx != NULL) {
            AVHWFramesContext *frames = (AVHWFramesContext *)avctx->hw_frames_ctx->data;
            if (frames->device_ref != NULL) {
                AVHWDeviceContext *device = (AVHWDeviceContext *)frames->device_ref->data;
                if (device->type == AV_HWDEVICE_TYPE_CUDA) {
                    AVCUDADeviceContext *cuda = (AVCUDADeviceContext *)device->hwctx;
                    cfg.cuda_context = (void *)cuda->cuda_ctx;
                    cfg.cuda_stream = (void *)cuda->stream;
                }
            }
        }
        if (avctx->hw_frames_ctx != NULL) {
            AVHWFramesContext *frames = (AVHWFramesContext *)avctx->hw_frames_ctx->data;
            srcFormat = frames->sw_format;
        } else if (avctx->sw_pix_fmt != AV_PIX_FMT_NONE && avctx->sw_pix_fmt != AV_PIX_FMT_CUDA) {
            srcFormat = avctx->sw_pix_fmt;
        } else {
            srcFormat = AV_PIX_FMT_YUV420P;
        }
        if (cfg.cuda_context == NULL) {
            av_log(avctx, AV_LOG_ERROR, "av1_gpu: AV_PIX_FMT_CUDA requires a CUDA hw_device_ctx or hw_frames_ctx\n");
            return AVERROR(EINVAL);
        }
    }
#endif
    ctx->swFormat = srcFormat;

    switch (srcFormat) {
    case AV_PIX_FMT_GRAY8:
        cfg.chroma = AV1_GPU_CHROMA_MONO;
        cfg.bit_depth = 8;
        chroma = 1;
        break;
    case AV_PIX_FMT_YUV420P:
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 8;
        chroma = 0;
        break;
    case AV_PIX_FMT_YUV420P10LE:
        cfg.chroma = AV1_GPU_CHROMA_420;
        cfg.bit_depth = 10;
        chroma = 0;
        break;
    default:
        av_log(avctx, AV_LOG_ERROR, "av1_gpu: unsupported pixel format %d\n", avctx->pix_fmt);
        return AVERROR(EINVAL);
    }
    (void)chroma;

    ctx->enc = av1_gpu_enc_create(&cfg);
    if (ctx->enc == NULL) {
        av_log(avctx, AV_LOG_ERROR, "av1_gpu: create failed: %s\n", av1_gpu_enc_last_create_error());
        return AVERROR(EINVAL);
    }
    ctx->frameIndex = 0;
    ctx->multiFrame = (cfg.gop_size != 1);
    ctx->flushed = 0;
    return 0;
}

static int av1_gpu_encode(AVCodecContext *avctx, AVPacket *pkt,
                           const AVFrame *frame, int *got_packet)
{
    Av1GpuEncCtx *ctx = avctx->priv_data;
    int ret;
    uint8_t *data = NULL;
    size_t size = 0;
    int64_t pts = 0;

    *got_packet = 0;

    if (ctx->enc == NULL) {
        return AVERROR(EINVAL);
    }
    if (frame == NULL) {
        if (ctx->multiFrame && !ctx->flushed) {
            uint8_t *drained = NULL;
            size_t drainedSize = 0;
            int64_t drainedPts = 0;
            av_log(avctx, AV_LOG_DEBUG, "av1_gpu: flushing multi-frame session (%d packets so far)\n",
                   (int)ctx->frameIndex);
            ret = av1_gpu_enc_send_frame(ctx->enc, NULL, NULL, NULL, NULL, 0);
            if (ret != AV1_GPU_ENC_OK) {
                av_log(avctx, AV_LOG_ERROR, "av1_gpu: flush failed (%d): %s\n", ret,
                       av1_gpu_enc_last_error(ctx->enc));
                return AVERROR_EXTERNAL;
            }
            ctx->flushed = 1;
            // Drain anything still queued by the C ABI. The current encoder
            // emits one TU per send, so this normally reaches EOF at once.
            while ((ret = av1_gpu_enc_receive_packet(ctx->enc, &drained, &drainedSize, &drainedPts))
                   == AV1_GPU_ENC_OK) {
                if (drainedSize > 0 && drainedSize <= INT_MAX) {
                    int err = ff_get_encode_buffer(avctx, pkt, (int64_t)drainedSize, 0);
                    if (err < 0) {
                        return err;
                    }
                    memcpy(pkt->data, drained, drainedSize);
                    pkt->pts = drainedPts;
                    pkt->dts = drainedPts;
                    *got_packet = 1;
                    return 0;
                }
            }
            if (ret != AV1_GPU_ENC_EOF && ret != AV1_GPU_ENC_AGAIN) {
                av_log(avctx, AV_LOG_ERROR, "av1_gpu: drain failed (%d): %s\n", ret,
                       av1_gpu_enc_last_error(ctx->enc));
                return AVERROR_EXTERNAL;
            }
        }
        return 0;
    }

    AVFrame *swFrame = NULL;
    const AVFrame *srcFrame = frame;
    if (frame->format == AV_PIX_FMT_CUDA) {
        swFrame = av_frame_alloc();
        if (swFrame == NULL) {
            return AVERROR(ENOMEM);
        }
        swFrame->format = ctx->swFormat;
        swFrame->width = frame->width;
        swFrame->height = frame->height;
        swFrame->pts = frame->pts;
        ret = av_frame_get_buffer(swFrame, 0);
        if (ret >= 0) {
            ret = av_hwframe_transfer_data(swFrame, frame, 0);
        }
        if (ret < 0) {
            av_log(avctx, AV_LOG_ERROR, "av1_gpu: CUDA frame transfer failed: %d\n", ret);
            av_frame_free(&swFrame);
            return ret;
        }
        srcFrame = swFrame;
    }

    const int srcStrides[3] = { srcFrame->linesize[0], srcFrame->linesize[1], srcFrame->linesize[2] };
    if (ctx->swFormat == AV_PIX_FMT_GRAY8) {
        ret = av1_gpu_enc_send_frame(ctx->enc, srcFrame->data[0], NULL, NULL, srcStrides, srcFrame->pts);
    } else {
        ret = av1_gpu_enc_send_frame(ctx->enc, srcFrame->data[0], srcFrame->data[1], srcFrame->data[2],
                                      srcStrides, srcFrame->pts);
    }
    if (ret != AV1_GPU_ENC_OK) {
        av_log(avctx, AV_LOG_ERROR, "av1_gpu: send_frame failed (%d): %s\n", ret,
               av1_gpu_enc_last_error(ctx->enc));
        av_frame_free(&swFrame);
        return AVERROR_EXTERNAL;
    }

    ret = av1_gpu_enc_receive_packet(ctx->enc, &data, &size, &pts);
    if (ret == AV1_GPU_ENC_AGAIN || ret == AV1_GPU_ENC_EOF) {
        av_frame_free(&swFrame);
        return 0;
    }
    if (ret != AV1_GPU_ENC_OK) {
        av_log(avctx, AV_LOG_ERROR, "av1_gpu: receive_packet failed (%d): %s\n", ret,
               av1_gpu_enc_last_error(ctx->enc));
        av_frame_free(&swFrame);
        return AVERROR_EXTERNAL;
    }
    if (size == 0 || size > INT_MAX) {
        av_frame_free(&swFrame);
        return AVERROR(EINVAL);
    }
    ret = ff_get_encode_buffer(avctx, pkt, (int64_t)size, 0);
    if (ret < 0) {
        av_frame_free(&swFrame);
        return ret;
    }
    memcpy(pkt->data, data, size);
    pkt->pts = srcFrame->pts;
    pkt->dts = srcFrame->pts;
    if (ctx->frameIndex == 0 || avctx->gop_size == 0 ||
        (avctx->gop_size > 1 && (ctx->frameIndex % avctx->gop_size) == 0)) {
        pkt->flags |= AV_PKT_FLAG_KEY;
    }
    *got_packet = 1;
    ctx->frameIndex++;
    av_frame_free(&swFrame);
    return 0;
}

static av_cold int av1_gpu_close(AVCodecContext *avctx)
{
    Av1GpuEncCtx *ctx = avctx->priv_data;
    if (ctx->enc != NULL) {
        av1_gpu_enc_destroy(ctx->enc);
        ctx->enc = NULL;
    }
    return 0;
}

const FFCodec ff_av1_gpu_encoder = {
    .p.name = "av1_gpu",
    CODEC_LONG_NAME("CuSV1 AV1 GPU encoder"),
    .p.type = AVMEDIA_TYPE_VIDEO,
    .p.id = AV_CODEC_ID_AV1,
    .priv_data_size = sizeof(Av1GpuEncCtx),
    .init = av1_gpu_init,
    FF_CODEC_ENCODE_CB(av1_gpu_encode),
    .close = av1_gpu_close,
    .p.capabilities = AV_CODEC_CAP_DR1 | AV_CODEC_CAP_DELAY,
    .p.pix_fmts = (const enum AVPixelFormat[]){
        AV_PIX_FMT_YUV420P, AV_PIX_FMT_YUV420P10LE, AV_PIX_FMT_GRAY8, AV_PIX_FMT_CUDA, AV_PIX_FMT_NONE
    },
    .p.priv_class = &av1_gpu_class,
    .defaults = av1_gpu_defaults,
    .p.wrapper_name = "av1_gpu",
#if CONFIG_CUDA
    .hw_configs = av1_gpu_hw_configs,
#endif
};
