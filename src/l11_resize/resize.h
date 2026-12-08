// l11_resize - the resize.c 1D kernel family (A11, AN21).
// Reference: third_party/SVT-AV1/Source/Lib/Codec/resize.c :147-:489.
// LANDED: get_down2_length/get_down2_steps/down2_symeven/down2_symodd/
// choose_interp_filter/interpolate_core/interpolate/resize_multistep/
// fill_arr_to_col/fill_col_to_arr/resize_plane_c/resize_plane_horizontal
// + the five 64x8 interp filter tables (mechanically extracted).
// LANDED (RS2): the highbd 1D family below (resize.c :489-:781). LANDED
// (RS3a): the two static highbd pack/unpack twins (resize.c :791-:869).
// PARKED: the svt_aom_resize_frame driver (resize.c :881-:1159, RS3b) +
// save_YUV_to_file (dead under DEBUG_SCALING=0). The is_2bcompress
// pack/unpack_highbd pair are l6-landed (pd_helpers); analyze_hor_freq is
// l11-landed (superres.cpp).
#pragma once

#include <cstdint>

namespace resize {

// get_down2_length resize.c:147
int getDown2Length(int length, int steps);
// get_down2_steps resize.c:154
int getDown2Steps(int inLength, int outLength);
// svt_av1_down2_symeven_c resize.c:170
void down2Symeven(const std::uint8_t* input, int length, std::uint8_t* output);
// down2_symodd resize.c:221
void down2Symodd(const std::uint8_t* input, int length, std::uint8_t* output);
// choose_interp_filter resize.c:272
const std::int16_t* chooseInterpFilter(int inLength, int outLength);
// svt_av1_interpolate_core_c resize.c:287
void interpolateCore(const std::uint8_t* input, int inLength, std::uint8_t* output, int outLength,
                     const std::int16_t* interpFilters);
// interpolate resize.c:360
void interpolate(const std::uint8_t* input, int inLength, std::uint8_t* output, int outLength);
// resize_multistep resize.c:366
void resizeMultistep(const std::uint8_t* input, int length, std::uint8_t* output, int olength, std::uint8_t* otmp);
// fill_arr_to_col resize.c:404
void fillArrToCol(std::uint8_t* img, int stride, int len, const std::uint8_t* arr);
// fill_col_to_arr resize.c:413
void fillColToArr(std::uint8_t* img, int stride, int len, std::uint8_t* arr);
// svt_av1_resize_plane_c resize.c:422; EbErrorType -> bool (deviation:
// EB_MALLOC_ARRAY -> new[], the EB_ErrorInsufficientResources branch is
// unreachable under throwing new).
bool resizePlaneC(const std::uint8_t* input, int height, int width, int inStride, std::uint8_t* output, int height2,
                  int width2, int outStride);
// svt_av1_resize_plane_horizontal resize.c:464; EbErrorType -> bool (same
// allocation deviation as resizePlaneC).
bool resizePlaneHorizontal(const std::uint8_t* input, int height, int width, int inStride, std::uint8_t* output,
                           int height2, int width2, int outStride);

// svt_av1_highbd_interpolate_core_c resize.c:489
void hbdInterpolateCore(const std::uint16_t* input, int inLength, std::uint16_t* output, int outLength, int bd,
                        const std::int16_t* interpFilters);
// highbd_interpolate resize.c:562
void hbdInterpolate(const std::uint16_t* input, int inLength, std::uint16_t* output, int outLength, int bd);
// svt_av1_highbd_down2_symeven_c resize.c:568
void hbdDown2Symeven(const std::uint16_t* input, int length, std::uint16_t* output, int bd);
// highbd_down2_symodd resize.c:619
void hbdDown2Symodd(const std::uint16_t* input, int length, std::uint16_t* output, int bd);
// highbd_resize_multistep resize.c:670
void hbdResizeMultistep(const std::uint16_t* input, int length, std::uint16_t* output, int olength,
                        std::uint16_t* otmp, int bd);
// highbd_fill_col_to_arr resize.c:707 (const arr: landed 8-bit fillColToArr shape)
void hbdFillColToArr(std::uint16_t* img, int stride, int len, std::uint16_t* arr);
// highbd_fill_arr_to_col resize.c:716
void hbdFillArrToCol(std::uint16_t* img, int stride, int len, const std::uint16_t* arr);
// svt_av1_highbd_resize_plane_c resize.c:725; EbErrorType -> bool (same
// allocation deviation as resizePlaneC).
bool hbdResizePlaneC(const std::uint16_t* input, int height, int width, int inStride, std::uint16_t* output,
                     int height2, int width2, int outStride, int bd);
// svt_av1_highbd_resize_plane_horizontal resize.c:761; EbErrorType -> bool.
bool hbdResizePlaneHorizontal(const std::uint16_t* input, int height, int width, int inStride, std::uint16_t* output,
                              int height2, int width2, int outStride, int bd);

// ---------------------------------------------------------------------------
// W22/A11 RS3a: the two static highbd pack/unpack twins of svt_aom_resize_frame
// (resize.c:791-828 pack_highbd_pic_2d, :830-869 svt_aom_unpack_highbd_pic_2d,
// under #if CONFIG_ENABLE_HIGH_BIT_DEPTH - live in this port). Their
// pack2d_src / un_pack2d callees (pic_operators.c:173 / :162) are l6-landed
// (pd::pack2dSrc / pd::unpack2d); l11 links only av1_core, so they thread as
// callback seams (Ruling 3: landed somewhere -> seam, not duplication). The
// seam signatures match the l6 forms so a future wiring binds them directly.
// ---------------------------------------------------------------------------

// The EbPictureBufferDesc window the twins consume (picture_buffer_desc.h):
// plane pointers, strides, bit-inc planes, height, border. Caller-owned
// pointers. No width field: the twins take width = y_stride (the resize.c
// :793/:832 quirk), pinned field-exactly.
struct ResizePicDesc {
    std::uint8_t* yBuffer = nullptr;
    std::uint8_t* uBuffer = nullptr;
    std::uint8_t* vBuffer = nullptr;
    std::uint8_t* yBufferBitInc = nullptr;
    std::uint8_t* uBufferBitInc = nullptr;
    std::uint8_t* vBufferBitInc = nullptr;
    std::uint32_t yStride = 0;
    std::uint32_t uStride = 0;
    std::uint32_t vStride = 0;
    std::uint32_t yStrideBitInc = 0;
    std::uint32_t uStrideBitInc = 0;
    std::uint32_t vStrideBitInc = 0;
    std::uint32_t height = 0;
    std::uint32_t border = 0;
};

// svt_aom_pack2d_src (pic_operators.c:173-182), l6-landed as pd::pack2dSrc.
using Pack2dSrcSeam = void (*)(std::uint8_t* in8, std::uint32_t in8Stride, std::uint8_t* innBit,
                               std::uint32_t innStride, std::uint16_t* out16, std::uint32_t outStride,
                               std::uint32_t width, std::uint32_t height);

// svt_aom_un_pack2d (pic_operators.c:162-171), l6-landed as pd::unpack2d
// (in16 const there; the reference declares it non-const but never writes it).
using UnPack2dSeam = void (*)(const std::uint16_t* in16, std::uint32_t inStride, std::uint8_t* out8,
                              std::uint32_t out8Stride, std::uint8_t* outn, std::uint32_t outnStride,
                              std::uint32_t width, std::uint32_t height);

// pack_highbd_pic_2d resize.c:791-828. width = y_stride (:793), height =
// pic.height + 2*border (:794); Y always packed, U/V only when buffer16bit
// [1]/[2] are non-null (:804/:816); chroma dims (width+ss)>>ss.
void packHighbdPic2d(const ResizePicDesc& pic, std::uint16_t* buffer16bit[3], std::uint32_t ssX, std::uint32_t ssY,
                     Pack2dSrcSeam pack2dSrc);

// svt_aom_unpack_highbd_pic_2d resize.c:830-869: the mirror through un_pack2d.
void unpackHighbdPic2d(std::uint16_t* bufferHighbd[3], ResizePicDesc& pic, std::uint32_t ssX, std::uint32_t ssY,
                       UnPack2dSeam unpack2d);

// ---------------------------------------------------------------------------
// RS3b: the svt_aom_resize_frame driver (resize.c:881-1159).
// ---------------------------------------------------------------------------

// EbPictureBufferDesc window the driver consumes (resize.c:881-883): plane
// pointers, strides, coded dims, border and the luma/chroma buffer sizes the
// HBD pack path allocates (:898-903). The HBD non-packed path views y/u/v_buffer
// as uint16 - resize.c:920-925 casts (uint16_t*)src->y_buffer - so the carrier
// stores uint8* and the driver casts 1:1. RS3b-3b: the six bit-inc fields
// (y/u/v_buffer_bit_inc + y/u/v_stride_bit_inc, picmgmt.h) land here so the
// driver can build the RS3a twins' ResizePicDesc carrier - the twins consume
// them unconditionally (resize.c:797-798/:808-810/:820-822 pack, :839-840/
// :850-852/:863-865 unpack). Additive with defaults: the 8-bit RS3b-2 path and
// the packed/cast RS3b-3a path never read them, so behavior is preserved.
struct ResizeFrameDesc {
    std::uint8_t* yBuffer = nullptr;
    std::uint8_t* uBuffer = nullptr;
    std::uint8_t* vBuffer = nullptr;
    std::uint8_t* yBufferBitInc = nullptr;
    std::uint8_t* uBufferBitInc = nullptr;
    std::uint8_t* vBufferBitInc = nullptr;
    std::uint32_t yStride = 0;
    std::uint32_t uStride = 0;
    std::uint32_t vStride = 0;
    std::uint32_t yStrideBitInc = 0;
    std::uint32_t uStrideBitInc = 0;
    std::uint32_t vStrideBitInc = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t border = 0;
    std::uint32_t lumaSize = 0;
    std::uint32_t chromaSize = 0;
};

// svt_aom_pack_highbd_pic (pic_operators.c:563-603), l6-landed as
// pd::packHighbdPic (pd_helpers.h:539). resize.c:905 calls it on the 2bcompress
// path; is_2bcompress is LIVE (resize.c:2113 passes 1), so this is a seam, not
// a named-dead branch (Ruling 3).
using PackHighbdPicSeam = void (*)(const ResizeFrameDesc& src, std::uint16_t* buffer16bit[3], std::uint32_t ssX,
                                   std::uint32_t ssY);

// svt_aom_unpack_highbd_pic (pic_operators.c:605-645), l6-landed as
// pd::unpackHighbdPic (pd_helpers.h:544). resize.c:1145.
using UnpackHighbdPicSeam = void (*)(std::uint16_t* bufferHighbd[3], ResizeFrameDesc& dst, std::uint32_t ssX,
                                     std::uint32_t ssY);

// svt_aom_generate_padding16_bit (pic_operators.c:348-388), l6-landed as
// picops::generatePadding16Bit. resize.c:1068/:1072/:1080 (the HBD Cr case at
// :1080-1085 passes dst->u_stride - the quirk preserved field-exactly).
using GeneratePadding16BitSeam = void (*)(std::uint16_t* buffer, std::uint32_t stride, std::uint32_t width,
                                          std::uint32_t height, std::uint32_t borderHorz, std::uint32_t borderVert);

// svt_aom_generate_padding (pic_operators.c:266), l9-landed as
// analysis::generatePadding. resize.c:1091/:1094/:1102 (8-bit). SEAM per the
// standing overrule (the l9 bridge), not a duplicate.
using GeneratePaddingSeam = void (*)(std::uint8_t* buffer, std::uint32_t stride, std::uint32_t width,
                                     std::uint32_t height, std::uint32_t borderHorz, std::uint32_t borderVert);

// The cross-layer callee bundle the driver threads (Ruling 3: landed somewhere
// -> seam). pack2dSrc/unpack2d feed the RS3a twins; the resize_plane family is
// l11-landed and called directly (same layer), so it is NOT a seam.
struct ResizeFrameSeams {
    Pack2dSrcSeam pack2dSrc = nullptr;
    UnPack2dSeam unpack2d = nullptr;
    PackHighbdPicSeam packHighbdPic = nullptr;
    UnpackHighbdPicSeam unpackHighbdPic = nullptr;
    GeneratePadding16BitSeam generatePadding16Bit = nullptr;
    GeneratePaddingSeam generatePadding = nullptr;
};

// svt_aom_resize_frame (resize.c:881-1159): resizes src into dst via HBD pack
// (:897-926) -> per-plane resize (:964-1062) -> padding (:1064-1109) -> HBD
// unpack + free (:1143-1155). The reference always returns EB_ErrorNone
// (:1157); the port uses bool (the resizePlaneC EbErrorType->bool convention).
// RS3b-1 is the skeleton; the paths land RS3b-2+.
bool resizeFrame(const ResizeFrameDesc& src, ResizeFrameDesc& dst, int bd, int num_planes, std::uint32_t ssX,
                 std::uint32_t ssY, std::uint8_t isPacked, std::uint32_t bufferEnableMask, std::uint8_t is2bcompress,
                 const ResizeFrameSeams& seams);

} // namespace resize
