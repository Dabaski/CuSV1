// Compiled-SVT oracle for the WEDGE arm of pickInterinterMask
// (pick_interinter_mask -> pick_interinter_wedge -> pick_wedge, plus
// pick_wedge_fixed_sign and the wedge mask tables).
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#include "../../third_party/SVT-AV1/Source/Lib/Codec/inter_prediction.c"
#include "../../third_party/SVT-AV1/Source/Lib/Codec/enc_inter_prediction.c"

void (*svt_aom_subtract_block)(int rows, int cols, int16_t *diff_ptr, ptrdiff_t diff_stride,
                                 const uint8_t *src_ptr, ptrdiff_t src_stride,
                                 const uint8_t *pred_ptr, ptrdiff_t pred_stride) = svt_aom_subtract_block_c;
uint64_t (*svt_aom_sum_squares_i16)(const int16_t *src, uint32_t N) = svt_aom_sum_squares_i16_c;
uint64_t (*svt_av1_wedge_sse_from_residuals)(const int16_t *r1, const int16_t *d, const uint8_t *m, int N) = svt_av1_wedge_sse_from_residuals_c;
void (*svt_av1_wedge_compute_delta_squares)(int16_t *d, const int16_t *a, const int16_t *b, int N) = svt_av1_wedge_compute_delta_squares_c;
int8_t (*svt_av1_wedge_sign_from_residuals)(const int16_t *ds, const uint8_t *m, int N, int64_t limit) = svt_av1_wedge_sign_from_residuals_c;
static void svt_memcpy_impl(void *dst_ptr, void const *src_ptr, size_t size) {
    memcpy(dst_ptr, src_ptr, size);
}
void (*svt_memcpy)(void *dst_ptr, void const *src_ptr, size_t size) = svt_memcpy_impl;

#define ORACLE_QUANTIZER 256
#define ORACLE_FULL_LAMBDA 33847u

static uint8_t g_src[64 * 64];
static uint8_t g_p0[32 * 32];
static uint8_t g_p1[32 * 32];
static int16_t g_r1[32 * 32];
static int16_t g_diff10[32 * 32];
static MdRateEstimationContext g_rateCtx;

static void fill_fixture(int pattern) {
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            g_src[y * 64 + x] = (uint8_t)((x * 7 + y * 13 + 11) & 255);
    for (int i = 0; i < 32 * 32; ++i) {
        g_p0[i] = (uint8_t)((i * 37 + 17) & 255);
        g_p1[i] = (uint8_t)((i * 29 + 5) & 255);
        if (pattern == 0) {
            g_r1[i] = (int16_t)(((i * 53) % 129) - 64);
            g_diff10[i] = (int16_t)(((i * 19) % 129) - 64);
        } else {
            g_r1[i] = 0;
            g_diff10[i] = 0;
        }
    }
}

