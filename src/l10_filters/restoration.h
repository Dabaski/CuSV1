#pragma once

#include <cstddef>
#include <cstdint>

// LR1 (A8 campaign): 1:1 port of the restoration math core of
// third_party/SVT-AV1/Source/Lib/Codec/restoration.c (1534 nb total):
//   sgr_params :31-:49 (the SgrParamsType[16] {r[2], s[2]} table),
//   extend_frame_lowbd :110-:126 + the svt_extend_frame entry :150-:157,
//   copy_tile_lowbd :159-:164 + the copy_tile dispatcher :173-:180
//   (8-bit path only; highbd named-parked),
//   boxsum1 :430-:495, boxsum2 :497-:584, boxsum :586-:594 (the
//   horizontal+vertical prefix-boxsum family over int32 buffers with the
//   sqr flag; the edge rows/cols of the given array get TRUNCATED sums:
//   2-sums at the outermost rows/cols for r=1, 3-sums for r=2 - the walk
//   never reads outside the given width/height),
//   svt_decode_xq :597-:608 (params-aware: r[0]==0 -> xq[0]=0,
//   xq[1]=(1<<SGRPROJ_PRJ_BITS)-xqd[1]; r[1]==0 -> xq[0]=xqd[0], xq[1]=0;
//   else xq[0]=xqd[0], xq[1]=(1<<7)-xq[0]-xqd[1]; SGRPROJ_PRJ_BITS = 7,
//   restoration.h:94),
//   x_by_xplus1 :610-:625 (256 entries, entry 0 special-cased to 1),
//   one_by_x :627-:630 (25 entries = MAX_NELEM, MAX_RADIUS = 2,
//   restoration.h:110-111).
// LR2 (A8 campaign): the selfguided family :632-:962 -
//   selfguided_restoration_fast_internal :632-:764 (estimation rows
//   stepped by 2, row-parity *6/*5 kernels, assert(r == 2) at the filter),
//   selfguided_restoration_internal :766-:884 (row stride 1, 3x3 *4/*3
//   kernel, nb = 5),
//   svt_av1_selfguided_restoration_c :886-:922 (the dgd32 staging copy +
//   the r[0]/r[1] skip pair),
//   svt_apply_selfguided_restoration_c :924-:962 (tmpbuf flt0/flt1, the
//   decodeXq composition, the u/v accumulation, the >> (PRJ+RST) and the
//   clip_pixel_highbd write).
// PARKED (named, port nothing): the highbd stripe twins
// wiener_filter_stripe_highbd :987-:1008 and sgrproj_filter_stripe_highbd
// :1010-:1029, the Av1Common-walled frame walkers FilterFrameCtxt /
// filter_frame_on_tile / filter_frame_on_unit :1112-:1149+ and the tile
// walkers / boundary-line savers :1150+.
// Coverage-only slice: moves no conformance count, touches no bitstream;
// the restoration header surface stays disabled (enable_restoration 0).
// BRIEF CORRECTION (worklog): the brief's decode_xq description
// ("0 -> 96 else 128 - 3*xqd[0], xqd[1] -> 5*xqd[1]") is the OLD spec
// decode_xq and does NOT exist in this tree; the vendored :597-:608 is the
// params-aware version ported above (grep-verified).

namespace convolve {
struct ConvolveParams;
}

