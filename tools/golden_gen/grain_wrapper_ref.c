/* Reference: third_party/SVT-AV1/Source/Lib/Codec/enc_dec_process.c:349-415
 * (extracted verbatim, minus static for external linkage)
 * Reference: SVT-AV1, BSD 3-Clause Clear, pinned commit fd116158.
 */
#include <stdint.h>
#include "grainSynthesis.h"
#include "pic_buffer_desc.h"
#define EB_EIGHT_BIT 8 /* EbSvtAv1Formats.h:102 */
#define EB_TEN_BIT 10 /* EbSvtAv1Formats.h:103 */
/* function svt_av1_add_film_grain: Codec/enc_dec_process.c:349-415 */
void svt_av1_add_film_grain(EbPictureBufferDesc* src, EbPictureBufferDesc* dst, AomFilmGrain* film_grain_ptr) {
    uint8_t *luma, *cb, *cr;
    int32_t  height, width, luma_stride, chroma_stride;
    int32_t  use_high_bit_depth = 0;
    int32_t  chroma_subsamp_x   = 0;
    int32_t  chroma_subsamp_y   = 0;

    AomFilmGrain params = *film_grain_ptr;

    switch (src->bit_depth) {
    case EB_EIGHT_BIT:
        params.bit_depth   = 8;
        use_high_bit_depth = 0;
        chroma_subsamp_x   = 1;
        chroma_subsamp_y   = 1;
        break;
    case EB_TEN_BIT:
        params.bit_depth   = 10;
        use_high_bit_depth = 1;
        chroma_subsamp_x   = 1;
        chroma_subsamp_y   = 1;
        break;
    default: //todo: Throw an error if unknown format?
        params.bit_depth   = 10;
        use_high_bit_depth = 1;
        chroma_subsamp_x   = 1;
        chroma_subsamp_y   = 1;
    }

    dst->max_width  = src->max_width;
    dst->max_height = src->max_height;

    svt_aom_fgn_copy_rect(
        src->y_buffer, src->y_stride, dst->y_buffer, dst->y_stride, dst->width, dst->height, use_high_bit_depth);

    const int32_t chroma_width  = (dst->width + chroma_subsamp_x) >> chroma_subsamp_x;
    const int32_t chroma_height = (dst->height + chroma_subsamp_y) >> chroma_subsamp_y;

    svt_aom_fgn_copy_rect(
        src->u_buffer, src->u_stride, dst->u_buffer, dst->u_stride, chroma_width, chroma_height, use_high_bit_depth);

    svt_aom_fgn_copy_rect(
        src->v_buffer, src->v_stride, dst->v_buffer, dst->v_stride, chroma_width, chroma_height, use_high_bit_depth);

    luma = dst->y_buffer;
    cb   = dst->u_buffer;
    cr   = dst->v_buffer;

    luma_stride   = dst->y_stride;
    chroma_stride = dst->u_stride;

    width  = dst->width;
    height = dst->height;

    svt_av1_add_film_grain_run(&params,
                               luma,
                               cb,
                               cr,
                               height,
                               width,
                               luma_stride,
                               chroma_stride,
                               use_high_bit_depth,
                               chroma_subsamp_y,
                               chroma_subsamp_x);
    return;
}