static uint32_t fnv_mask(const uint8_t* p, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static uint32_t all_masks_hash(BlockSize bsize) {
    const int bw = block_size_wide[bsize];
    const int bh = block_size_high[bsize];
    const int n = bw * bh;
    const int types = 1 << svt_aom_get_wedge_bits_lookup(bsize);
    uint32_t h = 2166136261u;
    for (int t = 0; t < types; ++t) {
        for (int sign = 0; sign < 2; ++sign) {
            const uint8_t* m = svt_aom_get_contiguous_soft_mask(t, sign, bsize);
            for (int i = 0; i < n; ++i) {
                h ^= m[i];
                h *= 16777619u;
            }
        }
    }
    return h;
}

static void vendor_score(PictureControlSet* pcs, ModeDecisionContext* ctx, BlockSize bsize,
                          int useRate, int wedgeIndex, int wedgeSign,
                          uint64_t* sseOut, uint32_t* rateOut, int64_t* distOut, int64_t* rdOut) {
    const int bw = block_size_wide[bsize];
    const int bh = block_size_high[bsize];
    const int n = bw * bh;
    const uint8_t* mask = svt_aom_get_contiguous_soft_mask(wedgeIndex, wedgeSign, bsize);
    const uint64_t sse = svt_av1_wedge_sse_from_residuals(g_r1, g_diff10, mask, n);
    *sseOut = sse;
    if (useRate) {
        int rate = 0;
        int64_t dist = 0;
        model_rd_with_curvfit(pcs, bsize, (int64_t)sse, n, &rate, &dist, ctx, ORACLE_FULL_LAMBDA);
        *rateOut = (uint32_t)rate;
        *distOut = dist;
        *rdOut = RDCOST(ORACLE_FULL_LAMBDA, rate, dist);
    } else {
        *rateOut = 0;
        *distOut = 0;
        *rdOut = (int64_t)sse;
    }
}

int main(void) {
    static const BlockSize sizes[9] = {
        BLOCK_8X8, BLOCK_8X16, BLOCK_16X8, BLOCK_16X16, BLOCK_16X32,
        BLOCK_32X16, BLOCK_32X32, BLOCK_8X32, BLOCK_32X8
    };
    PictureControlSet pcs;
    PictureParentControlSet ppcs;
    SequenceControlSet scs;
    EncodeContext encCtx;
    EbPictureBufferDesc pic;
    ModeDecisionContext ctx;
    memset(&pcs, 0, sizeof(pcs));
    memset(&ppcs, 0, sizeof(ppcs));
    memset(&scs, 0, sizeof(scs));
    memset(&encCtx, 0, sizeof(encCtx));
    memset(&pic, 0, sizeof(pic));
    memset(&ctx, 0, sizeof(ctx));
    memset(&g_rateCtx, 0, sizeof(g_rateCtx));
    pic.y_buffer = g_src;
    pic.y_stride = 64;
    pic.width = 64;
    pic.height = 64;
    ppcs.enhanced_pic = &pic;
    ppcs.frm_hdr.quantization_params.base_q_idx = 0;
    pcs.ppcs = &ppcs;
    pcs.scs = &scs;
    scs.enc_ctx = &encCtx;
    encCtx.deq_8bit.y_dequant_qtx[0][1] = ORACLE_QUANTIZER;
    encCtx.deq_bd.y_dequant_qtx[0][1] = ORACLE_QUANTIZER;
    ctx.hbd_md = EB_8_BIT_MD;
    ctx.full_lambda_md[0] = ORACLE_FULL_LAMBDA;
    ctx.full_lambda_md[1] = ORACLE_FULL_LAMBDA;
    ctx.blk_org_x = 0;
    ctx.blk_org_y = 0;
    ctx.md_rate_est_ctx = &g_rateCtx;
    for (int b = 0; b < BLOCK_SIZES_ALL; ++b)
        for (int i = 0; i < 16; ++i)
            g_rateCtx.wedge_idx_fac_bits[b][i] = i * 7 + 1;

    svt_av1_init_wedge_masks();
    printf("wedge_vendor_v1 %d %u\n", ORACLE_QUANTIZER, ORACLE_FULL_LAMBDA);
    for (int si = 0; si < 9; ++si) {
        const BlockSize bsize = sizes[si];
        const int bw = block_size_wide[bsize];
        const int bh = block_size_high[bsize];
        const int n = bw * bh;
        const int types = 1 << svt_aom_get_wedge_bits_lookup(bsize);
        for (int pattern = 0; pattern < 2; ++pattern) {
            fill_fixture(pattern);
            for (int useRate = 0; useRate < 2; ++useRate) {
                ctx.inter_comp_ctrls.use_rate = (uint8_t)useRate;
                InterInterCompoundData comp;
                memset(&comp, 0, sizeof(comp));
                comp.type = COMPOUND_WEDGE;
                pick_interinter_mask(&pcs, &ctx, &comp, bsize, g_p0, g_p1, g_r1, g_diff10);
                const uint8_t* mask = svt_aom_get_contiguous_soft_mask(comp.wedge_index, comp.wedge_sign, bsize);
                const uint32_t selectedHash = fnv_mask(mask, n);
                const uint32_t allHash = all_masks_hash(bsize);
                uint64_t sse = 0;
                uint32_t rate = 0;
                int64_t dist = 0;
                int64_t rd = 0;
                vendor_score(&pcs, &ctx, bsize, useRate, comp.wedge_index, comp.wedge_sign,
                             &sse, &rate, &dist, &rd);
                printf("wedge %d %d %d %d %d %d %u %u %llu %u %lld %lld\n",
                       (int)bsize, pattern, useRate, types, (int)comp.wedge_index,
                       (int)comp.wedge_sign, selectedHash, allHash,
                       (unsigned long long)sse, (unsigned)rate, (long long)dist, (long long)rd);
            }
        }
        // pick_wedge_fixed_sign arm (rate model on, deterministic wedge index costs).
        for (int sign = 0; sign < 2; ++sign) {
            fill_fixture(0);
            ctx.inter_intra_comp_ctrls.use_rd_model = 1;
            int8_t bestIndex = -1;
            const int64_t bestRd = pick_wedge_fixed_sign(&pcs, &ctx, bsize, g_r1, g_diff10,
                                                           (int8_t)sign, &bestIndex);
            uint64_t sse = 0;
            uint32_t rate = 0;
            int64_t dist = 0;
            int64_t rd = 0;
            vendor_score(&pcs, &ctx, bsize, 1, bestIndex, sign, &sse, &rate, &dist, &rd);
            printf("fixed %d %d %d %u %llu %u %lld %lld\n", (int)bsize, sign, types,
                   (unsigned)bestIndex, (unsigned long long)sse, (unsigned)rate,
                   (long long)dist, (long long)bestRd);
        }
    }
    return 0;
}