namespace l10_filters {

namespace restoration {

// SgrParamsType (restoration.h:86-89 shape): {r[2], s[2]} per
// sgr_params_idx. r = 0 skips the filter; the paired s is -1 (invalid).
struct SgrParamsType {
    std::int32_t r[2];
    std::int32_t s[2];
};

// LR2: the SGR constants of the reference header, verbatim values.
// SGRPROJ_BORDER_VERT / SGRPROJ_BORDER_HORZ (restoration.h:41-:42).
constexpr std::int32_t sgrprojBorderVert = 3;
constexpr std::int32_t sgrprojBorderHorz = 3;
// SGRPROJ_PRJ_BITS (:94), SGRPROJ_RST_BITS (:96), SGRPROJ_SGR_BITS (:98),
// SGRPROJ_SGR (:99).
constexpr std::int32_t sgrprojPrjBits = 7;
constexpr std::int32_t sgrprojRstBits = 4;
constexpr std::int32_t sgrprojSgrBits = 8;
constexpr std::int32_t sgrprojSgr = 1 << sgrprojSgrBits;
// MAX_RADIUS (:110); MAX_NELEM = 25 is the oneByX extent (:111).
constexpr std::int32_t maxRadius = 2;
// SGRPROJ_MTABLE_BITS (:112), SGRPROJ_RECIP_BITS (:113).
constexpr std::int32_t sgrprojMtableBits = 20;
constexpr std::int32_t sgrprojRecipBits = 12;
// RESTORATION_PROC_UNIT_PELS (:76-:78): (RESTORATION_PROC_UNIT_SIZE 64,
// :36 + RESTORATION_BORDER_HORZ/VERT = SGRPROJ_* via the :52/:61 #if, +
// RESTORATION_PADDING 20, :75) per side.
constexpr std::int32_t restorationProcUnitPels = (64 + sgrprojBorderHorz * 2 + 20) *
    (64 + sgrprojBorderVert * 2 + 20);
// RESTORATION_UNITPELS_MAX (:84): RESTORATION_UNITSIZE_MAX 256 (:80) * 3/2
// + 2*border + 16 (:81) x + 2*border + RESTORATION_UNIT_OFFSET 8 (:82-:83).
constexpr std::int32_t restorationUnitpelsMax =
    (256 * 3 / 2 + 2 * sgrprojBorderHorz + 16) * (256 * 3 / 2 + 2 * sgrprojBorderVert + 8);

// sgr_params (restoration.c:31-49): 16 rows indexed by sgr_params_idx.
extern const SgrParamsType sgrParams[16];

// boxsum1 (restoration.c:430-:495): radius-1 box sum, vertical-then-
// horizontal prefix walk. File-local static in the reference; exported for
// direct testability (named deviation, cdefSign precedent). The edge
// rows/cols of the given array get truncated sums (2-sums); no reads
// outside width/height.
void boxsum1(std::int32_t* src, std::int32_t width, std::int32_t height, std::int32_t src_stride, std::int32_t sqr,
             std::int32_t* dst, std::int32_t dst_stride);

// boxsum2 (restoration.c:497-:584): radius-2 twin of boxsum1; the outermost
// rows/cols get truncated 3-sums.
void boxsum2(std::int32_t* src, std::int32_t width, std::int32_t height, std::int32_t src_stride, std::int32_t sqr,
             std::int32_t* dst, std::int32_t dst_stride);

// boxsum (restoration.c:586-:594): the dispatch wrapper, r == 1 -> boxsum1,
// r == 2 -> boxsum2, anything else is invalid (assert(0) in the reference).
void boxsum(std::int32_t* src, std::int32_t width, std::int32_t height, std::int32_t src_stride, std::int32_t r,
            std::int32_t sqr, std::int32_t* dst, std::int32_t dst_stride);

// svt_decode_xq (restoration.c:597-:608): the params-aware xqd -> xq map
// (SGRPROJ_PRJ_BITS = 7 base, the LR2 sgrprojPrjBits constant). Named
// deviation: exported under decodeXq.
void decodeXq(const std::int32_t* xqd, std::int32_t* xq, const SgrParamsType* params);

// x_by_xplus1 (restoration.c:610-:625): 256 entries, entry 0 special-cased
// to 1, entry 255 = 256.
extern const std::int32_t xByXplus1[256];

// one_by_x (restoration.c:627-:630): 25 entries = MAX_NELEM.
extern const std::int32_t oneByX[25];

// extend_frame_lowbd (restoration.c:110-:126): fill the side borders by
// row-end pixel replication, then copy the extended first/last rows
// (width + 2*border_horz bytes) into the top/bottom borders. File-local in
// the reference; exported for direct testability (named deviation).
void extendFrameLowbd(std::uint8_t* data, std::int32_t width, std::int32_t height, std::int32_t stride,
                      std::int32_t border_horz, std::int32_t border_vert);

// extend_frame_highbd (restoration.c:128-:148): the uint16 twin - per-row
// pixel replication (no memset, the border is element-wise), then the
// extended first/last row copies scaled by sizeof(uint16). File-local in
// the reference; exported for direct testability (named deviation).
void extendFrameHighbd(std::uint8_t* data, std::int32_t width, std::int32_t height, std::int32_t stride,
                       std::int32_t border_horz, std::int32_t border_vert);

// svt_extend_frame (restoration.c:150-:157): the highbd dispatcher. The
// highbd branch is PARKED (named): assert(0), unreachable in our emission
// (enable_restoration 0, 8-bit mono); extend_frame_highbd :128-:148 is not
// ported.
void extendFrame(std::uint8_t* data, std::int32_t width, std::int32_t height, std::int32_t stride,
                 std::int32_t border_horz, std::int32_t border_vert, std::int32_t highbd);

// copy_tile_lowbd (restoration.c:159-:164): row-by-row width-byte copy.
// File-local in the reference; exported for direct testability (named
// deviation).
void copyTileLowbd(std::int32_t width, std::int32_t height, const std::uint8_t* src, std::int32_t src_stride,
                   std::uint8_t* dst, std::int32_t dst_stride);

// copy_tile_highbd (restoration.c:166-:171): the uint16 twin - width
// ELEMENTS per row (width * sizeof(uint16) bytes). File-local in the
// reference; exported for direct testability (named deviation).
void copyTileHighbd(std::int32_t width, std::int32_t height, const std::uint8_t* src, std::int32_t src_stride,
                    std::uint8_t* dst, std::int32_t dst_stride);

// copy_tile (restoration.c:173-:180): the highbd dispatcher; the highbd
// branch is PARKED (named): assert(0), copy_tile_highbd :166-:171 not
// ported.
void copyTile(std::int32_t width, std::int32_t height, const std::uint8_t* src, std::int32_t src_stride,
              std::uint8_t* dst, std::int32_t dst_stride, std::int32_t highbd);

// selfguided_restoration_fast_internal (restoration.c:632-:764): the
// radius-r boxsums over the 3-bordered dgd, the z/A/B estimation pass
// (rows stepped by 2), then the row-parity *6/*5 filter kernels. File-local
// static in the reference; exported for direct testability (named
// deviation, LR1 boxsum1 precedent). Requires r == 2 (assert) and the dgd
// buffer to carry 3 border rows/cols around the width x height content.
void selfguidedRestorationFastInternal(std::int32_t* dgd, std::int32_t width, std::int32_t height,
    std::int32_t dgd_stride, std::int32_t* dst, std::int32_t dst_stride, std::int32_t bit_depth,
    std::int32_t sgr_params_idx, std::int32_t radius_idx);

// selfguided_restoration_internal (restoration.c:766-:884): the slow twin -
// the same estimation pass with the row stride 1, then the 3x3 *4/*3
// kernel (nb = 5, no r == 2 assert). File-local static in the reference;
// exported for direct testability (named deviation).
void selfguidedRestorationInternal(std::int32_t* dgd, std::int32_t width, std::int32_t height,
    std::int32_t dgd_stride, std::int32_t* dst, std::int32_t dst_stride, std::int32_t bit_depth,
    std::int32_t sgr_params_idx, std::int32_t radius_idx);

// svt_av1_selfguided_restoration_c (restoration.c:886-:922): stage the
// 3-bordered dat8 window into a stack int32 buffer, then the r[0]/r[1]
// skip pair - fast into flt0, slow into flt1, a zero radius leaves its
// flt untouched. The highbd branch is PARKED (named): CONVERT_TO_SHORTPTR
// reads assert(0), unreachable in our 8-bit-only emission
// (enable_restoration 0).
void selfguidedRestoration(const std::uint8_t* dgd8, std::int32_t width, std::int32_t height,
    std::int32_t dgd_stride, std::int32_t* flt0, std::int32_t* flt1, std::int32_t flt_stride,
    std::int32_t sgr_params_idx, std::int32_t bit_depth, std::int32_t highbd);

// svt_apply_selfguided_restoration_c (restoration.c:924-:962): both
// filters into tmpbuf (flt1 = flt0 + RESTORATION_UNITPELS_MAX), decodeXq,
// then the per-pixel u/v accumulation, the >> (SGRPROJ_PRJ_BITS +
// SGRPROJ_RST_BITS) and the clip_pixel_highbd write. tmpbuf needs
// 2 * RESTORATION_UNITPELS_MAX int32; dat8 must carry 3 border rows/cols.
// The highbd reads/writes are PARKED (named, unreachable in our 8-bit
// emission).
void applySelfguidedRestoration(const std::uint8_t* dat8, std::int32_t width, std::int32_t height,
    std::int32_t stride, std::int32_t eps, const std::int32_t* xqd, std::uint8_t* dst8,
    std::int32_t dst_stride, std::int32_t* tmpbuf, std::int32_t bit_depth, std::int32_t highbd);

// LR3 (A8 campaign): the restoration stripe/unit family of restoration.c -
//   whole_frame_rect :51-:62 + count_units_in_tile :71-:73,
//   get_stripe_boundary_info :216-:234,
//   setup/restore_processing_stripe_boundary :249-:397,
//   wiener_filter_stripe :399-:421 (calls the landed
//   convolve::wienerConvolveAddSrc; the av1_convolve link line was added to
//   src/l10_filters/CMakeLists.txt under a judge-granted scoped court
//   order),
//   sgrproj_filter_stripe :964-:985 (calls the landed
//   applySelfguidedRestoration),
//   svt_av1_loop_restoration_filter_unit :1040-:1110 (the per-unit stripe
//   walk composing all of the above).
// Minimal struct carries, cited: FrameSize (av1_structs.h:269-:285, two
// read fields), Av1PixelRect (restoration.h:193-:195), RestorationTileLimits
// (:259-:261), RestorationStripeBoundaries (:217-:221),
// RestorationLineBuffers (:206-:215, the two save arrays only),
// WienerInfo (:167-:170, alignas(16) mirroring DECLARE_ALIGNED(16)),
// SgrprojInfo (:172-:175), RestorationUnitInfo (:182-:186),
// RestorationType (definitions.h:1421-:1428), and the stripe-geometry
// constants RESTORATION_PROC_UNIT_SIZE :36 / RESTORATION_UNIT_OFFSET :39 /
// RESTORATION_BORDER :64 / RESTORATION_CTX_VERT :68 /
// RESTORATION_EXTRA_HORZ :72 / RESTORATION_LINEBUFFER_WIDTH :199.

// Av1PixelRect (restoration.h:193-:195), minimal carry, verbatim fields.
struct Av1PixelRect {
    std::int32_t left, top, right, bottom;
};

// FrameSize (av1_structs.h:269-:285), minimal carry: whole_frame_rect
// reads ONLY frame_height and superres_upscaled_width (:58/:60); the other
// five fields are not carried (named deviation). The RS3 savers consume
// frame_width too (av1_superres_unscaled), threaded through SaverCm.
struct FrameSize {
    std::uint16_t frameHeight;
    std::uint16_t superresUpscaledWidth;
};

// The threaded Av1Common surface of the boundary-line savers
// (restoration.c:1507-:1682): the frm_size fields + the subsampling flags
// and bit depth, one field per consumed reference field (the DeblockContext
// pattern). frame_width == superres_upscaled_width selects the unscaled
// branch (av1_superres_unscaled, restoration.h:300-:302).
struct SaverCm {
    std::uint16_t frameWidth;
    std::uint16_t frameHeight;
    std::uint16_t superresUpscaledWidth;
    std::int32_t superresDenominator; // frm_size.superres_denominator (the corners fn)
    std::int32_t subsamplingX;
    std::int32_t subsamplingY;
    std::int32_t bitDepth;
    std::int32_t useHighbd; // cm->use_highbitdepth
};

// The svt_av1_upscale_normative_rows call-site wall (super_res.c, the
// resize driver - l11-walled): threaded (the A8D UpscaleNormativeRowsFn
// precedent). (src rows pointer, src stride, dst rows pointer, dst stride,
// lines_to_save, sx, bit_depth, use_highbd).
using UpscaleNormativeRowsFn = void (*)(const std::uint8_t* src, std::int32_t src_stride, std::uint8_t* dst,
    std::int32_t dst_stride, std::int32_t rows, std::int32_t sub_x, std::int32_t bit_depth,
    std::int32_t use_highbd);

// count_units_in_tile (restoration.c:71-:73): round-to-nearest division
// (the right/bottom unit may extend to up to 150% its size), floored at 1
// for tiles smaller than half a unit. File-local static in the reference;
// exported for direct testability (named deviation).
std::int32_t countUnitsInTile(std::int32_t unit_size, std::int32_t tile_size);

// whole_frame_rect (restoration.c:51-:62): the full-frame restoration rect;
// ss = is_uv && sub_*, top/left 0, bottom/right the subsampled dims.
Av1PixelRect wholeFrameRect(FrameSize* frm_size, std::int32_t sub_x, std::int32_t sub_y, std::int32_t is_uv);

// RestorationTileLimits (restoration.h:259-:261), verbatim fields.
struct RestorationTileLimits {
    std::int32_t h_start, h_end, v_start, v_end;
};

// RESTORATION_PROC_UNIT_SIZE (restoration.h:36) and RESTORATION_UNIT_OFFSET
// (restoration.h:39), the stripe-geometry constants.
constexpr std::int32_t restorationProcUnitSize = 64;
constexpr std::int32_t restorationUnitOffset = 8;
// RESTORATION_BORDER (restoration.h:64), RESTORATION_CTX_VERT (:68),
// RESTORATION_EXTRA_HORZ (:72) and RESTORATION_LINEBUFFER_WIDTH (:199 =
// RESTORATION_UNITSIZE_MAX * 3 / 2 + 2 * RESTORATION_EXTRA_HORZ).
constexpr std::int32_t restorationBorder = 3;
constexpr std::int32_t restorationCtxVert = 2;
constexpr std::int32_t restorationExtraHorz = 4;
constexpr std::int32_t restorationLinebufferWidth = 256 * 3 / 2 + 2 * restorationExtraHorz;

// get_stripe_boundary_info (restoration.c:216-:234): copy_above = 0 iff the
// stripe starts at the tile top; copy_below = 0 iff v_start + (full stripe
// height - first-stripe runit_offset) reaches tile_rect->bottom. File-local
// static in the reference; exported (named deviation).
void getStripeBoundaryInfo(const RestorationTileLimits* limits, const Av1PixelRect* tile_rect, std::int32_t ss_y,
    std::int32_t* copy_above, std::int32_t* copy_below);

// RestorationStripeBoundaries (restoration.h:217-:221), verbatim fields.
struct RestorationStripeBoundaries {
    std::uint8_t* stripe_boundary_above;
    std::uint8_t* stripe_boundary_below;
    std::int32_t stripe_boundary_stride;
    std::int32_t stripe_boundary_size;
};

// RestorationLineBuffers (restoration.h:206-:215), minimal carry: only the
// 3-line above/below save arrays the ported spans consume; the
// tmp_save_cdef/tmp_save_lr column-buffer arrays (:213-:214) are
// named-parked (used only by the vertical-edge machinery of the parked
// frame walkers).
struct RestorationLineBuffers {
    std::uint16_t tmp_save_above[restorationBorder][restorationLinebufferWidth];
    std::uint16_t tmp_save_below[restorationBorder][restorationLinebufferWidth];
};

// setup_processing_stripe_boundary (restoration.c:249-:332): overwrite the
// RESTORATION_BORDER rows above/below the stripe from the stored boundary
// lines, saving the originals into rlbs. REAL_PTR folded to identity -
// highbd is assert-parked (named deviation). opt = 1 saves/overwrites only
// the single outermost line each side (the optimized_lr path).
void setupProcessingStripeBoundary(const RestorationTileLimits* limits, const RestorationStripeBoundaries* rsb,
    std::int32_t rsb_row, std::int32_t use_highbd, std::int32_t h, std::uint8_t* data8, std::int32_t data_stride,
    RestorationLineBuffers* rlbs, std::int32_t copy_above, std::int32_t copy_below, std::int32_t opt);

// restore_processing_stripe_boundary (restoration.c:347-:397): write the
// saved boundary lines back. File-local static in the reference; exported
// (named deviation). REAL_PTR folded (highbd assert-parked).
void restoreProcessingStripeBoundary(const RestorationTileLimits* limits, const RestorationLineBuffers* rlbs,
    std::int32_t use_highbd, std::int32_t h, std::uint8_t* data8, std::int32_t data_stride, std::int32_t copy_above,
    std::int32_t copy_below, std::int32_t opt);

// SgrprojInfo (restoration.h:172-:175), verbatim fields.
struct SgrprojInfo {
    std::int32_t ep;
    std::int32_t xqd[2];
};

// InterpKernel (definitions.h:451), the 8-tap row the wiener filters use.
using WienerKernel = std::int16_t[8];

// WienerInfo (restoration.h:167-:170), verbatim field order: vfilter THEN
// hfilter. alignas(16) mirrors the reference's DECLARE_ALIGNED(16) fields -
// the wiener convolve's get_filter_base/offset mechanism selects the tap
// row BY ADDRESS ALIGNMENT, so an unaligned WienerInfo would read a
// misaligned (garbage) tap row.
// C4324 (structure padded due to alignment specifier) is expected here:
// RestorationUnitInfo inherits the 16-byte alignment; /WX would otherwise
// fail the build on the reference-mandated padding.
#pragma warning(push)
#pragma warning(disable : 4324)
struct alignas(16) WienerInfo {
    WienerKernel vfilter;
    WienerKernel hfilter;
};

// RestorationType (definitions.h:1421-:1428), verbatim enumerators.
enum RestorationType {
    RESTORE_NONE,
    RESTORE_WIENER,
    RESTORE_SGRPROJ,
    RESTORE_SWITCHABLE,
    RESTORE_SWITCHABLE_TYPES = RESTORE_SWITCHABLE,
    RESTORE_TYPES            = 4,
};

// RestorationUnitInfo (restoration.h:182-:186), verbatim fields.
struct RestorationUnitInfo {
    RestorationType restoration_type;
    WienerInfo wiener_info;
    SgrprojInfo sgrproj_info;
};
#pragma warning(pop)

// sgrproj_filter_stripe (restoration.c:964-:985): per procunit slice j,
// w = AOMMIN(procunit_width, stripe_width - j) - the PLAIN min, no
// round-up - then the landed applySelfguidedRestoration. File-local static
// in the reference; exported (named deviation). bit_depth asserted 8
// (highbd assert-parked); the highbd twin :1010-:1029 is not ported.
void sgrprojFilterStripe(const RestorationUnitInfo* rui, std::int32_t stripe_width, std::int32_t stripe_height,
    std::int32_t procunit_width, const std::uint8_t* src, std::int32_t src_stride, std::uint8_t* dst,
    std::int32_t dst_stride, std::int32_t* tmpbuf, std::int32_t bit_depth);

// wiener_filter_stripe (restoration.c:399-:421): per procunit slice j,
// w = AOMMIN(procunit_width, (stripe_width - j + 15) & ~15) - the ROUND-UP
// rule, deliberately different from sgrproj's plain min - then the landed
// convolve::wienerConvolveAddSrc. File-local static in the reference;
// exported (named deviation). bit_depth asserted 8 (highbd assert-parked);
// the highbd twin :987-:1008 is not ported.
void wienerFilterStripe(const RestorationUnitInfo* rui, std::int32_t stripe_width, std::int32_t stripe_height,
    std::int32_t procunit_width, const std::uint8_t* src, std::int32_t src_stride, std::uint8_t* dst,
    std::int32_t dst_stride, std::int32_t* tmpbuf, std::int32_t bit_depth);

// The svt_av1_highbd_wiener_convolve_add_src_c call-site wall
// (convolve.c:200-:243, the l12 CV1 park - the pinned build keeps
// CONFIG_ENABLE_HIGH_BIT_DEPTH 0): threaded (the AcQuantQtxFn /
// UpscaleNormativeRowsFn precedent). The uint8 params carry REAL uint16
// addresses under the port's alias convention (CONVERT_TO_SHORTPTR folds
// to the identity cast).
using HighbdWienerConvolveFn = void (*)(const std::uint8_t* src8, std::ptrdiff_t src_stride, std::uint8_t* dst8,
    std::ptrdiff_t dst_stride, const std::int16_t* filter_x, const std::int16_t* filter_y, std::int32_t w,
    std::int32_t h, const convolve::ConvolveParams* conv_params, std::int32_t bd);

// wiener_filter_stripe_highbd (restoration.c:987-:1008): the same ROUND-UP
// slice rule, get_conv_params_wiener(bit_depth), then the threaded hbd
// convolve per slice. tmpbuf is unread ((void)tmpbuf, 1:1). The hbd
// convolve call-site wall is threaded as highbdConvolve.
void wienerFilterStripeHighbd(const RestorationUnitInfo* rui, std::int32_t stripe_width, std::int32_t stripe_height,
    std::int32_t procunit_width, const std::uint8_t* src8, std::int32_t src_stride, std::uint8_t* dst8,
    std::int32_t dst_stride, std::int32_t* tmpbuf, std::int32_t bit_depth, HighbdWienerConvolveFn highbd_convolve);

// sgrproj_filter_stripe_highbd (restoration.c:1010-:1029): the PLAIN-MIN
// slice rule, then the landed applySelfguidedRestoration at highbd = 1
// (the S2 hbd staging resolves the callee).
void sgrprojFilterStripeHighbd(const RestorationUnitInfo* rui, std::int32_t stripe_width, std::int32_t stripe_height,
    std::int32_t procunit_width, const std::uint8_t* src8, std::int32_t src_stride, std::uint8_t* dst8,
    std::int32_t dst_stride, std::int32_t* tmpbuf, std::int32_t bit_depth);

// svt_av1_loop_restoration_filter_unit (restoration.c:1040-:1110): filter
// one restoration unit, stripe by stripe. The non-exported reference name
// is kept (it is declared non-static in the reference header). The
// StripeFilterFun dispatch table :1031-:1037 folds into the 4-way
// 2*highbd + (rtype == RESTORE_SGRPROJ) index; the highbd wiener entry
// takes the threaded convolve wall (the RS1 HighbdWienerConvolveFn), a
// trailing defaulted parameter (named deviation, the threaded-wall
// precedent; required non-null on the highbd wiener path, asserted).
// The Av1Common-walled frame walker (:1112-:1225) landed in slice E in
// restoration_pick.{h,cpp} (loopRestorationFilterFrame + the two visitors),
// driving this unit through the threaded FilterUnitFn seam.
void loopRestorationFilterUnit(std::uint8_t need_bounadaries, const RestorationTileLimits* limits,
    const RestorationUnitInfo* rui, const RestorationStripeBoundaries* rsb, RestorationLineBuffers* rlbs,
    const Av1PixelRect* tile_rect, std::int32_t tile_stripe0, std::int32_t ss_x, std::int32_t ss_y,
    std::int32_t highbd, std::int32_t bit_depth, std::uint8_t* data8, std::int32_t stride, std::uint8_t* dst8,
    std::int32_t dst_stride, std::int32_t* tmpbuf, std::int32_t optimized_lr,
    HighbdWienerConvolveFn highbd_convolve = nullptr);

// ---------------------------------------------------------------------------
// RS5 (A8E): the restoration allocation pair (restoration.c:75-:108,
// :1684-:1732). The EB_MALLOC walls thread as an allocator callback.
// ---------------------------------------------------------------------------

// RestorationInfo (restoration.h:224-:241), minimal carry: the fields the
// ported spans consume (the alloc pair, the unit walkers and the pick
// drivers).
struct RestorationInfo {
    RestorationType frameRestorationType;
    std::int32_t restorationUnitSize;
    std::int32_t unitsPerTile;
    std::int32_t vertUnitsPerTile;
    std::int32_t horzUnitsPerTile;
    RestorationUnitInfo* unitInfo;
    RestorationStripeBoundaries boundaries;
    std::int32_t optimizedLr;
};

// MI_SIZE_LOG2 (definitions.h:353) / MI_SIZE (definitions.h:354).
constexpr std::int32_t miSizeLog2 = 2;
constexpr std::int32_t miSize = 1 << miSizeLog2;
// ALIGN_POWER_OF_TWO (definitions.h:996).
constexpr std::int32_t alignPowerOfTwo(std::int32_t value, std::int32_t n) {
    return (value + ((1 << n) - 1)) & ~((1 << n) - 1);
}

// The EB_MALLOC / EB_MALLOC_ARRAY walls (svt_malloc.h; the allocation
// walls park - the caller owns the storage through this callback).
using RestAllocFn = void* (*)(std::int32_t size);

// svt_av1_alloc_restoration_struct (restoration.c:75-:108): whole_frame_rect
// over the frm_size fields (with the cm subsampling flags threaded), count_units_in_tile both dims
// (round-to-nearest, floored at 1), units_per_tile = horz * vert, then the unit_info
// allocation of 1 tile's units (ntiles = 1, the pinned single-tile walk).
void allocRestorationStruct(FrameSize* frm_size, RestorationInfo* rsi, std::int32_t is_uv, std::int32_t sub_x,
    std::int32_t sub_y, RestAllocFn alloc);

// svt_av1_alloc_restoration_buffers (restoration.c:1684-:1732): the struct
// alloc per plane, the single-tile-row stripe count (ext_h =
// RESTORATION_UNIT_OFFSET + mi_rows << MI_SIZE_LOG2; tile_stripes =
// (ext_h + 63) / 64 accumulated into rst_end_stripe[0] - the cm->tile_rows
// walk is pinned to 1 in the reference), then the per-plane boundary
// buffer sizing: plane_w = ((frame_w + ss_x) >> ss_x) + 2 * EXTRA_HORZ,
// stride = ALIGN_POWER_OF_TWO(plane_w, 5), buf_size = num_stripes * stride
// * CTX_VERT << 1. rst[3] is the pcs->rst_info carry; rst_end_stripe the
// caller's array.
void allocRestorationBuffers(const SaverCm* cm, RestorationInfo* rst, std::int32_t* rst_end_stripe,
    RestAllocFn alloc);

// ---------------------------------------------------------------------------
// RS4 (A8E): the per-plane stripe walk + the frame entry
// (restoration.c:1591-:1682).
// ---------------------------------------------------------------------------

// The threaded Yv12BufferConfig surface of
// svt_av1_loop_restoration_save_boundary_lines: per-plane buffer + stride
// and the is_uv-indexed crop dims.
struct SaverFrame {
    std::uint8_t* buf[3];
    std::int32_t stride[3];
    std::int32_t cropWidth[2];
    std::int32_t cropHeight[2];
};

// svt_aom_save_tile_row_boundary_lines (restoration.c:1591-:1662): the
// stripe walk - stripe_height = PROC_UNIT >> ss_y, offset UNIT_OFFSET >>
// ss_y; per stripe, rel_y0/y1 clamped to the tile rect (whole_frame_rect
// over the SaverCm frm_size fields); the deblock walk (after_cdef = 0)
// saves the internal boundaries through the deblock saver (the scaled
// path through the threaded upscale wall) and skips the frame edges; the
// CDEF walk (after_cdef = 1) row-duplicates ONLY the frame edges
// (frame_stripe 0 above, y1 == plane_height below).
void saveTileRowBoundaryLines(std::uint8_t* src, std::int32_t src_stride, std::int32_t src_width,
    std::int32_t src_height, std::int32_t use_highbd, std::int32_t plane, const SaverCm* cm,
    std::int32_t after_cdef, RestorationStripeBoundaries* boundaries, UpscaleNormativeRowsFn upscale_rows);

// svt_av1_loop_restoration_save_boundary_lines (restoration.c:1667-:1682):
// the 3-plane walk; boundaries[p] is the rst_info[p].boundaries of the
// reference (threaded; the alloc wall stays parked).
void loopRestorationSaveBoundaryLines(const SaverFrame* frame, const SaverCm* cm, std::int32_t after_cdef,
    RestorationStripeBoundaries* boundaries[3], UpscaleNormativeRowsFn upscale_rows);

// ---------------------------------------------------------------------------
// RS6 (A8E): svt_av1_loop_restoration_corners_in_sb
// (restoration.c:1410-:1489).
// ---------------------------------------------------------------------------

// SCALE_NUMERATOR (definitions.h:1430).
constexpr std::int32_t scaleNumerator = 8;

// The mi_size_wide/high lookup wall (utility.h, the l14 U1 surface - l10
// does not link l14): threads as (bsize, is_wide) -> the mi step count.
using MiSizeFn = std::int32_t (*)(int bsize, std::int32_t is_wide);

// svt_av1_loop_restoration_corners_in_sb (restoration.c:1410-:1489): the
// mi-unit corners of the restoration units a top-level sb covers. The
// gates: bsize != sb_size (the SeqHeader sb_size, threaded) and
// rst_info[plane].frame_restoration_type == RESTORE_NONE both return 0
// with the outs untouched; the superres arithmetic
// (mi_to_num_x = MI_SIZE * superres_denominator, denom_x = unit_size *
// SCALE_NUMERATOR, the ceil-div outs, the clamps against
// count_units_in_tile) is 1:1. tile_tl_idx = 0 * units_per_tile (the
// pinned single tile).
std::int32_t loopRestorationCornersInSb(const SaverCm* cm, const RestorationInfo* rsi, std::int32_t plane,
    std::int32_t mi_row, std::int32_t mi_col, int sb_size, int bsize, std::int32_t* rcol0, std::int32_t* rcol1,
    std::int32_t* rrow0, std::int32_t* rrow1, std::int32_t* tile_tl_idx, MiSizeFn mi_size);

// extend_lines (restoration.c:1492-:1505): per row, fill the `extend`
// columns left of col 0 with buf[0] and the columns from width with
// buf[width-1]; the hbd branch is the svt_aom_memset16 twin (the helper is
// cdef.cpp-local; the fill is the verbatim element loop of
// svt_malloc.h:95-:102 - named deviation). File-local static in the
// reference; exported for direct testability (named deviation).
void extendLines(std::uint8_t* buf, std::int32_t width, std::int32_t height, std::int32_t stride,
    std::int32_t extend, std::int32_t use_highbd);

// svt_aom_save_deblock_boundary_lines (restoration.c:1507-:1559): save
// min(RESTORATION_CTX_VERT, src_height - row) deblocked rows into the
// boundary buffer at RESTORATION_CTX_VERT*stripe (+ the
// RESTORATION_EXTRA_HORZ left offset); the single-row case duplicates it
// into the second context line; extend_lines over the upscaled width. The
// superres branch routes through the threaded upscale wall; the unscaled
// branch row-copies. The Av1Common surface is threaded as SaverCm.
void saveDeblockBoundaryLines(std::uint8_t* src_buf, std::int32_t src_stride, std::int32_t src_width,
    std::int32_t src_height, const SaverCm* cm, std::int32_t plane, std::int32_t row, std::int32_t stripe,
    std::int32_t use_highbd, std::int32_t is_above, RestorationStripeBoundaries* boundaries,
    UpscaleNormativeRowsFn upscale_rows);

// svt_aom_save_cdef_boundary_lines (restoration.c:1561-:1589): BOTH
// context lines carry the single row at 'row' (the outermost row of CDEF
// data extends the tile border), then extend_lines.
void saveCdefBoundaryLines(std::uint8_t* src_buf, std::int32_t src_stride, std::int32_t src_width,
    const SaverCm* cm, std::int32_t plane, std::int32_t row, std::int32_t stripe, std::int32_t use_highbd,
    std::int32_t is_above, RestorationStripeBoundaries* boundaries);

} // namespace restoration

} // namespace l10_filters
